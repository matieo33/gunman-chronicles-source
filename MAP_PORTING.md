# Map and asset conversion

Per-map numbers are in [docs/data/maps.csv](docs/data/maps.csv), level links in
[docs/data/transitions.csv](docs/data/transitions.csv). Always convert from `original-retail/`.

## Campaign order

**Verified** from retail level-change triggers. Most links work in both directions.

1. **City (training):** city1a, city1b, city2a, city2b, city3a, city3b
2. **Mayan (jungle):** mayan0a, mayan0b, mayan1, mayan3a, mayan4, mayan6, mayan8, then cinematic1 and cinematic2
3. **Rust (Ferrin moon):** rust1, rust2a, rust2b, rust3a, rust4a, rust4b, rust4c, rust5a, rust6a to rust6d, rust7a,
   (rust7e), rust7b, rust7c, rust7d, rust8a, rust9a, then cinematic3 and cinematic4
4. **West (Icnus):** west1, west2, west3a, west3b, west4a, west4b, west5b, west6a to west6e
5. **Rebar (facility):** rebar0a, rebar0b, then rebar2a to rebar2l, rebar3b, rebar3d and rebar3e, a branching hub
6. **End:** end1, end2

The code starts at `city1a` (`liblist.gam`). Rust7a and rust7e, and the rebar decks, are revisited, so persistent state
across transitions is required, not optional.

## Maps: two routes

| | A. BSP to BSP | B. BSP to VMF, then `vbsp`/`vvis`/`vrad` |
|---|---|---|
| Geometry and texture alignment | Kept | Rebuilt from planes; risk of cracks and lost brushes |
| Lighting | Original lightmaps reused | Re-simulated: a different look |
| Visibility | Must be converted (leaves to clusters) | Rebuilt |
| Collision | Must be generated | From brushes |
| Editable in Hammer | No | Yes |

**Recommendation: route A for the shipped maps**, because it alone keeps the original lighting, with route B's VMF
output for inspection. **Hypothesis** until one map has been converted. [goldsrctosource](https://github.com/GameChaos/goldsrctosource)
(MIT) reports 1:1 lighting conversion, which supports this, but also lists unfinished visibility, water, entities and
sprites. Evaluate it, then extend it or write our own converter with it as a reference.

**Known problems**

- *Collision:* invisible clip brushes survive only in the clipnode hulls, not in the visible BSP tree. They have to be
  rebuilt by comparing hulls. This is the hardest part.
- *Light styles:* switchable and flickering lights use up to four lightmaps per face; Source supports the same number.
- *Water:* `func_water` moves (51 uses) and the liquids behave differently in Source.
- *Render modes:* thousands of entities use additive, texture or alpha-test modes; map each to a material variant.
- *Ladders:* 161 `func_ladder` brushes, handled by our own movement code.

## Textures

WAD3 to VTF/VMT, scripted. 85 of the 1,061 names used are not power-of-two in size. Pad or resample them **and** correct
the texture coordinates, without visible change. `{` is alpha-test, `!` is liquid, `+` is animated or toggled, `~` emits
light. Keep mipmaps and filtering close to the original; no upscaling.

## Models

304 studio v10 files to SMD and QC, then `studiomdl`. Crowbar decompiles GoldSrc models. The exact frame rates, event
frames, hitboxes, attachments and activity numbers are in `docs/data/models.csv` and `sequences.csv`; use them as an
automatic check after conversion. Chrome, additive and flat-shaded textures need matching materials.

## Sounds and sprites

- WAVs should load as they are; keep the sample rates. Check the 321 with cue points for correct looping.
- Sprites become animated VTFs. Facing modes (parallel: 259, oriented or other: 3) need separate handling.
- `sentences.txt` drives much of the dialogue. Keep the names and grouping.

## Pipeline rules

One command converts everything into a build folder outside Git. Runs are repeatable, never write to the originals, and
fail on any missing asset.
