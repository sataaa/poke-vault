# Host build

Builds `PokeVault.exe` (OpenSiv3D 0.6.16, MSVC 14.44, Release x64) from WSL.

```sh
tools/host-build/build.sh
```

| Variable | Default | Meaning |
|---|---|---|
| `PV_ROOT` | `/mnt/d/games/poke-vault` | Folder for everything; the two below follow it |
| `PV_BUILD_DIR` | `$PV_ROOT/build/host` | Downloads, unpacked SDK and template, generated project, build log |
| `PV_APP_DIR` | `$PV_ROOT/app` | Install folder |
| `MSVC_TOOLSET` | `14.44` (from `pins.env`) | Override the pinned toolset, for development only |
| `PV_SKIP_TESTS` | `0` | `1` skips the host unit tests |
| `PV_FORCE_TESTS` | `0` | `1` runs the tests even when nothing they use changed since they last passed |
| `PV_LINK_CHECK` | `0` | `1` also builds `link-check.exe`, the checks with real games |
| `PV_REFERENCE_SAVES` | `reference/saves` beside the build folder, when it exists | A folder of real Gen 1 `.sav` files the tests also read |
| `PV_ROMS_DIR` | (none) | Your ROMs folder: the tests also scan it. It is only read |
| `PV_RUNTIME_ARCHIVES` | (none) | A folder holding `RetroArch.7z` and `RetroArch_cores.7z`: the tests then install the pinned game runtime from it into `runtime-test\` in the build folder, without the network. It unpacks about 430 MB, so it is never part of the default build |

## Steps

1. **Fetch and verify.** The OpenSiv3D SDK zip, the OpenSiv3D Visual Studio template zip, Kosugi Maru with its licence (google/fonts at a fixed commit), and Kenney's Interface Sounds (CC0). Each one is checked against the SHA-256 in `pins.env`. A mismatch stops the build. Verified files are cached in `downloads/`.
2. **Stage.** `host/src`, `host/tests`, `host/helper`, `host/themes`, `tools/firewall-check`, `tools/link-check`, `protocol/games.json`, `protocol/runtime.json`, the template's `stdafx.*` and its `App/engine` resources are copied to `proj/` with `rsync`: only files that changed, keeping their times, so the next step compiles only what changed.
3. **Generate.** `gen_project.py` turns the template's `.vcxproj` into `PokeVault.vcxproj`:
   - it removes the sample items and the post-build copy;
   - it adds `/utf-8` and the source include paths;
   - it compiles `platform/` and `app/` without the Siv3D precompiled header.

   Which file goes into which project is in `sources.txt`, one line per source with its kind (`portable` files also build on Linux); a new `.cpp` needs a line there. The build stops with a message when a source is not listed, listed twice or missing, and `python3 tools/host-build/sources.py` checks just that, in a moment.

   It also writes `App/Resource.rc` without the optional engine fonts and soundfont, draws the app's icon from the logo's shapes (`tools/logo/logo.py`: a cartridge with a vault dial), and writes `pvcore.vcxproj` (`src/app` and `src/platform` as one static library), `host_tests.vcxproj`, `pv-firewall.vcxproj` (the firewall helper), `firewall-check.vcxproj` (the by-hand firewall check) and `link-check.vcxproj` on top of it, and `all.proj`, which builds a list of them. A file is only rewritten when its content changes.
4. **Build.** `build.bat` opens a VS 2022 developer prompt with `-vcvars_ver=14.44` and refuses any other toolset, then runs `msbuild all.proj /m` with `SIV3D_0_6_16` set to the unpacked SDK: the projects side by side, each one compiling on every core (`/MP`), only what changed.
5. **Test.** `build.sh` runs `host_tests.exe`. When the tests, the files they read and the folders they are given are the same as when they last passed, they are not run again. A test that needs a folder it was not given is reported as `skip`, with the reason, and counted apart from the ones that passed; a folder that is given but missing stops the build. The log names the revision and ends with `N tests on Windows: ...` and `N checks, M failed`. To run only some, start `out\host_tests\host_tests.exe protocol\games.json --only NAME` in the build folder's `proj\` (one test, or all whose names start with `NAME`; `--list` names them).
6. **Install.** `PokeVault.exe`, `pv-firewall.exe`, `games.json`, `runtime.json`, `themes\` (the app's theme folders, from `host/themes`), `assets\fonts`, `assets\sounds`, `vc-runtime\`, `LICENSE.txt` and `THIRD-PARTY-NOTICES.txt` go to the app folder. `vc-runtime\` holds the six Microsoft Visual C++ runtime DLLs Dolphin needs (`msvcp140`, `msvcp140_1`, `msvcp140_2`, `msvcp140_atomic_wait`, `vcruntime140`, `vcruntime140_1`), copied unmodified from the newest `VC\Redist\MSVC\<version>\x64\Microsoft.VC14x.CRT` folder of Visual Studio that is 14.51 or newer (or from `PV_VC_REDIST_DIR`, a folder `collect_vc_redist` in `steps.sh` filled, taken first with the same checks), with `manifest.sha256`, their SHA-256 in `sha256sum`'s binary form, which the app checks before it copies a file beside Dolphin; the build log records their version and SHA-256. `build.sh` warns and leaves the folder out when this PC has no such Visual Studio (Dolphin then uses the runtime installed in Windows); `ci-build.sh` fails instead. `firewall-check.exe`, `firewall-check.bat`, a copy of `pv-firewall.exe` and `runtime.json` go to `firewall-check\` beside the build folder (see "Checking the firewall rule by hand" in [`docs/building.md`](../../docs/building.md)). With `PV_LINK_CHECK=1`, `link-check.exe` goes to `link-check\` beside the build folder (see "Window checks" and "Checking the link cable in the game runtime" in [`docs/building.md`](../../docs/building.md)); it is not part of the app. Its `journey` command runs one library from a fresh install through every leg (see "The whole journey" there), for example:

   ```
   link-check.exe journey --app D:\pv\app --root D:\pv\journey-1 --runtime-from D:\pv\runtime-archives ^
     --runtime-dir D:\pv\retroarch --roms D:\pv\roms --save-a D:\pv\saves\red_viridian_pc_pokedex.sav
   ```

The steps shared with the release build are in `steps.sh`. `ci-build.sh` runs them in Git Bash on Windows, for the release build on GitHub Actions (see "Release build" in [`docs/building.md`](../../docs/building.md)): the same downloads, projects, `build.bat` and unit tests, into an empty build folder, then a check that the app folder holds only the app's own files.

The build log is `build.log` in the build folder. A successful build has `HOST_BUILD_EXIT=0` and ends with the time of each stage (prepare, toolchain, compile, tests, install).

## Sounds

| File | Kenney Interface Sounds |
|---|---|
| `tick.ogg` (focus, tabs) | `tick_001` |
| `seat.ogg` (cartridge seats) | `click_002` |
| `power-on.ogg` | `switch_002` |
| `power-off.ogg` | `switch_005` |
| `prompt.ogg` (dialogs) | `question_001` |
| `chime.ogg` (welcome) | `confirmation_001` |
| `error.ogg` (rejected input in Settings) | `error_006` |

## The game runtime pins

`protocol/runtime.json` lists what the app's setup downloads: `RetroArch.7z` and `RetroArch_cores.7z` of RetroArch 1.22.2 (stable), and `dolphin-2609b-x64.7z` of Dolphin 2609b (installed in the runtime's `dolphin\` folder; its `dolphin` entry names `Dolphin.exe` and `DolphinTool.exe`), each with its size and SHA-256, and the SHA-256 of every program inside that the app installs (every `.exe` and `.dll` of RetroArch, and the Gambatte, mGBA and Mupen64Plus-Next cores). To pin another set, download both archives, unpack each with `tar.exe -xf` on Windows, and run

```sh
tools/runtime-pins.py --set-version N --retroarch RetroArch.7z RETROARCH_TREE --cores RetroArch_cores.7z CORES_TREE > protocol/runtime.json
```

with `N` one higher than before, so installed apps offer **Update**.

## Updating a pin

Download the new file, run `sha256sum` on it and replace both the URL and the hash in `pins.env`. The SDK and the template must have the same OpenSiv3D version. `gen_project.py` stops with a clear message if the template layout changes.
