# History: from recompiled games to RetroArch

Poke Vault first ran its games as native recompilations. Each game was a separate
process (a "spoke"), built from a community decompilation and driven by the app
through a shared pad protocol. In December 2026 that layer was replaced: every game
now runs on official, unmodified RetroArch and its cores. That brought
RetroAchievements and one way of running every console.

This page records where that history lives in Git, so the old approach can be
looked up without keeping it in the code.

## Timeline

| Date | Commit | What happened |
|---|---|---|
| 2026-11-29 | `b2e5073` | First commit. |
| 2026-11-30 | `ba2bfa5` | Game Boy spoke mode, the pad protocol contract, the build pipeline and `pvprobe`. |
| 2026-12-11 | `4e4160d` | Stadium recompilation merged into main (#14). |
| 2026-12-12 | `29869af` | The game runtime, RetroArch 1.22.2 with Gambatte and Mupen64Plus-Next, pinned (#15). From here both paths existed side by side. |
| 2026-12-14 | `938f3f2`, `7874a13` | Stadium and Stadium 2 run on the official N64 core (#28, #29). |
| 2026-12-14 | `e0fdc9d` | **The last commit on main with the recompiled-game layer.** |
| 2026-12-14 | `ee42db2` | **The pivot.** The recompiled-game layer is retired and every game runs on RetroArch (#32, commit `c9829f1`). The spoke process, the pad protocol and the recompilation build scripts are removed. |

To see the code as it was before the pivot:

```
git checkout e0fdc9d
```

## Unfinished work

The `recomp-edition` branch holds one more commit made on the recompilation path:
`7e392f6` (2026-12-11), "wip: Stadium 2 build and launch, shared N64 libraries
(paused, unfinished)". It was never merged. The `recomp-edition-wip` tag keeps it
reachable if the branch is deleted:

```
git checkout recomp-edition-wip
```
