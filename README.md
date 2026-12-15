# Poke Vault

A Windows desktop app for the Game Boy Pokémon games (Red, Blue, Yellow, Gold, Silver and Crystal) and Pokémon Stadium 1 and 2. It runs up to four games at once in one window, keeps every save in one library, joins games with a link cable and boots Stadium with your Game Boy saves in its Transfer Pak. The games run in [RetroArch](https://www.retroarch.com/), exactly as the libretro team releases it, which Poke Vault downloads and sets up for you.

**No ROMs or game content are included or distributed.** You supply your own dumps.

## Status

Early development.

## Getting started

You need a Windows 10 or 11 PC (64-bit), about 1 GB of free disk space, and your own dumps of the games. No compiler and no other program is needed.

1. **Get Poke Vault.** Download the zip of the latest release from the Releases page of this repository and unpack it into a folder of its own, for example `C:\Games\PokeVault\app`. (Until a release is published there, build it once as described in [Building from source](#building-from-source).)
2. **Start `PokeVault.exe`.** The first start asks for a profile name.
3. **Get the game runtime.** The next step offers RetroArch with the two cores the games need; press **Download** (about 430 MB, from `buildbot.libretro.com`, every file checked against the hashes Poke Vault pins). It goes into `retroarch\` beside the app folder. If you already have the files, **I have the files in a folder** installs them without the network. More in [Game runtime](#game-runtime).
4. **Allow the firewall rule.** The last step asks Windows once for permission to add a rule that keeps other computers away from the games. You can skip it; see [Firewall rule](#firewall-rule) for what that changes.
5. **Choose your ROMs folder.** The Library shows **Choose your ROMs folder**; pick the folder with your dumps (`.gb`, `.gbc`, `.z64` or `.zip`). Poke Vault only reads it: nothing is copied, moved or changed. Each dump it knows becomes a cartridge on the shelf; files it does not know are listed under **Not recognised**, with what they look like. You can change the folder later in Settings.
6. **Play.** Pick a cartridge and press **Play**. The game boots inside a handheld.

These dumps are recognised, by their hashes in [`protocol/games.json`](protocol/games.json), so file names do not matter:

- Pokémon Red, Blue, Yellow, Gold and Silver (USA, Europe)
- Pokémon Crystal (USA, Europe) (Rev A)
- Pokémon Stadium (USA), the first version, not Rev A or Rev B
- Pokémon Stadium 2 (USA)

Your settings and saves are kept in `%LOCALAPPDATA%\PokeVault\` (see [Link cable](#link-cable) for what is in it), so a new version of the app can simply replace the old folder. Data folders of earlier versions load as they are.

## Using Poke Vault

`PokeVault.exe` is the cartridge shelf, the handhelds and the TV the games play on, saves and settings. Pick a cartridge and press **Play**: the game boots inside a handheld and the shelf shrinks into the top row.

Up to four games run at once, side by side in the order they were started. Click a cartridge in the top row for its details and **Start on its own** (or connected by a [link cable](#link-cable)); a fifth can start once one is turned off. Each cartridge can run only once at a time; clicking a cart that is already playing focuses its handheld.

- **Focus.** Click a game screen or press F1–F4 to focus the corresponding handheld from left to right; Ctrl+Tab and Ctrl+Shift+Tab go to the next and previous running game. The focused game gets the keyboard and sound. A newly started game takes focus. F1–F4 and Esc belong to Poke Vault and never reach a game, even while a game window has the keyboard; with Ctrl, Alt or Win held they are left to Windows, and Alt+F4 closes Poke Vault as it does over its own window. Ctrl+Tab, Ctrl+Shift+Tab, F11, Alt+Enter and Ctrl+M are Poke Vault's too while a game window has the keyboard, so in all Poke Vault takes F1–F4, Esc, F11, Ctrl+Tab, Ctrl+Shift+Tab, Alt+Enter and Ctrl+M from the games; plain Tab, Enter and M still reach them. F1–F4, Esc and F11 cannot be chosen for a Game Boy button in Settings.
- **Start by dragging.** Drag a top-row cartridge down onto the empty stage to start it on its own, or onto a running handheld to start it joined to that one by a link cable (the port it will plug into lights up). Dropped anywhere else, or when four games already run, it flies back; dropped on a handheld it cannot join, it says why. Esc cancels a drag. The cartridge's menu stays for the keyboard.
- **Handheld menu.** Click the shell around the focused game. Use Up, Down and Enter to select an item, or Esc to close the menu. Esc on the stage gives the host keyboard focus.
- **Volume.** Poke Vault has one volume for everything: every game, Stadium and its own sounds. It replaces the separate game, Stadium and UI sliders of earlier versions. Click any speaker badge, or use the volume row in Settings, to change it. Use the gauge, arrow keys or wheel. The speaker control restores the last audible level after muting. Only the focused game is heard.
- **Clock.** Gold, Silver and Crystal keep their cartridge clock with the save. While a game is off its clock runs on, as a cartridge's battery would keep it: started two hours after you saved at 10:00, the game reads 12:00.
- **Controllers.** Each handheld in the game runtime gets its own XInput controller slot, in the order the games started: the first game slot 1, the next the lowest free one. A slot is free again once its handheld is turned off. The controller chosen in Settings does not apply to the games.
- **Poke Vault by controller.** While Poke Vault's window is in front, a controller moves through the shelf, the tabs, Saves, Settings, the Pokédex and dialogs, with its buttons as printed: the D-pad or left stick moves, **A** confirms, **B** goes back or closes, **LB**/**RB** change tabs (in the Pokédex, its filters), **Menu** opens the tabs, **X** opens the selected cartridge's saves and **Y** takes back the last change while its Undo shows. Other controllers only have their Game Boy A, B and Start buttons from Settings (confirm, back, the tabs) and their directions: they have no tab switching, **Manage save** or Undo button. The game runtime reads controllers itself, also in the background, so a controller whose slot a running game holds is that game's alone and never moves Poke Vault: with one controller and a game running, use the mouse or keyboard for Poke Vault. While a game runs in the game runtime, a controller that is not an XInput controller does not move Poke Vault either, and neither does any controller while such a controller is plugged in (the runtime's order of controllers is then not known).
- **Hints and tips.** A line at the bottom left of the shelf, Saves, Settings, the Pokédex and dialogs names the keys, or the controller's buttons after a controller was used. Icon-only controls (the speaker badges, the Pokédex, the sound button in the top bar, the setup progress) explain themselves after half a second of hover, and a Play that is off says why; tips never cover a game screen.
- **Sounds and fullscreen.** The speaker in the top bar, or Ctrl+M, turns Poke Vault's own sounds on and off (no controller button does). F11 or Alt+Enter switches to borderless fullscreen and back; the games follow.
- **Window.** Poke Vault draws its own title strip, so clicking into a game never makes the window look inactive; it dims slightly only while another program is in front. The strip works as a Windows title bar does: drag it to move the window (or to snap it to an edge, or down to restore a maximised window), double-click it to maximise or restore, right-click it or press Alt+Space for the system menu, hover maximise on Windows 11 for the snap layouts, and resize from any edge or corner. Its minimise, maximise and close buttons can also be reached from the tabs with Up (keyboard or controller), with tooltips; close asks first while games run, as the system menu's Close does. Fullscreen has no strip.

When the Pokédex or a dialog covers the stage, game windows give way to stills and the games continue running. Closing the app with games running asks for confirmation and then turns them off together so their saves can finish.

### Game runtime

The Game Boy games and Pokémon Stadium run in [RetroArch](https://www.retroarch.com/) 1.22.2 with the Gambatte and Mupen64Plus-Next cores, exactly as the libretro team releases them. Poke Vault does not include them: the second step of the first launch, or **Settings → Game runtime**, downloads them once (about 430 MB) from `buildbot.libretro.com`. Nothing is downloaded before you press **Download**.

- Every file is checked against the SHA-256 that Poke Vault pins in [`protocol/runtime.json`](protocol/runtime.json): the two archives, and every program inside them. A file that does not match is never installed. The cores come from the 1.22.2 stable bundle, because the nightly builds change every day.
- The download continues in the background while you use the app; **Pause**, **Resume** and **Cancel** keep what was downloaded, and so does closing Poke Vault: the next download continues where it stopped.
- **I have the files in a folder** installs without the network, from a folder that holds `RetroArch.7z` and `RetroArch_cores.7z` as downloaded from the addresses in `runtime.json`, or an unpacked `RetroArch-Win64` folder with the two cores in its `cores\` folder. The same checks apply.
- It is installed in `retroarch\` beside the app folder (`D:\games\poke-vault\retroarch\` by default), and Poke Vault never changes it afterwards except through this page. Partial downloads wait in `retroarch-setup\` next to it.
- **Check files** reads every program again; **Repair** replaces only those that changed or went missing (it downloads the archive that holds them again). **Update** appears when a newer Poke Vault pins a newer runtime. While games run, Repair and Update wait.
- The archives are unpacked with the `tar.exe` that comes with Windows. On Windows 10 it cannot open `.7z` files; use an unpacked folder there.
- Until the runtime is installed, **Play** says so and stays off.

### Firewall rule

Poke Vault talks to its games over `127.0.0.1` only. RetroArch's command interface, which it uses for that, listens on every address, and Windows asks about the network the first time a program does that. The last step of the first launch, **Continue**, adds one rule to Windows Defender Firewall instead: it blocks every incoming connection to the game runtime's `retroarch.exe` from other computers, so Windows has no reason to ask and nothing on the network reaches the games. Windows asks for permission once (its administrator prompt) to add it.

- The rule is called "Poke Vault game runtime" (group "Poke Vault"): inbound, block, every protocol and profile, for `<runtime folder>\retroarch.exe` only. `pv-firewall.exe`, beside `PokeVault.exe`, is the only part that changes it, and only after the prompt; it refuses any program that is not the pinned `retroarch.exe`. Poke Vault itself only reads the rules.
- **Skip for now**, or No at the prompt, is fine: games still start. Without a verified rule, Poke Vault leaves the command interface off and relies on RetroArch saving at exit. **Settings → Game runtime** shows the rule's state (✓ Set, Not set, or Old folder when the runtime moved) with **Fix**, or **Remove**, each with one prompt.
- To see what it would do without changing anything: `pv-firewall.exe add --program "<runtime folder>\retroarch.exe" --dry-run` prints the exact rule; `pv-firewall.exe status --program ...` lists the rules for it.

### RetroAchievements

[RetroAchievements](https://retroachievements.org/) is off until you sign in. **Settings → RetroAchievements** (or the RetroAchievements row on **Settings → Game runtime**) shows "Nothing goes online until you sign in" and a **Sign in…** button.

- The sign-in card asks for your RetroAchievements username and password. Poke Vault sends them once, over HTTPS, to `retroachievements.org` and gets a sign-in token back. The password is never stored, written to a file or a log, or shown again: Poke Vault clears it from its own buffers once the request is built (and when the card closes by any way), and the field is empty afterwards. Only https is used, with TLS 1.2 or newer, and no redirect is followed.
- Only the token (with your account name) is kept, in `retroachievements.dat` in the data folder, encrypted with Windows' data protection for your Windows account: another Windows user, or another PC, cannot read it.
- When a game starts, its RetroArch config gets four settings: achievements on, your account name, the token, and hardcore or casual. They are taken out of that config (and of any copy or override of it in the game's folder) as soon as the game runs (RetroArch has read it by then), again when the game ends, at the next start of Poke Vault if it ended without cleaning up, and on Sign out. RetroArch's log, in the game's folder and the copy kept in `logs\`, has the token blanked out. If the config cannot be cleaned while the game runs, the game is turned off (its save is kept) and you are told.
- **Hardcore** (the default) or casual is a switch on the same row. It is off while games run ("Turn the games off first"), and applies from the next start.
- With achievements on, Poke Vault only reads a game's memory (for the Pokédex) and never sends it button presses, memory writes, save states, frame delay, swap interval, black frame insertion or fast-forward. The check tools refuse to drive such a game (and any game whose config is not that game's own), and unattended runs started with `--mute` never use the account. A setting that would break hardcore at a game's start makes that game start without achievements, and you are told.
- **Sign out** removes the token from this PC. Games already running stay signed in until you turn them off; a game that is still starting goes without the account. If RetroAchievements no longer accepts the saved sign-in (an expired token), the row says so with **Sign in again…** and **Sign out**.
- **Sign out** deletes the token file and takes the account out of any session config left.

### Pokémon Stadium

Stadium plays on a TV with a Nintendo 64 below it, and always alone. Starting it while Game Boys are running asks first: **Turn off and continue** saves and turns off every one of them, then starts Stadium. If one of them does not close properly, Stadium does not start. While Stadium runs, a Game Boy cartridge in the top row offers **Turn off Stadium and start**.

- **Dumps.** Stadium and Stadium 2 run in the Mupen64Plus-Next core on Vulkan, in a 4:3 picture on the TV. Stadium needs Pokémon Stadium (USA), the first version, in your ROMs folder; Stadium 2 needs Pokémon Stadium 2 (USA). Poke Vault keeps one copy of that dump and of each cartridge's Game Boy ROM in `romcache\` in its data folder, named by content, and links them for each start; the ROMs folder is only read.
- **Turn off.** Click the TV or the console, press F1, or press the right stick in on any controller that has a port, and choose **Turn off**.
- **Buttons.** The keyboard and RetroArch's first controller play port 1, and the buttons are RetroArch's: a controller's bottom face button is A, the left one B, the left trigger Z, the shoulder buttons L and R, the right stick the C buttons.
- **Save.** Stadium has one save of its own, 128 KiB as emulators store it, with the last 10 backups next to it. It does not appear in the **Saves** tab. To go back to a backup, turn Stadium off and copy the one you want from `%LOCALAPPDATA%\PokeVault\gamedata\pokestadium\backups\` over `pokestadium.sav` in the folder above it. Stadium 2 keeps its own the same way, under `gamedata\pokestadium2\`. A copy set aside after a crash is in `%LOCALAPPDATA%\PokeVault\quarantine\` and goes to the same place.

Stadium follows the one app volume.

### Transfer Pak

Before Stadium starts, Poke Vault asks which Red, Blue or Yellow save goes into the Transfer Pak of port 1; for Stadium 2, a save of any of the six Game Boy games. One cartridge fits. Each save goes in with its game's ROM from your ROMs folder, so a game whose dump is not there offers no saves. Gold, Silver and Crystal do not work with the first Stadium.

- **Gold, Silver and Crystal in Stadium 2.** The core gives the cartridge no clock of its own: what Stadium 2 shows of a cartridge's time is meaningless. Poke Vault gives Stadium 2 the cartridge's 32 KiB of game data only and puts the save's clock back unchanged afterwards, so the clock keeps running in the Game Boy game as before. The GB Tower is not supported in Stadium or Stadium 2: it does not run in this core. Play the cartridge on the handheld instead.

- **Pick.** Click a cartridge, or use the arrow keys and Enter, or a controller's directions and its A. The same again takes it out, and so does clicking its slot. The saves in your cartridges come first, then the other saves of those games. A save without data, or one that can't be read, cannot be picked.
- **Start** starts Stadium with the cartridges you picked; the controller's Start button does the same. **No thanks** starts it with empty Transfer Paks. Esc, or the controller's B, goes back to the shelf.
- **While Stadium runs**, the saves in its ports are in use: their cartridges show the port in the top row and cannot be started, swapped, restored or deleted. To change a port, turn Stadium off.
- **Saving.** Stadium works on copies. When you turn it off, its own save and every save in a port are stored together, or none of them is, because a trade or a move to Stadium's storage changes two saves at once. A cartridge Stadium only read is not stored again (Stadium writes a few bytes at the start of every one it checks), so its save keeps its time. If you turn it off in the middle of a save, Poke Vault waits a few seconds for the game to finish it; if it does not, nothing is stored and all copies are kept.
- **When something goes wrong** (a crash, or a copy that can't be stored), your saves stay as they were before the session, and all copies are kept: those of the cartridges under **Set-aside copies** in the **Saves** tab, Stadium's own in the `quarantine` folder (see **Save** above). If you traded or moved Pokémon, recover all of them together, or a Pokémon may exist twice or not at all.
- In the Pokémon Lab, trading and moving Pokémon need a save with the Pokédex that was made in a Pokémon Center, as on the console.

### Link cable

Red, Blue and Yellow can trade and battle with each other over a link cable, at the counter of any Pokémon Center, as on two Game Boys; Gold, Silver and Crystal too, upstairs in any Pokémon Center. Any two of the six can be joined. Each handheld has one cable, so four games can form two pairs.

The cable needs the firewall step of the game runtime done (the block rule set): without it the games start as usual, without a cable. Poke Vault passes the bytes between the two games itself, on this computer only (`127.0.0.1`). Each game in the game runtime gets its own port from 56400 to 56420 for its whole session, even with no cable in, so a game never waits for a connection that is refused.

- **Connecting.** Right after it plugs in, the plug ends pulse softly until both games talk to each other, which happens at the receptionist. Then they stop, the plug seats with a click and **Link cable connected** shows in the top row. If one game talks and the other has not for 5 seconds, the top row says **Waiting for** the other game. Red, Blue and Yellow only talk once both players have answered the receptionist, so with them the pulse lasts until then.

- **Plug in.** With one game running, click another cartridge in the top row and choose **Start connected to** that game: it starts, and the cable plugs in by itself. For two games that already run, open the menu of either handheld and choose **Connect link cable**; with several possible partners it lists them.
- **Unplug.** Click the cable between the handhelds, or open the menu of either one, and choose **Unplug link cable**. There is no further question. Turning a game off, a crash and closing Poke Vault unplug it too. You can plug it in again at any time without restarting a game.
- **Leaving the Cable Club.** In Gold, Silver and Crystal, choose CANCEL and walk out of the room by its door: you are back on the second floor of the Pokémon Center, by the receptionist. The rooms of Red, Blue and Yellow have no way out, as on the cartridge: the receptionist saved before you went in, so turn the game off and on again (or reset it) to leave.
- **What unplugging does.** The games see what they would see if you pulled a real cable. In the game runtime, a game whose partner does not answer for a quarter of a second gets the answer of an empty cable, so neither game ever stops. At the counter, the receptionist closes the link. In the middle of a trade or battle, Red, Blue and Yellow wait for the other player forever ("Waiting...!"): turn the game off and on again. Nothing is lost: the game saved at the counter, and it saves again after every completed trade. Pulling the cable during the last moments of a trade can leave a Pokémon in both games or in neither, also as on the real thing.

Poke Vault keeps its data in `%LOCALAPPDATA%\PokeVault\`:

- `config.json` holds your settings.
- `library.json` lists the games found in your ROMs folder, every save, which save each cartridge holds, and the saves a running game is using.
- `saves\` holds the saves, one file per save, as emulators store them: the raw 32 KiB of cartridge RAM and, for Gold, Silver and Crystal once their clock exists, the 48-byte clock block that BGB, VBA-M and mGBA append (32,816 bytes in all). A cartridge's first save is `<gameId>.sav`; later ones are `<gameId>-<n>.sav`. A save belongs to one game for good. Backups and exports are copies of the same file, so they carry the clock too. Restoring an older backup that has no clock keeps the save's current one. A `<saveId>.rtc` clock file from an earlier version is moved into its save when Poke Vault starts.
- `gamedata\pokestadium\` holds Stadium's own save, `pokestadium.sav`, and its `backups\`. They stay there when you move the saves folder.
- `saves\backups\<saveId>\<time>.sav` are the backups. Before each game starts, its save is copied here, unless it is the same as the newest backup. If only the clock has moved on, the newest backup is updated instead. The last 10 per save are kept.
- `sessions\` holds the working copy a running game writes to: the 32 KiB cartridge RAM (`saves\<content>.srm`) and, for Gold, Silver and Crystal, the `.rtc` clock file beside it. It is committed to `saves\` after the game confirms its save, and when you turn the game off. Gambatte's `.rtc` holds only the time at which the clock read zero. When a game starts, the save's clock block becomes that time: the block's clock moved on by the time since the block was written, or not moved on if the block's clock is halted. A block with the day carry gets 512 more days, so the game sees the carry. Gambatte then moves its clock on by 511 days, not 512, and keeps the carry only while the game runs. So the game sees the carry and one day more than a cartridge would show, and the block stored after that session is one day later without the carry. The game asks for the clock to be set again either way. At the end the block is rebuilt from that time and the current time: days past 511 wrap and set the carry, the halt bit is clear. A save with no block gets no `.rtc`, and the game's clock starts at zero. The cartridge RAM is copied byte for byte both ways.
- `quarantine\` keeps working copies from games that crashed or were forced off, each with an `INFO.txt` naming its save. These copies are never committed on their own.
- `logs\host.log` is the log.

You can move the saves folder in Settings, for example to a synced drive. Poke Vault moves your saves and their backups there; any files already in that folder with the same names are renamed to `<name>.backup-<time>.sav` first, and Poke Vault tells you which.

### Pokédex

The Pokédex on the right edge of the window counts the Pokémon you own across all your saves. Click it, or press Esc, move right past **Settings** and press Enter, to open it. Games keep running underneath, and controllers keep playing them.

- It lists 251 Pokémon when Gold, Silver or Crystal is in your ROMs folder, otherwise 151. A Pokémon you own shows its picture, its name and one dot per game that owns it; for the others you see only the number. **All**, **Owned** and **Missing** choose what is listed.
- Every save in the library counts, whether or not it is in a cartridge or its game is in your ROMs folder. Pokémon 152 to 251 are only listed and counted while Gold, Silver or Crystal is there. Deleted saves do not count.
- Games running in the game runtime count too: when the Pokédex opens, and every 2 seconds while it is open, Poke Vault reads each running game's Pokédex from its memory (a read only, which RetroAchievements allows, also in hardcore). A Pokémon caught since that game's last save shows a ring instead of a dot, and its tile pops when it first appears. A game at its title screen, or with no save loaded yet, adds nothing. Your saves are never changed by this: once the game has saved and you have turned it off, the ring becomes a dot. This needs the firewall rule; without it a new catch appears only once the game has saved and you have turned it off.
- The pictures come from the ROM of one of your games in the ROMs folder, the first of Crystal, Gold, Silver, Yellow, Red and Blue that can be read. They are read when Poke Vault starts and kept in memory only. Red, Blue and Yellow only have pictures up to 151, so when one of them supplies the pictures for a list of 251, a Poké Ball stands in from 152 up. Without a usable ROM, every picture is a Poké Ball.
- **Minimise**, Esc or a click outside puts it away. F1–F4 do too, and focus that handheld.

### Saves

A cartridge holds one save at a time, and a game can have as many saves as you like. **Manage save** on the shelf, or the **Saves** tab, opens a cartridge to show its saves, each with the player name, play time and badges read from the save itself:

- **Put in cartridge** swaps which save the cartridge holds. No file moves; Play then boots that save. For 6 seconds the toast offers **Undo** (also Ctrl+Z, or Y on a controller), which puts the previous save back.
- **New save** and **Import .sav** go straight into the cartridge, and the save that was there stays listed. An import must be a save of that game with a valid checksum, such as one from an emulator. Red, Blue and Yellow take each other's saves, and so do Gold and Silver; Crystal takes only its own. Gold, Silver and Crystal saves may carry a clock (32,812 or 32,816 bytes).
- **Export .sav** writes a copy that loads in emulators.
- **Backups** lists the last 10 backups. **Restore** first backs up the current save, so a restore can be undone too.
- **Delete** is offered for a save that is in no cartridge, after a confirmation. Its bytes become its newest backup, and it can be restored as a new save from **Deleted saves**. For 6 seconds the toast also offers **Undo**, which brings the save back as it was, under its own name.
- **Set-aside copies** from a game that stopped unexpectedly can be kept as a new save; they never overwrite one.

While a game runs, the save it uses cannot be swapped, restored, replaced or deleted. Export still works.

Each game boots from its dump in your ROMs folder, read in place. A game whose dump is not there is not on the shelf; its saves are kept and come back with it.

## Building from source

Only for working on Poke Vault itself. The build runs in WSL and uses the Microsoft compilers of Windows; the result is the same Windows x64 app. It needs no ROMs. On a six-core PC the first build takes about a minute plus the downloads; later ones only redo what changed.

1. **On Windows**, install
   - WSL 2 with Ubuntu 22.04 or newer;
   - [Git for Windows](https://git-scm.com/download/win);
   - the [Visual Studio 2022 Build Tools](https://aka.ms/vs/17/release/vs_BuildTools.exe) with the workload **Desktop development with C++** and, under its individual components, **MSVC v143 - VS 2022 C++ x64/x86 build tools (v14.44)** and a **Windows 11 SDK**.
2. **In WSL**, install

   ```bash
   sudo apt update
   sudo apt install git python3 curl unzip rsync
   ```
3. **Clone this repository** into your WSL home folder:

   ```bash
   git clone https://github.com/sataaa/poke-vault.git
   cd poke-vault
   ```
4. **Choose one folder for everything else**, on a Windows drive and without spaces in its path. It gets the folders `build` (downloads, generated and compiled files) and `app` (the finished app). Without this step it is `D:\games\poke-vault`, and the paths below assume that.

   ```bash
   export PV_ROOT=/mnt/c/poke-vault   # C:\poke-vault; not needed for D:\games\poke-vault
   echo 'export PV_ROOT=/mnt/c/poke-vault' >> ~/.bashrc   # so that every new shell has it
   ```
5. **Build**, from the folder of the repository:

   ```sh
   tools/host-build/build.sh
   ```

   It stops with a message when something is missing, and can simply be started again.
6. **Start** `app\PokeVault.exe` in that folder, by default `D:\games\poke-vault\app\PokeVault.exe`, and go on from step 2 of [Getting started](#getting-started).

After `git pull`, run the command of step 5 again. The steps, options and pinned versions of the build are in [`tools/host-build/README.md`](tools/host-build/README.md).

## Built on

- [RetroArch](https://www.retroarch.com/) (GPL-3.0) with the [Gambatte](https://github.com/libretro/gambatte-libretro) and [Mupen64Plus-Next](https://github.com/libretro/mupen64plus-libretro-nx) cores, downloaded unmodified at setup
- [OpenSiv3D](https://siv3d.github.io/) (MIT) for the app window

## Testing

None of this is needed to play.

### Options of PokeVault.exe

```bat
PokeVault.exe --data-dir D:\tmp\pv-test --play pokered
```

`--data-dir` keeps all data in another folder. `--runtime-dir DIR` uses another game runtime folder, and `--open setup-runtime`, `--open setup-firewall`, `--open game-runtime`, `--open settings` or `--open saves` starts on that screen (`--open setup-firewall-continue` also presses Continue once). `--firewall-stub <rule>,<answer>` pretends the firewall for tests: the rule at start (`ok`, `missing`, `stale`) and the answer to the permission prompt (`accept`, `decline`, `refuse`); no prompt appears and no rule changes. `--play` starts that cartridge at start, after the first look through the ROMs folder if the cartridge is not on the shelf yet; without an installed game runtime nothing starts and `host.log` says why. A comma list such as `--play pokered,pokeblue` starts several side by side. `--link pokered,pokeblue` joins two of them with a cable once both run. For the window checks only, `--unplug-at S` takes every cable out at S seconds, `--open achievements` and `--open sign-in` start on the RetroAchievements row (and its sign-in card), `--achievements-server http://127.0.0.1:<port>/...` (only with `--mute` and `--data-dir`; nothing else is accepted) signs in at a pretend service on this PC instead of RetroAchievements, `--sign-in-user NAME` fills in the card's name, `--sign-out-at S` presses Sign out at S seconds and `--inert-account` gives muted games the stored account in their config with achievements off (so the clean-up can be checked; RetroArch never signs in), and `--test-pads` (only with `--mute` and `--data-dir`) lets a check program press the buttons of muted games in the game runtime and read their memory, over two more loopback ports per game written to `host.log`; `--relay-trace` (only with `--mute` and `--data-dir`) has the link cable relay write every frame, read, connection, reset and decision to `logs\relay-trace.log`, with the relay's clock and the local time it started. `--play pokestadium` starts Stadium with empty Transfer Paks; `--pak <saveId>` with it puts that save into the Transfer Pak of port 1 (the ids are in `library.json`). For pictures of the motion, `--ui-step S` moves every animation by S seconds a frame whatever the frame took (the game screens then show no pictures, and a cable plugs in no earlier than 0.3 s), `--ui-freeze T` stops them at T seconds, and `--then-open <tab>@T` changes to that tab (`library`, `saves`, `settings`) at T seconds; with `--mute` and `--data-dir` a comma list may also hold `pokedex` (open for 3 s), `pokedex-open`, `pokedex-close`, `turn-off-N` (handheld N turned off) and `wait-S` (S seconds more before the next).

### Testing a game in RetroArch

With the firewall rule set, Poke Vault checks each running game over its own local port. If the game stops answering for ten seconds, the app stops it and sets its working save aside. On a normal turn off, the app asks RetroArch to write the save before closing its window. Only a clean exit allows the library to store that copy.

Build the tools with `tools/pvprobe/build.sh` and `PV_LINK_CHECK=1 tools/host-build/build.sh` (link-check goes to `D:\games\poke-vault\build\link-check\`; neither is part of the app). Both commands below take a Red, Blue or Yellow ROM (loose or zipped) and a matching 32 KiB save in the Viridian Pokémon Center with the Pokédex and a party. Use absolute paths. From the build folder in Windows, with the runtime rule already set, run

```bat
pvprobe\pvprobe runtime --mute --runtime-dir "%RUNTIME%" --rom "%ROM%" --save "%SAVE%" --work "%CD%\checks"
link-check\link-check runtime --mute --runtime-dir "%RUNTIME%" --rom "%ROM%" --save "%SAVE%" --work "%CD%\checks"
```

Each run creates a new folder under `--work`, copies the save there, disables achievements and starts a muted game. Both tools press buttons to continue and compare the party in memory with the save. The second also saves from the game's menu, waits for the changed file before closing the window and compares it again after exit. Only the checks turn on RetroArch's network gamepad.

### Checking Gold's clock

```bat
link-check\link-check clock --mute --runtime-dir "%RUNTIME%" --rom "%GOLD%" --work "%CD%\clock-1"
```

`%GOLD%` is the Gold ROM (loose or zipped); `--work` must be a new or empty folder. Each game runs muted and without achievements, through the app's own save library in a data folder under `--work`. Without `--save FILE` (a 32 KiB Gold save), a new game is played first: the clock is set as offered, the name is GOLD, and the game is saved in the bedroom. The save RAM is kept as `gold-new-game.sav` in `--work` for later runs. Then the check reads the game's clock from its memory on the main menu:

- **later:** the save is imported with a clock of day 3 10:00:00, stored two hours ago. The game must read day 3 12:00. It is continued and saved, and the stored clock must be the one it ran on.
- **reboot:** the stored clock is moved three hours into the past, as if the game had been off for three hours. The game must read three hours more. It quits without saving, and the save RAM must be unchanged.
- **halted:** a halted clock must not be moved on.
- **carry:** a clock of day 5 10:00 with the day carry set. The game must read day 6 with the carry, and the stored clock must come back as day 6 without it (see the clock in `sessions\` below).

The time shown must be the clock plus the offset the game keeps.

### Checking the link cable in the game runtime

```bat
set GAMES=--mute --runtime-dir "%RUNTIME%" --roms D:\games\poke-vault\roms
link-check\link-check cable-saves %GAMES% --work "%CD%\cable-saves"
link-check\link-check cable trade  pokered,pokeblue --runs 3 --saves D:\games\poke-vault\build\reference\saves %GAMES% --work "%CD%\cable-1"
link-check\link-check cable battle pokegold,pokecrystal --runs 3 --saves "%CD%\cable-saves" %GAMES% --work "%CD%\cable-2"
link-check\link-check cable soak   pokesilver,pokesilver --saves "%CD%\cable-saves" %GAMES% --work "%CD%\cable-3"
link-check\link-check cable unplug pokered,pokeblue --at block --runs 2 --saves D:\games\poke-vault\build\reference\saves %GAMES% --work "%CD%\cable-4"
link-check\link-check cable off    pokered,pokeblue --runs 2 --saves D:\games\poke-vault\build\reference\saves %GAMES% --work "%CD%\cable-5"
```

`cable` starts two games in the game runtime (official RetroArch with Gambatte, muted, achievements off) with the app's own link relay between them, and plays them over the loopback command interface, so it needs the firewall step done. `--work` must be new or empty. Each run: both games walk to the receptionist, the cable plugs in, both connect, then `trade` trades the first Pokémon, `battle` plays one battle with the first move each turn (the two results must be opposite), `soak` trades twice, leaves the Cable Club (CANCEL and out of the door for Gold, Silver and Crystal; a reset for Red, Blue and Yellow) and trades once more; `trade-battle` trades once, leaves the same way and comes back for one battle (one winner, both agreeing). `stagger` is a trade where the second game talks to the receptionist 8 seconds after the first; the first game must keep running meanwhile (at least 20 samples a second in which its frame counter moved, from the plug to the room). `unplug --at menu|block|animation|battle` takes the cable out in that phase (both at the receptionist's menu, both exchanging their parties, both in the trade animation, or after the first or second turn of a battle): RetroArch must go on answering for 5 seconds (at least 20 memory reads a second, never none for over 2 seconds), then each game is reset with A+B+SELECT+START, or turned off and started again from its save when it does not take the reset, a new cable goes in and they trade (or battle) again. `off` turns one game off while both exchange their parties, as the app turns a game off: its save must be valid, the other must go on, and after a restart they trade again. These two run at real speed only. Both saves must be valid at the end, and each must hold the other's first Pokémon with everything a trade carries unchanged (species, moves, OT name and ID, experience, stat experience, DVs, level and nickname; HP, status and PP may change; the second game's copy of the start save gets another OT ID on its first Pokémon, so two copies of one save can trade too). After a pull, either game may or may not have stored the first trade, as on a real cable, so the parties must match one of those outcomes followed by the trade after the pull. A battle must leave those fields as they were. While the cable is in, the check samples a frame counter of each game every 15 ms (Gen 1: `hRandomAdd`, Gen 2: `hVBlankCounter`); the longest time it did not move between the plug and both games entering the room is the connect pause, which must be 2 seconds or less. One line per run with the relay's counters (frames passed, answers, stand-in answers, answers given at once to a game whose partner was silent, late answers dropped, longest wait); the relay's log of each run is `relay.log` in its folder.

The start saves are Red, Blue and Yellow's Viridian Pokémon Center saves (`<game>_viridian_pc_pokedex.sav`) and `<game>_cable.sav` for Gold, Silver and Crystal. `cable-saves` makes those three: a new game each (the name offered first), then, written into the running game's memory in that test run only, a party of two level 5 Pokémon and the event that opens the Cable Club, a walk upstairs in a Pokémon Center and a save in front of the trade receptionist.

### Checking the firewall rule by hand

Whether `127.0.0.1` still reaches `retroarch.exe` under the block rule can only be checked by a person, because adding the rule needs Windows' permission prompt. `tools/host-build/build.sh` puts `firewall-check.exe`, `firewall-check.bat`, a copy of `pv-firewall.exe` and `runtime.json` into `<build>\..\firewall-check\`. Copy them into a folder that also holds `retroarch\` (a game runtime install Windows has never asked about, for example a copy of one the app downloaded) and `saves\` (`red_viridian_pc_pokedex.sav`, `blue_viridian_pc_pokedex.sav`: each stands in the Viridian Pokémon Center with a Pokémon), two folders below the ROMs folder (`D:\games\poke-vault\build\firewall-gate\` with ROMs in `D:\games\poke-vault\roms\`), or give the three paths as arguments: `firewall-check.bat [retroarch.exe] [roms folder] [saves folder]`.

It adds the rule (one prompt), starts Red and Blue muted in two RetroArch windows with the command interface on and the Gambatte link as network client of a relay on `127.0.0.1`, checks `GET_STATUS` and `READ_CORE_MEMORY`, that both link clients connect, and that both games reach the Cable Club receptionist (which needs the cable to carry bytes; it presses their buttons through RetroArch's network gamepad, also on `127.0.0.1`, so do not click the two windows). Then it checks that no other rule for that `retroarch.exe` appeared, asks whether a Windows Security Alert showed, prints PASS or FAIL for each check, and asks whether to remove the rule (one more prompt). The log is `out\firewall-check.txt`. `--no-rule` rehearses everything without a rule, for a copy that Windows already allowed.

### Window checks

`link-check window onboarding|runtime|firewall|motion|settings|roms|embed|stage|cable|menus|dex|pad|frame|n64|n64-interrupt|n64-2|achievements|gen2-link --app DIR --data-dir DIR --out DIR [--save-a A.sav --save-b B.sav] [--seconds N] [--runtime-dir DIR] [--no-pad] [--games [--reference-app DIR]] [--gen2-saves DIR] [--gold GOLD.sav] [--silver SILVER.sav] [--mode battle-start|battle|trade-battle|trade-save-battle] [--runs N] [--late-console S [--late-side 0|1]] [--no-trace]` runs `PokeVault.exe` itself on a desktop nobody sees, takes pictures of its window and closes it with the normal close message: the first start with sounds off, `runtime`: the game runtime step, the Game runtime page and Settings at 1280×720 (each start gets a runtime folder inside the data folder, or the one `--runtime-dir` names, and nothing may be written to it), `firewall`: the firewall step as it opens and after the prompt was declined, refused and accepted, and the Game runtime page with the rule missing, set and stale, all with `--firewall-stub`, `motion`: a tab change stopped before, halfway and after (halfway must blend both pages, after must equal the tab opened directly, and with Animations off it must be a cut) and, with `--games` (Red and Blue from `--roms`), the start of the two linked games at set moments, which with `--reference-app` must match another build of the app except for the selected cart's lift, `cable`: Red and Blue in the game runtime with a cable (`--save-a` Red's save, Blue's beside it unless `--save-b`): the plug ends must pulse while the games do not talk yet; the check then plays both games to the Cable Club over `--test-pads`, Blue 9 seconds after Red, and requires one **Link cable connected** in the top row, no link message over a game screen, and both games running on after `--unplug-at`, `dex`: Red (`--save-a`) and a blank Blue under the Pokédex at their title screens give nothing; Red is played to its save, Pikachu's owned flag is set in its memory over `--test-pads` as a catch sets it, and the Pokédex opened again must show exactly that catch as not saved yet, with its pop, read no game while minimised and at most once every 2 s while open, and leave Red's stored save without Pikachu after turn off (with `--gen2-saves DIR`, holding `gold_cable.sav` and `crystal_cable.sav` from `cable-saves`, the same for Gold and Crystal), `pad` (needs `--save-a` with Red's save, `--runtime-dir` and `--roms`): the host UI by controller alone with presses simulated through `--then-open pad-<n>-<button>` and judged by the app's own rule (Settings and the other theme, the Pokédex open and closed, a save put in Red's cartridge and taken back with Y, another put in and taken back with a click on the toast's Undo, one deleted and brought back with Y, an Undo gone 7 s after its toast, Red started), then controller 1's press refused while Red reads its slot and controller 2's taken, Stadium's confirm cancelled with B, Yellow started and Ctrl+Tab and Ctrl+Shift+Tab moving the focus between the two, and F11's fullscreen and back, with pictures of the hint bar, the Pokédex, the Undo toast and the delete confirm at 1280×720 and 1910×1060, `frame` (the same options as `pad`): the app's own title strip, with what the window answers at each point (strip, top edge and corners, the system's edges, the three buttons, the page) restored and maximised, a window asked to be 800×500 kept at the smallest size (a 1280×720 page), the maximised inside equal to the monitor's work area, one taskbar button, the other theme's strip, the strip pictured the same with Red's window in front as with the app in front and dimmed for another program (told through `--then-open front-game|front-app|front-other|front-real`, because that desktop has no foreground window; a real `SetForegroundWindow` is tried and its outcome reported), presses on a button released over another, over the strip or outside the window acting on nothing, two clicks on maximise in one go both acting, Alt alone opening no menu mode, Red's window over its drawn screen and owned by the app after a move, the left half of the work area (where snapping puts it; Win+Left cannot be pressed there), maximise, restore, minimise and restore by the taskbar, Alt+Space's system menu at the strip, Up from the top-row carts to the buttons by a second controller while Red runs, its Close and the close button asking first, the buttons by controller with their tooltips and hint bar, and fullscreen without the strip, with pictures at 1280×720, 1910×1060, maximised and fullscreen,, and `n64` (the same options as `pad`): Stadium in the game runtime with Red's cartridge holding `--save-a`, its window owned, borderless and 4:3 on the TV, a moving picture, presses of the test pad reaching the game, the window following the app's moves and giving way to a still under the host menu, the stage of links into the ROM cache and a copy of the save, a session that only looked storing nothing new, a second start finding Stadium's own save, **No thanks** with no cartridge, **Booting…** on the TV, a RetroArch that ends by itself setting the copies aside, and the picker with one port (without the test channel it fails unless `--no-pad`), `n64-interrupt` (the same options, `--save-b` a whole Gen 1 save, Blue's reference save beside `--save-a` by default): Stadium's first session is played on the test pad into the map, where it makes its own save, and Red's cartridge is changed to `--save-b`; while the closing app stores the two saves, the check holds Red's file open without allowing it to be replaced, ends the app right after Stadium's save was replaced, requires RetroArch to end with it, and requires the next start to finish the storing with Stadium's save as 128 KiB and Red's as changed, `n64-2` (the same options as `n64`, `--gold` a Gold save, `gen2\gold_party_clock.sav` beside `--save-a` by default; one without a clock block is first played once in Gambatte to get one): Stadium 2 with Red, then Gold, in the Transfer Pak, each taken to the Game Pak Check on the test pad and pictured; the stage holds the cartridge's 32 KiB alone and no clock file, a session that only looked stores nothing, a change put into the staged copy comes back with a good checksum and Gold's clock block byte for byte, and a Gold save without a block comes back without one, `achievements` (the same options as `pad`): a pretend sign-in service on `127.0.0.1` stands in for RetroAchievements (nothing goes to the real service); a wrong password typed into the card is refused with the card and the name kept and nothing stored, the right one signs in and only an encrypted token is kept; a muted Red then starts with achievements off, no account in its config and no request to the service; with `--inert-account` the account goes into Red's config and must be gone from it once Red runs; then the token is written into RetroArch's log, the set-aside is made to fail and RetroArch is ended, and the kept session folder's config and log, the copied log and every other file of the data folder must be without it; neither password nor token may appear in plain text (UTF-8, UTF-16 or form-encoded) anywhere in the data folder (its own APPDATA included) or the check's text output (pictures are not searched); session configs left with the account (one in a kept, time-stamped folder) are scrubbed at the next start and still refused by the test tools, and one left after the start is scrubbed by Sign out; Sign out removes the token; and the Game runtime page must show everything at 1280×720 signed in and out, and `gen2-link` (the same options as `pad`): Gold and Silver joined by the app's cable, `--runs` starts in a row, each from the start saves `gen2\gold_cable.sav` and `gen2\silver_cable.sav` beside `--save-a` (or `--gold`, `--silver`), played over `--test-pads` at real speed: `battle-start` until both show their first FIGHT menu, `battle` one whole battle, `trade-battle` a trade, out of the door and back in, and a battle in the same start, `trade-save-battle` a trade, out of the door and saved, then a battle after a new start of both; each start keeps the relay's trace (`--relay-trace`, unless `--no-trace`) and the players' marks in `--out`, also when it fails, and a failure says where each game stood and whether it still ran. `--late-console S` (0 to 80) has Gold, or Silver with `--late-side 1`, use its console S seconds after the other (both seated), so the press-again-together path is taken. A game that gave up waiting at its console is pressed again only with the other one, when it is not linking, and the PASS line counts those presses; without `--late-console` of 14 or more, a press again fails the run unless the trace shows the giving up first (one request answered only with "no data" for 10 s or more, ended before the press).

### The whole journey

`link-check journey --app DIR --root NEW_DIR --runtime-from DIR --runtime-dir DIR --roms DIR --save-a RED.sav [--save-b YELLOW.sav] [--gold GOLD.sav] [--silver SILVER.sav]` carries one library through everything a new player does, with `PokeVault.exe` itself on a desktop nobody sees, every game muted and achievements off. `--root` must be a new folder; it gets the data folder (`data\`), the fresh game runtime (`retroarch\`) and the pictures and log (`evidence\`). In order:

1. **Setup** from the first start: the profile name typed in; the game runtime installed from `--runtime-from` (a folder with the pinned `RetroArch.7z` and `RetroArch_cores.7z`, or an unpacked RetroArch); the ROMs folder chosen; the firewall step with `--firewall-stub` (no prompt and no rule change). The name, ROMs folder and firewall steps are taken with controller presses on their own buttons; on the game runtime step the test step `runtime-folder` does what its **Use a folder** button does. The Windows folder dialogs are answered by the test option `--pick-folder runtime=DIR|roms=DIR`, and while it is given the app refuses every download, so the run stays offline; a press that reached **Download** fails the leg. Then `config.json` must hold the profile and the ROMs folder, the scan must know Red, Yellow, Gold, Silver, Stadium and Stadium 2, and the fresh install must hold the same `retroarch.exe` and cores as `--runtime-dir`.
2. **Red from the fresh install**: it has no firewall rule of its own, so it starts without the command interface, shows its picture and closes clean.
3. **The saves**: `--save-a` into Red's cartridge, `--save-b` into Yellow's (Yellow's Viridian save beside `--save-a` by default), `--gold` and `--silver` (`gen2\gold_cable.sav` and `gen2\silver_cable.sav` beside `--save-a`, as `cable-saves` makes them) into theirs.
4. **Red and Yellow**, then 5. **Gold and Silver**: both started and joined by the app's cable, played over the test channel at real speed: their first Pokémon traded, then out of the room (a reset for Red and Yellow, out of the door for Gold and Silver) and back in for a battle, in the same start. In the rooms of the second generation both players sit down before either uses the console, and both press A at the console again together when the game gave up waiting (the game that drives the clock waits for the other about 13 seconds). The relay's trace of each start is kept with the pictures (`--no-trace` runs without it). After each start both stored saves must be valid and hold the traded parties (every field a trade keeps), and both games must agree on the winner.
6. **Stadium** with save A in the Transfer Pak, taken past its title (its screen must change along the way): save A comes back unchanged and Stadium keeps a save of its own. 7. **Red continues** with save A: the traded party is in its memory.
8. **Stadium 2** with save A, taken past its title, with a Potion put into the bag of the Transfer Pak's copy while it runs (as moving an item in its Lab would leave it): save A is stored with it. This proves the way back into the library; the Lab itself is checked by hand. 9. **Red continues**: the party and the Potion are in its memory.

From step 3 on, every game runs from `--runtime-dir`, the install that has the firewall rule: the fresh install has none, because adding the rule is the player's own step with Windows' permission, and the rule names one program path. Only Red's boot in step 2 runs from the fresh install. Each leg's wall time is printed; a whole run takes 13 to 14 minutes, most of it the two linked legs at real speed. Seeing the traded Pokémon in Stadium's Lab, a Stadium battle and a real item move are checked by hand.

`tools/fresh-check.sh` checks a fresh install: `build` clones the repository into `build\fresh` and runs the commands of "Building from source" in a shell with only the programs the README names; `window` runs the first start and the Stadium window checks with that install; `journey` runs the journey above on a new folder `journey-N` under it (`PV_RUNTIME` must name the install with the firewall rule, `PV_RUNTIME_FROM` the folder of the game runtime's archives); `verify-untouched` shows that your own app, saves and ROMs did not change.

Pokémon is © Nintendo / Creatures / GAME FREAK. This is an unaffiliated fan project.
