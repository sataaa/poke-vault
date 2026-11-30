# GB build scripts

These scripts build Red, Blue and Yellow natively for Windows with MSVC and vcpkg.

| Script | Runs in | Purpose |
|---|---|---|
| `bss_rom_data.py <g>_rom.c <g>.c` | WSL | Post-generation. Turns the embedded ROM array into zeroed BSS, so the generated C carries no ROM bytes (the asset loader fills it at boot) |
| `win_chdir_tolerant.py <g>_main.c` | WSL | Post-generation. `gb_chdir_to_exe_dir()` has no Windows branch, so the generated main is made to continue. **The exe must be launched with CWD = its own folder** |
| `win-vcpkg-bootstrap.bat` | Windows (`cmd.exe /c`) | One-time setup: pinned vcpkg plus `sdl2 curl angle` for `x64-windows` (about 22 min) |
| `win-msvc-build.bat <g>` | Windows (`cmd.exe /c`) | Configure and build `%GB_BUILD_ROOT%\proj-<g>` into `%GB_BUILD_ROOT%\win-<g>` |

Environment overrides:
- `GB_BUILD_ROOT`: work dir. Default `D:\games\poke-vault\build\gb`.
- `VSDEVCMD`: path to `VsDevCmd.bat`. Default is the VS 2022 Build Tools location.

Everything generated from a ROM stays in `GB_BUILD_ROOT`, outside this repo.
