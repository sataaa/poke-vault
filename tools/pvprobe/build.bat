@echo off
rem build.bat <out_dir> [vcvars_ver] -- compile pvprobe.exe with the pinned MSVC 14.44 toolset.
setlocal
set OUT=%~1
set VCVARS=%~2
if "%VCVARS%"=="" set VCVARS=14.44
if "%VSDEVCMD%"=="" set VSDEVCMD=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat
call "%VSDEVCMD%" -arch=x64 -host_arch=x64 -vcvars_ver=%VCVARS% >nul
rem VsDevCmd does not fail when the -vcvars_ver toolset is only partly installed.
where cl >nul 2>&1 || (echo MSVC toolset %VCVARS% is not installed: add "MSVC v143 - VS 2022 C++ x64/x86 build tools (v%VCVARS%)" in the VS installer & echo PROBE_BUILD_EXIT=1 & exit /b 1)
echo %VCToolsVersion%| findstr /b /c:"%VCVARS%." >nul || (echo MSVC toolset is %VCToolsVersion%, not the requested %VCVARS% & echo PROBE_BUILD_EXIT=1 & exit /b 1)
cd /d "%OUT%"
cl /nologo /std:c++20 /MP /EHsc /O2 /W3 /utf-8 /DUNICODE /D_UNICODE src\pvprobe.cpp src\RuntimeJourney.cpp src\app\*.cpp src\platform\*.cpp /Fo:src\ /Fe:pvprobe.exe /link iphlpapi.lib ws2_32.lib user32.lib advapi32.lib
set RC=%ERRORLEVEL%
echo PROBE_BUILD_EXIT=%RC%
exit /b %RC%
