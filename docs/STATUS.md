# Status of the port

The game logic is written as Source classes, with the original as the specification. All 67 maps of the campaign are there and connected, but **nobody has played
it through from start to end yet**, and part of the latest repairs has not been seen in the game.

How it is built and where it differs from the original on purpose: [NATIVE_TRIAL.md](NATIVE_TRIAL.md). What changed since the last release:
[RELEASE_NOTES_BETA_1.3.md](RELEASE_NOTES_BETA_1.3.md).

| | This port (native) | Old port (hosted) |
|---|---|---|
| How | The game logic is written as Source classes | The original game code runs in a GoldSrc layer, Source displays it |
| Maps | All 67 of the campaign, without the five multiplayer maps | All 72 |
| Chosen by | `"gunman_native" "1"` in the map's `worldspawn`, which `native_map.py` writes; in code `GN_Native()` | Any other converted map |
| Role | What the installer makes and "New game" starts | The reference to compare with. Finished on the branch [`old-port`](https://github.com/matieo33/gunman-chronicles-source/tree/old-port), described in [OLD_PORT_STATUS.md](OLD_PORT_STATUS.md) |

Both are in the same DLLs. Every change to shared or Valve code has to leave maps without `gunman_native` as they are, or the reference is lost.

## Rules that proved necessary

- The original's code decides, not HL2's habits. Source's base classes differ in small rules that one does not notice by playing:
  every function taken over from HL2 has to be compared with its original line by line.
- `MIN`, `MAX` and `clamp` are macros: a call with an effect inside them, such as `VectorNormalize`, runs twice.
- Source scales damage only for hit groups 1 to 7. Any other group needs its own line in `CGnMonster::TraceAttack`.
- The player's origin is at the feet in Source and in the middle in the original (36 units, ducked 18).
- The world stops the player only through the original's clipping hulls (`CGnMovement::Box`, `GN_TraceWorld`), not through Source's brushes.
- Source allows 8192 brushes in a map. The converter's count for a large map (`west2`) is close to that, so nothing else should become a brush.
- Brush entities report 0 0 0 as their origin.
- A hidden window gets no keys. A test that needs one presses it on the server (`gunman_native_suit`).
- Source fires outputs at the end of a tick, and those of one name from the last to the first. What the original does at once comes one to five ticks (15 ms each) later.
- `Teleport` touches triggers at once, so whatever they need to find, the speed for example, has to be set before it.
- A brush trigger has to forget its `angles` once it has read its direction, or its box turns with them.
- A beam whose picture has no material in `materials/native` ends the game as soon as it is drawn. A new picture belongs in `BEAMS` of `native_map.py`.
- The original ends a monster's thought with the task it ran; Source would go on at once. Native monsters wait (`EndsThoughtWithTask`), or every rhythm is too fast.
- A monster of the original looks 0.1 s ahead: an event of its animation comes, and the animation counts as finished, one thought early (`DispatchAnimEvents`,
  `GetLastVisibleCycle`). An attack that is finished starts anew in the same thought.
- A monster of the original thinks every 0.1 s sharp. Source rounds that to 0.105 s and leaves out thoughts that come earlier or are far from the player (`CGnMonster::Think`).
- In the original a faster animation (`pev->framerate`) also moves the monster faster; Source leaves that out (`GetIdealSpeed`). What RunAI sets it to belongs in `Rate()`.
- `TASK_STOP_MOVING` and turning leave the animation of the original alone unless it walks. Source always asks for standing.
- A new enemy wakes a monster (`SCHED_WAKE_ANGRY`), always. Source leaves that out for an enemy it knows of, and then the first decision differs (`CGnMonster::SelectSchedule`).
- Around what stands in the way monsters go like in the original (`GN_Triangulate`): up to eight steps to either side. Source tries two and often none.
- What has no size flies through a figure's box and hits only the parts of the body, and the player walks through it. Source does neither (`GN_FlyingMask`,
  `GN_WalkedThrough` in `gn_explosive.h`). A new shot that is no `CGnExplosive` needs both.
