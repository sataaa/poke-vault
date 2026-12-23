#!/usr/bin/env python3
"""Builds the project's home page (GitHub Pages) into a folder: site/index.html with the features,
the supported games (from protocol/games.json) and the questions filled in, site/style.css, the
pictures of docs/images, the pages of pages.py (one a folder), the coverage report of tools/coverage when given, a sitemap and
robots.txt. Python's standard library only.

    python3 site/build.py --out _site [--coverage DIR] [--base-url URL]
"""
import argparse
import datetime
import html
import json
import pathlib
import shutil
import sys

import pages

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "tools" / "coverage"))
import report  # noqa: E402

REPO_URL = "https://github.com/sataaa/poke-vault"
BASE_URL = "https://sataaa.github.io/poke-vault/"
DISCORD = "https://discord.gg/ysXzuw8jU"
LATEST = REPO_URL + "/releases/latest/download/PokeVault-windows-x64.zip"
SNAPSHOT = REPO_URL + "/releases/download/snapshot/PokeVault-snapshot-windows-x64.zip"

# (picture, heading, text): the features, each with its picture in both themes.
FEATURES = [
    ("library", "A shelf of cartridges",
     "Every dump Poke Vault knows becomes a cartridge on a shelf, sorted by console. Files it does not know are listed apart, with the reason."),
    ("stage", "Up to four games at once",
     "Each game runs inside its own drawn handheld, side by side in one window. The focused one gets the keyboard, the controller and the sound."),
    ("cable", "Link cable trading",
     "Red, Blue and Yellow, and Gold, Silver and Crystal, trade and battle over a drawn link cable, as do the Game Boy Advance games in the Cable Club. The bytes stay on this computer."),
    ("tv", "Pokémon Stadium with your saves",
     "Stadium and Stadium 2 play on a TV with a Nintendo 64 below it, with the Game Boy save you pick in the Transfer Pak, stored back when you turn it off."),
    ("gamecube", "GameCube games with a Game Boy Advance",
     "Colosseum, XD and Box play in Dolphin, with the Ruby, Sapphire, Emerald, FireRed or LeafGreen save you pick in the Game Boy Advance on port 2, its screen beside the TV."),
    ("ds", "Nintendo DS games",
     "Diamond to White 2 and the DS spin-offs play on melonDS DS with both screens, touch on the lower screen and their saves in the library."),
    ("saves", "One save library",
     "Every save is kept in one place, with backups. Import from and export to other emulators, swap saves between cartridges, and keep set-aside copies safe."),
    ("pokedex", "A Pokédex of everything you own",
     "The Pokédex on the right edge counts the Pokémon you own across all your saves, from the first generation to the fifth."),
    ("fullscreen", "Fullscreen, pixel for pixel",
     "Any game can fill the screen, in whole-number steps that keep every pixel the same size, or as large as fits."),
    ("settings", "Keyboard or controller",
     "Every game is played with the keyboard or a controller, and Poke Vault itself works with a controller too. RetroAchievements sign-in, themes and keys are in Settings."),
]

FAQ = [
    ("Does Poke Vault come with games?",
     "No. No ROMs, BIOS files or game content are included or distributed. You supply your own dumps of games you own. Poke Vault only reads your ROMs folder."),
    ("What does it download?",
     "On the first start, and only when you press Download: RetroArch with the cores the games need, from the libretro build server, and Dolphin, from the Dolphin team's server. Every file is checked against a SHA-256 hash pinned in Poke Vault. Both run unmodified."),
    ("Does it work with RetroAchievements?",
     "Yes. Sign in under Settings, RetroAchievements (hardcore is the default). Your password is never stored, only an encrypted sign-in token readable by your Windows account alone. Unlocks show as toasts, and the Trainer Card shows your progress across every game."),
    ("Where are my saves kept?",
     "In %LOCALAPPDATA%\\PokeVault, with a backup before each session. A new version of the app can replace the old folder without touching them."),
    ("Is the link cable online?",
     "No. Linked games talk through Poke Vault on this computer only, and a firewall rule (asked once) keeps other computers away from them."),
    ("Which systems does it run on?",
     "Windows 10 and 11, 64-bit. A controller is optional."),
    ("Is it affiliated with Nintendo or The Pokémon Company?",
     "No. It is an unaffiliated fan project, free and open source."),
]


def picture(name, alt, w, h, caption, eager=False):
    # A link to the full-size file; viewer.js opens it over the page instead, with the next and previous ones.
    lazy = "" if eager else ' loading="lazy"'
    return (f'<a class="zoom" href="images/readme-{name}-light.webp" data-caption="{html.escape(caption)}">'
            f'<picture><source srcset="images/readme-{name}-dark.webp" media="(prefers-color-scheme: dark)">'
            f'<img src="images/readme-{name}-light.webp" width="{w}" height="{h}" alt="{html.escape(alt)}"{lazy}></picture></a>')


