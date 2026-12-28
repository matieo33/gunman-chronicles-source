# Game inventory

What the retail game consists of. The figures describe the `rewolf` folder unpacked from the disc's installer, and come from
the tools in `tools/inventory/`.

## Retail contents

3,605 files, 372 MB (the whole installer holds 3,639).

| Type | Count | Format | Route to Source |
|---|---|---|---|
| Maps | 72 | BSP v30 | Convert |
| Models | 304 | Studio model v10, single file each | Source files written directly |
| Sprites | 262 | SPR v2 | Convert to VTF/VMT |
| Sounds | 2,293 | PCM WAV; 67% are 11,025 Hz 8-bit mono | Copied; loops (321 have cue points) not checked |
| Texture archives | 6 | WAD3 | Convert to VTF/VMT |
| TGA / BMP | 310 / 163 | Skies, HUD, fonts, menu art | Convert |
| Node graphs | 58 | Engine cache | Copied; only the [old port](OLD_PORT_STATUS.md) reads them, Source makes its own |
| Event scripts | 46 | `.sc`, all 1,778 bytes | Not data: the logic is in `client.dll` |
| Text and configuration | about 85 | `titles.txt`, `Skill.cfg`, `sentences.txt`, `delta.lst` and others | Copied; the original code reads them |
| Video | 1 | `logo.avi`, plus the disc's intro files | Copied |

- Models: 1,652 sequences and 704 animation events. The most complex skeleton has 85 bones; 32 models use bone
  controllers.
- Sprites: 217 additive, 37 index-alpha, 6 alpha-test, 2 normal.
- Textures: 1,061 names used by maps, all present in the WADs. 85 are not power-of-two in size.
- All files parsed without errors, every level-change target exists, and every map entity class has code.

### Sounds that retail names but does not contain

Retail map entities name 42 WAV files that are not in the installer, for example `ambience/tr1.wav` (`city1a`) and
`ambience/tank_startup.wav` (`mayan0b`). The port keeps them silent, as retail presumably is; that has not been
confirmed in the running original. The models name 19 more that the disc lacks, for example the raptor's attack
(`tools/convert/check_assets.py` lists them all).

## Modified copies

Not every copy of the game is the retail one. A modified copy looked at for this project differs from the disc like this
(file dates 2001). Geometry is identical; only the entities changed:

| Map | Difference from retail |
|---|---|
| `mayan0b` | The exit to `mayan1` leads to `demo6` instead |
| `mayan4` | The link back to `mayan3a` leads to `demo7` instead |
| `city3b` | 5 gas cans removed; 3 gunmen, a gauss pistol and ammo added; one gunman moved |
| `mayan0a` | A gauss pistol, ammo, 2 gunmen and a node moved; one sentence given to another speaker |

Together with the extra maps `demo6`, `demo6a` and `demo7`, which are not on the disc, this puts the levels of the demo into
the campaign. It is probably a fan-made pack.

The port is made and tested with the maps of the disc. The installer compares the player's maps with
`docs/data/retail_manifest.csv` and says when some differ.

## Advertised versus actual

| Advertised | Found |
|---|---|
| 70 levels | 72 maps: 67 reachable from `city1a`, 5 multiplayer (`frontier`, `highnoon`, `meltdown`, `rusted`, `takeoff`) |
| 1,200 sound effects | 2,293 WAV files, dialogue included |
| 30 monsters | 44 `monster_*` classes placed in maps, including furniture, variants and generic props |
| Eight weapons | 8, plus the AI core story item: see [WEAPONS.md](WEAPONS.md) |
| Drivable vehicles | One type, `vehicle_tank`, placed 3 times |

## Music

The disc's installer has no music; the original played CD tracks, chosen by 9 `target_cdaudio` entities in the maps. The port
plays MP3s named `Track 2.mp3` to `Track 12.mp3` instead. They, and the opening movie `rewolf.bik` and `sierra.avi`, are taken
from the `rewolf/media` folder of an installed copy that has them.

## Generated data

`docs/data/`: `retail_manifest.csv`, `files.csv`, `maps.csv`, `transitions.csv`, `entities.csv`, `models.csv`,
`sequences.csv`, `sprites.csv`, `summary.json`.
