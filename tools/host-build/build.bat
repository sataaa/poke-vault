@echo off
rem build.bat <proj_dir> <siv3d_sdk_dir> [vcvars_ver] [projects, joined by +]
rem Builds the given projects (default PokeVault) of the generated all.proj, Release x64, with
rem the pinned MSVC toolset: side by side (msbuild /m), each compiling on every core (/MP),
rem only what changed since the last build. build.sh runs the tests and installs.
setlocal
set PROJ=%~1
set SDK=%~2
set VCVARS=%~3
set PROJECTS=%~4
if "%VCVARS%"=="" set VCVARS=14.44
if "%PROJECTS%"=="" set PROJECTS=PokeVault
if "%VSDEVCMD%"=="" set VSDEVCMD=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat
echo PVSTAGE toolchain %TIME%
call "%VSDEVCMD%" -arch=x64 -host_arch=x64 -vcvars_ver=%VCVARS% >nul
rem VsDevCmd does not fail when the -vcvars_ver toolset is only partly installed.
where cl >nul 2>&1 || (echo MSVC toolset %VCVARS% is not installed: add "MSVC v143 - VS 2022 C++ x64/x86 build tools (v%VCVARS%)" in the VS installer & echo HOST_BUILD_EXIT=1 & exit /b 1)
echo %VCToolsVersion%| findstr /b /c:"%VCVARS%." >nul || (echo MSVC toolset is %VCToolsVersion%, not the requested %VCVARS% & echo HOST_BUILD_EXIT=1 & exit /b 1)
cd /d "%PROJ%"

echo PVSTAGE compile %TIME%
msbuild all.proj /nologo /m /nodeReuse:false /v:minimal /p:Projects=%PROJECTS% ^
  /p:SolutionDir=%PROJ%\ /p:SIV3D_0_6_16=%SDK% /p:VCToolsVersion=%VCToolsVersion%
set RC=%ERRORLEVEL%
echo PVSTAGE end %TIME%
echo HOST_BUILD_EXIT=%RC%
exit /b %RC%
