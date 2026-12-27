# The native port: what is done and what is not

Read this first before working on native maps. How the native code is built and where it differs from the original on purpose:
[NATIVE_TRIAL.md](NATIVE_TRIAL.md). The hosted port, which plays the whole campaign, is described in [STATUS.md](STATUS.md).

## The two ports

| | Hosted port | Native port |
|---|---|---|
| How | The original game code runs in a GoldSrc layer, Source displays it | The game logic is written as Source classes |
| Maps | All 72 | The West chapter: `west1`, `west2`, `west3a`, `west3b`, `west4a`, `west4b`, `west5b`, `west6a` to `west6e` |
| Chosen by | Default | `"gunman_native" "1"` in the map's `worldspawn`; in code `GN_Native()` |
| Role | The playable version, and the reference to compare with | Grows beside it until it covers the campaign |

Both are in the same DLLs. Every change to shared or Valve code has to leave maps without `gunman_native` as they are.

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
- When a map starts for the first time, Source needs a second for its network of paths, in which nobody thinks. A test of timing has to start the map twice.
- The tank and its three parts move first and then the tank thinks (`Driven`). In Source's own order it drifts when it turns.
- Source does not pose a monster nobody sees, so its muzzle is somewhere else. Native monsters are always posed (`BCF_NO_ANIMATION_SKIP`).
- A monster with a name ignores enemies and noises for its first 5 seconds, as in the original, until it is hurt or a script takes it.
- Source draws a sprite with holes (blood) as a black square in `kRenderNormal`. Such sprites need `kRenderTransTexture`.
- Source sends the noise of a beam in 8 bits; the build script gives it 16, for beams that swing far.
- A thing that slides on the floor must not get `FL_ONGROUND`, or Source stops it. `CGnExplosive` keeps its own note (`m_grounded`).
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
| Chopper | Built. Its flight and its hits compared with the original; falls and crashes | `gn_chopper.cpp`, `gn_bullet.cpp` |
| 125 entity classes, scripted scenes, boxes to push | Built | `native_map.py`, `gn_entities.cpp`, `gn_pushable.cpp` |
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
| Saving, level change between native maps | Tested | Source's own |
| HUD and menus | The original client DLL | `gn_hud.cpp` |
| Tests, strict converter | Done: the converter stops and lists everything it would lose; `--incomplete` converts such a map anyway, for tests | `native_test.py`, `logic_test.py`, `fight_test.py`, `weapon_test.py`, `native_map.py` |

## Partly done

| System | What is missing |
|---|---|
| Brush entities other than `func_wall` | The player meets their brushes, not the original's clipping hulls: up to a unit off at slanted sides |
| `monstermaker` | In 32 maps some of them make a monster that has no native class yet; those are left out |
| Target of a `trigger_hurt` (only `end1` has one) | Translated, never tried |
| Ammunition lying about | Does not glow every few seconds (`CBasePlayerAmmo::GlowThink`) |

## Not done

Weapons: the AI core, which only the story uses. From the West chapter two level changes lead out: `west1` to `cinematic4` and `west6e` to `rebar0a`; they are left out.

Classes of the original's maps without a translation, with the number of maps that have them (67 of 192 classes):

| Kind | Classes |
|---|---|
| Monsters | `monster_scientist` 24, `monster_beak` 16, `monster_rustbot` 14, `monster_rustbit` 11, `monster_tube` 10, `monster_human_scientist` 8, `monster_critter` 6, `monster_hatchetfish` 5, `monster_human_gunman` 5, `monster_maggot` 5, `monster_rustbit_friendly` 4, `monster_rustflier` 4, `monster_rustgunr` 4, `monster_xenome` 4, `monster_aigirl` 3, `monster_beakbirther` 3, `monster_dragonfly` 3, `monster_gunner_friendly` 2, `monster_rustbot_friendly` 2, `monster_trainingbot` 2, `monster_darttrap` 1, `monster_endboss` 1, `monster_flashlight` 1, `monster_gator` 1, `monster_ourano` 1, `monster_renesaur` 1, `monster_sentry_mini` 1, `monster_tank` 1, `monster_tube_embryo` 1, `monster_tubequeen` 1, `monster_xenome_embryo` 1 |
| Decoration | `decore_cam` 11, `decore_pipes` 8, `decore_gutspile` 7, `decore_torch` 7, `decore_swampplants` 6, `decore_pteradon` 5, `decore_labstuff` 4, `decore_asteroid` 3, `decore_butterflyflock` 3, `decore_explodable` 3, `decore_baboon` 2, `decore_bodygib` 2, `decore_hatgib` 2, `decore_foot` 1, `decore_ice` 1, `decore_mushroom` 1, `decore_mushroom2` 1, `decore_sittingtubemortar` 1, `decore_spacedebris` 1 |
| Brushes | `func_tanklaserrust` 1, `momentary_door` 1, `momentary_rot_button` 1 |
| Weapons | `weapon_aicore` 1 |
| Other | `meteor_god` 11, `env_bubbles` 7, `info_player_deathmatch` 5, `meteor_target` 5, `button_aiwallplug` 4, `cycler` 2, `env_funnel` 2, `lava_god` 2, `entity_clustergod` 1, `entity_digitgod` 1, `env_clusterExplosion` 1, `hologram_beak` 1, `hologram_damage` 1 |

Also not translated, and reported by the converter: using a `trigger_autosave` (3), a bandit (1), a microraptor (1) or a `monster_generic` (1), a
`sphere_explosion` with more than the sphere (2), some contents of breakable boxes, a spawner's monster that has no native class. `decore_nest` is native, but the
`monster_ourano` it calls is not.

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
| N7 Other chapters | The other monsters, by family | The campaign connects |
| N8 Presentation | What is still different to see and hear | Side by side with the original |

### Adding a monster or a weapon

The original's tables are complete in `gn_tables.cpp`, also for what is not native yet, so nothing in there has to change:

- Monster: a class on `CGnMonster` that names its `Kind()` (the original's `Classify`) and its `Species()` (`MonsterType`). Relations, blood, view and
  gibs follow; one that overrides `IRelationship` in the original overrides `Relation()`. One without a species, such as the unarmed man, sets blood and view in its `Spawn`.
- Weapon: a class on `CGnWeapon` with its `Id()`. Its place in the HUD, its settings and their first values, and its ammunition are there.
- Either also needs its file in the list of `build_game.ps1` and its class in the lists of `native_map.py` (`MONSTERS` or `SAME`, `WEAPONS`, `INSIDE`).
- A class with think or touch functions cannot have a second base class: Source's function tables do not compile then.
