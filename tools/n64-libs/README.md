# Shared N64 libraries

Both N64 games, Pokémon Stadium and Pokémon Stadium 2, are built against the same recompiler, runtime and renderer. Their commits are pinned once, in [`pins.env`](pins.env), which [`tools/stadium-build`](../stadium-build) and [`tools/stadium2-build`](../stadium2-build) source.

| Library | Repository (branch `poke-vault`) | What it is |
|---|---|---|
| N64Recomp | [sataaa/N64Recomp](https://github.com/sataaa/N64Recomp) | Turns the game's code into C (`N64Recomp`) and its RSP microcode into C (`RSPRecomp`). The runtime builds the same commit as its nested `N64Recomp`. |
| N64ModernRuntime | [sataaa/N64ModernRuntime](https://github.com/sataaa/N64ModernRuntime) | The console's operating system, memory, saves and Transfer Pak cartridges |
| RT64 | [sataaa/rt64](https://github.com/sataaa/rt64) | The renderer, with the offscreen output that Poke Vault reads the pictures from |

Every change to a library is a commit on its `poke-vault` branch, on top of the upstream base. Nothing is patched at build time, and the game repositories hold no patches for these libraries. A pin names its repository and is fetched by its full SHA, never by branch name, so a deleted upstream branch cannot break a clean build.

Rules:

- A variable in `pins.env` is never defined again in a game's `pins.env`. Each build checks this first and stops, naming the variable and both files.
- A pin moves for both games in one change. Both games are rebuilt, and the recorded checks of both pass, before the new pin is committed.
- A library behaves the same for every game. Where a game needs something of its own, the library chooses it at run time from the game's data, never through a separate build.
- Before a commit is pinned, it is pushed to the fork and checked with `gh api repos/sataaa/<repo>/compare/<base>...<commit>`.
