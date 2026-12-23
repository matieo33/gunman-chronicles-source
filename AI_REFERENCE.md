# Enemies, characters and AI

From the server code (**Code**) and retail maps (**Verified**). Health is easy / medium / hard from the retail
`Skill.cfg`. This is an index for porting; the detailed specification of each monster is written when it is ported.

## AI model

Half-Life's `CBaseMonster`: conditions and memory select a schedule, a schedule runs tasks, and movement follows the node
graph (`nodes.cpp`) or direct local paths. Thinking runs about ten times a second. Humans share a Gunman base class
(`bandit.cpp`, `defaultai.cpp`). Squads come from `squadmonster.cpp`, talking characters from `talkmonster.cpp`.

Gib models, blood and per-species data are in the table `gMonsterTypes` in `gunman_pending.cpp`. Hostility comes from
`Classify()` and the relationship table; Gunman uses its own classes (`cbase.h:87-108`).

## Placed in retail maps

| Class | Placed | Source file | Health |
|---|---|---|---|
| `monster_human_bandit` | 109 | `banditgrunt.cpp`, `bandit.cpp` | 80 / 100 / 125 |
| `monster_human_demoman` | 33 | `demoman.cpp` | 120 / 135 / 145 |
| `monster_human_scientist` (hostile) | 15 | `hostilescientist.cpp` | |
| `monster_human_gunman` (ally) | 16 | `friendlygunman.cpp` | |
| `monster_human_unarmed` (ally) | 23 | `friendlyunarmed.cpp` | |
| `monster_scientist` | 63 | `scientist.cpp` | 45 / 55 / 65 |
| `monster_human_chopper` | 2 | `chopper.cpp` | 150 / 250 / 400 |
| `monster_beak`, `monster_beakbirther` | 60, 3 | `beak.cpp` | beak 30 / 45 / 60 (see below) |
| `monster_tube`, `monster_tubequeen` | 27, 1 | `tube.cpp`, `tubequeen.cpp` | tube 30 / 45 / 60 |
| `monster_critter`, `monster_maggot` | 12, 9 | `critter.cpp`, `maggot.cpp` | 75 / 100 / 120, 10 |
| `monster_xenome`, `monster_xenome_embryo` | 8, 8 | `xenome.cpp`, `decore.cpp` | xenome 60 / 90 / 120 |
| `monster_raptor`, `monster_microraptor` | 16, 5 | `raptor.cpp`, `microraptor.cpp` | raptor 75 / 90 / 110 |
| `monster_ourano`, `monster_renesaur` | 3, 1 | `ourano.cpp`, `renesaur.cpp` | ourano 70 / 70 / 80 |
| `monster_gator` | 4 | `gator.cpp` | 40 / 50 / 60 |
| `monster_scorpion`, `monster_largescorpion` | 43, 5 | `scorpion.cpp` | |
| `monster_hatchetfish`, `monster_cricket`, `monster_dragonfly` | 25, 7, 12 | `hatchetfish.cpp`, `cricket.cpp`, `butterfly.cpp` | hatchetfish 6 |
| `monster_rustbit`, `..._friendly` | 35, 15 | `rustbit.cpp` | hard: 60 |
| `monster_rustbot`, `..._friendly` | 43, 3 | `rustbot.cpp` | 60 / 75 / 85 |
| `monster_rustgunr`, `monster_gunner_friendly` | 4, 3 | `gunner.cpp` | 400 / 500 / 700 |
| `monster_rustflier` | 5 | `rustflier.cpp` | |
| `monster_sentry`, `monster_sentry_mini` | 16, 3 | `turret.cpp` | |
| `monster_tank` | 2 | `monstertank.cpp` | |
| `monster_darttrap`, `monster_targetrocket` | 4, 32 | `darttrap.cpp` | |
| `monster_aigirl` | 4 | `aigirl.cpp` | |
| `monster_endboss` | 1 | `endboss.cpp` | |
| `monster_generic`, `monster_flashlight`, `monster_furniture` | 53, 1, 147 | `genericmonster.cpp`, `scripted.cpp` | props |
| `monster_trainingbot`, `monster_tube_embryo` | 8, 2 | `decore.cpp` | |

A blank health cell means the value was not extracted, not that it is missing. `UTIL_RandomizeHealth`
(`util.cpp:1699`) can add a random 0 to 6, 12 or 18 percent by difficulty (`sk_percent_random_h`); check for each monster
whether it is called.

**Quirk:** beak health is read from `sk_tube_h` (`gamerules.cpp:169`). The `sk_beak_h*` values (30 / 40 / 50) are dead.

## Port order

1. Core: conditions, schedules, tasks, node graph, senses, relationships, damage groups
2. `monster_generic`, `monster_furniture`, `scripted_sequence`: the first maps depend on them
3. Humans: unarmed, gunman, bandit
4. Rust robots, then dinosaurs, then the alien family
5. Fliers, sentries, chopper, tank
6. Tube queen, renesaur, end boss

## Check for every monster

Sight range and cone, reaction delay, schedule sequence, attack range and rate, projectile speed, damage per difficulty,
hitgroup multipliers, flinching, death animation and gibs, sounds, and saving in the middle of an action.