- When a map starts for the first time, Source needs a second for its network of paths, in which nobody thinks, unless `node_graphs.py` made it before. A test of timing with a freshly converted map has to start it twice.
- The tank and its three parts move first and then the tank thinks (`Driven`). In Source's own order it drifts when it turns.
- Source does not pose a monster nobody sees, so its muzzle is somewhere else. Native monsters are always posed (`BCF_NO_ANIMATION_SKIP`).
- A monster of the original checks its attacks one thought after it notices an enemy, and only once a thought. Source does it in the same thought, and again when a schedule ends:
  an attack with its own clock was then found ready and lost (`FCanCheckAttacks`, `GatherConditions` in `CGnMonster`).
- "Stop" and "take an activity" cost no thought in the original (`EndsThoughtWithTask`).
- A cry of pain comes only when the last hurt is more than three seconds past, and never in a monster's first minute unless it was hurt before (`Moans`).
- Two classes with the same name in two files are mixed up by the linker without a word: one dart then did the other's damage. Class names have to be unique over all native files.
- A bounding box that is inside out (`null.mdl`) stops Source while a map loads; the original does not mind. Native maps ignore it.
- A monster with a name ignores enemies and noises for its first 5 seconds, as in the original, until it is hurt or a script takes it.
- Source draws a sprite with holes (blood) as a black square in `kRenderNormal`. Such sprites need `kRenderTransTexture`.
- Source sends the noise of a beam in 8 bits; the build script gives it 16, for beams that swing far.
- A thing that slides on the floor must not get `FL_ONGROUND`, or Source stops it. `CGnExplosive` keeps its own note (`m_grounded`).
- When a monster stands around, its next idle animation has to be noted as its "ideal" one, or Source chooses another in the next thought: fidgets were cut short and heard twice.
  The original changes it after the end of a round and leaves the picture where it is (`CGnMonster::PickIdle`).
- What is made under water has not crossed the surface: without its own note Source lets every rocket fired there splash (`GN_FirstWater`).
- While a map begins, all entities are there before the first one is solid. A list of solid brushes made then is out of date at once (`Brushes` in `gn_level.cpp`).
- The map names a sound without `.wav` twice (`rebar2l`, `city3b`). The original doesn't find those files either, so silence is right.
- `env_sound` sends Source's `room_type`, as the hosted port does. `SetPlayerDSP` laid the whole echo over every sound, also the player's own. Not listened to since.
- Source muffles a sound behind walls; the original's engine only looks at distance and side (`hw.dll` 10075FB0). `snd_obscured_gain_dB` is therefore 0 on native maps.
- HL2 moves the weapon in the hand with the pitch of the view; the original's `view.cpp` doesn't, so that is switched off (`CalcViewModelLag`).
- The eyes that Source hands to the weapon already go up and down with the steps. The original's `view.cpp` adds that to eyes without it; added again, the hands jump (`AddViewmodelBob`).
- `delay` of a `scripted_sentence` is the time before its target in the original, and how long it lasts in Source.
- Source keeps the state "script" for one thought after a script, and with it the last pose, at a place the monster has already left. The build script ends the animation at once.
- Source's pushers leave out what is not solid, such as weapons that lie around. `Lifted` in `gn_level.cpp` moves them as `SV_PushMove` does.
- A picture that the server has not precached is not shown, without a word: two of the three muzzle flashes were missing.
- What the player fires makes its first step at once (`CGnShot::Launch`), or it is first seen at his eyes. It starts there in the original too (`CFastShot::Shoot`).
- After our own movement of a thing Source looks at its box once more and stops it when that touches a wall. A weapon falls as a point, so that is off (`PhysicsCustom`).
- The client chooses a weapon by itself when it gets one and has none in the hand. The test runner has no client, so there nothing is drawn.
- After any change to native code, the converter or the build script's changes: `tools/ingame/native_test.py`, `logic_test.py`, `fight_test.py` and `weapon_test.py` ([TESTING.md](TESTING.md#native-maps)).

## Done

