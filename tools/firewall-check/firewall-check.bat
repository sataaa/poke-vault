@echo off
rem firewall-check.bat [retroarch.exe] [roms folder] [saves folder]
rem Checks, by hand and once, that the game runtime still answers on 127.0.0.1 when the Windows
rem firewall blocks every incoming connection to its retroarch.exe. Windows asks for permission
rem once to add the rule (and once more if you remove it at the end). See docs/building.md.
rem Defaults: retroarch\retroarch.exe and saves\ beside this file, roms\ two folders up.
setlocal
set HERE=%~dp0
set RA=%~1
set ROMS=%~2
set SAVES=%~3
if "%RA%"=="" set RA=%HERE%retroarch\retroarch.exe
if "%ROMS%"=="" set ROMS=%HERE%..\..\roms
if "%SAVES%"=="" set SAVES=%HERE%saves
"%HERE%firewall-check.exe" --retroarch "%RA%" --helper "%HERE%pv-firewall.exe" --roms "%ROMS%" --saves "%SAVES%" --out "%HERE%out"
set RC=%ERRORLEVEL%
echo.
echo firewall-check ended with code %RC% (0 = PASS). The full log is %HERE%out\firewall-check.txt
pause
exit /b %RC%
