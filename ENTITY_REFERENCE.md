# Entity reference

The full table (every class, its C++ class, source line, number of uses and the keys found on it in retail maps) is
generated: [docs/data/entities.csv](docs/data/entities.csv).

**Verified, retail maps:** 36,502 entities in 72 maps, using 192 classes. The server code links 359 class names, and
every class used in a map has code. The other 167 are created at run time, are aliases, or are unused. A further 79 names
exist only in leftover Half-Life sources that the project file does not compile (`agrunt.cpp`, `nihilanth.cpp` and
similar); **do not port those**.

## By port effort

Counts are placements in retail maps.

### Compile-time or static
`light` (9,345), `light_spot` (1,347), `light_environment` (76), `info_node` (5,077), `infodecal` (1,057).
With converted lightmaps, named lights still need their switchable styles. Nodes feed the ported node graph.

### Half-Life classes to match closely
`func_wall` (1,828), `func_wall_toggle` (354), `func_illusionary` (580), `func_breakable` (808), `func_pushable` (88),
`func_door` (318), `func_door_rotating` (167), `func_button` (162), `func_rot_button` (35), `func_train` (177),
`func_tracktrain` (5), `func_rotating` (107), `func_pendulum` (21), `func_conveyor` (16), `func_water` (51),
`func_ladder` (161), `func_tank` (11), `path_corner` (745), `path_track` (45), `trigger_*`, `env_*`, `multi_manager`
(546), `multisource` (28), `ambient_generic` (1,436), `env_sound` (472), `scripted_sequence` (738),
`scripted_sentence` (236), `monstermaker` (408).

Source has classes with many of these names, but **the same name does not mean the same behaviour**. Gunman also changed
some of them; for example, `monstermaker` spawns weapons and ammo in `mayan0a`. Compare each with its file first.

### Gunman's own

| Group | Classes |
|---|---|
| Tank | `vehicle_tank` (3), `vehicle_tank_body`, `_turret`, `_barrel` (8 each), `trigger_tank`, `trigger_tankshell`, `trigger_tankoutofgas`, `item_gascan`, `func_tanklaserrust` |
| Scenery | `decore_*` (20+ classes), `gunman_cycler` (373), `monster_furniture` (147) |
| Hazards and effects | `meteor_god`, `meteor_target`, `lava_god`, `entity_spritegod`, `entity_digitgod`, `entity_clustergod`, `sphere_explosion`, `env_clusterExplosion`, `demoman_mine` |
| Holograms and training | `hologram_beak`, `hologram_damage`, `monster_trainingbot`, `monster_targetrocket` |
| Sound | `random_speaker` (265), `targ_speaker` (73), `player_speaker` (72) |
| Logic | `random_trigger`, `trigger_gunmanteleport`, `trigger_gravity`, `player_giveitems`, `player_togglehud`, `button_aiwallplug` |
| Weapon upgrades | `cust_2GaussPistolSniper` (8), `cust_2MinigunCooled` (4) |

Class names are matched with their original spelling and capitals (`weapon_SPchemicalgun`, `ammo_minigunClip`), and the
misspelt `guass_bolt` is the real class name.

## Behaviour to specify before porting triggers

- `SUB_UseTargets`: delay, `killtarget`, and firing order when several entities share a name
- `USE_TOGGLE`, `USE_ON`, `USE_OFF` and `USE_SET` handling per class
- masters (`multisource`) and locked sounds
- activator and caller passing through `multi_manager` and `trigger_relay`
- which state is saved, and which entities move across a transition (`trigger_transition`, `FCAP_ACROSS_TRANSITION`)

Monsters are in [AI_REFERENCE.md](AI_REFERENCE.md), pickups and weapons in [WEAPONS.md](WEAPONS.md).