| System | State | Where |
|---|---|---|
| Player movement on land, on ladders and in water | Compared tick by tick with the retail DLL: 170 of 180 runs equal in the three maps, 119 of 120 in two maps with water and lava; the others part by rounding | `gn_movement.cpp` |
| Water, slime and lava: `func_water`, its waves, fog and look, drowning, burning | Drowning, getting the health back and lava tried in hidden windows | `gn_water.cpp` (server and client), `gn_player.cpp`, `gm_effects.cpp` |
| Collision of the player with the world | The original's own collision trees, stored in the map (lump `GNCL`), and its own trace | `native_map.py`, `gm_hull.cpp`, `GN_TraceWorld` in `gn_level.cpp` |
| Player: speed, damage, armour | Built; what armour takes is the original's | `gn_player.cpp` |
| Flashlight with its battery; death, the view when dead, loading again | Tried in hidden windows | `gn_player.cpp`, `gm_view.cpp` |
| Messages and titles on the screen, fades, a dark start, the HUD switched off, weapons taken away | Tried in `city1a` and `rust5a`; `player_weaponstrip` only built | `gn_message.cpp`, `gn_hud.cpp` |
| Subtitles | The hosted port's texts and rules, for every sound and sentence of a native map | `CGnCaptions` in `gn_message.cpp` |
| Player's pose and the parts of the body that shots hit | His outline for shots compared with the original in eight poses | `gn_player.cpp` |
| Who is whose enemy | The original's table, all 441 pairs compared with the retail DLL. As in the original, nobody attacks those whom he only fears | `gn_tables.cpp` |
| Values of each kind of monster: blood, view, gibs | The original's table, compared with the retail DLL; bursting tested for the four classes of `west4a` and `west4b` | `gn_tables.cpp`, `gn_monster.cpp` |
| Weapons, settings and ammunition as the HUD hears of them; ammunition to pick up; `player_giveitems` | One table for all 29 items, compared with the original's messages. A weapon one has already gives its ammunition, and all of it is gone, as in the original. The AI core is left out | `gn_tables.cpp`, `gn_ammo.h`, `gn_hud.cpp`, `gn_entities.cpp` |
| Suit | Worn from the start, for its voice. HL2's sprinting, zoom, light and HUD that come with it are off | `gn_player.cpp` |
| Gauss pistol: single, bolt, rapid, sniper | Built; damage of the single shot tested on every part of the body, the sniper shot compared with the original code | `gn_gauss.cpp` |
| Shotgun, minigun with coolers, fists and knife, beam gun, DML grenades with tripmine, chemical gun | Damage, rhythm, ammunition, heat and animations compared with the original code; looked at in hidden windows | `gn_shotgun.cpp`, `gn_minigun.cpp`, `gn_fists.cpp`, `gn_beamgun.cpp`, `gn_dmlgrenade.cpp`, `gn_chemgun.cpp` |
| DML launcher with all settings | Built, flight paths compared with the hosted game | `gn_dml.cpp` |
| Explosions, grenades, mines, rockets | Built | `gn_explosive.cpp` |
| Bandit, demoman, scorpion, unarmed man | Built, on `CAI_BaseNPC` | `gn_bandit.*`, `gn_demoman.cpp`, `gn_scorpion.cpp`, `gn_unarmed.cpp` |
| Raptor, microraptor, large scorpion, cricket | Built. Their attacks compared with the original: when it comes, rhythm, damage | `gn_raptor.cpp`, `gn_scorpion.cpp`, `gn_cricket.cpp` |
| Sentry | Built. Its fire at the player compared with the original | `gn_sentry.cpp` |
| Tank: driving, shell, rocket, guns, fuel, getting in and out, its HUD, `trigger_tank`, `trigger_tankshell`, `trigger_tankoutofgas` | Driving compared with the retail DLL, same keys: at most 0.03 units off, 3 at walls and when firing. Goes along through level changes and saved games | `gn_tank.cpp` |
| Manta with its bombs, target rockets, eagle | Flight, bombs and rocket compared with the original | `gn_flyers.cpp` |
| Beak with its birther, xenome with its embryo, critter, maggot, gator, ourano, renesaur | Attacks of beak, xenome, critter, maggot and gator compared with the original; the ourano harms nobody there in either. Birther, embryo and renesaur only seen in their maps | `gn_hunter.cpp`, `gn_critter.cpp` |
| Alien tube, its embryo and queen | Attacks of the tube compared; the queen only seen in her map | `gn_tube.cpp` |
| Rustbit, rustbot, their friendly kinds, training bots | Attacks of the hostile ones compared; the friendly ones only seen in their maps | `gn_rust.*`, `gn_decore.cpp` |
| Rust gunner, friendly gunner | Attacks of the first compared; the second only seen in its map | `gn_gunner.cpp` |
| Endboss with katagun, rockets, guns, stomp | Its fight compared at its place in `end1`; losing the katagun and dying not seen yet | `gn_endboss.cpp` |
| Rust flier, dart trap, hatchetfish, small sentry, scripted tank | The flier's flight and the fish compared; the others only seen in their maps | `gn_flyers.cpp`, `gn_fish.cpp`, `gn_sentry.cpp`, `gn_tank.cpp` |
| Scientists, gunman, AI girl, hostile scientist | Attacks of the hostile one compared; the others only seen in their maps | `gn_scientist.cpp`, `gn_talk.*`, `gn_hologram.cpp` |
| Meteors, clusters, dragonfly, decoration of all chapters, AI plugs, digits, lever doors | Only seen in their maps | `gn_meteor.cpp`, `gn_decore.*`, `gn_scenery.cpp`, `gn_hologram.cpp` |
| The campaign | All 67 maps convert without a loss. All 138 level links lead to a native map and every map can be reached from `city1a`; the maps were gone through one after the other by level changes | `native_map.py` |
| Chopper | Built. Its flight and its hits compared with the original; falls and crashes | `gn_chopper.cpp`, `gn_bullet.cpp` |
| 191 of the 192 entity classes of the original's maps, scripted scenes, boxes to push | Built | `native_map.py`, `gn_entities.cpp`, `gn_pushable.cpp` |
| Scenery: nests, furniture, puppets, sprays, lasers, conveyors, rotating brushes, chargers, speakers | Looked at beside the hosted port; rotating brushes compared with the original, the health charger used | `gn_scenery.cpp`, `gn_entities.cpp`, `gn_effects.cpp` |
| Paths and trains: `path_corner`, `func_train`, `path_track`, `func_tracktrain` | Compared tick by tick with the original code | `gn_train.cpp` |
| Logic: `multi_manager`, `multisource`, `trigger_relay`, `trigger_auto`, `trigger_counter`, `trigger_changetarget`, `trigger_kill`, `env_global`; switching on, off or over as each user of a target does | The same | `gn_logic.cpp`, `native_map.py` |
| Triggers one touches: `trigger_multiple`, `trigger_once`, `trigger_teleport`, `trigger_push`, `trigger_gravity`; also `trigger_gunmanteleport` | The same | `gn_logic.cpp` |
| `trigger_camera` | Its path is compared the same way; the view was looked at in `mayan8` | `gn_logic.cpp` |
| `monstermaker` | Compared for one monster and two kinds of ammunition. Makes whatever has a native class | `gn_logic.cpp` |
| `env_explosion`, and the damage of every explosion | Damage compared with the original code | `gn_explosive.cpp` |
| Lights that are switched | The styles are compared the same way; walls and models follow them, looked at in `rust2a` and `rebar2e` | Source's `light`, `gm_model.cpp` |
| Light on models | The hosted port's code, from the original's light in the lump `GNCL`: the floor below, light styles, sun, moving lights | `gm_model.cpp` (`GN_BeginModelLight`) |
| `func_wall` that changes its picture when used; `player_loadsaved` | The first tried in `west3b`; the second only built | `build_game.ps1`, `gn_entities.cpp` |
| Listing what is heard, and noting a place where it is wrong | `gunman_sounds`, `gunman_mark` ([NATIVE_TRIAL.md](NATIVE_TRIAL.md#finding-out-where-the-sound-is-wrong)) | `gn_listen.cpp`, `gn_soundlog.cpp` |
| Saving, level change between native maps | Tested | Source's own |
| HUD and menus | The original client DLL | `gn_hud.cpp` |
| Glow of sprites and of the laser spot: how far, how large, in front of what | The engine's own rules (`hw.dll`), looked at beside the hosted port | `GN_GlowBlend` in `gn_effects.cpp` |
| Rocket fire and its smoke, bubbles of shots in water | Beside the hosted port, the bubbles only natively | `gn_effects.cpp`, `gn_bullet.cpp` |
| Using things: what is in reach, and its two sounds | The original's `PlayerUse`; heard with a button and with nothing in reach | `gn_player.cpp` |
| Things to pick up: how they fall, lie and are taken, their glow | Resting place of all 789 compared with the original; saved and loaded while lying and falling | `gn_entities.cpp`, `gn_level.cpp` |
| Tests, strict converter | Done: the converter stops and lists everything it would lose; `--incomplete` converts such a map anyway, for tests | `native_test.py`, `logic_test.py`, `fight_test.py`, `weapon_test.py`, `native_map.py` |

## HUD, menus, installation

"Built": in the game, but not compared closely with the original.

| Feature | State | Note |
|---|---|---|
| HUD: health, armour, ammunition, heat gauge, pickups, lock-on, tank | Built | Original client code. Same pictures as with the retail `client.dll`, except lock-on and tank, which were not compared |
| Main menu | Built | "New game" starts the native campaign. The original's pages and pictures, as wide as the screen. Limits: [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#decision-draw-the-main-menu-ourselves) |
| Options | Built | All the original's pages. What Source has no counterpart for is grey |
| Films at the start | Built | Valve's film from Source, the Sierra film, then the opening movie. Esc, Space, Enter or a click ends each. "Replay Intro" shows the opening movie |
| Loading pictures | Built | The original's |
| Launcher (`Gunman.exe`) | Built | Not in the original. Why: [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#decision-a-launcher-for-what-is-not-original) |
| In Steam's library | Built | Through a link in `sourcemods` |
| Ragdolls (off unless chosen) | Built | Joints can bend up to 40 degrees further than in the animations. Not tried on lifts and trains, or for every monster. Only looks different: what one hits stays where the original has it |
| Game folder works anywhere | Built | Can be copied, renamed and moved. Everything the game writes is in the folder |
| Recording and replaying (`record`, `playdemo`) | Built | Not in the original's form: Source's own, with a free camera. How: [BUILDING.md](BUILDING.md#recording-and-replaying) |
| Subtitles, closed captions (off unless chosen) | Built | Not in the original. 686 sounds have a text. Written down by a speech recogniser and corrected by reading, so single words may be wrong. Three loudspeaker announcements of `city2a` have gaps ("...") where nothing could be understood. The films have none |
| Installer | Built | Makes the game folder with the 67 native maps from the player's own copy; the result was started, saved and loaded in a hidden window. Installing from the CD's `INSTALL.EXE` has not been tried |
| Running without Source SDK Base 2013 | Missing | Not investigated |

## Partly done

| System | What is missing |
|---|---|
| Brush entities other than `func_wall` | The player meets their brushes, not the original's clipping hulls: up to a unit off at slanted sides |
| Target of a `trigger_hurt` (only `end1` has one) | Translated, never tried |

## Repaired from play, not yet confirmed

Built, but not run since: no weapon at the start of a map, the HUD in `city2a`, hands while walking and on steps, the dialogue in `city2a`, the messages about precaching, the flashes
of shotgun and minigun, rapid fire at the eyes, sounds behind walls.

A first repair of these did not work, the second one is built but not run in the game:

| What | Cause | How it was checked |
|---|---|---|
| Ships of `city1a` show a wrong pose between two scripts | The original plays `prefix#idle` there (monsters.cpp:1339), ours chose the first animation | Code; the converted models have these animations |
| Mouths flicker | The server's 0 replaced the client's value before the bones were placed | Code |
| Weapons on the tables of `city3a` | Source's doors are `SOLID_VPHYSICS` and were left out of what things collide with | Computed with the map's collision trees: all four end at the height the retail DLL gives them |

Found and repaired with them, also not run in the game:

- The train stops at the change from `city1a` to `city1b`: it did not look for its nearest track there (`OverrideReset`, plats.cpp). The tracks of both maps lie on the same place.
- Doors of `city3b` close after loading: `trigger_auto` stayed and fired again. The original removes it whatever its flags are; seen in the retail DLL. Doors that do not wait to be used again are also deaf while open.
- Every sound whose name is put together at run time (fists, knife, cries, steps in water) was silent: the name was overwritten while it was looked up.
- Crash when a Gunman is hit: his group of sentences begins at 1, the choice at 0. The original is silent then, ours read a sentence that does not exist.
- Gunmen, bandits and demomen bend down while they shoot: the blend of the animation was never set.
- Purple dust from the shots of Gunmen and demomen: they used Source's bullets. Now they have the original's, with its spread, shells and marks.

Later repairs, built and checked outside the game, but not seen in it yet:

| What | Cause | How it was checked |
|---|---|---|
| Monster in the tank of `rebar2b` does not break away | Its script may take it from the one that keeps it idle: `m_bAbsoluteControl` is on where the map says nothing (scripted.cpp:158). The converter left it out | Retail DLL; the chain read in the converted map |
| Three bandits of `rebar2a` had pistols | `MechaGunBandit` was not read: they carry a minigun, with its own animations, and drop one minigun | Code; retail DLL for what they drop |
| Pieces of bodies slide on without end | `CGib::BounceGibTouch` brakes them on the ground | Simulated: one thrown at 300 units/s stops after 1.1 s and 257 units, before it never did |
| Things are taken 2 units too late | The original enlarges both boxes by a unit | Measured in the retail DLL: 34 units to the side, -74 to +18 in height. Ours worked out from the boxes |
| Beam of the sniper shot stays | It was not removed once it had faded | Code |
| Flash at the barrel missing | It ended before a picture was drawn | Code |
| Cut-off shadows under models | The original has none (`r_shadows` is 0), natively Source's were on | Code |
| Ragdolls and the loading picture had no effect | Ragdolls knew only the models of the hosted port (now `gn_body.cpp`); the loading picture needed our own menu | Code. All 67 maps hold the collision that the bodies fall on |
| Crash after a wall or crate broke, with ragdolls on | The ragdolls' physics kept the body of a wall whose entity was gone, and Source's physics called it | Crash dump: the call in `CPhysicsSystem::PhysicsSimulate` to a deleted entity. Bodies of walls and ragdolls now go together with their entity |
| Bodies burst too easily | A body has half the monster's health and only blasts, blows, falls and crushing wear it down (combat.cpp:1293) | Code |
| Monsters glide while they stand | **Likely cause, not proven:** Source let one that stops run on along what was left of an older way, and a walk began a step before its animation. If it still happens, the console says `GN GLIDES` with the monster and what it is doing, while `sv_cheats` is on | Code |
| General and mainframe's gunner in `end1` stand still, no duel | Their body for Source's paths was a centred one, and Source looks for the floor right under a path point: no point fitted, so they knew only straight ways. The gunner stopped at the second of his places, far from the General | Computed with the map's graph: the gunner's real box now fits every link, the General loses 2 of the 34 points in his area. The retail DLL's duel was measured (TESTING.md) |
| General's kata gun shoots the wrong way | Source's sprites turn to angle 0 when they are made, so the ball always flew along the map's X axis. The beam gun's balls and bugs lost their direction in the same way | Code (endboss.cpp:95) |
| Mounted guns (`rebar3b`) cannot be used | Source wants the player inside the gun's own box. The original takes the use key from anywhere in reach and lets go beyond 30 units (func_tank.cpp:341); it also aims where he looks, not at what he looks at (func_tank.cpp:521) | Code |
| Flooded doors of `rebar3d` stay shut, and other things that share a name | The wheel sent `Toggle` for the wall and `Use` for the bubbles; the wall understands both and went twice. Each kind now hears only its own input (`GunmanInput`) | All 67 maps: 2127 outputs, each still has one that hears it |
| Webs of `rebar3b` with a black background | An `env_render` makes them additive, which in Source is a matter of the material. It now shows the brush with the other materials (`gunman_ways`), with the original's strength | Nine maps have such brushes; each second brush has the same shape and the other materials |
| Healing station heard for ever | On that channel Source does not let a silent sound replace another, so it never stopped. The same for rotating brushes, holograms, the manta and the beam gun | Code |
| Large creature of `rebar0a` does not move | The original's client moves its idle animation on, ours waited for the server | Code (`decore_explodable`) |
| Flashlight shines from inside the tank | The engine skips whoever is not drawn before it gives him his light | Machine code: `hw.dll` 10009956 |
| Monsters could be switched off after loading a map without path points | Source takes that for a missing graph | Code |

The wiring is part of the map and of its saves: a save made before in one of these maps keeps the old one.

## Not done

The only class of the original's maps without a translation is `info_player_deathmatch`, the start of multiplayer. The five multiplayer maps are not converted.

Never seen at work yet, although built: the rust flier's fight and crash, the dart trap, the scripted tank's rocket, the small sentry, the renesaur, the tube's queen, the AI girl's and the friendly
robots' deeds, what the endboss's katagun sets off when it hits, and the end of the game after his death. No chapter was played through.

What is left:

1. Playing the campaign from start to end, on all three difficulties, and fixing what turns up.
2. Running the four tests of the native maps again: they have not run since the repairs from play began.
3. Making the monsters' networks of paths during installation. Now Source makes one at the first start of each map, and monsters stand still for that second.
4. Trying the installer on a clean PC and from the CD.

## Roadmap

The order follows what depends on what. Each step ends with something that can be tested, and uses one new map as its test.

| Step | Content | Done when |
|---|---|---|
| N0 Safety net | Regression test, strict converter | **Done** |
| N1 Combat core | One table each for relations, monsters, items and ammunition; suit and `sv_maxvelocity` | **Done** |
| N2 World logic | Paths, trains, spawners, explosions, `trigger_multiple`, `trigger_changetarget`, switched lights | **Done** |
| N3 Third map | Raptor, chopper, `west3b` | **Done** |
| N4 Arsenal | Shotgun, minigun, fists, sniper shot, then DML grenades, beam gun, chemical gun | **Done** |
| N5 Player | Water, flashlight, death, messages | **Done** |
| N6 West chapter | Large scorpion, cricket, microraptor, sentry, tank | **Done** |
| N7 Other chapters | The other monsters, by family | **Done** |
| N8 Presentation | What was still different to see and hear: sounds, breakables, shells of light, blood, glow, rocket fire, bubbles, things to pick up, reach of bites, sight through fences, sounds of using things | **Done** |

### Adding a monster or a weapon

The original's tables are complete in `gn_tables.cpp`, also for what is not native yet, so nothing in there has to change:

- Monster: a class on `CGnMonster` that names its `Kind()` (the original's `Classify`) and its `Species()` (`MonsterType`). Relations, blood, view and
  gibs follow; one that overrides `IRelationship` in the original overrides `Relation()`. One without a species, such as the unarmed man, sets blood and view in its `Spawn`.
- Weapon: a class on `CGnWeapon` with its `Id()`. Its place in the HUD, its settings and their first values, and its ammunition are there.
- Either also needs its file in the list of `build_game.ps1` and its class in the lists of `native_map.py` (`MONSTERS` or `SAME`, `WEAPONS`, `INSIDE`).
- Its class name must not exist in any other native file.
- What it does on its own (a target it fires, for example) needs its output in `DEEDS`, a squad in `SQUADS`, one that flies along corners in `CHOPPERS`.
- A case in `fight_test.py` with a letter in `MIXED` compares its attacks.
- A class with think or touch functions cannot have a second base class: Source's function tables do not compile then.
