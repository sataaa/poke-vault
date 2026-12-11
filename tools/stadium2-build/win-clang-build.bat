@echo off
rem One Windows build step of the Stadium 2 spoke, with clang-cl and Ninja:
rem   win-clang-build.bat recompiler|generate|game <build_root> [vcvars_ver] [jobs] [clang_version]
rem Expects <build_root>\src (fork checkout with its lib\ and n64recomp\ in place)
rem and <build_root>\sdl2 (unpacked SDL2 development archive).
rem Output: <build_root>\win-recompiler\N64Recomp.exe, <build_root>\src\generated\
rem and <build_root>\win\PokemonStadium2Recomp.exe + DLLs.
setlocal
set STEP=%~1
set R=%~2
if "%R%"=="" (echo usage: win-clang-build.bat recompiler^|generate^|game ^<build_root^> [vcvars_ver] [jobs] & exit /b 2)
set VCVARS=%~3
if "%VCVARS%"=="" set VCVARS=14.44
set JOBS=%~4
if "%JOBS%"=="" set JOBS=5
if "%STEP%"=="generate" goto generate
if "%VSDEVCMD%"=="" set VSDEVCMD=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat
call "%VSDEVCMD%" -arch=x64 -host_arch=x64 -vcvars_ver=%VCVARS% >nul
if errorlevel 1 (echo VsDevCmd -vcvars_ver=%VCVARS% failed & echo BUILD_EXIT=1 & exit /b 1)
where cl >nul 2>&1 || (echo MSVC toolset %VCVARS% is not installed & echo BUILD_EXIT=1 & exit /b 1)
set LLVM=%VSINSTALLDIR%VC\Tools\Llvm\x64\bin
if not exist "%LLVM%\clang-cl.exe" (echo clang-cl not found: add "C++ Clang tools for Windows" in the VS installer & echo BUILD_EXIT=1 & exit /b 1)
set PATH=%LLVM%;%PATH%
clang-cl --version
if not "%~5"=="" clang-cl --version| findstr /c:"clang version %~5" >nul || (echo clang-cl is not the pinned version %~5 & echo BUILD_EXIT=1 & exit /b 1)
if "%STEP%"=="recompiler" goto recompiler
if "%STEP%"=="game" goto game
echo unknown step %STEP%
exit /b 2

:recompiler
call :configure "%R%\src\n64recomp" "%R%\win-recompiler"
if errorlevel 1 (echo BUILD_EXIT=1 & exit /b 1)
cmake --build "%R%\win-recompiler" --target N64RecompCLI RSPRecomp --parallel %JOBS%
goto done

:generate
cd /d "%R%\src"
"%R%\win-recompiler\N64Recomp.exe" game.toml
goto done

:game
call :configure "%R%\src" "%R%\win" "-DPV_SPOKE=ON" "-DWITH_ARES_BRIDGE=OFF" "-DWITH_DEV_DIVERGENCE=OFF" ^
  "-DFETCHCONTENT_SOURCE_DIR_SDL2=%R%\sdl2"
if errorlevel 1 (echo BUILD_EXIT=1 & exit /b 1)
cmake --build "%R%\win" --target PokemonStadiumGSRecomp --parallel %JOBS%

:done
set RC=%ERRORLEVEL%
echo BUILD_EXIT=%RC%
exit /b %RC%

rem :configure <source> <build> [quoted options]
rem With clang-cl, CMake writes other paths into build.ninja the second time it runs,
rem and everything would be compiled again. So a new folder is configured twice.
:configure
if exist "%~2\build.ninja" goto configure_once
cmake -G Ninja -S "%~1" -B "%~2" -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl %3 %4 %5 %6 %7 %8 %9
if errorlevel 1 exit /b 1
:configure_once
cmake -G Ninja -S "%~1" -B "%~2" -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl %3 %4 %5 %6 %7 %8 %9
exit /b %ERRORLEVEL%
