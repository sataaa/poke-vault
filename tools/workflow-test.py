#!/usr/bin/env python3
"""Which jobs of .github/workflows/build.yml run for each event, worked out from the file itself:
nothing is published unless the Windows build and the Linux unit tests both passed. And of
site.yml: only main is deployed, and nothing older than what is there. Needs PyYAML.

    python3 tools/workflow-test.py
"""
import os
import pathlib
import re
import subprocess
import tempfile
import unittest

import yaml

HERE = os.path.dirname(os.path.abspath(__file__))
WORKFLOWS = os.path.join(HERE, "..", ".github", "workflows")
MAIN = "refs/heads/main"


def read(name):
    with open(os.path.join(WORKFLOWS, name), encoding="utf-8") as f:
        return yaml.safe_load(f)


def load():
    return read("build.yml")["jobs"]


def needs_of(job):
    n = job.get("needs", [])
    return [n] if isinstance(n, str) else n


def ancestors(jobs, name):
    out = set()
    for n in needs_of(jobs[name]):
        out |= {n} | ancestors(jobs, n)
    return out


def condition(text, github, results, outputs, before):
    """The job conditions this workflow uses: && || ! == != ( ), github.ref, needs.*, the status checks.
    Without a status check GitHub adds success(): every job before it, near or far, succeeded."""
    text = str(text).strip()
    text = text[3:-2].strip() if text.startswith("${{") else text
    values = {
        "success()": all(results[n] == "success" for n in before),
        "failure()": any(results[n] == "failure" for n in before),
        "cancelled()": any(results[n] == "cancelled" for n in before),
        "always()": True,
    }
    status = any(k in text for k in values)

    def value(m):
        t = m.group(0)
        if t.startswith("'") or t in ("&&", "||", "==", "!=", "!", "(", ")"):
            return {"&&": " and ", "||": " or ", "!": " not "}.get(t, t)
        if t in values:
            return str(values[t])
        parts = t.split(".")
        if parts[0] == "github":
            at = github
            for p in parts[1:]:
                at = at.get(p, "") if isinstance(at, dict) else ""
            return repr(at)
        if parts[0] == "needs" and parts[2] == "result":
            return repr(results[parts[1]])
        if parts[0] == "needs" and parts[2] == "outputs":
            return repr(outputs.get(parts[1], {}).get(parts[3], "") if results[parts[1]] == "success" else "")
        raise ValueError(f"not known here: {t}")

    word = r"'[^']*'|&&|\|\||==|!=|!|(?:success|failure|cancelled|always)\(\)|[a-z][\w.-]*|\(|\)"
    if re.sub(word, "", text).strip():
        raise ValueError(f"not known here: {text}")
    ok = bool(eval(re.sub(word, value, text), {"__builtins__": {}})) if text else True
    return ok and (status or values["success()"])


def run(event="schedule", ref=MAIN, tag="", changed=True, **ends):
    """The result of every job; `ends` says how a job that runs ends (unit_tests="failure"). `changed`
    is the answer of the first job, or "failure" when it had none."""
    jobs, results = load(), {}
    if changed == "failure":
        ends["changed"] = changed
    outputs = {"changed": {"run": "true" if changed is True else "false"}, "build": {"tag": tag, "zip": "x.zip"}}
    while len(results) < len(jobs):
        for name, job in jobs.items():
            if name in results or any(n not in results for n in needs_of(job)):
                continue
            github = {"ref": ref, "event_name": event}
            starts = condition(job.get("if", ""), github, results, outputs, ancestors(jobs, name))
            results[name] = ends.get(name.replace("-", "_"), "success") if starts else "skipped"
    return results


