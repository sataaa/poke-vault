# Stadium 2 build pipeline

`build-all.sh` builds Pokémon Stadium 2 as a Poke Vault spoke, from a clean checkout and your own ROM zip, and installs it under `D:\games\poke-vault\app\games\pokestadium2\`. It runs in WSL. The compiler steps run natively on Windows through `cmd.exe`.

```sh
tools/stadium2-build/build-all.sh             # default paths
tools/stadium2-build/build-all.sh --roms /mnt/d/games/poke-vault/roms --no-install
```

It accepts exactly one dump, the US cartridge listed in [`protocol/games.json`](../../protocol/games.json). Any other one stops the build with a message naming the expected zip. Run `build-all.sh --help` for every option. The game's versions are pinned in [`pins.env`](pins.env); the recompiler, the runtime and RT64 in [`../n64-libs/pins.env`](../n64-libs/pins.env), shared with Pokémon Stadium.

| Step | What happens | Output (all outside the repo) |
|---|---|---|
| 1 | Fetch the pinned game fork (`sataaa/PokemonStadium2Recomp`, branch `poke-vault`), the shared recompiler, runtime and renderer, and SDL2 (hash-checked). Check that the fork's `include/pvproto.h` equals `protocol/pvproto.h` | `build/stadium2/src`, `build/stadium2/sdl2` |
| 2 | Find the ROM zip by its SHA-256, extract the ROM and verify it | `build/stadium2/roms/` |
| 3 | Build the pret disassembly (`pret/pokestadiumgs`) from your ROM with the Python packages of [`pret-requirements.txt`](pret-requirements.txt), check that the result equals your ROM, keep its `.elf` | `build/stadium2/elf/` |
| 4 | Build `N64Recomp` and `RSPRecomp` | `build/stadium2/win-recompiler/` |
| 5 | Generate C from your ROM and the `.elf`, and the RSP microcode C (audio, JPEG, the GB Tower's Game Boy video) from your ROM | `build/stadium2/src/generated/`, `build/stadium2/src/rsp/` |
| 6 | Build the game with clang-cl and `-DPV_SPOKE=ON`. Configuring it runs the fork's two checks and repairs of the generated C (`tools/fix_fragment20_bounds.py`, `tools/fix_menu_cursor_relocation.py`) | `build/stadium2/win/` |
| 7 | Install the exe and its DLLs, your ROM (Poke Vault boots the game from it) and a `BUILD-INFO.txt` | `app/games/pokestadium2/` |

Logs of every step go to `build/stadium2/logs/`. The generated C is about 4.9 GB, so the first step 6 takes more than an hour on a six-core machine, and the build folder needs about 15 GB of disk space; `--clang-jobs` limits the parallel compiles. The pret build takes about 15 minutes.

A step whose inputs did not change is skipped, and step 6 is an incremental ninja build: a second run compiles nothing. The inputs are recorded in `build/stadium2/stamps/`. Never edit the sources in the build folder: the script resets them to the pins. Work in a clone of the fork and pass `--game-repo` and `--game-commit`.

Requirements are those of [the Stadium build](../stadium-build/README.md), plus Python 3 on Windows for the configure step.

## The spoke

The spoke works as Stadium's does (see [the Stadium build](../stadium-build/README.md#the-spoke)): no window, no sockets, no files beside the exe, pictures and the pads over [`protocol/pvproto.h`](../../protocol/pvproto.h). It is started as:

```
PokemonStadium2Recomp.exe --pv-instance pokestadium2-1 --rom <ROM copy> --save <session working copy>
```

Its own save is the 128 KiB FlashRAM, replaced as a whole. Poke Vault gives it no Transfer Pak cartridge yet. The exe still reads `PSR_TRANSFER_PAK_P1_ROM`/`_SAVE` (and `P2` to `P4`) and accepts only a complete Red, Blue or Yellow save in a port, as Stadium does.

Functions the static build missed run in the runtime's interpreter. The TinyCC loader is compiled out: a `libtcc.dll` beside the exe is never loaded.
