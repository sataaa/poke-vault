# Stadium build pipeline

`build-all.sh` builds Pokémon Stadium as a Poke Vault spoke, from a clean checkout and your own ROM zip, and installs it under `D:\games\poke-vault\app\games\pokestadium\`. It runs in WSL. The compiler steps run natively on Windows through `cmd.exe`.

```sh
tools/stadium-build/build-all.sh             # default paths
tools/stadium-build/build-all.sh --roms /mnt/d/games/poke-vault/roms --no-install
```

It accepts exactly one dump, the US 1.0 cartridge listed in [`protocol/games.json`](../../protocol/games.json). Any other one stops the build with a message naming the expected zip. Run `build-all.sh --help` for every option. All versions are pinned in [`pins.env`](pins.env).

| Step | What happens | Output (all outside the repo) |
|---|---|---|
| 1 | Fetch the pinned game fork (`sataaa/PokemonStadiumRecomp`, branch `poke-vault`), the recompiler, the runtime (N64ModernRuntime), the renderer (RT64), two small libraries and SDL2 (hash-checked). Apply the fork's numbered library patches. Check that the fork's `include/pvproto.h` equals `protocol/pvproto.h` | `build/stadium/src`, `build/stadium/sdl2` |
| 2 | Find the ROM zip by its SHA-256, extract the ROM and verify it | `build/stadium/roms/` |
| 3 | Build the pret disassembly from your ROM, check that the result equals your ROM, keep its `.elf` (function names and relocations) | `build/stadium/elf/` |
| 4 | Build `N64Recomp` | `build/stadium/win-recompiler/` |
| 5 | Generate C from your ROM and the `.elf` | `build/stadium/src/generated/` |
| 6 | Build the game with clang-cl and `-DPV_SPOKE=ON` | `build/stadium/win/` |
| 7 | Install the exe and its DLLs, your ROM (Poke Vault boots the game from it) and a `BUILD-INFO.txt` | `app/games/pokestadium/` |

Logs of every step go to `build/stadium/logs/`. The generated C is about 2.7 GB, so the first step 6 takes most of an hour on a six-core machine and needs about 10 GB of disk space; `--clang-jobs` limits the parallel compiles.

A step whose inputs did not change is skipped, and step 6 is an incremental ninja build: a second run compiles nothing. The inputs are recorded in `build/stadium/stamps/`. Delete that folder to fetch and generate everything again. Never edit the sources in the build folder: the script resets them to the pins. Work in a clone of the fork and pass `--game-repo` and `--game-commit`.

Requirements: WSL with `git`, `python3` with `venv`, `make`, `gcc`, `curl`, `unzip`, `rsync`, `cmp`, `sha256sum`, `md5sum` and the MIPS binutils (`apt install binutils-mips-linux-gnu python3-venv`). On Windows: VS 2022 Build Tools with the MSVC 14.44 toolset, the Windows 10/11 SDK, "C++ CMake tools for Windows" and "C++ Clang tools for Windows" (clang-cl 19.1.5). `--build-root` must be on a Windows drive (`/mnt/<drive>/...`). Override `VSDEVCMD` if `VsDevCmd.bat` is not at the default Build Tools location.

## The spoke

`PV_SPOKE=ON` makes the game a windowless spoke of the Poke Vault host. It is started as:

```
PokemonStadiumRecomp.exe --pv-instance pokestadium-1 --rom <ROM copy> --save <session working copy>
```

It talks [`protocol/pvproto.h`](../../protocol/pvproto.h) over `\\.\pipe\PokeVault.<instanceId>` and publishes 960x720 pictures to `Local\PokeVault.<instanceId>.frame`. RT64 draws into a texture of its own, which is copied back and published; no window is ever shown, and nothing is presented. A picture is published only when the game finished a new one: about 30 per second in a battle, none on a still screen.

The launcher, online play, update check, debug server and file dialogs are compiled out, so the exe opens no sockets. The ROM is read from `--rom` and never copied. It writes only its `--save` file (128 KiB, replaced as a whole), the saves in its Transfer Paks and its log (`%LOCALAPPDATA%\PokeVault\logs\<instanceId>.log`), which also gets the measured rates every 5 seconds. Run on its own, the exe prints a usage line and exits.

Developer settings in the environment (`PSR_*`, `RECOMP_*`, `N64RECOMP_*`, `N64MR_*`, `RT64_*`, `SDL_*`) are dropped at the start, except `PSR_TRANSFER_PAK_P1_ROM`, `PSR_TRANSFER_PAK_P1_SAVE` and the same for `P2` to `P4`, which put a Game Boy cartridge into the Transfer Pak of that port. Poke Vault sets them for the cartridges picked before Stadium starts and passes no other `PSR_*` variable on.

## Transfer Pak saves

A port needs both variables: full paths to the game's own ROM, which is only read, and to a copy of its 32 KiB save. When the ROM cannot be used, or the save is missing, unreadable or of another size, the game reports the port (`PV_ERR_ROM` or `PV_ERR_SAVE_READ`) and ends with code 1 before it starts. It never goes on with an empty port or a blank save.

Stadium saves to a cartridge in many 32-byte steps, with a wrong checksum until the last one, and some saves change two cartridges or a cartridge and Stadium's own memory. The cartridge files are therefore written only when all of them are finished: nothing was written for 500 ms and the main checksum of every cartridge is right. Each file is replaced as a whole. Stadium's own file follows earlier, after 150 ms, so after a crash right behind a save the copies may not match; only `SAVE_FLUSH` and `EXIT` bring all of them to the same state. `SAVE_FLUSH` waits for that up to 2.5 s and `EXIT` up to 1 s; a save that is still not finished is a failure (`PV_ERR_SAVE_WRITE`, exit code 1), and the host then keeps none of them.

For tests, `DEBUG_RAM_READ` reads the console's memory by its address in the game (from `0x80000000`), and the RAM of the cartridge in port *n* from `0x10000 * (n - 1)`.

Test it with `pvprobe`: see [Testing a spoke with pvprobe](../../README.md#testing-a-spoke-with-pvprobe) in the main README.