class Publishing(unittest.TestCase):
    def published(self, **kw):
        r = run(**kw)
        return {n for n in ("release", "snapshot") if r[n] != "skipped"}

    def test_events(self):
        for kw, want in [
            (dict(), {"snapshot"}),
            (dict(changed=False), set()),
            (dict(event="push", ref="refs/tags/v1.0.0", tag="v1.0.0"), {"release"}),
            (dict(event="workflow_dispatch", tag="v1.0.0"), {"release"}),
            (dict(event="workflow_dispatch"), {"snapshot"}),
            (dict(event="workflow_dispatch", ref="refs/heads/other"), set()),
        ]:
            with self.subTest(kw):
                self.assertEqual(self.published(**kw), want)

    def test_nothing_without_both_tests(self):
        for job in ("build", "unit_tests"):
            for end in ("failure", "cancelled", "skipped"):
                for kw in (dict(), dict(event="push", ref="refs/tags/v1.0.0", tag="v1.0.0"),
                           dict(event="workflow_dispatch", tag="v1.0.0")):
                    with self.subTest(job=job, end=end, **kw):
                        self.assertEqual(self.published(**{job: end}, **kw), set())

    def test_nothing_when_the_published_nightly_is_not_known(self):
        self.assertEqual(set(run(changed="failure").values()), {"failure", "skipped"})

    def test_unchanged_night_does_nothing(self):
        r = run(changed=False)
        self.assertEqual({n for n, end in r.items() if end != "skipped"}, {"changed"})

    def test_tests_run_for_a_tag_and_the_report_does_not(self):
        r = run(event="push", ref="refs/tags/v1.0.0", tag="v1.0.0")
        self.assertEqual((r["unit-tests"], r["coverage"]), ("success", "skipped"))

    def test_a_failed_report_holds_nothing_back(self):
        r = run(coverage="failure")
        self.assertEqual(r["snapshot"], "success")

    def test_no_report_of_failed_tests(self):
        self.assertEqual(run(unit_tests="failure")["coverage"], "skipped")

    def test_only_these_jobs_may_write(self):
        writes = {n: sorted(k for k, v in j.get("permissions", {}).items() if v == "write") for n, j in load().items()}
        self.assertEqual({n: w for n, w in writes.items() if w},
                         {"release": ["contents"], "snapshot": ["contents"]})

    def test_one_version_at_a_time(self):
        self.assertEqual(load()["release"]["concurrency"], {"group": "version-release", "cancel-in-progress": False})

    def test_actions_are_pinned(self):
        for name in ("build.yml", "site.yml"):
            for job in read(name)["jobs"].values():
                for step in job["steps"]:
                    if "uses" in step:
                        self.assertRegex(step["uses"], r"@[0-9a-f]{40}$", name)


def script(job, step, workflow="build.yml"):
    return next(s for s in read(workflow)["jobs"][job]["steps"] if s.get("id", s.get("name")) == step)["run"]


class Website(unittest.TestCase):
    def starts(self, event, ref=MAIN, source="me/app"):
        github = {"ref": ref, "event_name": event, "repository": "me/app"}
        if event == "workflow_run":
            github["event"] = {"workflow_run": {"head_repository": {"full_name": source}}}
        return condition(read("site.yml")["jobs"]["pages"]["if"], github, {}, {}, set())

    def test_only_main_is_deployed(self):
        self.assertTrue(all(self.starts(e) for e in ("push", "workflow_run", "workflow_dispatch")))
        self.assertFalse(self.starts("workflow_dispatch", ref="refs/heads/other"))
        self.assertFalse(self.starts("workflow_run", source="other/app"))

    def test_the_only_one_that_deploys(self):
        uses = [(name, s["uses"].split("@")[0]) for name in ("build.yml", "site.yml") for j in read(name)["jobs"].values()
                for s in j["steps"] if "uses" in s]
        self.assertEqual([n for n, u in uses if u == "actions/deploy-pages"], ["site.yml"])
        on = read("site.yml")[True]  # YAML reads the key `on` as true
        self.assertEqual(on["workflow_run"], {"workflows": [read("build.yml")["name"]], "types": ["completed"], "branches": ["main"]})

    def test_every_run_shows_main_as_it_is(self):
        job = read("site.yml")["jobs"]["pages"]
        self.assertEqual(job["steps"][0]["with"], {"ref": MAIN, "fetch-depth": 0, "persist-credentials": False})
        self.assertEqual(job["concurrency"], {"group": "pages", "cancel-in-progress": False})
        self.assertEqual([s["name"] for s in job["steps"] if "if" in s], ["Deploy"])

    def test_main_moves_on_meanwhile(self):
        """Not deployed only when the change starts a run of its own, by the paths of the push trigger."""
        step = script("pages", "current", "site.yml")
        paths = read("site.yml")[True]["push"]["paths"]
        self.assertEqual(re.findall(r"'([^']+)'", step), paths)
        with tempfile.TemporaryDirectory() as folder:
            def git(where, *args):
                subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.com", *args], cwd=where, check=True, capture_output=True)

            def current():
                out.write_text("")
                end = subprocess.run(["bash", "-e", "-c", step], cwd=here, env={**os.environ, "GITHUB_OUTPUT": str(out)}, capture_output=True)
                return end.returncode, out.read_text().strip()
            main, here, out = pathlib.Path(folder, "main"), pathlib.Path(folder, "here"), pathlib.Path(folder, "out")
            main.mkdir()
            git(main, "init", "-q", "-b", "main")
            git(main, "commit", "-q", "--allow-empty", "-m", "first")
            git(folder, "clone", "-q", str(main), str(here))
            self.assertEqual(current(), (0, "current=true"))
            changes = {"host/a.cpp": True, "tools/coverage/coverage.sh": True, "site/pages.py": False, "docs/a/b.md": False, "README.md": False,
                       "tools/coverage/report.py": False}
            for path, stays in changes.items():
                with self.subTest(path):
                    (main / path).parent.mkdir(parents=True, exist_ok=True)
                    (main / path).write_text("x")
                    git(main, "add", ".")
                    git(main, "commit", "-q", "-m", path)
                    self.assertEqual(current(), (0, "current=true" if stays else "current=false"))
                    git(here, "merge", "-q", "FETCH_HEAD")
            main.rename(folder + "/gone")
            self.assertNotEqual(current()[0], 0)


