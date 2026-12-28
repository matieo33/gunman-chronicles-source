# How the native maps work

The 67 maps of the campaign on Source's own systems instead of the original game code in a GoldSrc layer. It began as a trial with two maps and is now the
port itself; what is done, missing and next is in [STATUS.md](STATUS.md). "Normal" and "hosted port" below mean the [old port](OLD_PORT_STATUS.md). Its maps are not affected: a map without `"gunman_native"` in its
`worldspawn` runs as before.

## What is native

| Part | How | State |
|---|---|---|
| Movement | `CGnMovement`, on HL2's movement: `pm_shared.c` rewritten for Source's origin at the feet | Checked against the retail DLL, tick by tick ([TESTING.md](TESTING.md#native-maps)), on land, on ladders and in water |
| Water | `func_water` is not solid; the server asks the original's trees what is where, the client draws the surface with the hosted port's code | Tried in `mayan6` and `rust6c` |
| Messages, fades, subtitles | `gn_message.cpp` sends the original HUD the original's messages; the subtitles are the hosted port's | Tried in `city1a` and `rust5a` |
| Player | HL2's, with the original's speed, damage in whole points and strengths from `skill.cfg` | Built |
| Gauss pistol | A Source weapon: single, bolt, rapid and sniper fire | Built |
| Shotgun, minigun, fists, beam gun, DML grenades, chemical gun | Source weapons with all settings of the original | Compared with the original code, shot by shot ([TESTING.md](TESTING.md#native-maps)) |
| DML rocket launcher | A Source weapon with all settings of the original: two ways to launch, guided, homing and spiral flight, four ways to detonate, explosive or clusters | Built. Each flight path was compared with the hosted game: the same places within a few units |
| Bandits | `CAI_BaseNPC` with the original's schedules, tasks and conditions, on Source's paths, senses and squads | Built. They see, shoot, reload, flinch, die, drop their guns and lose their heads. In `west4a` they climb out of the pits and attack |
| Demoman | On the bandit: homing rockets, grenades, mines, shotgun, kick | Built. Lays his mine in the scripted scene, then fights. Sometimes leaves a rocket behind |
| Scorpions | `CAI_BaseNPC`, the original's schedules | Built. They charge, sting and are squashed underfoot |
| Raptor | `CAI_BaseNPC`, the original's schedules: runs, leaps, bites, eats | Built |
| Microraptor, large scorpion, cricket | `CAI_BaseNPC`, the original's schedules | Compared with the original in a fight |
| Sentry | Its own turning and firing as in the original | Compared with the original |
| Tank | The original's own driving, tracing and turning, on three parts with the original's hulls; its HUD through the original client | Compared with the retail DLL |
| Manta, target rocket, eagle | Their own flight as in the original | Compared with the original, except the eagle |
| Chopper | Its own flight as in the original, on path corners and around its enemy; fire in bursts, smoke, fall and crash | Built |
| The monsters of the other chapters | `CAI_BaseNPC` with the original's schedules, or their own flight and movement where the original has that; families share a base (`CGnRust` for the robots, `gn_talk` for the talking people) | Most fights compared with the original ([TESTING.md](TESTING.md#native-maps)), the rest built |
| Player as a target | The original's pose and all its hit boxes, traced as the original does. HL2 takes a plain box | Checked against the original |
| Unarmed man | Answers when used, never follows | Built. He says nothing while his own sentence is running, as in the original |
| Explosions | The original's damage and shapes: fire, smoke, sparks, scorch marks | Built |
| Boxes to push | Our own class: Source's hangs in its physics | Built. Pushed, pulled with "use", broken, with their contents; the four in the water of `rebar3d` float |
| Level change | Source's own, between native maps only | Built. Health, ammunition, weapons and their settings go along in both directions |
| Map entities | Source's own with inputs and outputs; our own classes for what Source lacks | Built. Scripted scenes, sentences, triggers, health kit, armour, ammunition, a button and the gun at the window were tried, the rest only loads |
| Shots, rings, marks | Source's beams, sprites and decals; the rings, flames, trails and the shock wave of a cluster are drawn by us as the original does | Built |
| Collision | Brushes for shots, sight and monsters. The player meets the world only in the original's clipping hulls, standing and ducked: the map holds the original collision trees and they are traced with the original's method. At slanted walls that lets the player's box reach into the wall. The standing hull is there a second time as clip brushes, for the monsters | Checked for the player. Source's physics would push the player out again, so it is off for the player |
| Light on models | The original's formula, worked out while drawing, by the same code as in the normal port. Ropes, debris and the like that this does not reach have Source's ambient cubes, computed beforehand with the same formula. Source's slow blending (`r_lightinterp`) is off | Built |
| Saving and loading | Source's own | Tried in fights in both maps |
| HUD and menus | The original's own client DLL, as in the normal port. The native code sends it the original's messages (`gn_hud.cpp`) and takes its commands | Numbers, weapon selection, pickups, damage flashes and the customization menus of pistol and launcher were tried |

## Known differences

- Whatever fires a target does so one to five ticks (15 to 75 ms) later than in the original: Source works through its outputs at the end of a tick. After
  loading it can be up to twelve, and once up to 14 for a trigger that fires again and again under the player. A chain of several adds up.
- `city2a` started from the console begins with the HUD that one has when one comes from `city1a`: hidden for a second, then there. In the original it goes away then,
  because the map's trigger only switches it over.
- How loud a sound still is at a distance follows Source's curve. The original's falls in a straight line and ends at 1000 units divided by the attenuation; Source's is
  steeper nearby and never quite ends, so distant sounds are heard that are silent in the original. Walls muffle nothing, as in the original (`gn_listen.cpp`).
- The pieces of `func_breakable` are the original's now, but have only been compared by their sounds.
- What is fired or thrown first moves one tick (15 ms) later: Source does not move a thing in the tick it is made in. A bouncing chemical blob therefore meets the floor elsewhere and can go off a bounce earlier or later.
- The beam gun can overheat one heating step (0.1 s) earlier or later.
- Health is whole numbers in Source: 13.5 points of damage take 13.
- Boxes are a unit smaller on each side when they touch something. The original counts the box around the model, Source the brushes.
- Against brush entities other than `func_wall` the player meets the brushes, not their clipping hulls. At slanted sides he stands up to a unit higher or lower.
- Nothing is predicted on the client. In a single-player game that makes no difference one can see.
- For the ways of the General and the mainframe's gunner Source counts them as 70 units wide and deep and 32 high, the nearest of its sizes to the original's cube of 64. The General therefore goes a little
  closer to walls than Source would like for his real size, as he does in the original, where his body reaches into them too.
- Rapid fire stops at 0 rounds; the original goes to -1. Source cannot count that.
- Monsters reach the player up to 0.4 seconds earlier than in the original, mostly 0.1 to 0.2, now and then a little later; from then on both keep the same rhythm.
- If a map has no up-to-date network of paths, monsters begin a second late at its first start, because Source makes one then. `node_graphs.py` makes them ahead of time ([BUILDING.md](BUILDING.md#testing-the-native-maps)); it has to run after every conversion.
- What flies and is no monster thinks every 0.105 s and not every 0.1 s. A target rocket is 0.08 s later at a player 360 units away.
- Bandits have no machine gun or ropes: none in the campaign uses them. Those with the minigun (`MechaGunBandit`, `rebar2a`) are there. Near obstacles monsters go round as in the original, but the network of paths for longer
  ways and the search for cover are Source's, so there they do not go where the original's would.

## Finding out where the sound is wrong

Console commands for all maps, native or not. No cheats needed.

| Command | What it does |
|---|---|
| `gunman_sounds 1` | The console lists every sound: `HEAR` when the game asks for it, `HEARD` when it is heard, and every change of the echo. `0` ends it |
| `gunman_sounds 2` | The same, and the picture shows what is playing at the moment |
| `gunman_sounds_now` | Lists once what is playing |
| `gunman_mark <words>` | The same with map, place and direction, also added to `gunman_marks.txt` in the game's folder. Useful on a key: `bind F8 gunman_mark` |
| `room_type 0` | No echo, until the map sets the next one |

A line of `HEARD` says: file, channel, volume (`v`), pitch (`p`), who makes it, where, how far away, whether a wall is in between, the attenuation (`a`), and how much of the
volume the distance leaves here and in the original. That is worked out from the formulas, not measured. The attenuation is that with which the file was last played.

## What it cost

| | Lines |
|---|---|
| Movement, player, water, collision, messages, HUD | 2846 |
| The original's tables | 250 |
| Base of the monsters, and of those that talk | 1693 |
| Bandits, unarmed man, scientists | 2128 |
| Raptors, scorpions, cricket | 986 |
| Beak, xenome, critter and other animals, alien tube, fish | 2977 |
| Robots: rustbit, rustbot, gunner, sentry, endboss | 2827 |
| Chopper, manta, rust flier, bullets | 1661 |
| Tank | 1571 |
| Weapons | 4571 |
| Rockets, mines, explosions | 793 |
| Holograms, meteors, decoration, scenery | 3198 |
| Map entities, logic, trains, boxes | 2257 |
| Effects on the client | 1289 |
| Map converter | 643 |

One monster is about as long as its original code, a weapon a quarter to half as long. A monster's code is only partly reusable: its schedules
are its own, while movement, light, collision, sounds and shots are there for all. The campaign beyond the West chapter needed about 10000 more lines.

## Building and running

The installer puts everything into one folder: [BUILDING.md](BUILDING.md#converting-the-games-files). For development beside the old port, a mod folder that borrows from that of the old port
is handier:

1. `build_game.ps1 -Sdk <copy> -Out <mod>/bin -SkipLogic`. In a worktree without the reconstructed code, also `-Original <its folder>`.
2. `python -I tools/convert/native_map.py <retail rewolf folder> <a map of the campaign> <mod> <SDK Base bin folder>` writes the map, its beam materials
   and the scripts of the weapons.
3. The mod's `gameinfo.txt` has the folder of the normal port as a second search path, for models, sounds and textures. Its `bin` also needs
   `vgui.dll` from there; the HUD reads `original/` from it.
4. `python -I tools/convert/native_map.py --data <mod>`: for broken wood, stone and metal in the original's pieces it changes `scripts/propdata.txt` of Valve's empty
   mod (`game/mod_hl2`), which has to be there.
5. Copy `build/launcher/Gunman.exe` (`tools/launcher/build.ps1`) into the mod folder. It finds the menu's pictures through `gameinfo.txt`. For Source's own menu, `chapter.py` writes
   `cfg/chapter1.cfg` with `map city1a_native`. "New game" in the original's menu starts the native map by itself.
6. Start it, or enter `map city1a_native` in the console, the start of the campaign, or any other of its maps. `gunman_native_where` prints position, speed and health of the player,
   `gunman_native_who <class>` place, health, animation, schedule and enemy of the monsters.
