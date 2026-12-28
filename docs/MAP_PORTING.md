# Map and asset conversion

Per-map numbers are in [data/maps.csv](data/maps.csv), level links in
[data/transitions.csv](data/transitions.csv). Always convert from the files of the disc.

`native_map.py` makes the maps of the port. It builds on `bsp_to_source.py`, which converts geometry, textures, light and visibility as described here, and
translates the entities: [NATIVE_TRIAL.md](NATIVE_TRIAL.md). `bsp_to_source.py` by itself makes maps of the [old port](OLD_PORT_STATUS.md).

## Campaign order

From the retail level-change triggers. Most links work in both directions.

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

**Decision: route A**. It keeps the original lighting, visibility and
invisible clip brushes, which route B loses or re-creates. The converter is our own ([tools/convert](../tools/convert)).

### How the converter works

- **Copied:** vertices, edges, faces, visibility and lightmaps.
- **Entities and collision:** the original map, without its texture pictures, is stored in the converted one (game lump `GMHL`).
  Its light data is what lights the models.
  The original game code reads its entities, collision trees and visibility from there. Source's own entity list only holds
  the world and the player start.
- **Materials:** one per texture and way of drawing: lit, blended, added, plain colour, or unlit liquid. `+` textures are
  animated and switched, `scroll` textures move with their conveyor, as in the original renderer.
- **Brushes that change:** an `env_render` can give a brush another render mode in play. The way of drawing is fixed in a Source material, so
  such a brush gets a second model with other materials, after the original ones. The worldspawn key `gunman_ways` lists them (`36l58`: *58 is *36, lit),
  and `gm_proxy.cpp` shows the one that fits (`env_render` itself in the native maps, `gn_entities.cpp`). A map converted before this still runs, with the old look.
- **Solid brushes** are built from the visible tree, for what Source traces itself: shots, sight and physics.
- **Light:** `min(1023, light * 264 * 338 / 16384) / 1023`, read from the retail `hw.dll` at default settings. Textures
  are unmodified: in the original, `texgamma` makes no measurable difference (OpenGL, windowed).
- **Textures** that are not a power of two in size are enlarged, and their coordinates scaled to match.
- **Physics block:** Source needs one to start a map. A small helper builds it with Valve's `vphysics.dll`. Unused by
  the original's gameplay.

### Differences found

| Original behaviour | State |
|---|---|
| The sky is drawn as a box of `MaxRange * 0.577` units (2,596 in `city1a`) and hides everything farther away | Done, see [Sky](#sky) |
| Trams face backwards along their track | Done: the original code moves them |
| `rendercolor` on brushes is ignored except in render mode 1 | Done in the converter |
| Brushes in other render modes with no `renderamt` | Invisible, as in `hw.dll` |
| Liquid surfaces wave | Done, see [Water](#water-and-see-through-walls) |
| Black view at the start of `rust1`, `west1` and `end2` | The game moves the player elsewhere; all three start in the right place. `rust1` and `west1` are meant to be black for 5 seconds and clear up within 5 (`startdark`) |
| Decals | Done with other rules for size and direction, see [Decals](#decals) |

**All 72 retail maps** convert. In each, the collision trees are identical to the original and 1,000 of 1,000 sampled
points agree. The most brushes in one map is 2,470 (`rust4a`), against a limit of 8,192. This is a check of the files:
not every map has been played yet, and only a few places were compared with the original by eye ([TESTING.md](TESTING.md)).

Switchable and flickering lights use up to four lightmaps per face; Source supports the same number.

## Textures

WAD3 to VTF/VMT, scripted. 85 of the 1,061 names used are not power-of-two in size; they are enlarged and their coordinates corrected. `{` is alpha-test, `!` is liquid, `+` is animated or toggled, `~` emits
light. No upscaling.

## Models and sprites

300 models and 262 sprites, converted by our own tools. See [MODEL_PORTING.md](MODEL_PORTING.md).

## Sounds

- WAVs are copied as they are. The 321 with cue points have not been checked for correct looping.
- `sentences.txt` drives much of the dialogue. The original code reads it unchanged.

## Pipeline rules

There is one script each for maps, models, sprites and data; the installer (`tools/release/install.py`) runs them all. Runs are repeatable, never write to the originals, and
fail on any missing asset.

## Decals

`tools/convert/decals_to_source.py` makes a material of each of the 139 pictures in `decals.wad`: the last colour of the palette, with the
number of each pixel's colour as its alpha. The original server code places them, as it does in the original; Source draws them.

Differences from the original:

- The original turns and stretches a decal with the texture of the wall. Source's have one unit per pixel and stand upright. That is the
  same on walls whose texture has one unit per pixel (81% of all faces) and is not turned.
- Decals of the map come back after loading. Bullet holes, scorch marks and blood do not survive loading or a level change.
- Sizes that are not a power of two get an empty border, so that no pixel is scaled.

## Moving lights

The flashlight, muzzle flashes and explosions. The original adds "radius minus distance" to the points of the light map (`hw.dll` 10030190), and
that times the texture is the picture. So the port draws the texture times the added light over the finished wall (`CGmLight::Walls`,
`GM_DrawWallLights`). It works from the original map, which is kept inside the converted one.

- *Source's own moving light* was used first. It is bright within a few units and then fades with the square of the distance; no setting changes that.
- *Source's projected flashlight* is a cone from the eye, with shading by angle. The original has neither.

Differences: a decal under such a light gets the light of the wall behind it, so it looks a little too bright. Walls with `scroll` textures are left out.

## Sky

The original draws the sky as a box around the eye, tested against and written into the depth of the picture. So it hides what lies farther away. Each side
covers only the rectangle around the sky polygons in sight (`hw.dll` 100387F6 to 10038A66). `CGmLight::Sky` finds those polygons in the original map, `DrawSky`
in `gm_effects.cpp` draws the sides after everything opaque. The view ends at the map's `MaxRange`, as in the original (1002F287).

- *Source's own sky* stays behind it. It has no depth, and it is missing in some places, for example around the start of `west6a`.
- *Alternative:* giving Source's sky a depth. It always draws whole sides, so it would also hide distant walls where the original shows them.
- To see the difference: `gunman_skybox 0`, with `sv_cheats 1`.

## Water and see-through walls

The converter gives every liquid a material that draws nothing, and the client draws it from the original map (`CGmLight::Water`, `GM_DrawWater`).

- *Which surfaces:* of a brush entity the original draws only level surfaces above its lowest place (`hw.dll` 10031F8F to 10031FCB), of the world all
  that face the eye.
- *Twice:* it draws those of an entity from both sides, and the map has each once for either side. So see-through water is blended twice.
- *Waves:* the surface is cut into pieces of 64 units (10036AE2). Two sine waves lift their corners, as high as the entity's `WaveHeight` says, and two
  more shift the texture (1003754C). The texture repeats every 64 units, though it is 128 wide. Water of the world has no height, only the shifting.
- *Colours:* the original mixes colours as they are on the screen, Source in linear light. `$gammacolorread` and `$linearwrite` in the materials
  `@blend` and `@add` switch that off. It applies to every see-through wall and window.
- *Under water:* fog from the eye on, full at 1536 minus four times the density (`hw.dll` 1002EF81). Colour and density are four bytes in the palette of the
  liquid drawn last; the converter writes them into its material as `$gunmanfog`. Source's own shaders do the mixing, by another curve, so dark places
  come out a little darker than in the original. The sky and the effects (sparks, smoke, beams) get no fog; the original's code has it on while it draws the world.
- *Alternative:* a shader of our own could move the corners, but Source would still need the finer pieces and the second copy in the map.
