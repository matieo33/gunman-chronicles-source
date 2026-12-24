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
| `gunman_damage` | Multiplies the damage of the guns, default 1. Creatures with a health of up to 200 get half of it anyway, see below |
| `gunman_goto`, `gunman_aim`, `gunman_ride`, `gunman_state` | For testing, with `sv_cheats 1`: go to the nearest entity of a class or name, keep aiming at it, get into a vehicle, print health and positions |
| `gunman_sandbox` | 0: HL2's own guns, from the next map on. The HUD stays Gunman's and shows old numbers |

## How it works

HL2 runs its map, creatures and player. The original code runs beside it on an empty map and has only the guns and what flies out of
them. Source answers its traces, with HL2's hit boxes. What they hit, and what is near the player or a projectile, gets one of 96 hidden
stand-ins in the original's world (`monster_sandbox`); it reports the damage and HL2 deals it. Ammunition that does not fit stays as a
reserve and refills the guns.

- **Damage.** Gunman's bandit has a health of 100, HL2's soldier 50 and policeman 40. So creatures with up to 200 take half: a soldier
  falls after ten shots of the minigun, as the bandit does. Larger ones, and things that break, take the full damage.
- **Explosions.** HL2's sniper, helicopter and ground turret ask what hit them and where it was. The original's rockets reach them as an
  invisible `gunman_blast`, a missile in HL2's eyes. The helicopter has 5600 health: a direct rocket takes a twelfth. As in HL2,
  bullets do nothing to it. Shotgun pellets count as buckshot.
- **Bullet holes and impacts.** They are the original's; it chooses them by texture, so HL2's materials are translated into names of its
  `sound/materials.txt` (metal: sparks, wood, sand, tiles, concrete). On props the mark is HL2's.
- **What lies around.** HL2's weapons, ammunition, medkits and batteries stay where they are, unseen, and work as before; an entity
  `gunman_pickup` shows the original's model in their place. Weapons in the hands of HL2's people keep their looks.

- `src/game/server/gunman/gm_hl2.cpp`: the Source side. `goldsrc/gm_sandbox.cpp`, `tools/logic/sandbox.cpp`: the original's side.
- The original limits its world to 4096 units; for the sandbox alone it is 16384 (`EDITS` in `tools/logic/build_logic.py`).

## Tried (2026-12-24)

By console commands and screenshots, in short runs. **Nobody has played the campaign through yet.**

- 21 maps from `d1_trainstation_06` to `d3_breen_01` one after the other in one run (seven of them by level change, six also saved and
  loaded), with a few shots in each. HL2's menu with its chapters and their titles.
- Every gun fires. Pistol, shotgun, minigun, beam gun, chemical gun and DML hurt Combine soldiers. With half damage, measured:
  minigun and beam gun ten hits of 5.
- Rockets hurt the gunship (a fifth each) and the antlion guard. A direct rocket
  takes 50 of a strider's 350; HL2 lets near misses do nothing to it.
- Helicopter of `d1_canals_13`: down after 13 rockets. Sniper and roller mine: one or two rockets. Zombie: two shotgun blasts,
  six stabs of the knife. Metropolice, fast zombie, poison headcrab, barnacle, manhack and scanner take damage.
- Floor turrets fall over, as in HL2, and have no health to lose. A ceiling turret takes no damage.
- Three citizens in the squad: Gunman's guns do them no harm, they shoot soldiers and follow orders.
- Airboat: in, drive, out; the gun comes back into the hand.
- `gunman_arsenal 0`: only the knife at first; six of HL2's weapons picked up, each gave and drew Gunman's.
- Bullet holes of the minigun, shotgun and Gauss pistol on walls and floor; a puff of dust from a wooden crate.
- Pickups: 15 kinds laid out on `d2_coast_04`; a medkit (88 to 100) and AR2 ammunition taken; a dead soldier's shotgun; save and load.
- Guns and ammunition survive saving, loading and a level change. After death the map starts again.
- Gravity gun, the jeep (in, drive, out), the Citadel's weapon field and the charged gravity gun. The field does not take Gunman's guns.
- Shots, beams and explosions 12,000 units from the middle of a map.
- The normal game: the runner gives the same numbers as in TESTING.md (`touch` 51, `change` 63, `save` 62 of 72); HUD pictures and logs on
  `city1a` and `rebar2a` are identical to those of the retail `client.dll`.

## Known

- The first visit to a map stops for some seconds: "Node Graph out of Date. Rebuilding".
- Untried: the damage of the airboat's gun, the ground turret, the friendly turrets of Nova Prospekt, marks on props that move (they rolled out
  of the picture), playing for hours.
