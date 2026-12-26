# Game inventory

**Verified** 2026-12-23 with the tools in `tools/inventory/`. Unless stated otherwise, figures describe the **retail**
`rewolf` folder unpacked from the disc's installer.

## The supplied copy is not the retail game

`gamedata/rewolf` was compared by SHA-256 with the retail installer: 3,543 files identical, 62 different, 161 extra,
none missing.

### Changes that alter the campaign

| Map (file date in `gamedata`) | Difference from retail (entity lump only; geometry is identical) |
|---|---|
| `mayan0b` (2001-06-09) | The exit to `mayan1` leads to `demo6` instead |
| `mayan4` (2001-06-09) | The link back to `mayan3a` leads to `demo7` instead |
| `city3b` (2001-04-30) | 5 gas cans removed; 3 gunmen, a gauss pistol and ammo added; one gunman moved |
| `mayan0a` (2001-06-09) | A gauss pistol, ammo, 2 gunmen and a node moved; one sentence given to another speaker |

`demo6`, `demo6a`, `demo7` and `gmdemo.wad` are not on the disc. Together these edits insert the demo levels into the
campaign: `mayan0b` → `demo6` → `demo6a` → `demo7` → `mayan4`. In that chain nothing leads forward to `mayan1` and
`mayan3a`, which retail visits in between. **Hypothesis:** a fan-made "demo integration" pack from 2001.

### Other differences

- 57 `maps/graphs/*.nod` files differ and 79 graph files are extra. The dates (2015, 2018) suggest regenerated caches.
- `gfx/shell/kb_act.lst` was edited: one key description added, one reworded.
- Later additions, not original: `1920_*` fonts, `subtitles.txt`, `controls_modern.cfg`, `devmenu.*`, `graphics.cfg`,
  `*_16x9.bmp`, `gfx/subfont.*`, `resource/`, `scripts/`, `models/tank/*.bsp`, `models/tankbig.mdl`, 13 sounds and
  `sprites/glow_aicore_no.spr`. Ten of the sounds fill gaps in retail (next section).
- `media/`: the MP3s, `cdaudio.txt` and `StartupVids.txt` are not in the installer. `rewolf.bik`, `rewolf.exe` (a RAD
  player with the same intro) and `sierra.avi` are loose files on the disc.

**Rule: convert from `original-retail/`, never from `gamedata/`.** Exact lists come from running `verify_retail.py`.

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
| Node graphs | 58 | Engine cache | Copied; the original code reads them |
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
`ambience/tank_startup.wav` (`mayan0b`). `gamedata/` supplies 10 of them, of unknown origin. By our rules the port keeps
them **silent**, as retail presumably is. **Open:** confirm in the running original. The models name 19 more that the disc lacks, for example the raptor's
attack (`tools/convert/check_assets.py` lists them all).

## Advertised versus actual

| Advertised | Found |
|---|---|
| 70 levels | 72 maps: 67 reachable from `city1a`, 5 multiplayer (`frontier`, `highnoon`, `meltdown`, `rusted`, `takeoff`) |
| 1,200 sound effects | 2,293 WAV files, dialogue included |
| 30 monsters | 44 `monster_*` classes placed in maps, including furniture, variants and generic props |
| Eight weapons | 8, plus the AI core story item: see [WEAPONS.md](WEAPONS.md) |
| Drivable vehicles | One type, `vehicle_tank`, placed 3 times |

## Music

The installer has no music; the original played CD tracks, chosen by 9 `target_cdaudio` entities in the maps. `gamedata/rewolf/media` holds
"Track 2" to "Track 12" as MP3 plus a set of Half-Life-named MP3s from another package, the opening movie `rewolf.bik` and `sierra.avi`. The port plays the
numbered tracks. They match the CD's audio according to the user (2026-12-26); the available disc image is a data track only, so no tool has compared them.

## Generated data

`docs/data/`: `retail_manifest.csv`, `files.csv`, `maps.csv`, `transitions.csv`, `entities.csv`, `models.csv`,
`sequences.csv`, `sprites.csv`, `summary.json`.
