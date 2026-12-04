# GB build pipeline

`build-all.sh` builds Pokémon Red, Blue, Yellow, Gold, Silver and Crystal as Poke Vault spokes, from a clean checkout and your own ROM zips, and installs them under `D:\games\poke-vault\app\games\<gameId>\`. It runs in WSL. The MSVC steps run natively on Windows through `cmd.exe`.

```sh
tools/gb-build/build-all.sh            # all six games, default paths
tools/gb-build/build-all.sh --games pokered --roms /mnt/d/games/poke-vault/roms
```

Each game accepts exactly one dump, listed in [`protocol/games.json`](../../protocol/games.json). For Crystal that is Rev A, `Pokemon - Crystal Version (USA, Europe) (Rev A).zip`. Any other revision stops the build with a message naming the expected zip.

Run `build-all.sh --help` for every option. `--msvc-jobs` (default 3) limits parallel MSVC compiles: with 6, `cl` ran out of heap on the large generated Gold sources (C1002). `--msvc-toolset <ver>` (and `MSVC_TOOLSET=<ver> tools/pvprobe/build.sh`) override the 14.44 pin for local testing. The build prints a warning, and `BUILD-INFO.txt` records the toolset used. Release builds use the pin. If the pinned toolset is missing, the scripts stop with a message naming the VS installer component to add. Pins (engine fork commit, game shells, pret, rgbds, vcpkg, MSVC toolset) are in [`pins.env`](pins.env).

| Step | What happens | Output (all outside the repo) |
|---|---|---|
| 1 | Fetch the pinned engine fork (`sataaa/gb-recompiled`, branch `poke-vault`), the GB-Recomp game shells and the pret disassemblies. Check that the fork's vendored `runtime/include/pvproto.h` equals `protocol/pvproto.h` | `build/gb/gb-recompiled`, `shell-<g>`, `pret-*` |
| 2 | Find each ROM zip by its SHA-256 from `protocol/games.json`, extract the ROM and verify its SHA-1 (`extract_roms.py`) | `build/gb/roms/` |
| 3 | Download rgbds (hash-checked), build pret at its pin (pret/pokered: Red, Blue; pret/pokeyellow; pret/pokegold: Gold, Silver; pret/pokecrystal: `crystal11`, Rev A), check that the built ROM equals your ROM, keep the `.sym` | `build/gb/sym/` |
| 4 | Build the `gbrecomp` host tool from the fork | `build/gb/gbrecomp-host/` |
| 5 | Generate C from your ROM: `gbrecomp --emit-asset-loader --prefix-symbols --symbols <sym>` | `build/gb/gen/<g>/` |
| 6 | Assemble the project (`assemble_project.py`): shell + generated C, BSS-ify the ROM array (`bss_rom_data.py`), generated source list, plain spoke entry point | `build/gb/proj-<g>/` |
| 7 | Once per machine: pinned vcpkg with `sdl2` (`win-vcpkg-bootstrap.bat`). Then the MSVC 14.44 build with `-DGBRT_PV_SPOKE=ON` (`win-msvc-build.bat`) | `build/gb/vcpkg-win/`, `build/gb/win-<g>/` |
| 8 | Install the exe and its DLLs, your ROM (Poke Vault boots the game from it) and a `BUILD-INFO.txt` | `app/games/<g>/` |

Logs for every step go to `build/gb/logs/`.

Rebuilds only redo what changed:
- **Step 3** keeps each `.sym` with a stamp (pret pin, rgbds version, ROM). pret is skipped while the stamp matches.
- **Steps 5–6** are skipped while `gbrecomp`, the ROM, the `.sym`, the game shell pin and the assemble scripts are unchanged. When they do run, the project is synced into `proj-<g>` file by file, so unchanged sources keep their timestamps.
- **Step 7** is an incremental ninja build.

After an engine runtime change, only the changed engine files are recompiled. Delete `build/gb/sym`, `build/gb/gen` and `build/gb/proj-*` to force a full rebuild.

Requirements: WSL with `git`, `python3`, `cmake` ≥ 3.24, `ninja`, `make`, `gcc`, `curl`, `tar`, `xz`, `sha256sum`, `sha1sum` and `cmp`. On Windows: VS 2022 Build Tools with the MSVC 14.44 toolset, the Windows 10/11 SDK and "C++ CMake tools for Windows" (CMake and Ninja), all from the Build Tools installer, plus Git. `--build-root` and `--vcpkg-root` must be on a Windows drive (`/mnt/<drive>/…`). If the pinned vcpkg commit, the toolset or the port list changes, the next run re-bootstraps vcpkg (the tree keeps a `.poke-vault-stamp`). Override `VSDEVCMD` if `VsDevCmd.bat` is not at the default Build Tools location.

## Spoke builds

`GBRT_PV_SPOKE=ON` makes each game a windowless spoke of the Poke Vault host. It is started as:

```
pokered.exe --pv-instance pokered-1 --rom <ROM copy> --save <session working copy>
```

It then talks [`protocol/pvproto.h`](../../protocol/pvproto.h) over `\\.\pipe\PokeVault.<instanceId>` and publishes frames to `Local\PokeVault.<instanceId>.frame`. The TCP link, LAN discovery, relay, curl and the ImGui menus are compiled out, so a spoke opens no sockets. GL is replaced by no-op stubs (a spoke has no window), so it ships with `SDL2.dll` only. Its colours follow the cart header: Game Boy Color when the cart supports it (Yellow, Gold, Silver, Crystal), else Super Game Boy palettes with no border (Red, Blue), else plain Game Boy. `runtime_prefs.ini` is not read for per-game settings, and its colour settings never apply. It writes only its `--save` file, a `.rtc` clock file beside it for Gold, Silver and Crystal, and its log (`%LOCALAPPDATA%\PokeVault\logs\<instanceId>.log`). Run on its own, the exe prints a usage line and exits.

While a link cable is plugged in, the game serves it about once per millisecond instead of once per frame, and always runs at 100 % speed. The game that drives the clock stands still until the answer to its byte arrives, as a Game Boy cannot run ahead of its own transfer. It waits at most 500 ms; after that the other game counts as absent (every byte reads 0xFF, as with no cable) until something arrives from it, and the late answer is thrown away. When the cable comes out, the game writes its link counters to its log (`[LINK] stats: ...`). The engine's own test of this is `runtime/tests/link` in the fork (Linux).

Test a spoke with `pvprobe`: see [Testing a spoke with pvprobe](../../README.md#testing-a-spoke-with-pvprobe) in the main README.
