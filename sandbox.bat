@echo off
rem EXPERIMENT: Gunman guns on a HL2 map. sandbox.bat [map]     e.g. sandbox.bat d1_canals_05
set "MAP=%~1"
if not defined MAP set "MAP=d1_trainstation_02"
start "" "C:\Dev\gunman_sandbox\Gunman.exe" -console -condebug -novid +sv_cheats 1 +map %MAP%
