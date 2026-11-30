@echo off
rem MSVC build of one GB spoke:
rem   win-msvc-build.bat <game> [build_root] [vcpkg_root] [vcvars_ver] [jobs]
rem Expects <build_root>\proj-<game> (assembled project) and <build_root>\gb-recompiled
rem (engine fork at its pin). Output: <build_root>\win-<game>\<game>.exe + DLLs.
setlocal
if "%~1"=="" (echo usage: win-msvc-build.bat ^<game^> [build_root] [vcpkg_root] [vcvars_ver] & exit /b 2)
set G=%~1
set R=%~2
if "%R%"=="" set R=%GB_BUILD_ROOT%
if "%R%"=="" set R=D:\games\poke-vault\build\gb
set V=%~3
if "%V%"=="" set V=%R%\vcpkg-win
set VCVARS=%~4
if "%VCVARS%"=="" set VCVARS=14.44
set JOBS=%~5
if "%JOBS%"=="" set JOBS=6
if "%VSDEVCMD%"=="" set VSDEVCMD=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat
call "%VSDEVCMD%" -arch=x64 -host_arch=x64 -vcvars_ver=%VCVARS% >nul
if errorlevel 1 (echo VsDevCmd -vcvars_ver=%VCVARS% failed & echo BUILD_EXIT=1 & exit /b 1)
rem VsDevCmd does not fail when the -vcvars_ver toolset is only partly installed.
where cl >nul 2>&1 || (echo MSVC toolset %VCVARS% is not installed: add "MSVC v143 - VS 2022 C++ x64/x86 build tools (v%VCVARS%)" in the VS installer & echo BUILD_EXIT=1 & exit /b 1)
echo %VCToolsVersion%| findstr /b /c:"%VCVARS%." >nul || (echo MSVC toolset is %VCToolsVersion%, not the requested %VCVARS% & echo BUILD_EXIT=1 & exit /b 1)
cmake -G Ninja -S "%R%\proj-%G%" -B "%R%\win-%G%" -DCMAKE_BUILD_TYPE=Release ^
  "-DCMAKE_TOOLCHAIN_FILE=%V%\scripts\buildsystems\vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows ^
  "-DFETCHCONTENT_SOURCE_DIR_GB_RECOMPILED=%R%\gb-recompiled" -DGBRT_PV_SPOKE=ON ^
  "-DCMAKE_C_FLAGS=/DWIN32 /D_WINDOWS /D__ORDER_LITTLE_ENDIAN__=1234 /D__BYTE_ORDER__=1234"
if errorlevel 1 (echo BUILD_EXIT=1 & exit /b 1)
cmake --build "%R%\win-%G%" --parallel %JOBS%
set RC=%ERRORLEVEL%
echo BUILD_EXIT=%RC%
exit /b %RC%
