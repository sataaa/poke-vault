# Poke Vault

A Windows desktop app that hosts native recompilations of the Gen 1/2 Pokémon games and Pokémon Stadium. It runs several games at once in one window, with managed saves, Transfer Pak boots and link cables between instances.

**No ROMs or game content are included or distributed.** You supply your own dumps.

## Status

Early development.

## Built on

- [gb-recompiled](https://github.com/GB-Recomp/gb-recompiled) (MIT): Game Boy static recompiler
- [PokemonStadiumRecomp](https://github.com/bearfeet0511/PokemonStadiumRecomp) (GPL-3.0), via [N64Recomp](https://github.com/N64Recomp/N64Recomp), [N64ModernRuntime](https://github.com/N64Recomp/N64ModernRuntime) and [RT64](https://github.com/rt64/rt64)

## Development

Development happens in WSL2, cross-compiling to Windows x64.

## Building the GB games

Red, Blue and Yellow are recompiled on your machine from your own ROMs. Nothing ROM-derived is ever committed or distributed.

1. Put your ROM zips in one folder, by default `D:\games\poke-vault\roms\`. The accepted dumps are listed in [`protocol/games.json`](protocol/games.json). Zips are matched by hash, so their names do not matter.
2. Install the toolchain:
   - WSL (Ubuntu 22.04): `git`, `python3`, `make`, `gcc`, `curl`, `tar`, `xz`, `sha256sum`, `sha1sum`, `cmp`, `ninja`, and CMake 3.24 or newer.
   - Windows: VS 2022 Build Tools with the C++ workload, the **MSVC v143 14.44** toolset, a **Windows 10/11 SDK** and **C++ CMake tools for Windows**, plus Git.
3. From the repo root in WSL, run:

   ```sh
   tools/gb-build/build-all.sh
   ```

   The first run also sets up vcpkg (SDL2 only, a few minutes). The spokes end up in `D:\games\poke-vault\app\games\<gameId>\`, each with a copy of your ROM that Poke Vault boots it from. Generated C, objects and logs stay in `D:\games\poke-vault\build\gb\`.

See [`tools/gb-build/README.md`](tools/gb-build/README.md) for the steps, options and pins.

### Testing a spoke with pvprobe

`pvprobe` plays the host's part until the real host exists. It creates the pipe and the shared memory, starts a spoke, drives it and checks its obligations: no window, no network endpoints, nothing written to the install folder, heartbeat, frame rate and shutdown.

```sh
tools/pvprobe/build.sh        # builds D:\games\poke-vault\build\pvprobe\pvprobe.exe
```

Then, on Windows:

```bat
pvprobe boot pokered --frames 3000 --dump
pvprobe boot pokered --expect-hash 1650:EDF5413F
pvprobe boot pokeblue --expect-hash 1650:593C1EF3
pvprobe boot pokeyellow --expect-hash 1000:D77CDF67,1650:192EEF20,2900:E18B6970
pvprobe boot pokegold --frames 3700 --expect-hash 3600:9E96194B
pvprobe boot pokesilver --frames 3700 --expect-hash 3600:6E393B76
pvprobe boot pokecrystal --expect-hash 2400:4C4BBE7F
pvprobe boot pokered --frames 2400 --pads 2000:S:10 --expect-hash 2300:34E380E0,2400:34E380E0
pvprobe boot pokegold --rtc-check --mute
pvprobe boot pokecrystal --rtc-check --mute
pvprobe boot pokered --bad-version
pvprobe boot pokered --frames 600 --drop-pipe
pvprobe link pokered pokeblue --script t6
pvprobe link pokered pokeblue --script t6 --detach-at 8000
```

- Frames are written as PNG to `D:\games\poke-vault\build\pvprobe\out\`.
- `--expect-hash` compares a frame with a known hash. Red and Blue hashes are in their Super Game Boy colours, Yellow's, Gold's, Silver's and Crystal's in Game Boy Color colours (Gold and Silver at their own title screens, after the intro they share), so a wrong colour mode fails them. pvprobe prints the hash of every frame it dumps (`frame N 160x144 hash X`); take new reference hashes from a `--dump-at` run whose PNGs look right. If the probe does not land exactly on a reference frame, the run fails.
- The `--pads` line checks that `PV_MSG_PAD` reaches the game. START pressed on Red's title screen at frame 2000 opens the NEW GAME / OPTION menu, which stays still: frames 2300 and 2400 both hash to `34E380E0`. Without the press, the title keeps animating (2300 `FE739724`, 2400 `F4137DA7`).
- `--rtc-check` (Gold, Silver, Crystal) starts the game with a cartridge clock at zero, last saved an hour ago, and checks that the clock it writes back is at least an hour on. It fails if the engine loses the clock while booting. Without `--save` it uses a minimal save made on the spot, because the games clear the clock themselves when there is no save.
- `--drop-pipe` closes the pipe without EXIT. The game must exit by itself with `PV_EXIT_HOST_LOST` (3).
- `--detach-at F` unplugs the cable mid-trade. Both games must keep running. Gen 1 then shows a still "Waiting...!", as on hardware, so the probe reads the serial state over `PV_MSG_DEBUG_RAM_READ` (Red/Blue HRAM `hSerialConnectionStatus`, `hSerialReceiveData`). The internal-clock side must keep completing transfers with 0xFF (no cable), which shows no transfer was left pending.
- `link --script t6` replays a Red↔Blue Cable Club trade over the pipes. The trade was recorded from real play (see the next point). Its inputs are game frames in Super Game Boy mode, and SGB packets slow down boot and screen changes, so record it again after any change to engine timing. It then checks both session saves (Gen 1 checksum, traded Pokémon). By default it uses the reference Viridian Pokémon Center saves. Pass others with `--saves A.sav B.sav`.
- To record an input script, start the host with `POKEVAULT_PAD_LOG=1` in its environment (from WSL: `POKEVAULT_PAD_LOG=1 WSLENV=POKEVAULT_PAD_LOG PokeVault.exe ...`). Each game then logs every pad change with the frame it lands on (`[PV] pad <frame> <mask>`) to its instance log. Play, then turn the log into a script with `tools/pvprobe/pads2input.py <instanceId>.log <gameId>.input`. Games that are not focused see their buttons released, so switching between games is recorded too. Start the games with `--play` so they boot together, as pvprobe starts them.
- Sessions go to `%LOCALAPPDATA%\PokeVault\sessions\<instanceId>\` and logs to `%LOCALAPPDATA%\PokeVault\logs\<instanceId>.log`.

Pokémon is © Nintendo / Creatures / GAME FREAK. This is an unaffiliated fan project.

## Building and running Poke Vault

`PokeVault.exe` is the host: the cartridge shelf, the handheld the games play in, saves and settings. It is built with OpenSiv3D 0.6.16 and MSVC 14.44, from WSL.

1. Build the GB games first (above). The shelf shows every game found under `D:\games\poke-vault\app\games\` that has a valid `BUILD-INFO.txt`.
2. From the repo root in WSL, run:

   ```sh
   tools/host-build/build.sh
   ```

   The script downloads the pinned OpenSiv3D SDK and project template, the Kosugi Maru font and the UI sounds, and checks every download against its SHA-256 in [`tools/host-build/pins.env`](tools/host-build/pins.env). It then runs the host unit tests, builds the project and installs `PokeVault.exe`, `games.json` and `assets\` into `D:\games\poke-vault\app\`. Downloads and build files stay in `D:\games\poke-vault\build\host\`. Nothing it fetches or builds is committed.
3. Run `D:\games\poke-vault\app\PokeVault.exe`.

On first launch Poke Vault asks for a profile name. Pick a cartridge and press **Play**. The game boots inside a handheld and the shelf shrinks into the top row.

Up to four games run at once, side by side in the order they were started. Click a cartridge in the top row for its details and **Start on its own**; a fifth can start once one is turned off. Each cartridge can run only once at a time; clicking a cart that is already playing focuses its handheld.

- **Focus.** One handheld has focus: it gets the keyboard and it is the only one you hear. Click a handheld, or press F1–F4 for handheld 1–4 from the left, to focus it. A newly started game takes focus. The others keep running, muted.
- **Handheld menu.** Click the focused handheld for **Turn off** and **Use another controller**. Turning one off, or a crash, ends only that game.
- **Controllers.** The controller chosen in Settings (or every controller, when none is chosen) plays the focused game along with the keyboard. **Use another controller** gives a controller to one handheld: it then plays only that game, focused or not, until it is unplugged or Poke Vault closes.
- Esc moves keyboard focus to the tabs (Left from the first tab reaches the top-row cartridges); F1–F4 give it back to the games. F1–F4 and Esc never reach a game, and no game gets input while the window is in the background.

Closing the window saves and turns off every running game.

Poke Vault keeps its data in `%LOCALAPPDATA%\PokeVault\`:

- `config.json` holds your settings.
- `library.json` lists the installed games, every save, which save each cartridge holds, and the saves a running game is using.
- `saves\` holds the saves, one file per save, as emulators store them: the raw 32 KiB of cartridge RAM and, for Gold, Silver and Crystal once their clock exists, the 48-byte clock block that BGB, VBA-M and mGBA append (32,816 bytes in all). A cartridge's first save is `<gameId>.sav`; later ones are `<gameId>-<n>.sav`. A save belongs to one game for good. Backups and exports are copies of the same file, so they carry the clock too. Restoring an older backup that has no clock keeps the save's current one. A `<saveId>.rtc` clock file from an earlier version is moved into its save when Poke Vault starts.
- `saves\backups\<saveId>\<time>.sav` are the backups. Before each game starts, its save is copied here, unless it is the same as the newest backup. If only the clock has moved on, the newest backup is updated instead. The last 10 per save are kept.
- `sessions\` holds the working copy a running game writes to: a 32 KiB `.sav` and, for Gold, Silver and Crystal, the game engine's `.rtc` clock file, which becomes the clock block of the save. It is committed to `saves\` after the game confirms its save, and when you turn the game off.
- `quarantine\` keeps working copies from games that crashed or were forced off, each with an `INFO.txt` naming its save. These copies are never committed on their own.
- `logs\host.log` is the log.

You can move the saves folder in Settings, for example to a synced drive. Poke Vault moves your saves and their backups there; any files already in that folder with the same names are renamed to `<name>.backup-<time>.sav` first, and Poke Vault tells you which.

### Pokédex

The Pokédex on the right edge of the window counts the Pokémon you own across all your saves. Click it, or press Esc, move right past **Settings** and press Enter, to open it. Games keep running underneath, and controllers keep playing them.

- It lists 251 Pokémon when Gold, Silver or Crystal is installed, otherwise 151. A Pokémon you own shows its picture, its name and one dot per game that owns it; for the others you see only the number. **All**, **Owned** and **Missing** choose what is listed.
- Every save in the library counts, whether or not it is in a cartridge or its game is installed. Pokémon 152 to 251 are only listed and counted while Gold, Silver or Crystal is installed. Deleted saves do not count. A new catch appears once the game has saved and you have turned it off.
- The pictures come from the ROM of one of your installed games, the first of Crystal, Gold, Silver, Yellow, Red and Blue that can be read. They are read when Poke Vault starts and kept in memory only. Red, Blue and Yellow only have pictures up to 151, so when one of them supplies the pictures for a list of 251, a Poké Ball stands in from 152 up. Without a usable ROM, every picture is a Poké Ball.
- **Minimise**, Esc or a click outside puts it away. F1–F4 do too, and focus that handheld.

### Saves

A cartridge holds one save at a time, and a game can have as many saves as you like. **Manage save** on the shelf, or the **Saves** tab, opens a cartridge to show its saves, each with the player name, play time and badges read from the save itself:

- **Put in cartridge** swaps which save the cartridge holds. No file moves; Play then boots that save.
- **New save** and **Import .sav** go straight into the cartridge, and the save that was there stays listed. An import must be a save of that game with a valid checksum, such as one from an emulator. Red, Blue and Yellow take each other's saves, and so do Gold and Silver; Crystal takes only its own. Gold, Silver and Crystal saves may carry a clock (32,812 or 32,816 bytes).
- **Export .sav** writes a copy that loads in emulators.
- **Backups** lists the last 10 backups. **Restore** first backs up the current save, so a restore can be undone too.
- **Delete** is offered for a save that is in no cartridge. Its bytes become its newest backup, and it can be restored as a new save from **Deleted saves**.
- **Set-aside copies** from a game that stopped unexpectedly can be kept as a new save; they never overwrite one.

While a game runs, the save it uses cannot be swapped, restored, replaced or deleted. Export still works.

Each game boots from the ROM installed in its own folder under `app\games\`. A game folder without its ROM is not shown on the shelf; build and install the game again to put it back.

Options for testing:

```bat
PokeVault.exe --data-dir D:\tmp\pv-test --play pokered --log-frame-hash 1650
```

`--data-dir` keeps all data in another folder. `--play` starts that cartridge at start; a comma list such as `--play pokered,pokeblue` starts several side by side. `--log-frame-hash N` writes the hash of the host's own copy of frame N to `host.log`. For Red's title screen, frame 1650 is `EDF5413F`.

See [`tools/host-build/README.md`](tools/host-build/README.md) for the build steps and the pins.
