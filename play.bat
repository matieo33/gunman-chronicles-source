@echo off
rem Starts the port. Double-click and choose a map, or give it one:  play.bat city2b
rem Steam has to be running. Change the two folders if yours are elsewhere.
setlocal
set "MOD=C:\Dev\gunman_test"
set "BASE=C:\Program Files (x86)\Steam\steamapps\common\Source SDK Base 2013 Singleplayer"
title Gunman Chronicles

if not exist "%BASE%\hl2.exe" echo Source SDK Base 2013 Singleplayer is not in "%BASE%".& pause & exit /b 1
if not exist "%MOD%\gameinfo.txt" echo The mod is not in "%MOD%".& pause & exit /b 1
tasklist /fi "imagename eq hl2.exe" | "%SystemRoot%\System32\find.exe" /i "hl2.exe" >nul && (echo A Source game is already running. Close it first.& pause & exit /b 1)

set "MAP=%~1"
if defined MAP goto check
echo.
echo   Enter     from the beginning (city1a)
echo   a name    that map, for example city2a, city2b, rust1, west1, mayan1
echo   list      all maps
echo   menu      only the main menu, for loading a saved game
:ask
echo.
set "MAP="
set /p "MAP=Map: "
if not defined MAP set "MAP=city1a"
if /i "%MAP%"=="list" (dir /b /w "%MOD%\maps\*.bsp" | "%SystemRoot%\System32\find.exe" ".bsp" & goto ask)
if /i "%MAP%"=="menu" (start "" /d "%BASE%" "%BASE%\hl2.exe" -game "%MOD%" -novid -console & exit /b 0)
:check
if exist "%MOD%\maps\%MAP%.bsp" goto play
echo There is no map "%MAP%". Type list to see them all.
set "MAP="
goto ask
:play
start "" /d "%BASE%" "%BASE%\hl2.exe" -game "%MOD%" -novid -console +map %MAP%