class FirstJob(unittest.TestCase):
    """The first job's own steps, with a stand-in for the scripts they ask."""

    def answer(self, step, event, reply, **env):
        """(exit code, the output, what the script was asked)"""
        with tempfile.TemporaryDirectory() as folder:
            out, asked = os.path.join(folder, "out"), os.path.join(folder, "asked")
            with open(os.path.join(folder, "python3"), "w", encoding="utf-8") as f:
                f.write(f'#!/bin/sh\necho "$@" >> {asked}\n{reply}\n')
            os.chmod(f.name, 0o755)
            env = {"PATH": folder + os.pathsep + os.environ["PATH"], "EVENT": event, "GITHUB_SHA": "a" * 40, "GITHUB_OUTPUT": out, **env}
            end = subprocess.run(["bash", "-e", "-c", script("changed", step)], env=env, cwd=HERE).returncode
            return end, *(pathlib.Path(f).read_text(encoding="utf-8").strip() if os.path.exists(f) else "" for f in (out, asked))

    def test_a_night_does_what_the_script_says(self):
        asked = "tools/release/snapshot.py needed " + "a" * 40
        self.assertEqual(self.answer("check", "schedule", "echo true"), (0, "run=true", asked))
        self.assertEqual(self.answer("check", "schedule", "echo false"), (0, "run=false", asked))
        self.assertEqual(self.answer("check", "schedule", "exit 1"), (1, "", asked))

    def test_by_hand_and_for_a_tag_every_run_builds(self):
        for event in ("workflow_dispatch", "push"):
            self.assertEqual(self.answer("check", event, "exit 1"), (0, "run=true", ""))

    def test_a_version_is_checked_first(self):
        head = subprocess.run(["git", "rev-parse", "HEAD"], cwd=HERE, capture_output=True, text=True, check=True).stdout.strip()
        for event, env in (("push", dict(REF_TYPE="tag", REF_NAME="v1.0.0", INPUT_TAG="")),
                           ("workflow_dispatch", dict(REF_TYPE="branch", REF_NAME="main", INPUT_TAG="v1.0.0"))):
            asked = f"tools/release/version.py check v1.0.0 {head}"
            self.assertEqual(self.answer("tag", event, "", **env), (0, "tag=v1.0.0", asked))
            self.assertEqual(self.answer("tag", event, "exit 1", **env), (1, "", asked))

    def test_no_version(self):
        for event in ("schedule", "workflow_dispatch"):
            env = dict(REF_TYPE="branch", REF_NAME="main", INPUT_TAG="")
            self.assertEqual(self.answer("tag", event, "exit 1", **env), (0, "tag=", ""))


if __name__ == "__main__":
    unittest.main()