def games_html(games_json):
    j = json.loads(games_json.read_text(encoding="utf-8"))
    out = []
    for con in j["consoles"]:
        titles = [g["title"] for g in j["games"] if (g.get("console") or g.get("system")) == con["id"]]
        if not titles:
            continue
        items = "".join(f"<li>{html.escape(t)}</li>" for t in titles)
        out.append(f'      <div class="card"><h3>{html.escape(con["name"])} <span>{len(titles)}</span></h3><ul>{items}</ul></div>')
    return "\n".join(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--coverage", help="the report folder of tools/coverage/coverage.sh")
    ap.add_argument("--base-url", default=BASE_URL)
    a = ap.parse_args()
    here = pathlib.Path(__file__).resolve().parent
    repo = here.parent
    out = pathlib.Path(a.out)
    base = a.base_url if a.base_url.endswith("/") else a.base_url + "/"
    if out.exists():
        shutil.rmtree(out)
    (out / "images").mkdir(parents=True)
    for f in sorted((repo / "docs" / "images").iterdir()):
        if f.suffix in (".webp", ".png", ".svg"):
            shutil.copy2(f, out / "images" / f.name)
    shutil.copy2(here / "style.css", out / "style.css")
    shutil.copy2(here / "viewer.js", out / "viewer.js")
    shutil.copy2(here / "theme.js", out / "theme.js")
    shutil.copytree(here / "fonts", out / "fonts") # Kosugi Maru, cut to the page's letters, with its licence
    sizes = json.loads((repo / "docs" / "images" / "images.json").read_text(encoding="utf-8"))
    alts = {k: v["alt"] for k, v in sizes.items()}
    cards = []
    for name, head, text in FEATURES:
        s = sizes[f"readme-{name}-light.webp"]
        cards.append(f'      <article class="card">{picture(name, alts[f"readme-{name}-light.webp"], s["width"], s["height"], head)}'
                     f"<h3>{html.escape(head)}</h3><p>{html.escape(text)}</p></article>")
    faq = "\n".join(f"    <details><summary>{html.escape(q)}</summary><p>{html.escape(ans)}</p></details>" for q, ans in FAQ)
    page = (here / "index.html").read_text(encoding="utf-8")
    for key, value in {
        "{{FEATURES}}": "\n".join(cards), "{{GAMES}}": games_html(repo / "protocol" / "games.json"), "{{FAQ}}": faq,
        "{{BASE}}": base, "{{REPO}}": REPO_URL, "{{DISCORD}}": DISCORD, "{{LATEST_ZIP}}": LATEST, "{{LATEST_SHA}}": LATEST + ".sha256", "{{SNAPSHOT_ZIP}}": SNAPSHOT,
        "{{SNAPSHOT_SHA}}": SNAPSHOT + ".sha256", "{{BUILD_DATE}}": datetime.date.today().isoformat(),
    }.items():
        page = page.replace(key, value)
    if "{{" in page:
        raise SystemExit("build.py: a marker was left in index.html")
    (out / "index.html").write_text(page, encoding="utf-8")
    names = {}
    for name in pages.PAGES:
        pic = pages.PAGES[name][4]
        s = sizes[f"readme-{pic}-light.webp"]
        names[name] = pages.feature_page(name, picture(pic, alts[f"readme-{pic}-light.webp"], s["width"], s["height"], pages.PAGES[name][2], eager=True))
    names["guide"] = pages.guide_page((repo / "docs" / "guide.md").read_text(encoding="utf-8"), REPO_URL)
    for name, (title, description, main_html) in names.items():
        (out / name).mkdir()
        (out / name / "index.html").write_text(pages.shell(page, base, name, title, description, main_html), encoding="utf-8")
    cov = out / "coverage"
    problem = report.problem_with(pathlib.Path(a.coverage)) if a.coverage else "none given"
    if not problem:
        shutil.copytree(a.coverage, cov)
    else:
        print(f"site: no coverage report ({problem})")
        report.write_unavailable(cov)
    # Without dates: each build would call every page new, and search engines then stop believing them.
    (out / "sitemap.xml").write_text(
        '<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n'
        + "".join(f"  <url><loc>{base}{n}</loc></url>\n" for n in ["", *(f"{n}/" for n in names)])
        + "</urlset>\n", encoding="utf-8")
    (out / "robots.txt").write_text(f"User-agent: *\nAllow: /\nSitemap: {base}sitemap.xml\n", encoding="utf-8")
    (out / ".nojekyll").write_text("", encoding="utf-8")
    print(f"site: {out} ({sum(1 for _ in out.rglob('*') if _.is_file())} files)")


if __name__ == "__main__":
    main()
