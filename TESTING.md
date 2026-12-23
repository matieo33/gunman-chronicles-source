# Testing

A feature is faithful when it *matches a measurement of the original*, not when it works.

## References, in order

1. The retail game from the disc: `original-retail/gunman.exe`. Authoritative for everything.
2. The reconstructed code: exact game-logic values and order of operations.
3. The recompilation ([sp00nznet/gunman](https://github.com/sp00nznet/gunman)): instrumentable runs. Not for visuals.
4. Xash3D: convenience only. Never cite it for engine behaviour.

Record the version, map, difficulty and frame rate with every measurement. The original's behaviour can depend on frame
rate, so use its `fps_max` default of 72.

## Procedure

1. Write the test and the expected value, with its source (code line or measurement).
2. Run it in the original, then in the port.
3. Record both. Mark it **match**, **accepted deviation** (with the reason) or **open**.

## Planned measurements

| Area | Measure | Expected (code or engine defaults) |
|---|---|---|
| Movement | Run speed, acceleration, stopping distance, step height | 320 maximum, 18-unit step |
| Jumping | Apex, air time | Launch speed `sqrt(2 * 800 * 45)` = 268.3 units/s |
| Falling | Damage by height | Safe to 580, fatal at 1024 units/s |
| Weapons | Shots per 10 s, spread, damage per range, ammo use | [WEAPONS.md](WEAPONS.md) |
| Projectiles | Position per frame, bounce, fuse | Code |
| AI | Time to notice, attack interval, path taken | Code |
| Animation | Length and event times | `docs/data/sequences.csv` |
| Maps | Screenshots at fixed cameras, collision probes | Original |
| Triggers | Order and time of fired targets | Code |
| Transitions | Position offset, carried entities, state on return | Original |
| Saves | Save and load during scripts, combat and tank driving | Original |

## Automatic checks to build

- Converter: entity count, face count, bounds and texture names equal to the source map

## Results

| Date | Test | Result |
|---|---|---|
| 2026-12-23 | Retail unpack against its manifest | 3,639 of 3,639 files identical |
| 2026-12-23 | Local DLLs against retail hashes | Both identical |
| 2026-12-23 | Parse all retail maps, models, sprites, WAVs, WADs | No errors |
| 2026-12-23 | `city1a`: 10,000 standing-player moves traced by Source against GoldSrc's algorithm | All agree within half a unit |
| 2026-12-23 | `city1a`: 10,000 point traces, same method | 9,999 agree; one grazing trace misses in Source. **Open** |
| 2026-12-23 | `city1a`: colour at 289 points in 4 views, original against Source | Median difference 2 of 255. A fifth view differs where the original hides distant rock behind its sky |
| 2026-12-23 | `city1a`, `mayan1`, `rust1`, `west1`, `rebar2a`, `end2`: solid or empty at 3,000 random points each | All agree (file check, not in the engine) |
| 2026-12-23 | All 72 retail maps converted: collision trees, and solid or empty at 1,000 points each | Trees identical, 72,000 of 72,000 points agree (file check) |
| 2026-12-23 | Player movement through our engine layer: our build against the retail server DLL, 200 runs on 5 maps | All 200 match on every tick; largest difference 0.0021 units |
| 2026-12-23 | Map logic of all 72 maps: our build against the retail server DLL | See below |
| 2026-12-23 | 282 arrivals through level changes, offline | Player lands exactly on the offset of the landmark in 281; `rebar2k` to `rebar2e` is 1 unit off. **Open** |
| 2026-12-23 | First start in the Source game: `city1a`, saving, loading, `rust1` | Ran without a crash; the opening train carries the player, goes on after loading, and leads into `city1b` |
| 2026-12-23 | All 300 models and 262 sprites converted: every stored value and pixel against the original | No differences (file check); details in [MODEL_PORTING.md](MODEL_PORTING.md#checks) |
| 2026-12-23 | Bone poses of all models at 419,523 samples, with the game's version of Valve's bone code | All within 0.01 units (offline, not in the game) |
| 2026-12-23 | All models opened in Valve's model viewer | 299 of 300 load; the empty `null.mdl` does not |
| 2026-12-23 | Models and sprites in the game: short launches of `city2a`, `rust1`, `west1` | No crash. Soldiers, monsters, crates and glow sprites appear and move, as bright as their surroundings by eye. **Not** compared with the original |
| 2026-12-23 | Light on a model at each placed entity of all 72 maps, offline | Runs, all values in range. Says nothing about whether they are right |

### Map logic without the game

[tools/logic/runner](tools/logic/runner) plays each original map through our engine layer. It touches every trigger, uses
every button, takes every level change, and saves and loads. It does this with our build and with the retail DLL, and logs every entity,
sound, message and console variable.

| Mode | Runs to the end | Same log |
|---|---|---|
| `touch`: triggers, and what a player can press | 72 of 72 | 50 |
| `300`: also uses what a player cannot | 71 of 72 | 36 |
| `change`: every level change and back | 72 of 72 | 63 |
| `save`: save, load, go on | 72 of 72 | 62 |

- `rust6a` crashes in mode `300`, in both DLLs at the same place: something is used there that no player can use.
- For the other logs the first difference was read. Most are the last digit of a number, the sign of a zero, or random numbers drawn in
  another order, after which the two runs drift apart. That is what another compiler causes.
- **Open:** in `rust7d` the player starts with another animation sequence (0 in our build, 2 in the retail DLL), and some weapons have
  meaningless angles, in one DLL or the other. Neither is explained.
- The converted maps give byte-identical logs to the original ones in mode `touch`.

What this does not show:

- The engine layer is the same on both sides, so a mistake in it stays hidden. It follows the disassembled `hw.dll`, but nothing in it has been
  compared with a recording of the running original.
- What Source shows and plays: brush positions, sounds, texts, fades.
- Later differences in a log, once it has drifted apart.

### Movement test

`tools/movement/reference.cpp` plays scripted and random input through the retail `client.dll`: running, stopping, jumping,
crouching, falls, ladders and water. The runner's mode `play` plays the same input through the server DLL. Every 15 ms tick is compared; a
run fails at the first difference above 0.01 units.

On maps with water the two references themselves differ: the original server slows a swimming player once more, which its
client does not know. There the retail server DLL is the one to compare with.

The original runs at up to 72 frames per second, Source at 66.7 ticks. Any effect of frame length is not measured.

### To check by playing

| What | Where |
|---|---|
| Opening ride, speech, first level changes | `city1a`, `city1b` |
| Doors, buttons, lifts, breakables, ladders | City maps; `rust7b` for ladders |
| Moving water | `rust5a`, `mayan8` |
| Going back to an earlier map: doors and dead things stay as they were | `rust7a` and `rust7e`, the `rebar2` maps |
| Saving in the middle of a ride or a script | `city1a`, `rust1` |
| Cameras, fades, texts | `cinematic1` to `cinematic4`, `end2` |
| Conveyors, animated and see-through textures | `rebar2a` to `rebar2l` |

| Monsters, people, items: place, movement, animation, brightness | `city2a`, `rust1`, `west1`, then any map |
| Lights with a glow, flames, smoke | `city2a`, `rust1` |
| Things carried by others, turning heads and turrets | `city2a`, `west1` |

Not visible yet: beams, muzzle flashes, explosions, blood, decals, the weapon in your hand and the HUD. Chrome does not move with
the view. `notarget` keeps monsters quiet.

The collision expectations of the `city1a` trace test come from our Python version of GoldSrc's trace, not from traces recorded in the running original.
