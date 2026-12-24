@echo off
rem EXPERIMENT: Half-Life 2 with Gunman's guns. Without a map it opens HL2's menu: New Game, then a chapter.
rem   sandbox.bat [map]     e.g. sandbox.bat d1_canals_05
rem G: gravity gun and bugbait. Right mouse: change the gun. Lies in the game's folder, or uses the one below.
setlocal
set "MOD=%~dp0"
if not exist "%MOD%gameinfo.txt" set "MOD=C:\Dev\gunman_sandbox\"
if not exist "%MOD%Gunman.exe" echo The game is not in "%MOD%". See SANDBOX.md.& pause & exit /b 1
set "START="
if not "%~1"=="" set "START=+map %~1"
start "" "%MOD%Gunman.exe" -console -condebug -novid +sv_cheats 1 %START%
