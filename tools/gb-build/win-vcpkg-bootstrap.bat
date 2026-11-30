@echo off
rem One-time vcpkg setup for the GB build: win-vcpkg-bootstrap.bat
rem Override GB_BUILD_ROOT (work dir) and VSDEVCMD (VsDevCmd.bat path) as needed.
if "%GB_BUILD_ROOT%"=="" set GB_BUILD_ROOT=D:\games\poke-vault\build\gb
if "%VSDEVCMD%"=="" set VSDEVCMD=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat
if not exist "%GB_BUILD_ROOT%" mkdir "%GB_BUILD_ROOT%"
cd /d "%GB_BUILD_ROOT%"
if not exist vcpkg-win git clone https://github.com/microsoft/vcpkg.git vcpkg-win
cd vcpkg-win
git fetch -q origin 5f96cd15fd745122cf27e0524606d6c1efc5fd07
git checkout -q 5f96cd15fd745122cf27e0524606d6c1efc5fd07
call bootstrap-vcpkg.bat -disableMetrics
call "%VSDEVCMD%" -arch=x64 -host_arch=x64
vcpkg.exe install sdl2 curl angle --triplet x64-windows --x-buildtrees-root=%GB_BUILD_ROOT%\vcpkg-win-bt
echo VCPKG_EXIT=%ERRORLEVEL%
