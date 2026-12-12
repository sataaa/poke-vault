@echo off
rem build.bat <proj_dir> <siv3d_sdk_dir> [vcvars_ver] [skip_tests] [reference_saves_dir] [installed_games_dir] [runtime_archives_dir] [runtime_work_dir]
rem Builds the host tests, link-check.exe and PokeVault.exe (Release x64) with the pinned MSVC toolset.
setlocal
set PROJ=%~1
set SDK=%~2
set VCVARS=%~3
set SKIP_TESTS=%~4
set REF_SAVES=%~5
set GAMES=%~6
set RT_ARCHIVES=%~7
set RT_WORK=%~8
if "%VCVARS%"=="" set VCVARS=14.44
if "%VSDEVCMD%"=="" set VSDEVCMD=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat
call "%VSDEVCMD%" -arch=x64 -host_arch=x64 -vcvars_ver=%VCVARS% >nul
rem VsDevCmd does not fail when the -vcvars_ver toolset is only partly installed.
where cl >nul 2>&1 || (echo MSVC toolset %VCVARS% is not installed: add "MSVC v143 - VS 2022 C++ x64/x86 build tools (v%VCVARS%)" in the VS installer & echo HOST_BUILD_EXIT=1 & exit /b 1)
echo %VCToolsVersion%| findstr /b /c:"%VCVARS%." >nul || (echo MSVC toolset is %VCToolsVersion%, not the requested %VCVARS% & echo HOST_BUILD_EXIT=1 & exit /b 1)
cd /d "%PROJ%"

if "%SKIP_TESTS%"=="1" goto build
if not exist tests\obj mkdir tests\obj
cl /nologo /std:c++20 /EHsc /O2 /W3 /utf-8 /DUNICODE /D_UNICODE /Isrc /Iprotocol ^
  tests\test_main.cpp src\app\Json.cpp src\app\Catalogue.cpp src\app\Config.cpp src\app\InputMap.cpp ^
  src\app\SaveLibrary.cpp src\app\SessionSaves.cpp src\app\TransferPak.cpp src\app\Gen1Save.cpp src\app\Gen2Save.cpp src\app\SessionPolicy.cpp src\app\Paths.cpp src\app\Stage.cpp src\app\LinkBroker.cpp src\app\Pokedex.cpp src\app\DexPictures.cpp src\app\RuntimePins.cpp src\app\RuntimeInstall.cpp ^
  src\platform\Fs.cpp src\platform\Log.cpp src\platform\Sha256.cpp src\platform\Http.cpp src\platform\Unpack.cpp src\platform\Win32Util.cpp ^
  /Fo:tests\obj\ /Fe:tests\host_tests.exe /link user32.lib
if errorlevel 1 (echo HOST_TESTS_EXIT=1 & echo HOST_BUILD_EXIT=1 & exit /b 1)
tests\host_tests.exe protocol\games.json "%REF_SAVES%" "%GAMES%" "%RT_ARCHIVES%" "%RT_WORK%"
if errorlevel 1 (echo HOST_BUILD_EXIT=1 & exit /b 1)

rem The unattended trade and battle player: everything of the host but its window.
if not exist link-check\obj mkdir link-check\obj
cl /nologo /std:c++20 /EHsc /O2 /W3 /utf-8 /DUNICODE /D_UNICODE /Isrc /Iprotocol ^
  link-check\link_check.cpp link-check\journey.cpp link-check\window.cpp src\app\Json.cpp src\app\Catalogue.cpp src\app\SaveLibrary.cpp src\app\Gen1Save.cpp ^
  src\app\Gen2Save.cpp src\app\SessionPolicy.cpp src\app\SessionSaves.cpp src\app\TransferPak.cpp src\app\Paths.cpp src\app\LinkBroker.cpp src\app\Session.cpp ^
  src\platform\SpokeProcess.cpp src\platform\Win32Util.cpp src\platform\Fs.cpp src\platform\Log.cpp ^
  /Fo:link-check\obj\ /Fe:link-check\link-check.exe /link user32.lib gdi32.lib
if errorlevel 1 (echo HOST_BUILD_EXIT=1 & exit /b 1)

:build
msbuild PokeVault.vcxproj /nologo /m /v:minimal /p:Configuration=Release /p:Platform=x64 ^
  /p:SolutionDir=%PROJ%\ /p:SIV3D_0_6_16=%SDK% /p:VCToolsVersion=%VCToolsVersion%
set RC=%ERRORLEVEL%
echo HOST_BUILD_EXIT=%RC%
exit /b %RC%
