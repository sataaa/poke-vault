<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/logo-dark.svg">
    <img src="docs/images/logo-light.svg" width="480" alt="Poke Vault">
  </picture>
</p>

<p align="center">
<a href="https://github.com/sataaa/poke-vault/actions/workflows/build.yml"><img alt="Nightly build" src="https://img.shields.io/github/actions/workflow/status/sataaa/poke-vault/build.yml?branch=main&amp;label=nightly%20build"></a>
<a href="https://github.com/sataaa/poke-vault/releases"><img alt="Latest release" src="https://img.shields.io/github/v/release/sataaa/poke-vault?label=download"></a>
<img alt="Platform: Windows 10 and 11" src="https://img.shields.io/badge/platform-Windows%2010%20%7C%2011-0078D6">
<a href="https://sataaa.github.io/poke-vault/coverage/"><img alt="Unit test coverage of the portable code, on Linux" src="https://img.shields.io/endpoint?url=https%3A%2F%2Fsataaa.github.io%2Fpoke-vault%2Fcoverage%2Fcoverage.json"></a>
<a href="https://sataaa.github.io/poke-vault/coverage/"><img alt="Unit checks, on Linux" src="https://img.shields.io/endpoint?url=https%3A%2F%2Fsataaa.github.io%2Fpoke-vault%2Fcoverage%2Fchecks.json"></a>
<a href="https://github.com/sataaa/poke-vault/commits/main"><img alt="Last commit" src="https://img.shields.io/github/last-commit/sataaa/poke-vault"></a>
<a href="https://github.com/sataaa/poke-vault/issues"><img alt="Open issues" src="https://img.shields.io/github/issues/sataaa/poke-vault"></a>
<a href="https://discord.gg/ysXzuw8jU"><img alt="Discord" src="https://img.shields.io/discord/1582922988133679106?label=Discord&amp;logo=discord"></a>
</p>

<p align="center"><b>A Pokémon game launcher and save manager for Windows, from Game Boy to Nintendo DS.</b></p>

<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/images/readme-stage-dark.webp"><img src="docs/images/readme-stage-light.webp" width="900" alt="Four handhelds side by side on Poke Vault's stage, two Game Boy Color and two Game Boy Advance, each screen showing a placeholder where the game runs, with the cartridges in the row above."></picture></p>

