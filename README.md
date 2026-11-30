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
   - Windows: VS 2022 Build Tools with the C++ workload, the **MSVC v143 14.35** toolset, a **Windows 10/11 SDK** and **C++ CMake tools for Windows**, plus Git.
3. From the repo root in WSL, run:

   ```sh
   tools/gb-build/build-all.sh
   ```

   The first run also sets up vcpkg (SDL2 only, a few minutes). The spokes end up in `D:\games\poke-vault\app\games\<gameId>\`. Generated C, objects and logs stay in `D:\games\poke-vault\build\gb\`.

See [`tools/gb-build/README.md`](tools/gb-build/README.md) for the steps, options and pins.

### Testing a spoke with pvprobe

`pvprobe` plays the host's part until the real host exists. It creates the pipe and the shared memory, starts a spoke, drives it and checks its obligations: no window, no network endpoints, nothing written to the install folder, heartbeat, frame rate and shutdown.

```sh
tools/pvprobe/build.sh        # builds D:\games\poke-vault\build\pvprobe\pvprobe.exe
```

Then, on Windows:

```bat
pvprobe boot pokered --frames 3000 --dump
pvprobe boot pokered --expect-hash 1650:8516F5BD
pvprobe boot pokered --frames 2400 --pads 2000:S:10 --expect-hash 2300:40084CE0,2400:40084CE0
pvprobe boot pokered --bad-version
pvprobe boot pokered --frames 600 --drop-pipe
pvprobe link pokered pokeblue --script t6
pvprobe link pokered pokeblue --script t6 --detach-at 8000
```

- Frames are written as PNG to `D:\games\poke-vault\build\pvprobe\out\`.
- `--expect-hash` compares a frame with the hash logged by the standalone reference build. If the probe does not land exactly on a reference frame, the run fails.
- The `--pads` line checks that `PV_MSG_PAD` reaches the game. START pressed on Red's title screen at frame 2000 opens the NEW GAME / OPTION menu, which stays still: frames 2300 and 2400 both hash to `40084CE0`. Without the press, the title keeps animating (2300 `9DF6CC02`, 2400 `10D57172`).
- `--drop-pipe` closes the pipe without EXIT. The game must exit by itself with `PV_EXIT_HOST_LOST` (3).
- `--detach-at F` unplugs the cable mid-trade. Both games must keep running. Gen 1 then shows a still "Waiting...!", as on hardware, so the probe reads the serial state over `PV_MSG_DEBUG_RAM_READ` (Red/Blue HRAM `hSerialConnectionStatus`, `hSerialReceiveData`). The internal-clock side must keep completing transfers with 0xFF (no cable), which shows no transfer was left pending.
- `link --script t6` replays the reference Red↔Blue Cable Club trade over the pipes, then checks both session saves (Gen 1 checksum, traded Pokémon). By default it uses the reference Viridian Pokémon Center saves. Pass others with `--saves A.sav B.sav`.
- Sessions go to `%LOCALAPPDATA%\PokeVault\sessions\<instanceId>\` and logs to `%LOCALAPPDATA%\PokeVault\logs\<instanceId>.log`.

Pokémon is © Nintendo / Creatures / GAME FREAK. This is an unaffiliated fan project.
