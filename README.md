# Poke Vault

A Windows desktop app for the Game Boy Pokémon games (Red, Blue, Yellow, Gold, Silver and Crystal), the Game Boy Advance ones (Ruby, Sapphire, Emerald, FireRed and LeafGreen), Pokémon Stadium 1 and 2, and the GameCube games Pokémon Colosseum, XD: Gale of Darkness and Box: Ruby & Sapphire, along with the spin-offs that have RetroAchievements sets on those systems (Trading Card Game 1 and 2, Pinball, Puzzle Challenge, Pinball: Ruby & Sapphire, Mystery Dungeon: Red Rescue Team, Snap, Puzzle League and Channel) the Pokémon mini games and the Nintendo DS games (Diamond to White 2, Ranger, Mystery Dungeon, Dash, Trozei!, Conquest and Card Game: How to Play DS). It runs up to four games at once in one window, keeps every save in one library, joins games with a link cable and boots Stadium with your Game Boy saves in its Transfer Pak. The games run in [RetroArch](https://www.retroarch.com/), exactly as the libretro team releases it, and the GameCube games in [Dolphin](https://dolphin-emu.org/), exactly as the Dolphin team releases it; Poke Vault downloads and sets up both for you.

**No ROMs or game content are included or distributed.** You supply your own dumps.

## Status

Early development. The downloads are beta versions.

## Download

You need a Windows 10 or 11 PC (64-bit), about 1 GB of free disk space, and your own dumps of the games. No compiler and no other program is needed.

Download the zip of the latest release from the [Releases page](https://github.com/sataaa/poke-vault/releases) and unpack it into a folder of its own, for example `C:\Games\PokeVault\app`. The zip holds the app's own files only: `PokeVault.exe`, its firewall helper `pv-firewall.exe`, `games.json`, `runtime.json`, `themes\` (the Poké Ball and Ultra Ball themes, one folder each), `assets\` (font and sounds, with their licences), `vc-runtime\` (the Microsoft Visual C++ runtime that Dolphin needs, copied unmodified from Visual Studio) and `THIRD-PARTY-NOTICES.txt`. Each release also has the zip's SHA-256, in a `.sha256` file beside it.

To build it yourself instead, see [Building from source](docs/building.md#building-from-source).

## First start

1. **Start `PokeVault.exe`.** The first start asks for a profile name.
2. **Get the game runtime.** The next step offers RetroArch with the six cores the games need (Gambatte, mGBA, gpSP, Mupen64Plus-Next, PokeMini and melonDS DS) and Dolphin 2609b for the GameCube games; press **Download** (about 450 MB, from `buildbot.libretro.com` and `dl.dolphin-emu.org`, every file checked against the hashes Poke Vault pins). It goes into `retroarch\` beside the app folder. If you already have the files, **I have the files in a folder** installs them without the network. More in [Game runtime](docs/guide.md#game-runtime).
3. **Allow the firewall rule.** The last step asks Windows once for permission to add a rule that keeps other computers away from the games. You can skip it; see [Firewall rule](docs/guide.md#firewall-rule) for what that changes.
4. **Choose your ROMs folder.** The Library shows **Choose your ROMs folder**; pick the folder with your dumps (see [ROMs](#roms)). You can change the folder later in Settings.
5. **Play.** Pick a cartridge and press **Play**. The game boots inside a handheld.

Your settings and saves are kept in `%LOCALAPPDATA%\PokeVault\` (see [Data folder](docs/guide.md#data-folder) for what is in it), so a new version of the app can simply replace the old folder. Data folders of earlier versions load as they are.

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

Hey You, Pikachu! needs the Voice Recognition Unit, which no emulator has: it is listed under **Not recognised** as a game that cannot be played. The event distribution carts (10th Anniversary, Aura Mew, Aurora Ticket, Liechi Berry) are listed there too, as they are not games. The spin-offs keep their saves like the other games; the Pokédex counts only the main games.

The Game Boy, Game Boy Advance, Super Game Boy, Pokémon mini and Nintendo DS games need no BIOS (the DS games start on melonDS DS's own open BIOS and firmware). Only the Game Boy Advance plugged into a GameCube game needs your own Game Boy Advance BIOS dump: put it in the ROMs folder (it is found by its hash, also inside a `.zip`) or choose it in **Settings → Game runtime & BIOS**. It is read in place and never copied anywhere but into the running game's own folder. Without it the GameCube games play, and their Game Boy Advance port says why it is off.

## Playing

Up to four games run at once, side by side, each inside its own handheld; the focused one gets the keyboard and sound (click its screen, or press F1–F4). Red and Blue started on their own play with their Super Game Boy colours and border. Every game is played with the keyboard or a controller, and Poke Vault itself works with a controller too. Each save has its backups, and saves can be imported from and exported to emulators. The Pokédex on the right edge counts the Pokémon you own across all your saves.

All of it, with every key and button, is in the [player's guide](docs/guide.md): [the handhelds](docs/guide.md#playing-poke-vault), [saves](docs/guide.md#saves) and [the Pokédex](docs/guide.md#pokédex).

## Linking

- **Game Boy.** Red, Blue and Yellow trade and battle with each other over a link cable at a Pokémon Center, as on two Game Boys, and so do Gold, Silver and Crystal. Any two of the six can be joined, and four games can form two pairs. Poke Vault passes the bytes between the two games on this computer only. See [Link cable](docs/guide.md#link-cable).
- **Game Boy Advance.** Two of Ruby, Sapphire, Emerald, FireRed and LeafGreen link for trades and battles in the Cable Club. Linked games restart on gpSP and have achievements off while linked. See [Game Boy Advance link](docs/guide.md#game-boy-advance-link).

Both need the firewall step of the first start done.

## Pokémon Stadium

Stadium and Stadium 2 play on a TV with a Nintendo 64 below it, always alone. Before Stadium starts, Poke Vault asks which Game Boy save goes into the Transfer Pak, and stores the saves back together when you turn it off. See [Pokémon Stadium](docs/guide.md#pokémon-stadium) and [Transfer Pak](docs/guide.md#transfer-pak).

## GameCube games

Colosseum, XD and Box play on the TV with a GameCube below it, always alone, in Dolphin with a user folder of their own (your own Dolphin settings are never read or written). Before one starts, Poke Vault asks which Ruby, Sapphire, Emerald, FireRed or LeafGreen save goes into the Game Boy Advance on port 2; its screen shows beside the TV, and the save comes back to the library when you turn the game off. Click the TV or the Game Boy Advance screen to play that one; the Game Boy Advance has its own keys (M, N, Y, U, O, P and the number pad). Each game's memory card file is kept in the library. See [GameCube games](docs/guide.md#gamecube-games).

## RetroAchievements

[RetroAchievements](https://retroachievements.org/) is off until you sign in, in **Settings → RetroAchievements**. Hardcore is the default. Your password is never stored: only an encrypted sign-in token, readable by your Windows account alone. Unlocks show as a toast, and **Achievements** shows your progress per game. See [RetroAchievements](docs/guide.md#retroachievements).

## Troubleshooting

- **Play stays off.** The game runtime is not installed yet, or it lacks a core that game needs: **Settings → Game runtime & BIOS** downloads it, or **Update** adds the core. See [Game runtime](docs/guide.md#game-runtime).
- **A game is missing from the shelf.** Its dump is not in the ROMs folder, or it is not one of the dumps listed under [ROMs](#roms): look under **Not recognised**. Its saves are kept and come back with it.
- **No link cable.** The firewall step was skipped: **Settings → Game runtime & BIOS** shows the rule with **Fix**. See [Firewall rule](docs/guide.md#firewall-rule).
- **Windows 10 cannot unpack the game runtime.** Its `tar.exe` cannot open `.7z` files; use **I have the files in a folder** with an unpacked RetroArch.
- **A game stopped unexpectedly.** Its working copy is set aside, never stored over your save; **Set-aside copies** in the **Saves** tab can keep it as a new save. See [Saves](docs/guide.md#saves).

## More

- [Player's guide](docs/guide.md): everything above in full.
- [Building and testing](docs/building.md): building from source, the release build and the checks.
- [Host build](tools/host-build/README.md): the build's steps, options and pinned versions.
- [Third-party notices](tools/host-build/THIRD-PARTY-NOTICES.txt).

## Built on

- [Dolphin](https://dolphin-emu.org/) 2609b (GPL-2.0-or-later), downloaded unmodified at setup
- [RetroArch](https://www.retroarch.com/) (GPL-3.0) with the [Gambatte](https://github.com/libretro/gambatte-libretro), [mGBA](https://github.com/libretro/mgba) (MPL-2.0), [gpSP](https://github.com/libretro/gpsp) (GPL-2.0) and [Mupen64Plus-Next](https://github.com/libretro/mupen64plus-libretro-nx), PokeMini and [melonDS DS](https://github.com/JesseTG/melonds-ds) (GPL-3.0) cores, downloaded unmodified at setup
- [OpenSiv3D](https://siv3d.github.io/) (MIT) for the app window

Pokémon is © Nintendo / Creatures / GAME FREAK. This is an unaffiliated fan project.
