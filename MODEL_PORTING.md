# Models and sprites

How the original's 300 models and 262 sprites become Source files, what the game code must do to show them correctly,
and what cannot be kept. Labels as in [README.md](README.md#evidence-labels).

```powershell
python -I tools/convert/model_to_source.py original-retail/rewolf converted/gunman
```

```powershell
python -I tools/convert/sprite_to_source.py original-retail/rewolf converted/gunman
```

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
| Skins | Same numbers. An equal number of additive skins follows, for render mode 5 |
| Triangles, vertices, normals, texture coordinates | Same, one bone per vertex |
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
| `skin` | Unchanged; in render mode 5 add half of the model's number of skin families |
| `blending[0]` | `blend0` = value / 255. Always set it: an unset one stands in the middle in Source |
| `controller[i]` | `controller<i>`: value / 255 of the range, or value / 256 if the parameter loops |
| `mouth.mouthopen` | `mouth`: value / 64, at most 1. Source's client sets a parameter of this name itself |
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
- **Movement:** monsters move ten times a second and are shown gliding between the places. Source's interpolation does that.
- **Attached models** (`MOVETYPE_FOLLOW`) take over the other model's bones. Sprites can stand at an attachment.
- **Glow sprites** keep their size on the screen, fade with distance and vanish behind the world and solid brushes.
- **Light:** `gm_light.cpp` repeats the original's calculation. It looks at the light on the floor 2,048 units down, takes the direction
  from four more points around it, or uses the sun where the sky is in sight. 90% comes from that side and only the rest from
  everywhere. Source's own model light is switched off: it is even from all sides and looked far too bright.
- `null.mdl` is not shown at all.

## Limits

| What | Effect | Way out |
|---|---|---|
| **Chrome** (55 models, 4% of all triangles) | The original's reflection moves with the view. Source has no such shader; the texture stays still, as seen from one fixed point: the player's eye for `v_` models, otherwise from the front | A custom shader. The materials are marked `// GoldSrc: chrome` |
| **Flat shading** (texture flag on 64 of 67 chrome textures and on one other, in `w_aicore`) | The original lights these evenly, Source by normal | Same shader; marked `flat shaded` |
| Light on slanted surfaces | The formula is the original's for surfaces facing along an axis; Source blends between those six for all others | The same custom shader |
| Light from muzzle flashes, explosions and similar | None on models yet | With the effects (M8) |
| Glow shell, "explode" and animation events | Not shown yet | M8, M9 |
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

The checker reads the converted files back with its own reader and compares every value with the original. For poses,
`pose_check.cpp` runs Valve's `bone_setup.cpp` on the converted file and our version of GoldSrc's published arithmetic
on the original, and measures how far apart they put each vertex.

Results of 2026-12-23, all retail files:

| Check | Result |
|---|---|
| Models without a difference | 300 of 300 |
| Sequences, events, hitboxes, attachments, controllers | 1,652, 704, 2,549, 101, 93: identical |
| Animation channels | 92,879, all copied byte for byte; 7 more hold a bone at zero |
| Triangles | 151,597, in the original order; vertices within 0.0002 units, texture coordinates exact |
| Texture pixels | 18,017,616 in 893 textures: identical |
| Poses on whole frames (419,523 poses of all kinds) | Within 0.004 units |
| Poses between frames, blends | Up to 1.7 units with Valve's code; below 0.01 with the game's change |
| Poses with moved controllers | Within 0.011 units |
| Sprites without a difference | 262 of 262: 1,591 frames, 8,413,248 pixels |
| `soldier.mdl` split into a sequence file for the test | Same result as unsplit |
| Ten deliberate errors in a converted file | All found |
| Loading in Valve's model viewer (`hlmv`) | 299 of 299 with something to draw. The empty `null.mdl` is refused, and so is an empty model made with Valve's own compiler. Nine looked at on screen, correct by eye |

**What this does not show**

- What the game does with the files was seen in three short launches only, and not compared with the running original.
- Both sides of the pose check read the original through code written for this project. A misunderstanding of the old
  format shared by converter and checker would not appear, though it would look wrong in the viewer.
- Few sprites have been seen on screen. That Source accepts textures whose size is not a power of two (36 sprites) was
  seen on a model in the viewer.
