@echo off
rem One-time vcpkg setup for the GB spoke builds.
rem   win-vcpkg-bootstrap.bat [vcpkg_root] [vcpkg_commit] [vcvars_ver]
rem Defaults: %GB_BUILD_ROOT%\vcpkg-win, the pin from pins.env, 14.44.
rem Ports: sdl2 for x64-windows (spoke builds use neither curl nor ANGLE).
setlocal
if "%GB_BUILD_ROOT%"=="" set GB_BUILD_ROOT=D:\games\poke-vault\build\gb
if "%VSDEVCMD%"=="" set VSDEVCMD=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat
set VCPKG_DIR=%~1
if "%VCPKG_DIR%"=="" set VCPKG_DIR=%GB_BUILD_ROOT%\vcpkg-win
set VCPKG_PIN=%~2
if "%VCPKG_PIN%"=="" set VCPKG_PIN=5f96cd15fd745122cf27e0524606d6c1efc5fd07
set VCVARS=%~3
if "%VCVARS%"=="" set VCVARS=14.44
if not exist "%GB_BUILD_ROOT%" mkdir "%GB_BUILD_ROOT%"
if not exist "%VCPKG_DIR%\.git" git clone https://github.com/microsoft/vcpkg.git "%VCPKG_DIR%"
if errorlevel 1 (echo VCPKG_EXIT=1 & exit /b 1)
cd /d "%VCPKG_DIR%"
git fetch -q origin %VCPKG_PIN%
git checkout -q %VCPKG_PIN%
if errorlevel 1 (echo VCPKG_EXIT=1 & exit /b 1)
if not exist vcpkg.exe call bootstrap-vcpkg.bat -disableMetrics
call "%VSDEVCMD%" -arch=x64 -host_arch=x64 -vcvars_ver=%VCVARS% >nul
if errorlevel 1 (echo VsDevCmd failed & echo VCPKG_EXIT=1 & exit /b 1)
rem VsDevCmd does not fail when the -vcvars_ver toolset is only partly installed.
where cl >nul 2>&1 || (echo MSVC toolset %VCVARS% is not installed: add "MSVC v143 - VS 2022 C++ x64/x86 build tools (v%VCVARS%)" in the VS installer & echo VCPKG_EXIT=1 & exit /b 1)
echo %VCToolsVersion%| findstr /b /c:"%VCVARS%." >nul || (echo MSVC toolset is %VCToolsVersion%, not the requested %VCVARS% & echo VCPKG_EXIT=1 & exit /b 1)
rem vcpkg picks the newest MSVC on its own; an overlay triplet pins the ports to %VCVARS% too.
set TRIPLETS=%VCPKG_DIR%-triplets
if not exist "%TRIPLETS%" mkdir "%TRIPLETS%"
> "%TRIPLETS%\x64-windows.cmake" (
  echo set^(VCPKG_TARGET_ARCHITECTURE x64^)
  echo set^(VCPKG_CRT_LINKAGE dynamic^)
  echo set^(VCPKG_LIBRARY_LINKAGE dynamic^)
  echo set^(VCPKG_PLATFORM_TOOLSET v143^)
  echo set^(VCPKG_PLATFORM_TOOLSET_VERSION %VCVARS%^)
)
vcpkg.exe install sdl2 --triplet x64-windows --overlay-triplets="%TRIPLETS%" "--x-buildtrees-root=%VCPKG_DIR%-bt"
set RC=%ERRORLEVEL%
echo VCPKG_EXIT=%RC%
exit /b %RC%
