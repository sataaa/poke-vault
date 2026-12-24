#!/usr/bin/env python3
"""Turns the pictures of `link-check window readme` into the README's and the home page's
pictures: docs/images/readme-<scene>-<theme>.webp, images.json (their sizes and alt text) and
og-image.png (the link preview). Needs Pillow; run by hand after the window check, then look at
every picture before committing it.

    python3 site/prepare_images.py README_CHECK_OUT_DIR
"""
import json
import pathlib
import sys

from PIL import Image, ImageDraw

SCENES = {
    "library": "Poke Vault's library: a shelf of cartridges for every supported Pokémon game, sorted by console, with the selected cartridge lifted and its Play button.",
    "saves": "The Saves page: the cartridges on the left and the saves of the selected game with their backups and buttons to import, export and swap.",
    "settings": "The Settings page: the ROMs folder, the game runtime, RetroAchievements, themes, sound and controls.",
    "pokedex": "The Pokédex open over the library: a grid of species numbers and names with the ones owned across all saves marked.",
    "stage": "Four handhelds side by side on Poke Vault's stage, two Game Boy Color and two Game Boy Advance, each screen showing a placeholder where the game runs, with the cartridges in the row above.",
    "cable": "Two Game Boy handhelds joined by a drawn link cable, each screen showing a placeholder where the game runs.",
    "tv": "Pokémon Stadium's place: a TV on a Nintendo 64 style console with a controller and Transfer Pak, its screen showing a placeholder where the game runs.",
    "gamecube": "A GameCube game on the TV with a Game Boy Advance beside it on port 2, both screens showing a placeholder where the games run.",
    "ds": "A Nintendo DS game in its handheld with both screens, each showing a placeholder where the game runs.",
    "fullscreen": "A Game Boy Advance game in fullscreen, its picture scaled in whole-number steps with black around it, showing a placeholder where the game runs.",
    "menu": "A handheld with its menu open beside it: keep playing, fullscreen, fast-forward, event Pokémon, achievements and turn off.",
    "keys": "The Nintendo 64 controller drawn beside the TV with a key on each of its buttons.",
    "buttons": "Settings, Controls: the list of buttons with the key and the controller button of each.",
    "mini": "A Pokémon mini game in its own small handheld, showing a placeholder where the game runs.",
    "copies": "The question which save a second copy of the Pokémon Trading Card Game plays with.",
    "pak": "The Transfer Pak picker before Pokémon Stadium 2 starts: Game Boy cartridges with their saves.",
    "wheel": "The event wheel with its Pokémon gifts, ready for the day's spin.",
    "challenge": "A made-up challenge under way: its badge hangs on a strap beside the handheld with its name and rule, clear of the screen.",
    "count": "A made-up count that went up, 58 of 129, on a badge beside the handheld, next to the glowing badge of a challenge.",
    "challenge-tv": "A made-up challenge under way in a GameCube game: its badge hangs under the TV.",
    "challenge-full": "A made-up challenge under way in fullscreen: its badge hangs in the black margin beside the picture.",
    "unlock": "A made-up achievement unlocked in hardcore: its badge in a gold frame, title and description above the handheld.",
    "badge-case": "The Badge Case open beside the shelf: a game's made-up achievements, unlocked ones in colour, locked ones grey.",
    "trainer-card": "The Trainer Card: progress in each game with made-up achievements.",
}


# The part of the picture that is kept (left, top, width; the window's own shape), where what it shows is small.
CLOSER = {"challenge": (260, 200, 1000), "count": (200, 160, 1200), "unlock": (300, 0, 1000)}


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    src = pathlib.Path(sys.argv[1])
    repo = pathlib.Path(__file__).resolve().parent.parent
    out = repo / "docs" / "images"
    out.mkdir(parents=True, exist_ok=True)
    meta = {}
    for scene, alt in SCENES.items():
        for theme in ("light", "dark"):
            png = src / f"readme-{scene}-{theme}.png"
            img = Image.open(png).convert("RGB")
            if scene in CLOSER:
                x, y, w = CLOSER[scene]
                img = img.crop((x, y, x + w, y + round(w * img.height / img.width)))
            name = f"readme-{scene}-{theme}.webp"
            img.save(out / name, "WEBP", quality=82, method=6)
            meta[name] = {"width": img.width, "height": img.height, "alt": alt}
    (out / "images.json").write_text(json.dumps(meta, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    # The link preview: the logo over the four handhelds, 1200 x 630.
    og = Image.new("RGB", (1200, 630), (241, 236, 238))
    logo = Image.open(out / "logo-light.png").convert("RGBA")
    lh = 84
    logo = logo.resize((round(logo.width * lh / logo.height), lh), Image.LANCZOS)
    og.paste(logo, ((1200 - logo.width) // 2, 28), logo)
    shot = Image.open(src / "readme-stage-light.png").convert("RGB")
    box_h = 630 - 28 - lh - 28 - 28
    sw = round(shot.width * box_h / shot.height)
    shot = shot.resize((sw, box_h), Image.LANCZOS)
    mask = Image.new("L", shot.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, shot.width - 1, shot.height - 1), radius=18, fill=255)
    og.paste(shot, ((1200 - sw) // 2, 28 + lh + 28), mask)
    og.save(out / "og-image.png", optimize=True)
    print(f"{len(meta)} pictures and og-image.png in {out}")


if __name__ == "__main__":
    main()
