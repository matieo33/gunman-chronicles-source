# Experiment: Gunman guns on Half-Life 2 maps

Branch `experiment/hl2-sandbox`. Not part of the port, rough on purpose.

`sandbox.bat [map]` starts it from `C:\Dev\gunman_sandbox`: a copy of the test folder whose `gameinfo.txt` also mounts
Half-Life 2, after SDK Base's own files (before them, HL2's newer shaders turn the world white).

How: the original code gets an empty map; its traces against the world are answered by Source; the player stays HL2's own;
hidden `monster_generic` stand-ins sit on the 48 nearest creatures and breakables and pass the damage on
(`goldsrc/gm_sandbox.cpp`, `gm_host.cpp`). `gunman_sandbox 0` turns it off.

Tried (2026-12-24): `d1_trainstation_02`, minigun on a zombie and a headcrab: both take 10 a bullet.

Known or likely: inventory starts anew on each map; far from a map's middle (beyond 4096 units) effects may appear in the
wrong place; HL2's own weapons should not be carried too; other weapons, rockets and saved games are untried.