Poke Vault plays your own dumps of the Pokémon games on Windows: Game Boy and Game Boy Color, Game Boy Advance, Nintendo 64, GameCube, Pokémon mini and Nintendo DS. It is a frontend for [RetroArch](https://www.retroarch.com/) and [Dolphin](https://dolphin-emu.org/), which run exactly as their teams release them; Poke Vault downloads and sets up both for you. Up to four games run at once in one window, every save is kept in one library with backups, games trade over a link cable, Pokémon Stadium boots with your Game Boy saves in its Transfer Pak, and [RetroAchievements](https://retroachievements.org/) unlock as you play.

**No ROMs or game content are included or distributed.** You supply your own dumps. The pictures show Poke Vault with a placeholder where each game's picture goes.

## Features

### Play

<table>
<tr><td width="50%" valign="top"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/images/readme-library-dark.webp"><img src="docs/images/readme-library-light.webp" width="420" alt="Poke Vault's library: a shelf of cartridges for every supported Pokémon game, sorted by console, with the selected cartridge lifted and its Play button."></picture><br><b>A shelf of cartridges</b><br>Every dump Poke Vault knows becomes a cartridge on a shelf, sorted by console. Files it does not know are listed apart, with the reason.</td><td width="50%" valign="top"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/images/readme-gamecube-dark.webp"><img src="docs/images/readme-gamecube-light.webp" width="420" alt="A GameCube game on the TV with a Game Boy Advance beside it on port 2, both screens showing a placeholder where the games run."></picture><br><b>GameCube games with a Game Boy Advance</b><br>Colosseum, XD and Box play in Dolphin, with a Game Boy Advance on port 2, its screen beside the TV.</td></tr>
<tr><td width="50%" valign="top"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/images/readme-ds-dark.webp"><img src="docs/images/readme-ds-light.webp" width="420" alt="A Nintendo DS game in its handheld with both screens, each showing a placeholder where the game runs."></picture><br><b>Nintendo DS games</b><br>Diamond to White 2 and the DS spin-offs play on melonDS DS with both screens, touch on the lower screen and their saves in the library.</td><td width="50%" valign="top"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/images/readme-fullscreen-dark.webp"><img src="docs/images/readme-fullscreen-light.webp" width="420" alt="A Game Boy Advance game in fullscreen, its picture scaled in whole-number steps with black around it, showing a placeholder where the game runs."></picture><br><b>Fullscreen, pixel for pixel</b><br>Any game can fill the screen, in whole-number steps that keep every pixel the same size, or as large as fits.</td></tr>
</table>

### Achievements while you play

<table>
<tr><td width="50%" valign="top"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/images/readme-challenge-dark.webp"><img src="docs/images/readme-challenge-light.webp" width="420" alt="A made-up challenge under way: its badge hangs on a strap beside the handheld with its name and rule, clear of the screen."></picture><br><b>Challenges you are in, on a strap</b><br>When a challenge starts, its badge drops on a strap beside the handheld with its name and rule, and glows for as long as you are in it. It never covers the game.</td><td width="50%" valign="top"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/images/readme-count-dark.webp"><img src="docs/images/readme-count-light.webp" width="420" alt="A made-up count that went up, 58 of 129, on a badge beside the handheld, next to the glowing badge of a challenge."></picture><br><b>Counts as they go up</b><br>Caught another one? The badge shows the new count for a moment and goes back up.</td></tr>
<tr><td width="50%" valign="top"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/images/readme-unlock-dark.webp"><img src="docs/images/readme-unlock-light.webp" width="420" alt="A made-up achievement unlocked in hardcore: its badge in a gold frame, title and description above the handheld."></picture><br><b>Unlocks, clear of the game</b><br>Each unlock shows its badge, title and description clear of the game's picture: gold for hardcore, silver for softcore.</td><td width="50%" valign="top"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/images/readme-challenge-full-dark.webp"><img src="docs/images/readme-challenge-full-light.webp" width="420" alt="A made-up challenge under way in fullscreen: its badge hangs in the black margin beside the picture."></picture><br><b>In fullscreen as well</b><br>In fullscreen, badges and unlocks use the black margin beside the picture.</td></tr>
<tr><td width="50%" valign="top"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/images/readme-badge-case-dark.webp"><img src="docs/images/readme-badge-case-light.webp" width="420" alt="The Badge Case open beside the shelf: a game's made-up achievements, unlocked ones in colour, locked ones grey."></picture><br><b>The Badge Case</b><br>All of a game's achievements in one panel: what you have, what is missing, and which ones can be missed for good.</td><td width="50%" valign="top"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/images/readme-trainer-card-dark.webp"><img src="docs/images/readme-trainer-card-light.webp" width="420" alt="The Trainer Card: progress in each game with made-up achievements."></picture><br><b>Your Trainer Card</b><br>Your points and your progress in every game, on one card.</td></tr>
</table>

### Link cable, Transfer Pak and events

<table>
<tr><td width="50%" valign="top"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/images/readme-cable-dark.webp"><img src="docs/images/readme-cable-light.webp" width="420" alt="Two Game Boy handhelds joined by a drawn link cable, each screen showing a placeholder where the game runs."></picture><br><b>Link cable trading</b><br>Red, Blue, Yellow, Gold, Silver and Crystal trade and battle over a drawn link cable. The bytes stay on this computer.</td><td width="50%" valign="top"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/images/readme-wheel-dark.webp"><img src="docs/images/readme-wheel-light.webp" width="420" alt="The event wheel with its Pokémon gifts, ready for the day's spin."></picture><br><b>Event Pokémon, one spin a day</b><br>A wheel picks an event Pokémon that your save doesn't have yet. It arrives by the game's own trade or Mystery Gift, never by editing the save.</td></tr>
<tr><td width="50%" valign="top"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/images/readme-pak-dark.webp"><img src="docs/images/readme-pak-light.webp" width="420" alt="The Transfer Pak picker before Pokémon Stadium 2 starts: Game Boy cartridges with their saves."></picture><br><b>Your saves in Pokémon Stadium</b><br>Pick the Game Boy save that goes into the Transfer Pak. It is stored back when you turn the game off.</td><td width="50%" valign="top"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/images/readme-copies-dark.webp"><img src="docs/images/readme-copies-light.webp" width="420" alt="The question which save a second copy of the Pokémon Trading Card Game plays with."></picture><br><b>Two copies for a card duel</b><br>The Trading Card Games run twice at once, each copy with its own save, for a duel over the cable.</td></tr>
</table>

### Saves, Pokédex and settings

<table>
<tr><td width="50%" valign="top"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/images/readme-saves-dark.webp"><img src="docs/images/readme-saves-light.webp" width="420" alt="The Saves page: the cartridges on the left and the saves of the selected game with their backups and buttons to import, export and swap."></picture><br><b>One save library</b><br>Every save is kept in one place, with backups. Import from and export to other emulators, swap saves between cartridges, and keep set-aside copies safe.</td><td width="50%" valign="top"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/images/readme-pokedex-dark.webp"><img src="docs/images/readme-pokedex-light.webp" width="420" alt="The Pokédex open over the library: a grid of species numbers and names with the ones owned across all saves marked."></picture><br><b>A Pokédex of everything you own</b><br>The Pokédex on the right edge counts the Pokémon you own across all your saves, from the first generation to the fifth.</td></tr>
<tr><td width="50%" valign="top"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/images/readme-keys-dark.webp"><img src="docs/images/readme-keys-light.webp" width="420" alt="The Nintendo 64 controller drawn beside the TV with a key on each of its buttons."></picture><br><b>The keys, on the controller</b><br>Every console's buttons are drawn with the key or the controller button that works them, and light up as you press.</td><td width="50%" valign="top"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/images/readme-settings-dark.webp"><img src="docs/images/readme-settings-light.webp" width="420" alt="The Settings page: the ROMs folder, the game runtime, RetroAchievements, themes, sound and controls."></picture><br><b>Light or dark, as you like it</b><br>Poké Ball and Ultra Ball themes, or your own, with sound, folders and RetroAchievements in the same place.</td></tr>
</table>

More pictures, one for every feature, are on the [home page](https://sataaa.github.io/poke-vault/#features). The achievements in them are made up; in the app you see the real ones.

## Status

Early development. The downloads are beta versions.

## Download

You need a Windows 10 or 11 PC (64-bit), about 1 GB of free disk space, and your own dumps of the games. No compiler and no other program is needed.

**[Download the newest version](https://github.com/sataaa/poke-vault/releases/latest/download/PokeVault-windows-x64.zip)** (a zip, with its [SHA-256](https://github.com/sataaa/poke-vault/releases/latest/download/PokeVault-windows-x64.zip.sha256)). The [nightly build](https://github.com/sataaa/poke-vault/releases/download/snapshot/PokeVault-snapshot-windows-x64.zip) has the newest changes, built every night that something changed. Every version is on the [Releases page](https://github.com/sataaa/poke-vault/releases).

Unpack the zip into a folder of its own, for example `C:\Games\PokeVault\app`. The zip holds the app's own files only: `PokeVault.exe`, its firewall helper `pv-firewall.exe`, `games.json`, `runtime.json`, `themes\` (the Poké Ball and Ultra Ball themes, one folder each), `assets\` (font and sounds, with their licences), `vc-runtime\` (the Microsoft Visual C++ runtime that Dolphin needs, copied unmodified from Visual Studio), `LICENSE.txt` and `THIRD-PARTY-NOTICES.txt`. Each release also has the zip's SHA-256, in a `.sha256` file beside it.

To build it yourself instead, see [Building from source](docs/building.md#building-from-source).

## First start

1. **Start `PokeVault.exe`.** The first start asks for a profile name.
2. **Get the game runtime.** The next step offers RetroArch with the six cores the games need (Gambatte, mGBA, gpSP, Mupen64Plus-Next, PokeMini and melonDS DS) and Dolphin 2609b for the GameCube games; press **Download** (about 450 MB, from `buildbot.libretro.com` and `dl.dolphin-emu.org`, every file checked against the hashes Poke Vault pins). It goes into `retroarch\` beside the app folder. If you already have the files, **I have the files in a folder** installs them without the network. More in [Game runtime](docs/guide.md#game-runtime).
3. **Choose your ROMs folder.** Pick the folder with your dumps (see [ROMs](#roms)). Poke Vault only reads it: nothing is copied, moved or changed. You can change the folder later in Settings.
4. **Sign in to RetroAchievements (optional).** Sign in with a free [RetroAchievements](https://retroachievements.org) account to unlock achievements as you play; they show in the Badge Case and on your Trainer Card. **Create a free account** opens the site's sign-up page. Your password goes to RetroAchievements once and is never kept. **Skip for now** goes on; you can sign in any time in Settings → RetroAchievements.
5. **Allow the firewall rule.** The last step asks Windows once for permission to add a rule that keeps other computers away from the games. You can skip it; see [Firewall rule](docs/guide.md#firewall-rule) for what that changes.
6. **Play.** Pick a cartridge and press **Play**. The game boots inside a handheld.

Your settings and saves are kept in `%LOCALAPPDATA%\PokeVault\` (see [Data folder](docs/guide.md#data-folder) for what is in it), so a new version of the app can simply replace the old folder. Data folders of earlier versions load as they are.

## Supported games

| Console | Games |
|---|---|
| Game Boy | Red, Blue, Yellow |
| Game Boy Color | Gold, Silver, Crystal, Trading Card Game, Trading Card Game 2: The Invasion of Team GR!, Pinball, Puzzle Challenge |
| Game Boy Advance | Ruby, Sapphire, Emerald, FireRed, LeafGreen, Pinball: Ruby & Sapphire, Mystery Dungeon: Red Rescue Team |
| Pokémon mini | Party mini, Pinball mini, Puzzle Collection, Puzzle Collection Vol. 2, Zany Cards, Shock Tetris, Race mini, Pichu Bros. mini, Togepi no Daibouken, Breeder mini |
| Nintendo DS | Diamond, Pearl, Platinum, HeartGold, SoulSilver, Black, White, Black 2, White 2, Ranger, Ranger: Shadows of Almia, Ranger: Guardian Signs, Mystery Dungeon: Blue Rescue Team, Mystery Dungeon: Explorers of Time, Mystery Dungeon: Explorers of Darkness, Mystery Dungeon: Explorers of Sky, Dash, Trozei!, Conquest, Card Game: How to Play DS |
| Nintendo 64 | Stadium, Stadium 2, Snap, Puzzle League |
| GameCube | Colosseum, XD: Gale of Darkness, Box: Ruby & Sapphire, Channel |

Which dumps are recognised, and which play without achievements, is under [ROMs](#roms).

## ROMs

Poke Vault never provides games: bring your own dumps (`.gb`, `.gbc`, `.gba`, `.z64`, `.min` or `.zip`, and GameCube discs as `.iso`, `.gcm`, `.rvz`, `.gcz` or `.ciso`; subfolders of the ROMs folder up to three levels down are read too). Poke Vault only reads the ROMs folder: nothing is copied, moved or changed. Each dump it knows becomes a cartridge on the shelf; files it does not know are listed under **Not recognised**, grouped by reason (another version of a game, not a supported game, event distribution carts, games that cannot be played, discs waiting for the game runtime, files that cannot be read).

These dumps are recognised, by their hashes in [`protocol/games.json`](protocol/games.json), so file names do not matter:

- Pokémon Red, Blue, Yellow, Gold and Silver (USA, Europe)
- Pokémon Crystal (USA, Europe) (Rev A)
- Pokémon Ruby and Sapphire (USA, Europe) (Rev 2), Emerald (USA, Europe), FireRed and LeafGreen (USA, Europe) (Rev 1): one revision per game. Another revision is listed under **Not recognised**, naming the one that is wanted.
- Pokémon Stadium (USA); Rev A and Rev B play too, with no achievements (RetroAchievements has a set for the first version only)
- Pokémon Stadium 2 (USA)
- Pokémon Trading Card Game, Pinball and Puzzle Challenge (USA, Australia); Pokémon Trading Card Game 2: The Invasion of Team GR!, the Japanese Pokémon Card GB2 with the English translation by Artemis251 (v1.0), which you apply yourself: the untranslated game is listed under **Not recognised**, saying so
- Pokémon Pinball: Ruby & Sapphire (USA) and Mystery Dungeon: Red Rescue Team (USA, Australia)
- Pokémon Snap and Puzzle League (USA)
- Pokémon Channel (Europe, with achievements; USA without)
- Pokémon mini: Party mini (USA), Pinball mini and Puzzle Collection (USA, Europe), Zany Cards (USA, Europe), Shock Tetris (Europe), and the English translations RetroAchievements accepts of Puzzle Collection Vol. 2, Race mini and Breeder mini (Sodateyasan mini) by Mr. Blinky and of Pichu Bros. mini by NikcDC; Togepi no Daibouken (an English translation) plays with no achievements, as it has no set
- Nintendo DS: Diamond, Pearl, Platinum, HeartGold and SoulSilver (USA), Black, White, Black 2 and White 2 (USA, Europe), Ranger, Shadows of Almia and Guardian Signs (Europe), Mystery Dungeon: Blue Rescue Team, Explorers of Sky (Europe) and Explorers of Darkness (USA), Dash and Link! (Trozei!) (Europe), Conquest (USA, Australia) and Card Game: How to Play DS (Japan); Explorers of Time (Europe) plays with no achievements, as it has no set. Wireless trading between DS games is not available yet
- Pokémon Colosseum, XD: Gale of Darkness and Box: Ruby & Sapphire (USA or Europe), told by the game ID in the disc's header. Achievements need the disc RetroAchievements accepts (Colosseum USA, XD Europe, Box Europe Rev 1); another disc of the same game plays with achievements off and says why. A disc inside a `.zip` is listed under **Not recognised**: unzip it first.

Hey You, Pikachu! needs the Voice Recognition Unit, which no emulator has: it is listed under **Not recognised** as a game that cannot be played. The event distribution carts (10th Anniversary, Aura Mew, Aurora Ticket, Liechi Berry) are listed there too, as they are not games; with the Aurora Ticket one in the ROMs folder, FireRed and LeafGreen can [receive its ticket](docs/guide.md#the-aurora-ticket). The spin-offs keep their saves like the other games; the Pokédex counts only the main games.

The Game Boy, Game Boy Advance, Super Game Boy, Pokémon mini and Nintendo DS games need no BIOS (the DS games start on melonDS DS's own open BIOS and firmware). Only the Game Boy Advance plugged into a GameCube game needs your own Game Boy Advance BIOS dump: put it in the ROMs folder (it is found by its hash, also inside a `.zip`) or choose it in **Settings → Game runtime & BIOS**. It is read in place and never copied anywhere but into the running game's own folder. Without it the GameCube games play, and their Game Boy Advance port says why it is off.

## Playing

Up to four games run at once, side by side, each inside its own handheld; the focused one gets the keyboard, the controller and the sound (click its screen, press F1–F4, or the right stick on a controller). Red and Blue started on their own play with their Super Game Boy colours and border. Every game is played with the keyboard or a controller, and Poke Vault itself works with a controller too. Each save has its backups, and saves can be imported from and exported to emulators. The Pokédex on the right edge counts the Pokémon you own across all your saves.

All of it, with every key and button, is in the [player's guide](docs/guide.md): [the handhelds](docs/guide.md#playing-poke-vault), [saves](docs/guide.md#saves) and [the Pokédex](docs/guide.md#pokédex).

## Linking

- **Game Boy.** Red, Blue and Yellow trade and battle with each other over a link cable at a Pokémon Center, as on two Game Boys, and so do Gold, Silver and Crystal. Any two of the six can be joined, and four games can form two pairs. Poke Vault passes the bytes between the two games on this computer only. See [Link cable](docs/guide.md#link-cable).
- **Event Pokémon.** One spin of the wheel a day, for one of your games: Red, Blue and Yellow can win the event Mew (MARIO, 1998) and the surfing Pikachu (YOSHIRA, 1999), and Gold, Silver and Crystal the Pokémon Center New York's Celebi, shiny legendaries and special eggs, by a trade over the link cable, as from the machines at Nintendo's events: once per save, with achievements on. FireRed and LeafGreen can receive the Aurora Ticket from your own dump of its event cartridge, by the game's Mystery Gift. The DS games from Diamond to White 2 get Arceus, Darkrai, Celebi, Meloetta and many others by their own Mystery Gift over Wi-Fi, answered on your PC, once you add the certificate "Wii NWC Prod 1" from your own Wii. See [Event Pokémon](docs/guide.md#event-pokémon).
- **Game Boy Advance.** Two of Ruby, Sapphire, Emerald, FireRed and LeafGreen link for trades and battles in the Cable Club. Linked games restart on gpSP and have achievements off while linked. See [Game Boy Advance link](docs/guide.md#game-boy-advance-link).

Both need the firewall step of the first start done.

## Pokémon Stadium

Stadium and Stadium 2 play on a TV with a Nintendo 64 below it, always alone. Before Stadium starts, Poke Vault asks which Game Boy save goes into the Transfer Pak, and stores the saves back together when you turn it off. See [Pokémon Stadium](docs/guide.md#pokémon-stadium) and [Transfer Pak](docs/guide.md#transfer-pak).

## GameCube games

Colosseum, XD and Box play on the TV with a GameCube below it, always alone, in Dolphin with a user folder of their own (your own Dolphin settings are never read or written). Before one starts, Poke Vault asks which Ruby, Sapphire, Emerald, FireRed or LeafGreen save goes into the Game Boy Advance on port 2; its screen shows beside the TV, and the save comes back to the library when you turn the game off. Click the TV or the Game Boy Advance screen to play that one; the Game Boy Advance has its own keys (M, N, Y, U, O, P and the number pad). Each game's memory card file is kept in the library. See [GameCube games](docs/guide.md#gamecube-games).

## RetroAchievements

[RetroAchievements](https://retroachievements.org/) is off until you sign in, on the first start or later in **Settings → RetroAchievements**. Hardcore is the default. Your password is never stored: only an encrypted sign-in token, readable by your Windows account alone. Unlocks show as a toast, and **Achievements** shows your progress per game. See [RetroAchievements](docs/guide.md#retroachievements).

## Troubleshooting

- **Play stays off.** The game runtime is not installed yet, or it lacks a core that game needs: **Settings → Game runtime & BIOS** downloads it, or **Update** adds the core. See [Game runtime](docs/guide.md#game-runtime).
- **A game is missing from the shelf.** Its dump is not in the ROMs folder, or it is not one of the dumps listed under [ROMs](#roms): look under **Not recognised**. Its saves are kept and come back with it.
- **No link cable.** The firewall step was skipped: **Settings → Game runtime & BIOS** shows the rule with **Fix**. See [Firewall rule](docs/guide.md#firewall-rule).
- **A game stopped unexpectedly.** Its working copy is set aside, never stored over your save; **Set-aside copies** in the **Saves** tab can keep it as a new save. See [Saves](docs/guide.md#saves).

## FAQ

**Does Poke Vault come with games?** No. No ROMs, BIOS files or game content are included or distributed. You supply your own dumps of games you own, and Poke Vault only reads your ROMs folder.

**What does it download?** Only when you press **Download**: RetroArch with the cores the games need, from the libretro build server, and Dolphin, from the Dolphin team's server. Every file is checked against a SHA-256 that Poke Vault pins, and both run unmodified.

**Is the link cable online?** No. Linked games talk through Poke Vault on this computer only, and the firewall rule keeps other computers away from them.

**Where are my saves?** In `%LOCALAPPDATA%\PokeVault\`, with a backup before each session. See [Saves](docs/guide.md#saves).

**Is it affiliated with Nintendo or The Pokémon Company?** No. Poke Vault is an unaffiliated fan project.

## Documentation and community

- [Home page](https://sataaa.github.io/poke-vault/): the same tour, with the download.
- [Player's guide](docs/guide.md): every screen, key and button.
- [Building and testing](docs/building.md): building from source, the release build and the checks.
- [Host build](tools/host-build/README.md): the build's steps, options and pinned versions.
- [History](docs/history.md): how the project moved from recompiled games to RetroArch, and the commits to look at.
- [Unit test coverage](https://sataaa.github.io/poke-vault/coverage/), measured by the nightly build.
- [Third-party notices](tools/host-build/THIRD-PARTY-NOTICES.txt).
- [Discord](https://discord.gg/ysXzuw8jU): questions, help and your shelves.

## Credits

- [Dolphin](https://dolphin-emu.org/) 2609b (GPL-2.0-or-later), downloaded unmodified at setup
- [RetroArch](https://www.retroarch.com/) (GPL-3.0) with the [Gambatte](https://github.com/libretro/gambatte-libretro), [mGBA](https://github.com/libretro/mgba) (MPL-2.0), [gpSP](https://github.com/libretro/gpsp) (GPL-2.0) and [Mupen64Plus-Next](https://github.com/libretro/mupen64plus-libretro-nx), PokeMini and [melonDS DS](https://github.com/JesseTG/melonds-ds) (GPL-3.0) cores, downloaded unmodified at setup
- [OpenSiv3D](https://siv3d.github.io/) (MIT) for the app window

## Licence

Copyright © 2026 Rodrigo Godoy (Sata) and the Poke Vault contributors.

Poke Vault is free software: you can redistribute it and/or modify it under the terms of the [GNU General Public License](LICENSE) as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version. It comes without any warranty. The components it is built with keep their own licences, listed in the [third-party notices](tools/host-build/THIRD-PARTY-NOTICES.txt).

Pokémon is © Nintendo / Creatures / GAME FREAK; the licence gives no rights to its names, characters or games. This is an unaffiliated fan project.
