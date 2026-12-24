@echo off
rem Starts the port with the original's two films and its main menu. A map can be given to start there: play.bat city2b
rem Esc, Space or a click skips a film. "play.bat list" shows all maps.
rem Writes what the console says to console.log in the mod's folder, and allows impulse 101 (all weapons): the original only
rem looks at sv_cheats when a map starts.
rem Steam has to be running. Change the two folders if yours are elsewhere.
setlocal
set "MOD=C:\Dev\gunman_test"
set "BASE=C:\Program Files (x86)\Steam\steamapps\common\Source SDK Base 2013 Singleplayer"
title Gunman Chronicles

if not exist "%BASE%\hl2.exe" echo Source SDK Base 2013 Singleplayer is not in "%BASE%".& pause & exit /b 1
if not exist "%MOD%\gameinfo.txt" echo The mod is not in "%MOD%".& pause & exit /b 1

set "MAP=%~1"
if /i "%MAP%"=="list" dir /b /w "%MOD%\maps\*.bsp" | "%SystemRoot%\System32\find.exe" ".bsp" & exit /b 0
if defined MAP if not exist "%MOD%\maps\%MAP%.bsp" echo There is no map "%MAP%". "play.bat list" shows them all.& pause & exit /b 1
tasklist /fi "imagename eq hl2.exe" | "%SystemRoot%\System32\find.exe" /i "hl2.exe" >nul && (echo A Source game is already running. Close it first.& pause & exit /b 1)

set "START="
if defined MAP set "START=-novid +map %MAP%"
start "" /d "%BASE%" "%BASE%\hl2.exe" -game "%MOD%" -console -condebug +sv_cheats 1 %START%
