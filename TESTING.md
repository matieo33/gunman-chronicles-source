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
- Models: sequence count, frames, rate and events equal to `sequences.csv`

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
| 2026-12-23 | Movement in the Source game against the retail `client.dll`, 200 runs on 5 maps | 199 runs match on every tick; see below |

### Movement test

`tools/movement/reference.cpp` loads the retail `client.dll`, which contains the player movement, and feeds it scripted
and random input: running, stopping, jumping, crouching, falls, ladders and water. The console command `gm_movetest` plays
the same file in the Source game. Position, velocity, ground and crouch state, view height and landing punch are compared
on every 15 ms tick. A run fails at the first difference above 0.01 units.

| Map | Ticks | Runs equal | Largest difference |
|---|---|---|---|
| `city1a` | 15,899 | 40 of 40 | 0.0004 |
| `rust7b` (3 ladders) | 14,621 | 40 of 40 | 0.0017 |
| `mayan8` (ladder, water) | 15,778 | 40 of 40 | 0.0003 |
| `west2` (2 ladders) | 15,286 | 40 of 40 | 0.0003 |
| `rust5a` (water) | 15,740 | **39 of 40** | 0.0004 before the split |

The `rust5a` run splits at a corner where rounding decides: moving its start by less than 0.001 units makes the retail
code give our result.

What this does not show:

- The world around the retail movement code (traces, entity list) is our own `gm_pmhost.cpp` on both sides. A mistake in
  it would not appear. Its trace follows the disassembled `hw.dll`, but no walk recorded in the running original has been compared.
- Moving entities, `func_water`, conveyors and pushes are not covered. Nor are view bob, stair smoothing and sounds.
- The original runs at up to 72 frames per second, Source at 66.7 ticks. Both sides of the test use 15 ms, so any effect
  of frame length on the original's movement is not measured.

The collision expectations of the `city1a` trace test come from our Python version of GoldSrc's trace, not from traces recorded in the running original.
