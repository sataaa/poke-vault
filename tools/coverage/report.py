#!/usr/bin/env python3
"""The coverage report of coverage.sh: reads gcov's JSON files (one per object), keeps the files
of host/src, merges the counts of each line over every object that holds it, and writes the HTML
report, two shields.io endpoint badges and report.json: what was measured, when and where, as
coverage.sh noted it in measured.json beside the tests' log.

    report.py --repo DIR --json-dir DIR --tests-log FILE --out DIR
"""
import argparse
import datetime
import gzip
import html
import json
import pathlib
import re

REPO_URL = "https://github.com/sataaa/poke-vault"
SCOPE = "the unit tests' line coverage of host/src, without the files only Windows builds"


def badge(label, message, colour):
    return json.dumps({"schemaVersion": 1, "label": label, "message": message, "color": colour}) + "\n"


def write_badges(out, coverage="unavailable", checks="unavailable", colour="lightgrey"):
    """The two badges the README shows; without a report they say so, and give no number."""
    (out / "coverage.json").write_text(badge("Linux portable coverage", coverage, colour), encoding="utf-8")
    (out / "checks.json").write_text(badge("Linux unit checks", checks, "lightgrey" if checks == "unavailable" else "blue"), encoding="utf-8")


def problem_with(folder):
    """Why a report folder cannot be shown as a measurement, or None. One without a commit and a
    time (as older ones are) cannot."""
    try:
        r = json.loads((folder / "report.json").read_text(encoding="utf-8"))
        badges = [json.loads((folder / n).read_text(encoding="utf-8")) for n in ("coverage.json", "checks.json")]
        if not re.fullmatch(r"[0-9a-f]{40}(-dirty)?", r["commit"]):
            return "it names no commit"
        measured(r)
        lines = r["lines"]
        if not (0 <= lines["run"] <= lines["all"] and lines["all"] > 0 and r["checks"] > 0 and r["platform"]):
            return "its numbers make no sense"
        if [b["message"] for b in badges] != [f"{100.0 * lines['run'] / lines['all']:.0f}%", f"{r['checks']:,}"]:
            return "its badges say something else"
        if r["commit"][:12] not in (folder / "index.html").read_text(encoding="utf-8"):
            return "its page is of another commit"
    except FileNotFoundError as e:
        return f"it has no {pathlib.Path(e.filename).name}"
    except (OSError, ValueError, KeyError, TypeError, AttributeError) as e:
        return f"{type(e).__name__}: {e}"
    return None


def measured(report):
    return datetime.datetime.strptime(report["measured"], "%Y-%m-%dT%H:%M:%SZ")


def badge_colour(pct):
    for limit, colour in ((80, "brightgreen"), (70, "green"), (60, "yellowgreen"), (50, "yellow"), (40, "orange")):
        if pct >= limit:
            return colour
    return "red"


def read_counts(repo, json_dir):
    src = (repo / "host" / "src").resolve()
    lines = {}  # relative path -> {line: count}
    for f in sorted(json_dir.glob("*.gcov.json.gz")):
        data = json.loads(gzip.decompress(f.read_bytes()))
        cwd = pathlib.Path(data.get("current_working_directory", str(repo)))
        for entry in data.get("files", []):
            path = pathlib.Path(entry["file"])
            path = (path if path.is_absolute() else cwd / path).resolve()
            try:
                rel = path.relative_to(src)
            except ValueError:
                continue  # the tests, the standard library
            counts = lines.setdefault(str(rel), {})
            for ln in entry.get("lines", []):
                n = ln["line_number"]
                counts[n] = max(counts.get(n, 0), ln["count"])
    return lines


PAGE = """<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>{title}</title>
<style>
:root {{ color-scheme: light dark; --bg:#F1ECEE; --surface:#FFFFFF; --ink:#3A2A31; --muted:#776670; --hit:#DDF3E6; --miss:#FBE0E4; --bar:#2FB06E; }}
@media (prefers-color-scheme: dark) {{ :root {{ --bg:#121114; --surface:#1D1C21; --ink:#F3F1EA; --muted:#A8A49A; --hit:#173326; --miss:#3A1A22; --bar:#3DD68C; }} }}
body {{ margin:0; padding:24px; background:var(--bg); color:var(--ink); font:15px/1.5 system-ui, sans-serif; }}
main {{ max-width:1100px; margin:auto; background:var(--surface); border-radius:24px; padding:24px 32px; }}
a {{ color:inherit; }} h1 {{ font-weight:400; }}
table {{ border-collapse:collapse; width:100%; }} td, th {{ padding:4px 8px; text-align:left; border-bottom:1px solid color-mix(in srgb, var(--muted) 25%, transparent); }}
th {{ font-weight:400; color:var(--muted); }} .num {{ text-align:right; font-variant-numeric:tabular-nums; }}
.bar {{ width:120px; height:8px; border-radius:4px; background:color-mix(in srgb, var(--muted) 25%, transparent); }}
.bar span {{ display:block; height:8px; border-radius:4px; background:var(--bar); }}
pre {{ margin:0; font:13px/1.45 ui-monospace, Consolas, monospace; }} .src td {{ border:0; padding:0 8px; vertical-align:top; }}
.hit {{ background:var(--hit); }} .miss {{ background:var(--miss); }} .ln, .cnt {{ color:var(--muted); text-align:right; }}
</style></head><body><main>
{body}
</main></body></html>
"""


