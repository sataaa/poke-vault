@echo off
rem Native MSVC build of one GB game: win-msvc-build.bat <game>   (pokered, pokeblue, pokeyellow)
rem Expects %GB_BUILD_ROOT%\proj-<game> (generated project), %GB_BUILD_ROOT%\gb-recompiled, %GB_BUILD_ROOT%\vcpkg-win.
if "%~1"=="" (echo usage: win-msvc-build.bat ^<game^> & exit /b 2)
if "%GB_BUILD_ROOT%"=="" set GB_BUILD_ROOT=D:\games\poke-vault\build\gb
if "%VSDEVCMD%"=="" set VSDEVCMD=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat
call "%VSDEVCMD%" -arch=x64 -host_arch=x64 >nul
set R=%GB_BUILD_ROOT%
cmake -G Ninja -S %R%\proj-%1 -B %R%\win-%1 -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_TOOLCHAIN_FILE=%R%\vcpkg-win\scripts\buildsystems\vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows ^
  -DFETCHCONTENT_SOURCE_DIR_GB_RECOMPILED=%R%\gb-recompiled "-DCMAKE_C_FLAGS=/DWIN32 /D_WINDOWS /D__ORDER_LITTLE_ENDIAN__=1234 /D__BYTE_ORDER__=1234"
if errorlevel 1 exit /b 1
cmake --build %R%\win-%1 --parallel 6
echo BUILD_EXIT=%ERRORLEVEL%
