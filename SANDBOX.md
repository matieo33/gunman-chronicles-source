# Experiment: Half-Life 2 with Gunman's guns

Branch `experiment/hl2-sandbox`. A playground, not part of the port, rough on purpose. Not to be merged into `main`.
Nothing of Half-Life 2 is in the repository (`setup.py` copies its chapter list and menu texts on your own computer): you need **Half-Life 2** and **Source SDK Base 2013 Singleplayer** in Steam.

## Set up and play

1. A working copy of the port has to exist (`C:\Dev\gunman_test`, or what the installer made). It is only read.
2. `python -I tools/sandbox/setup.py [working copy] [new folder]` makes the folder, by default `C:\Dev\gunman_sandbox`.
3. `pwsh -File tools/build/build_game.ps1 -Out C:\Dev\gunman_sandbox\bin` builds the game into it.
4. Start Steam, then `sandbox.bat` (HL2's menu: New Game, a chapter) or `sandbox.bat d1_canals_05` (a map).

| Key | |
|---|---|
| Right mouse button | The gun's own settings, as in Gunman |
| G | Gravity gun, bugbait, back to the guns |
| Z, C | HL2's zoom, squad |
| F6, F9 | Save, load |

| Console | |
|---|---|
| `gunman_arsenal` | 1: all guns from the start. 0: found where HL2 has its own (crowbar: knife, pistol and 357: Gauss pistol, SMG: minigun, shotgun: shotgun, AR2: beam gun, crossbow: chemical gun, RPG and grenades: DML) |
| `gunman_damage` | Multiplies the damage of the guns, default 1 |
| `gunman_sandbox` | 0: HL2's own guns, from the next map on. The HUD stays Gunman's and shows old numbers |

## How it works

HL2 runs its map, creatures and player. The original code runs beside it on an empty map and has only the guns and what flies out of
them. Source answers its traces, with HL2's hit boxes. What they hit, and what is near the player or a projectile, gets one of 96 hidden
stand-ins in the original's world (`monster_sandbox`); it reports the damage and HL2 deals it. Ammunition that does not fit stays as a
reserve and refills the guns.

- `src/game/server/gunman/gm_hl2.cpp`: the Source side. `goldsrc/gm_sandbox.cpp`, `tools/logic/sandbox.cpp`: the original's side.
- The original limits its world to 4096 units; for the sandbox alone it is 16384 (`EDITS` in `tools/logic/build_logic.py`).

## Tried (2026-12-24)

By console commands and screenshots, in short runs. **Nobody has played the campaign through yet.**

- Start of 13 maps from `d1_trainstation_01` to `d3_citadel_03`; HL2's menu with its chapters and their titles.
- Every gun fires. Pistol, shotgun, minigun, beam gun, chemical gun and DML hurt Combine soldiers with the original's amounts.
- Rockets hurt the gunship (a fifth each) and the antlion guard. A direct rocket
  takes 50 of a strider's 350; HL2 lets near misses do nothing to it.
- The knife kills a zombie in three stabs.
- Guns and ammunition survive saving, loading and a level change. After death the map starts again.
- Gravity gun, the jeep (in, drive, out), the Citadel's weapon field and the charged gravity gun. The field does not take Gunman's guns.
- Shots, beams and explosions 12,000 units from the middle of a map.
- The normal game: the runner gives the same numbers as in TESTING.md (`touch` 51, `change` 63, `save` 62 of 72); HUD pictures and logs on
  `city1a` and `rebar2a` are identical to those of the retail `client.dll`.

## Known

- The first visit to a map stops for some seconds: "Node Graph out of Date. Rebuilding".
- In a vehicle and with the gravity gun, Gunman's ammunition symbol and temperature gauge stay on the screen.
- Untried: the airboat and its gun, helicopter, turrets, allies in a squad, `gunman_arsenal 0`, playing for long.
