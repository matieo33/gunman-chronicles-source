# Models and sprites

How the original's 300 models and 262 sprites become Source files, what the game code must do to show them correctly,
and what cannot be kept. Labels as in [README.md](README.md#evidence-labels).

```powershell
python -I tools/convert/model_to_source.py original-retail/rewolf converted/gunman
```

```powershell
python -I tools/convert/sprite_to_source.py original-retail/rewolf converted/gunman
```

Some materials need our own shader. This builds it into `<mod folder>/bin` and `<mod folder>/shaders/fxc`:

```powershell
pwsh -File tools/build/build_shaders.ps1 -Out <mod folder>
```

Without the shader, convert the models with `--no-shader`: chrome then stays still, and flat shading becomes normal
lighting. The choice cannot be left to the game: **verified** in Valve's viewer, a material whose shader is missing is
not drawn at all.

## Decision: write the Source files directly

| | A. Write MDL, VVD and VTX ourselves | B. Decompile to SMD and QC, compile with `studiomdl` |
|---|---|---|
| Animation | **Original bytes copied** | Converted to text, transformed, compressed again |
| Bones, sequences, events, hitboxes | Original order and numbers | The compiler may drop unused bones, reorder and merge; each case needs a QC option |
| Bone controllers | Exact, through pose parameters | Source's own controllers: four slots, different rotation order |
| Duplicate names (5 models repeat a sequence name) | Kept | Must be renamed |
| Risk | Our writer must follow the format exactly | Hidden changes by the compiler |

**Route A.** It works because Source inherited GoldSrc's animation format: the same run-length encoding, default values
and scales. B's changes would have to be found and undone one by one. Its compiler served only as a reference for the
file layout. Crowbar is not needed.

## What becomes what

Paths and names stay the same, in lower case: `models/foo.mdl` with `.vvd` and `.dx90.vtx`, and
`materials/models/foo/<texture>`. Sprites become `materials/sprites/foo.vmt` and `.vtf`, where Source looks for
`sprites/foo.spr` by itself.

| Original | Converted |
|---|---|
| Bones, hitboxes with groups, attachments, body groups | Same order, numbers and values. All 101 attachments have no name; they are called `0`, `1`, ... |
| Sequences | Same number, name, rate, looping, movement, box, transition nodes. Added ones only follow after the last |
| Events | Same number, type and text. The frame is stored as a fraction of the sequence |
| Activities | Same number, plus Half-Life's name, because Source's code looks them up by name |
| Two-way blends (279 sequences) | Pose parameter `blend0`, 0 to 1 |
| Bone controllers, mouth | Pose parameters `controller0` to `controller3` and `mouth`, in the original's degrees, each driving a hidden sequence `gm_...` that runs by itself |
| Skins | Same numbers. An equal number of additive skins follows, for render mode 5. The game must not show one of those for a skin number the original lacks |
| Triangles, vertices, normals, texture coordinates | Same, relative to their one bone as in the original. See [the shader](#chrome-flat-shading-and-the-glow-shell) for what the weights and chrome coordinates hold |
| Models with one bone (131) | Get a second, unused bone `gm_unused`, since Source keeps no weights without one |
| Textures | Same pixels. 444 are not a power of two in size: they get a border that repeats the edge, no scaling |
| Texture file `namet.mdl`, sequence files `name01.mdl` | Merged. Retail needs one of the first kind and has none of the second |
| Sprite frames, size, origin, orientation | Same. Index-alpha sprites get their transparency in the texture |

Not in retail, so not converted: additive, masked and full-bright texture flags, sprite frame groups.
**Verified** in the retail `hw.dll`: its model renderer ignores the first two flags anyway. No model uses the texture
name (`DM_Base`) that the original recolours while running.

## What the game code must do

The converter stores the data; these conversions belong in the code that shows an original entity through a Source one.

**Models**

| Original value | Source value |
|---|---|
| `sequence`, `body` | Unchanged |
| `frame` (0 to 256) | Cycle = `frame / 256` |
| `skin` | A number the original model lacks is 0 (`hw.dll` 1007342F); in render mode 5 add half of the model's number of skin families |
| `blending[0]` | `blend0` = value / 255. Always set it: an unset one stands in the middle in Source |
| `controller[i]` | `controller<i>`: value / 255 of the range, or value / 256 if the parameter loops |
| `mouth.mouthopen` | `mouth`: value / 64, at most 1. `gm_mouth.cpp` counts it from the wave that plays; Source's own value changes too often |
| `angles` | Pitch negated: **verified** in `hw.dll` (1006EEE4) |

Render mode 5 on models, used by 25 placed entities, ignores alpha and lighting in the original: texture times
`renderamt`, added to the picture (**verified** in `hw.dll`). The additive skins do this.

**Blending between frames.** Source mixes rotations with a shortcut (`QuaternionBlend`), GoldSrc with `QuaternionSlerp`.
In 74 models a vertex is off by more than 0.01 units at some moment between two frames, at most by 1.7 units.
[build_game.ps1](tools/build/build_game.ps1) puts the second function into the game's `bone_setup.cpp`, at the two places
that mix frames and poses. That removes the difference: below 0.01 units everywhere.

**Sprites**

| Original render mode | Source |
|---|---|
| 0 normal | `kRenderTransTexture`. The original blends by default (`gl_spriteblend 1`); Source's normal mode is opaque |
| 2 texture, 4 alpha | Same mode |
| 3 glow, 5 additive | Same mode. See the limits for index-alpha sprites |

### How the game does it

`gm_model.cpp` and `gm_sprite.cpp`, on the server and the client, follow the machine code of the retail `hw.dll`. The addresses
are in the code.

- **Animation:** the server sends the original's own numbers, and the client works out the frame, the 0.2 second fade between
  sequences and the glide of heads and turrets as the original did. Source's own animation clock is not used.
- **Movement:** monsters move ten times a second and are shown gliding between the places. Source's interpolation does that,
  0.1 s late. What `hw.dll` does not smooth (10009663: everything but walking, stepping and flying things) is shown at its newest place. When the server
  puts something elsewhere, place and pose change in the same picture, without a fade from the old pose (10073CB0).
- **Attached models** (`MOVETYPE_FOLLOW`) take over the other model's bones. Sprites can stand at an attachment.
- **Glow sprites** keep their size on the screen, fade with distance and vanish behind the world and solid brushes.
- **Light:** `gm_light.cpp` repeats the original's calculation. It looks at the light on the floor 2,048 units down, takes the direction
  from four more points around it, or uses the sun where the sky is in sight. 90% comes from that side and only the rest from
  everywhere. Source's own model light is switched off: it is even from all sides and looked far too bright. The flashlight is added
  as the original adds moving lights (1007283B).
- `null.mdl` is not shown at all.

## Chrome, flat shading and the glow shell

The shader `GunmanModel` ([source](src/materialsystem/gunman)) draws what Source's own shaders cannot.

**What the original does.** All **verified** in the machine code of the retail `hw.dll`:

| Effect | Rule | Address |
|---|---|---|
| Chrome (55 models, 4% of all triangles) | For each bone, one direction from the eye to the bone's origin. With the view's right vector it gives two axes; the normal's share on each is the texture coordinate, 0 to 64 texels | 10070AB0 |
| Flat shading (64 of 67 chrome textures, and one other in `w_aicore`) | Ambient light plus 0.8 times the directed light, whatever the normal | 10070550 |
| Glow shell (`renderfx` 19) | After the normal model, the model again with `sprites/shellchrome.spr`, unlit, added, tinted with `rendercolor` | 10072F60 |
| Its size | Each vertex moves `renderamt` x 0.05 units along the first normal it is drawn with | 1006EBA0, 1006EC0C |
| Its texture | As chrome at a quarter of the scale, seen from a point that circles 4000 units away: `cos(2.2t)`, `sin(2.2t)`, `cos(0.33 x 2.2t)` | 1006ECC4, 1007375D |

**Decision: how the game loads it.** **Verified** in SDK Base's `materialsystem.dll` (1006F8D8 to 1006FAB6) and by the
viewer's module list: Source loads `game_shader_dx6.dll` up to the current DirectX level, then `game_shader_generic*.dll`,
from the mod's `bin`. It does not do so if the mod's folder is called `hl2`, `episodic`, `ep2`, `portal`, `hl1`, `hl2mp`,
`cstrike`, `cstrike_beta`, `dod`, `tf`, `tf_beta` or `lostcoast`.

| Alternative | Why not |
|---|---|
| **`game_shader_dx9.dll` in the mod** | Chosen: the route Valve provides |
| `game_shader_generic.dll` | Would work the same; the other name says what it needs |
| Replace `VertexLitGeneric` | The engine refuses game shaders with the name of its own (10070A76) |
| Move texture coordinates in the client code | Source's models are fixed in graphics memory; every chrome model would have to be drawn by us |
| Source's `$envmap` | A different picture: a cube map instead of the original texture |

**Decision: where the shader finds its data.** Source rounds normals of hardware-skinned models to about 1/63 and drops
tangents (**verified**: `studiorender.dll` 10053530). So the converter writes:

- vertices relative to their bone, so that a bone's matrix holds the bone's origin;
- in chrome texture coordinates: the exact normal;
- in the three weights, which all name the same bone: the shell's normal. Any weights that add up to 1 give the same position.

**Decision: how it is compiled.** [compile_shaders.py](tools/build/compile_shaders.py) calls Microsoft's `fxc.exe`
(Windows SDK) and writes the `.vcs` files. Valve's route through `shadercompile` also needs Perl scripts; it was not tried.

The parameter is called `$flatshade` because `$flat` is a flag of Source's own, which never reaches a shader's parameter.

**Glow shell in the game.** The original scales the shell's texture coordinates by the size of the texture the model part wears, not
by the shell's own (`hw.dll` 100737BB). So every model has a third set of skins: for each of its textures a material `gunman_shell_<width>x<height>`
with the shell's picture and that size. Skins come in the order normal, additive, shell. For `renderfx` 19 the client draws the model a
second time with the shell's skin; `renderamt` goes in as the blend and is the shell's distance.

**"Explode" (`renderfx` 18)** changes the bones' matrices, as `hw.dll` does; see `BuildTransformations` in the client's `gm_model.cpp`.

**Our adaptation: light for flat shading.** Source has no single ambient and directed light. We take the darkest side of
its ambient cube as "ambient", the brightest side plus the local lights as "ambient plus directed", and mix them 0.2 to
0.8 in screen brightness. In the game, `gm_light.cpp` fills that cube with the original's light.

## Limits

| What | Effect | Way out |
|---|---|---|
| Chrome and flat shading under Source's projected flashlight | `GunmanModel` skips that pass, so such a light adds nothing to these textures | Extra pass in the shader |
| Flat shading | Even, as in the original. When the light comes at a slant it is up to about a quarter too dark: the shader only sees the light on six sides, and none of them shows it in full | Give the shader the original's two numbers |
| Light on slanted surfaces | The formula is the original's for surfaces facing along an axis; Source blends between those six for all others | The same custom shader |
| Lights that belong to entities (`hw.dll` 10072AE0) | The three strongest, as in the original, but added by Source's own lighting | None needed |
| Sprite pixels with alpha up to 0.25 | The original does not draw them, Source does, faintly. Matters for index-alpha sprites (36) | `$alphatest` does not mix with blending; custom shader |
| Index-alpha sprites in render modes 3 and 5 (3 placed) | The original ignores the alpha, Source uses it | A second, opaque material |
| Three death sequences of `soldier.mdl`, four sequences of the bandits | The original holds one bone at position zero. The stored steps allow 0.001 units | None needed |
| `null.mdl` (invisible placeholder) | Has no bones; one unused bone was added, as Valve's compiler always writes one | None needed |
| Only `.dx90.vtx` is written | No DirectX 8 hardware | None needed |

## Checks

The pose part compares Valve's bone code as written and as the game uses it, so build the game first (see [README.md](README.md)).

```powershell
pwsh -File tools/convert/build_pose_check.ps1
```

```powershell
python -I tools/convert/check_models.py original-retail/rewolf converted/gunman "C:\Program Files (x86)\Steam\steamapps\common\Source SDK Base 2013 Singleplayer\bin"
```

```powershell
python tools/convert/check_shader.py original-retail/rewolf converted/gunman <folder of build_shaders.ps1> "C:\Program Files (x86)\Steam\steamapps\common\Source SDK Base 2013 Singleplayer" build/shader_check
```

`check_shader.py` photographs models in Valve's viewer, with a texture whose colour is its coordinate, and compares each
pixel with a picture calculated from the original file and the rules above. It opens viewer windows for about a minute.

The checker reads the converted files back with its own reader and compares every value with the original. For poses,
`pose_check.cpp` runs Valve's `bone_setup.cpp` on the converted file and our version of GoldSrc's published arithmetic
on the original, and measures how far apart they put each vertex.

Results of 2026-12-23, all retail files:

| Check | Result |
|---|---|
| Models without a difference | 300 of 300 |
| Sequences, events, hitboxes, attachments, controllers | 1,652, 704, 2,549, 101, 93: identical |
| Animation channels | 92,879, all copied byte for byte; 7 more hold a bone at zero |
| Triangles | 151,597, in the original order; vertices, normals and texture coordinates exact |
| Texture pixels | 18,017,616 in 893 textures: identical |
| Poses on whole frames (419,523 poses of all kinds) | Within 0.004 units |
| Poses between frames, blends | Up to 1.7 units with Valve's code; below 0.01 with the game's change |
| Poses with moved controllers | Within 0.011 units |
| Sprites without a difference | 262 of 262: 1,591 frames, 8,413,248 pixels |
| `soldier.mdl` split into a sequence file for the test | Same result as unsplit |
| Normals for the shader | Chrome within 0.0000002, glow shell within 0.0003 |
| Models converted with `--no-shader` | 300 of 300 without a difference |
| Fifteen deliberate errors in converted files | All found |
| Chrome in the viewer, 6 pictures | Mean difference 1.5 to 2.6 of 255 |
| Glow shell, 4 pictures, up to 54 bones, `renderamt` 255 | Mean difference 0.4 to 1.6 of 255 per layer |
| The same with the size of the worn texture (2026-12-24) | Mean difference 0.8 to 0.9; `endboss_`, whose many layers add up, 2.00 and 2.04 in two runs, at the limit of 2 |
| Flat shading, 1 picture | Mean difference 1.2 of 255 from our adaptation |
| Ten deliberate errors in the calculated pictures | All found |
| Loading in Valve's model viewer (`hlmv`) | 299 of 299 with something to draw. The empty `null.mdl` is refused, and so is an empty model made with Valve's own compiler. Nine looked at on screen, correct by eye |
| The same after the vertices changed for the shader | 299 of 299 drawn. Two needed another camera: a part of `computergibs` was seen edge-on, and the huge `mayanring` only shows from close by, with the old files too |

**What this does not show**

- What the game does with the files was seen in three short launches only, and not compared with the running original.
- The shader has run only in Valve's viewer: not with map lighting, fog, water, or several lights. Smaller shell sizes and
  the game code above are untested, as the viewer always sets full blend. The shell's moment in time was fitted, because
  the photograph's is unknown. No picture was compared with one from the original game.
- Both sides of the pose check read the original through code written for this project. A misunderstanding of the old
  format shared by converter and checker would not appear, though it would look wrong in the viewer.
- Few sprites have been seen on screen. That Source accepts textures whose size is not a power of two (36 sprites) was
  seen on a model in the viewer.
