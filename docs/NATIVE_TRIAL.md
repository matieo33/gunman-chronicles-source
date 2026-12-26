# The native trial

Two maps in a row, `west4a` and `west4b`, on Source's own systems instead of the original game code in a GoldSrc layer. It exists on this branch only, to
see how that plays and what it costs. `west4b` was played once and works. The normal port and its maps are not affected: a map without `"gunman_native"` in its
`worldspawn` runs as before.

## What is native

| Part | How | State |
|---|---|---|
| Movement | `CGnMovement`, on HL2's movement: `pm_shared.c` rewritten for Source's origin at the feet | Built. 320 units a second, a jump of 45 units with the same speed and arc as in the hosted map |
| Player | HL2's, with the original's speed, damage in whole points and strengths from `skill.cfg` | Built |
| Gauss pistol | A Source weapon: single, bolt and rapid fire | Built. No sniper shot: the map has no case for it |
| Bandits | `CAI_BaseNPC` with the original's schedules, tasks and conditions, on Source's paths, senses and squads | Built. They see, shoot, reload, flinch, die, drop their guns and lose their heads. In `west4a` they climb out of the pits and attack |
| Demoman | On the bandit: homing rockets, grenades, mines, shotgun, kick | Built. Lays his mine in the scripted scene, then fights |
| Scorpions | `CAI_BaseNPC`, the original's schedules | Built. They charge, sting and are squashed underfoot |
| Unarmed man | Answers when used, never follows | Built. He says nothing while his own sentence is running, as in the original |
| Explosions | The original's damage and shapes: fire, smoke, sparks, scorch marks | Built |
| Boxes to push | Our own class: Source's hangs in its physics | Built. Pushed, pulled with "use", broken, with their contents |
| Level change | Source's own, between native maps only | Built. Health, ammunition and weapon go along in both directions |
| Map entities | Source's own with inputs and outputs; our own classes for what Source lacks | Built. Scripted scenes, sentences, triggers, health kit, armour, ammunition, a button and the gun at the window were tried, the rest only loads |
| Shots, rings, marks | Source's beams, sprites and decals; two shapes drawn by us | Built |
| Collision | Brushes, plus the original's clipping hull as clip brushes | Built |
| Light on models | Source's ambient cubes, computed with the original's formula. Source's slow blending (`r_lightinterp`) is off | Built |
| Saving and loading | Source's own | Tried in fights in both maps |
| HUD | Numbers, heartbeat, armour and sight | A stand-in |

## Known differences

- `gunman_firetype 1`, `2` or `3` in the console stands for the customization menu.
- One starts with the pistol and 150 rounds. Level changes to maps that are not native are left out (`west3b`, `west5b`).
- The DML rocket launcher is left out: the weapon on the ground in `west4a`, and the rocket that a dead demoman sometimes drops.
- Blood of scorpions is a lighter yellow: Source has no colour 200.
- Boxes are a unit smaller on each side when they touch something. The original counts the box around the model, Source the brushes.
- Not the original's: messages, menus, damage flashes, flashlight, view when dead, movement in water, the sounds of using things,
  the tank's tracers.
- Ducked players against walls that exist only in the clipping hull are inexact. Only the standing hull was converted.
- Nothing is predicted on the client. In a single-player game that makes no difference one can see.
- Rapid fire stops at 0 rounds; the original goes to -1. Source cannot count that.
- Bandits have no machine gun or ropes: none in these maps uses them. `COND_ENEMY_FACING_ME`, the route finder and the search
  for cover are Source's, so they do not go where the original's would.
- The texts for maps (`MaxRange` and the like) are not read.

## What it cost

| | Lines |
|---|---|
| Movement | 630 |
| Base of the monsters | 270 |
| Bandit | 967 |
| Demoman | 378 |
| Scorpion | 184 |
| Unarmed man | 60 |
| Grenades, mines, rockets, explosions | 521 |
| Gauss pistol | 365 |
| Effects on the client, for shots and explosions | 401 |
| Map entities, boxes | 688 |
| Player, settings, sounds | 291 |
| HUD, a stand-in | 102 |
| Map converter | 382 |

One monster is about as long as its original code, one weapon half as long. A monster's code is only partly reusable: its schedules
are its own, while movement, light, collision, sounds and shots are there for all. The second map needed about 1700 more lines, most of them for
three new monsters and their explosives.

## Building and running

It needs an SDK copy and a mod folder of its own.

1. `build_game.ps1 -Sdk <copy> -Out <mod>/bin -SkipLogic`. In a worktree without the reconstructed code, also `-Original <its folder>`.
2. `python -I tools/convert/native_map.py <retail rewolf folder> <west4a or west4b> <mod> <SDK Base bin folder>` writes the map, its beam materials
   and the weapon's script.
3. The mod's `gameinfo.txt` has the folder of the normal port as a second search path, for models, sounds and textures. Its `bin` must not
   hold `gunman_client.dll` or `gunman_clientengine.dll`.
4. For broken wood, stone and metal in the original's pieces: `propdata.txt` with `models/woodgibs.mdl`, `rockgibs.mdl` and `metalgibs.mdl`
   as `WoodChunks`, `ConcreteChunks` and `MetalChunks`.
5. Start the mod and enter `map west4a_native` or `map west4b_native`. `gunman_native_where` prints position, speed and health of the player,
   `gunman_native_who <class>` place, health, animation, schedule and enemy of the monsters.
