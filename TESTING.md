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
- Movement: replay recorded input through the ported code and compare positions

## Results

| Date | Test | Result |
|---|---|---|
| 2026-12-23 | Retail unpack against its manifest | 3,639 of 3,639 files identical |
| 2026-12-23 | Local DLLs against retail hashes | Both identical |
| 2026-12-23 | Parse all retail maps, models, sprites, WAVs, WADs | No errors |

**Not tested yet:** neither the original game nor any Source build has been run in this project.