def write_unavailable(out):
    """The page and the badges for a site without a report."""
    out.mkdir(parents=True, exist_ok=True)
    body = ('<h1>Poke Vault: unit test coverage</h1><p>There is no coverage report at the moment. The next nightly build that '
            'passes its unit tests brings one.</p><p><a href="../">Back to the home page</a></p>')
    (out / "index.html").write_text(PAGE.format(title="Poke Vault: unit test coverage", body=body), encoding="utf-8")
    write_badges(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", required=True)
    ap.add_argument("--json-dir", required=True)
    ap.add_argument("--tests-log", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    repo, out = pathlib.Path(a.repo).resolve(), pathlib.Path(a.out)
    counts = read_counts(repo, pathlib.Path(a.json_dir))
    if not counts:
        raise SystemExit("report.py: no coverage data for host/src")
    (out / "files").mkdir(parents=True, exist_ok=True)
    rows, total_hit, total_all = [], 0, 0
    for rel in sorted(counts):
        c = counts[rel]
        hit = sum(1 for n in c.values() if n > 0)
        total_hit += hit
        total_all += len(c)
        page = "files/" + rel.replace("/", "_") + ".html"
        pct = 100.0 * hit / len(c) if c else 100.0
        rows.append(f'<tr><td><a href="{page}">{html.escape(rel)}</a></td><td class="num">{hit} / {len(c)}</td>'
                    f'<td class="num">{pct:.1f} %</td><td><div class="bar"><span style="width:{pct:.0f}%"></span></div></td></tr>')
        source = (repo / "host" / "src" / rel).read_text(encoding="utf-8", errors="replace").splitlines()
        body = [f'<p><a href="../index.html">All files</a></p><h1>{html.escape(rel)}</h1><p>{hit} of {len(c)} lines run ({pct:.1f} %)</p><table class="src">']
        for i, text in enumerate(source, 1):
            cls = "" if i not in c else (' class="hit"' if c[i] > 0 else ' class="miss"')
            cnt = "" if i not in c else str(c[i])
            body.append(f'<tr{cls}><td class="ln">{i}</td><td class="cnt">{cnt}</td><td><pre>{html.escape(text)}</pre></td></tr>')
        body.append("</table>")
        (out / page).write_text(PAGE.format(title=f"{rel}: coverage", body="\n".join(body)), encoding="utf-8")
    pct = 100.0 * total_hit / total_all
    log = pathlib.Path(a.tests_log).read_text(encoding="utf-8", errors="replace")
    m = re.findall(r"(\d+) checks, (\d+) failed", log)
    if not m:
        raise SystemExit("report.py: the tests' log has no \"N checks, M failed\" line")
    checks = int(m[-1][0])
    info = json.loads(pathlib.Path(a.tests_log).with_name("measured.json").read_text(encoding="utf-8"))
    info = {"schemaVersion": 1, "commit": info["commit"], "measured": info["measured"], "platform": info["platform"], "scope": SCOPE,
            "lines": {"run": total_hit, "all": total_all}, "checks": checks}
    ran = f"{checks:,} checks"
    if named := re.findall(r"^(\d+) tests on .*, (\d+) skipped$", log, re.M):
        info["tests"], info["skipped"] = map(int, named[-1])
        ran = f"{info['tests']:,} tests ({info['skipped']:,} skipped) with {ran}"
    commit, _, changed = info["commit"].partition("-")
    body = (f"<h1>Poke Vault: unit test coverage</h1><p>The host's unit tests, run on Linux: {total_hit} of {total_all} lines "
            f"of <code>host/src</code> run ({pct:.1f} %), {ran}. The Windows-only files (the window, the game "
            f"processes) are not in this count.</p><p>Measured on {measured(info):%Y-%m-%d at %H:%M} UTC from commit "
            f'<a href="{REPO_URL}/commit/{commit}">{commit[:12]}</a>{" with local changes" if changed else ""}, on {html.escape(info["platform"])}.</p>'
            f"<table><tr><th>File</th><th class=\"num\">Lines run</th><th class=\"num\">"
            f"Coverage</th><th></th></tr>" + "\n".join(rows) + "</table>")
    (out / "index.html").write_text(PAGE.format(title="Poke Vault: unit test coverage", body=body), encoding="utf-8")
    write_badges(out, f"{pct:.0f}%", f"{checks:,}", badge_colour(pct))
    (out / "report.json").write_text(json.dumps(info, indent=2) + "\n", encoding="utf-8")
    print(f"coverage: {total_hit} of {total_all} lines ({pct:.1f} %), {checks} checks, {len(rows)} files")


if __name__ == "__main__":
    main()
