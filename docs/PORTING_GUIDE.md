# Porting a GoldSrc game to Source

A guide for anyone who wants to bring a Half-Life 1 mod or another GoldSrc game to the Source engine: what we did with *Gunman
Chronicles*, what we used, what went wrong, and how to plan and coordinate such a project. It is written for people and for AI agents.

**How far our experience goes.** One game, one Source branch (SDK 2013 `singleplayer`), one operating system (Windows), single-player only.
We ported it twice, in two different ways. Neither version has been played from start to end in one go yet, so treat the guide as
a working report, not as proof that everything is solved.

In the text:

- What is stated plainly, we did or measured in this project. The other documents hold the details and the numbers.
- **Advice** marks a conclusion we draw for other games. It is reasoned, not tested.
- **Not tried** marks what we do not know.
- "Original" is the GoldSrc game you port, "retail" its released files, `hw.dll` the GoldSrc engine.

## Contents

| Section | Read it when |
|---|---|
| [1. The short version](#1-the-short-version) | Always |
| [2. Is your game a good candidate?](#2-is-your-game-a-good-candidate) | Before you promise anything to anyone |
| [3. Hosted or native](#3-the-big-decision-hosted-or-native) | Before you write code |
| [4. What we used](#4-what-we-used) | Setting up |
| [5. The plan](#5-the-plan-step-by-step) | Planning, and at the start of each step |
| [6. Part by part](#6-part-by-part-how-each-thing-is-converted) | Converting: textures, sprites, maps, models, sounds, monsters, weapons, HUD and so on |
| [7. Testing](#7-testing-how-to-know-that-it-is-right) | Before the first line of game code |
| [8. Coordination](#8-coordinating-people-and-agents) | More than one person or agent, or more than one week |
| [9. Traps](#9-traps-symptom-cause-cure) | Something looks wrong |
| [10. Cheat sheet](#10-cheat-sheet-goldsrc-to-source) | Converting values |
| [11. What we would do differently](#11-what-we-would-do-differently) | Planning |
| [12. What you can reuse](#12-what-you-can-reuse-from-this-repository) | Before writing your own tools |
| [13. Templates](#13-templates) | Setting up a project |

**If you are an AI agent:** read sections 1, 3, 5 and 7 completely, then only the part of section 6 for your task. Use section 9 as a lookup
table. Numbers and addresses here belong to *Gunman Chronicles* and its own `hw.dll`. Check them against the game in front of you before you use
them.

## 1. The short version

1. **The original is the specification.** Not your memory of it, not Half-Life, not Half-Life 2. Whenever we assumed that HL2's entity, monster or
   movement of the same name "does the same", it did not.
2. **You may not need to rewrite the game code.** GoldSrc game code talks to its engine through function tables. If you write
   the other side of those tables, the original code runs inside Source and Source only shows the result. We call this the *hosted* port. It
   was the shorter way to a playable game.
3. **Convert files directly, not through the editor's tools.** BSP to BSP and MDL to MDL keep the original light, visibility, animation bytes and
   numbering. Decompiling and recompiling changes them.
4. **Keep the original collision trees** and trace them with GoldSrc's own method. This settles movement, clip brushes and hull sizes at once.
5. **Build a way to compare before you build the game.** A program that runs the original DLL and yours with the same input and compares the logs is worth
   more than any amount of careful reading.
6. **Make the converter strict.** It must stop and list what it would lose. A silent loss turns up much later, as "a door does not open".
7. **Prove the risky things first, on one map:** building the SDK, saving, level changes, converted light, collision.
8. **"It compiles", "it was compared" and "someone played it" are three different states.** Write down which one you have.
9. **One person has to play the game.** Our tests found many faults, and six rounds of playing the native port still brought five to twelve findings each.
10. **Go part by part.** Textures, sprites, maps, models, monsters: each has its own converter or class and its own check. [Section 6](#6-part-by-part-how-each-thing-is-converted) goes through
    all of them.

## 2. Is your game a good candidate?

### What you need

| Question | Why it matters | If not |
|---|---|---|
| Do you have a clean copy of the retail files? | They are the reference for everything. One copy we looked at turned out to be modified: four maps had other entities | Get one, and make a list of its files with hashes. Convert only from that |
| Is there source code for the game DLLs? | Reading it is the difference between porting and guessing | See below |
| Does the original still run? | You need it for pictures, sounds and arguments | An engine compatible with GoldSrc, such as [Xash3D FWGS](https://github.com/FWGS/xash3d-fwgs), helps, but is not proof of how the original engine behaves |
| Does it have its own launcher, engine or renderer? | Those are never in the SDK. *Gunman* has its own `gunman.exe` with the menus, and we had to redraw them from its machine code | Plan it as a separate piece of work |
| Single-player with level changes? | Then saving and level changes decide which Source branch you take | |
| Multiplayer? | **Not tried.** We left it out | |

**Where source code can come from:**

- The mod's authors. Ask them first.
- [Valve's Half-Life SDK](https://github.com/ValveSoftware/halflife), which most GoldSrc games started from.
- Reconstructions. We used [FWGS/sdk-decomps](https://github.com/FWGS/sdk-decomps), which reports DLLs that rebuild byte for byte. It has a branch for each game;
  when we last looked there were also *They Hunger*, *Sweet Half-Life*, *Point of View*, *Wanted*, *Scientist Slaughterhouse* and others.
- None. **Advice:** the hosted way could still work, because a retail DLL fits the same function tables. In our test program the retail `gunman.dll` runs
  on our engine layer. We have not played the game inside Source with it. You could then not repair anything in the game code.

### Do you want a port at all?

| Goal | Better way |
|---|---|
| Play the old game on a new computer | Xash3D FWGS or Steam's Half-Life. No port needed |
| The old game exactly as it was, on Source | Hosted port |
| The old game as a base for new Source maps and mods | Native port |
| Better graphics, new levels, a new design | A remake. This guide helps you with files and facts, not with the design |

Decide which one it is and write it down in one sentence. Ours was: *a pure preservation port; nothing is added, removed or redesigned*. That sentence
answered a great many later questions without a discussion.

## 3. The big decision: hosted or native

We built both. They live in the same DLLs, and each map says which one it uses. The hosted port came first and is finished on the branch
[`old-port`](https://github.com/matieo33/gunman-chronicles-source/tree/old-port); the native one is what `main` holds and players get since Beta 1.3.

```
HOSTED                                             NATIVE

original server code, its own DLL                  original server code
   |  eiface.h, the original interface                |  read, then written again
our copy of the GoldSrc engine                     Source classes: CAI_BaseNPC, weapons, triggers
(edicts, traces, physics, saves)                   (on Source's entities, saves, AI network)
   |                                                  |
Source: draws, plays sounds, takes input           Source: everything else
(entities are puppets without behaviour)           + the original's collision trees and light
```

| | Hosted | Native |
|---|---|---|
| Idea | The original DLLs run; Source is screen, speaker and keyboard | The game logic is written again as Source classes |
| New code | About 21,000 lines in the game, of them some 13,000 for the copy of the engine (server and client, menu included) | About 31,000 more, on top of what it shares with the hosted port |
| Changes to Valve's files | 34 small replacements | 148 |
| Faithfulness | Almost for free. Bugs of the original stay in, even those nobody knows | Has to be earned function by function |
| Saves and level changes | The original writes its own; Source's save carries them as one block | Source's own |
| Typical faults | A wrong detail in the engine layer; something not drawn | Small differences in timing and rules, everywhere |
| Works with Source's physics, AI, new maps and Hammer entities | No. Two worlds that do not know each other | Yes |
| Comparing with the original | Same input to both DLLs, compare the logs | Harder. Every system needs its own test |
| Limits | 32-bit; needs the original code or DLL | Whatever Source limits: brushes, whole-number health, its tick |

### What we recommend

**Advice: build the hosted port first, even if you want a native one.**

- You see the whole game running early, and that shows whether the project is worth it.
- Everything around the game code is needed for both: converters, light, water, sprites, HUD, sounds, menus.
- The hosted port is then the best reference for the native one. You can start both at the same place and look at them side by side.

Go native only if you need what it gives: Source's own entities for new content, or independence from the old code. It is not "the hosted port, but
better". To a player who wants the old game, the best native port looks like the hosted one.

You can also mix. Our native port still runs the original *client* DLL for HUD, weapon menus and view, and gets the original's messages from the new code.

### Alternatives we rejected

| Alternative | Why not |
|---|---|
| Use HL2's entities of the same name | Hundreds of small differences in order, timing and flags, to be found one by one |
| Compile the original code into Source's `server.dll` | Hundreds of class names collide, and the old code needs its own compiler settings |
| Port subsystem by subsystem into a Source player | We started that with the movement. It worked, and was thrown away on the same day, when the whole server DLL could run instead |

Look at the largest thing you can take over whole before you port a part of it.

## 4. What we used

| Purpose | Tool | Note |
|---|---|---|
| Source engine | [Source SDK 2013](https://github.com/ValveSoftware/source-sdk-2013), branch `singleplayer`, with Source SDK Base 2013 Singleplayer | Players need its `upcoming` beta; on the default version our game crashed at the start. Why this branch: [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#1-engine-branch) |
| Compiler | Visual Studio 2026 Build Tools (v145) | Needs a few repairs to the old SDK, all applied by [build_sdk.ps1](../tools/sdk_spike/build_sdk.ps1) |
| Game code | FWGS/sdk-decomps | Written for Visual C++ 6. A script respells what new compilers refuse, on a copy |
| Truth about the engine | Retail `hw.dll`, disassembled | Where no source exists, the machine code decides. We note the address in a comment |
| Converters and scripts | Python, almost only its standard library | Direct readers and writers for WAD3, BSP, MDL, SPR, VTF, VVD, VTX |
| Checking models | Valve's `hlmv`, and Valve's `bone_setup.cpp` compiled into a test program | |
| Shaders | `fxc.exe` of the Windows SDK, called directly | |
| Crashes | WinDbg, Steam's crash dumps, AddressSanitizer | Keep the PDB files of the build you play |
| Subtitles (optional) | A speech recogniser, corrected by hand | |
| Writing the code | AI agents to a large part, directed and tested by a person | See [section 8](#8-coordinating-people-and-agents) |

Not needed: Hammer, `vbsp`, `vrad`, `studiomdl`, Crowbar. Their output was at most a sample of a file format.

**On size and time.** The original has 72 maps, 304 models and about 180,000 lines of server and client code, headers included. By the commit history the hosted port had
its first public release on the second day, and the native one covered all 67 campaign maps about two days after its first trial. That was dense work with AI
agents, on a game with complete reconstructed code and one person testing at once. Playing, repairing and comparing goes on after it. **Do not
use these figures as an estimate for your team.** Use the order of the steps, and measure your own speed on step 1 to 3.

## 5. The plan, step by step

Each step ends with something that can be run and checked. Do not start a step because the previous one is "nearly done": the gate is the point.

| # | Step | Needs | Done when |
|---|---|---|---|
| P0 | **Goal.** One sentence, and who decides | | It is written down |
| P1 | **Inventory.** List every file with its hash, every map, model, sequence, sound, entity class and level link | Retail files | Every file parses; every entity class in the maps has code; you know which files the game names but lacks |
| P2 | **SDK trial.** Build the *unmodified* SDK, start a map, save, load, change level | | All of it works in a new process, on the exact engine version players will use |
| P3 | **One map.** Convert geometry, light, visibility and collision of the first map ([6.2](#62-textures), [6.5](#65-maps-geometry-and-visibility) to [6.7](#67-maps-collision)) | P1, P2 | You can walk in it; light compared at fixed cameras; collision compared with thousands of traces |
| P4 | **Decide: hosted or native.** | P3 | Written down with the alternatives |
| P5 | **Test rig.** A program that runs the original server DLL without the game and logs what happens | P1 | Two runs of the same DLL give the same log |
| P6 | **All files.** All maps, models, sprites, sounds, with a checker for each ([6.2](#62-textures) to [6.11](#611-sounds-sentences-music-texts)) | P3 | Everything converts; the checker finds errors that you put in on purpose |
| P7 | **Game logic.** Hosted: the engine layer ([6.19](#619-the-hosted-way-running-the-original-server-code)). Native: N0 to N8 below ([6.8](#68-maps-entities), [6.12](#612-the-players-movement) to [6.14](#614-weapons)) | P4, P5 | All maps run to the end in the rig, and every first difference in a log is explained |
| P8 | **Show it.** Models, sprites, HUD, weapon in the hand, effects, light, water, sky, sounds | P6, P7 | First chapter can be played |
| P9 | **First chapter as a whole,** played by a person | P8 | List of findings, each repaired or explained |
| P10 | **Menus, options, films, music, installer** | P9 | Someone else can install and start it |
| P11 | **Whole campaign,** played on every difficulty | P10 | Played through, with the known differences written down |

P5 and P6 can run at the same time, by different people. So can models and maps.

### If you go native

The order follows what depends on what. Each step used one new map as its test.

| # | Step | Why here |
|---|---|---|
| N0 | Regression test and strict converter | Everything later leans on it |
| N1 | The tables: who hates whom, monsters, items, ammunition | They are data. Take them whole, also for what does not exist yet |
| N2 | World logic: triggers, paths, trains, spawners, explosions, lights | Maps cannot be judged without it |
| N3 | One complete new map with one walking and one flying monster | Shows what the base classes lack |
| N4 | All weapons | |
| N5 | The player: water, lamp, death, messages | |
| N6 | One whole chapter | First time that everything meets |
| N7 | The other monsters, by family | By then a monster is mostly its own schedules |
| N8 | Presentation: glow, blood, sounds, pickups | Last, because it is measured beside the finished rest |

Resist the wish to do maps and looks first. A beautiful map on half a combat system has to be tested twice.

## 6. Part by part: how each thing is converted

This is the main part of the guide. Each part has the same shape: what the original has, what Source wants, the steps, what goes wrong, and how to
check it. The scripts named here are ours; read them beside the text.

| Part | From | To | Our code |
|---|---|---|---|
| [6.1](#61-before-the-first-converter) | Folder of the game | Lists and readers | `tools/inventory/`, `goldsrc.py`, `goldsrc_studio.py` |
| [6.2](#62-textures) | WAD3, textures in the BSP | VTF, VMT | `vtf.py`, `bsp_to_source.py` |
| [6.3](#63-sprites) | SPR v2 | VTF with frames, VMT | `sprite_to_source.py` |
| [6.4](#64-decals) | `decals.wad` | VTF, VMT | `decals_to_source.py` |
| [6.5](#65-maps-geometry-and-visibility) | BSP v30 | BSP v20 | `bsp_to_source.py` |
| [6.6](#66-maps-light) | Lightmaps, 8 bits a colour | Lightmaps, linear with exponent | `bsp_to_source.py` |
| [6.7](#67-maps-collision) | Visible tree, clipnodes | Brushes, and the original trees | `bsp_to_source.py`, `native_map.py`, `gm_hull.cpp` |
| [6.8](#68-maps-entities) | Keys, `target`, `Use` | Keys, outputs, inputs | `native_map.py` |
| [6.9](#69-models) | MDL v10 | MDL v48, VVD, VTX | `model_to_source.py` |
| [6.10](#610-chrome-flat-shading-glow-shell) | Texture flags, `renderfx` | A shader | `src/materialsystem/gunman/` |
| [6.11](#611-sounds-sentences-music-texts) | WAV, `sentences.txt`, `titles.txt`, CD tracks | The same, in other folders | `copy_data.py`, `captions.py` |
| [6.12](#612-the-players-movement) | `pm_shared.c` | A `CGameMovement` class | `gn_movement.cpp` |
| [6.13](#613-monsters) | `CBaseMonster` | `CAI_BaseNPC` | `gn_monster.*`, one file for each family |
| [6.14](#614-weapons) | `CBasePlayerWeapon` | `CBaseHLCombatWeapon` | `gn_weapon.*`, one file for each weapon |
| [6.15](#615-hud-and-in-game-menus) | `client.dll`, VGUI 1 | The same DLL, on an engine of ours | `gm_hud.cpp`, `gn_hud.cpp`, `goldsrc/` |
| [6.16](#616-light-water-sky-and-effects) | Renderer of `hw.dll` | Drawing code in the client | `gm_light.cpp`, `gm_effects.cpp`, `gn_effects.cpp` |
| [6.17](#617-saves-and-level-changes) | `TYPEDESCRIPTION` | `DECLARE_DATADESC` | Each class |
| [6.18](#618-main-menu-launcher-installer) | The game's `.exe` | Drawn again | `gm_menu.cpp`, `tools/launcher/`, `tools/release/` |
| [6.19](#619-the-hosted-way-running-the-original-server-code) | Server DLL | The same DLL, on an engine of ours | `src/game/server/gunman/goldsrc/` |
| [6.20](#620-building-old-code-and-changing-valves) | Code of 1998, Valve's SDK | Both built with a current compiler | `tools/logic/`, `tools/build/` |

A good order for the files is 6.2, 6.5, 6.6, 6.7 on one map, then 6.9 and 6.3. Entities and code come after you can walk through a map.

### 6.1 Before the first converter

1. **Unpack the game** into a folder that nobody writes to. Convert only from there.
2. **Write a reader for each format** that checks as it reads: the magic number, the version, that no offset leaves the file. Let it run over every file of the game. All of ours
   parsed without an error, and only then did we trust the readers.
3. **Make lists:** every map with its entities, brush models and faces; every sequence with frames and events; every entity class with its number of uses. Sort by "how often".
   The list tells you what to do first and what is not worth a rule of its own.
4. **Look for what the files do *not* use.** We never wrote code for sprite frame groups or additive model textures, because no file has them. Let the
   converter stop with an error if one turns up.
5. **Compare the worst case with Source's limits** before choosing a method: brushes, brush models, texinfos, edicts, size of the world.

All converters share a few rules: lower-case names, no writing into the source folder, the same input gives the same bytes, several files at once in several processes, a non-zero
exit code when anything failed.

### 6.2 Textures

**What the original has.** A *miptex*: a name of 16 bytes, width, height, four offsets to the picture in four sizes, then a palette of 256 colours. It lies in a WAD3 file (directory
entries of type `0x43`) or in the map itself. The first letters of the name say how it is drawn.

**Steps**

1. Take the list of textures from the map, the pictures from the map or from the WADs named in the `wad` key of `worldspawn`.
2. Turn the palette numbers into RGB. The palette stands after the smallest picture, behind a 2-byte count.
3. If a side is not a power of two, enlarge the picture to the next one, with bilinear mixing that wraps around at the edges, as the texture tiles. Remember the factor: the
   map's texture coordinates need it too ([6.5](#65-maps-geometry-and-visibility)).
4. Make the smaller pictures (mipmaps) down to 1 x 1.
5. Write a VTF 7.2, uncompressed: BGR888, or BGRA8888 with alpha. The smallest picture comes first in the file, and within one size all frames. Compression would change the colours.
6. Write a VMT for each *way the texture is used*, see below.

**Names**

| Name begins with | Meaning | What we make |
|---|---|---|
| `{` | Colour 255 is a hole | Alpha 0 for that colour, `$alphatest 1`, `$alphatestreference 0.5` |
| `!` | Liquid | A material that draws nothing; the client draws the water ([6.16](#616-light-water-sky-and-effects)). The fog under water hides in the palette |
| `+0` to `+9`, `+a` to `+j` | Moving picture, and a second row for "switched" | One VTF with all frames, a material proxy chooses the frame |
| `scroll` | Moves with a conveyor | A material proxy |
| `sky`, `clip`, `origin`, `trigger`, `null` | Tools | Sky, or a surface that is not drawn |

`{`, `!`, `+` and `~` are awkward in file names. We write `mask_`, `liquid_`, `anim_` and `glow_`. Code that looks up a texture by name, such as the one for footsteps, has to know it.

**One material for each way of drawing.** In GoldSrc the entity has a render mode; in Source the material decides.

| `rendermode` of the brush | Original draws | Material |
|---|---|---|
| 0 normal, 4 solid | Texture times lightmap | `LightmappedGeneric` |
| 1 colour | Plain `rendercolor` | `UnlitGeneric` with `vgui/white` |
| 2 texture, 3 glow | Texture without light, mixed | `UnlitGeneric`, `$gammacolorread 1`, `$linearwrite 1` |
| 5 additive | Texture without light, added | The same with `$additive 1` |

An entity can change its mode in play (`env_render`). For those brushes we write a second brush model with the other materials behind the original ones, and swap.

**Check:** read the VTF back with other code than the one that wrote it, and compare all pixels with the original.

### 6.3 Sprites

**What the original has.** SPR v2: a type (how it turns to the viewer), a texture format, one palette, and frames with a size and an origin.

**Steps**

1. Read all frames. Stop if they differ in size or origin, or if there are frame groups.
2. Turn them into colours. The rule depends on the texture format:

| Format | Colour | Alpha |
|---|---|---|
| 0 normal, 1 additive | Palette | None |
| 2 index alpha | For *all* pixels the last colour of the palette | The palette number itself |
| 3 alpha test | Palette | Number 255 is a hole |

3. Write one VTF with all frames. We keep the size, also when it is not a power of two (36 sprites). Clamp both axes. For index alpha set the flag for 8-bit alpha (`0x2000`), not
   the one for 1-bit alpha (`0x1000`), or the soft edge turns hard.
4. Write a VMT with the shader `Sprite`, `$spriteorientation` from the type and `$spriteorigin` from the origin: `-x / width` and `y / height`.
5. Put it at `materials/sprites/<name>.vmt`. Source then finds `sprites/<name>.spr` by itself, so entity keys and code keep their paths.

| Type | `$spriteorientation` |
|---|---|
| 0 | `parallel_upright` |
| 1 | `facing_upright` |
| 2 | `vp_parallel` |
| 3 | `oriented` |
| 4 | `vp_parallel_oriented` |

**What goes wrong**

- *A black square.* The original blends a sprite in render mode "normal" too. Use `kRenderTransTexture` there, not `kRenderNormal`.
- *Beams.* A beam needs a plain material, not the `Sprite` shader. We write a second VMT with `UnlitGeneric`, `$additive`, `$vertexcolor`, `$vertexalpha` and `$nocull` for each picture a beam
  uses. A beam whose material is missing ends the game when it is drawn, so list them all.
- *Glows.* How far they shine, how large they are and what hides them are rules of `hw.dll`, not data of the sprite.

**Check:** 262 of 262 read back without a difference in frames, sizes and pixels.

### 6.4 Decals

`decals.wad` holds them as miptex. The original draws a decal in *one* colour, the last of its palette, and takes each pixel's palette number as its alpha.

1. Fill a picture with that colour, alpha 0.
2. Make it a power of two by adding an empty border, not by scaling: one pixel is one unit on the wall.
3. Put the palette numbers into the alpha channel. 8-bit alpha flag, clamped.
4. VMT: `LightmappedGeneric`, `$translucent 1`, `$decal 1`, `$decalscale 1`.
5. Entities: `infodecal` keeps its name and gets the new path as its texture, without the `{`.

Left over: GoldSrc turns and stretches a decal with the wall's texture, Source does not.

### 6.5 Maps: geometry and visibility

**Two ways.** BSP to VMF and through Valve's compilers gives a map you can edit, with new light, new visibility and small cracks. BSP to BSP gives the same map again. We took the
second, because light and look had to stay. If you want to go on building the maps, you need the first, or both.

A BSP is a list of tables ("lumps"), and Source's are GoldSrc's with additions:

| GoldSrc lump | Source lump | What to do |
|---|---|---|
| 0 entities | 0 | [6.8](#68-maps-entities) |
| 1 planes | 1 | Copy, but in pairs: each plane beside its opposite |
| 2 textures | 2, 43, 44 | Names, sizes and average colours; the pictures go into VTF |
| 3 vertices | 3 | Copy |
| 4 visibility | 4 | Unpack, pack again with offsets for each cluster |
| 5 nodes | 5 | Copy, with 32-bit children |
| 6 texinfo | 6 | Texture *and* lightmap vectors |
| 7 faces | 7 | Copy, plus area and size of the lightmap |
| 8 light | 8 | [6.6](#66-maps-light) |
| 9 clipnodes | 35, as a game lump of our own | [6.7](#67-maps-collision) |
| 10 leaves | 10 | Copy, plus one new leaf for each solid region |
| 11 marksurfaces | 16 | Copy |
| 12 edges, 13 surfedges | 12, 13 | Copy |
| 14 models | 14 | Copy, plus the second models of [6.2](#62-textures) |
| | 17, 18, 19 | New: leaf brushes, brushes, brush sides |
| | 15, 20, 21, 29, 30, 31, 46, 52, 56, 59 | New: one light, one area, physics, normals, ambient light, flags |

**Steps and their traps**

1. **Texinfo.** Source wants two sets of vectors. The lightmap's are the texture's divided by 16. The texture's are multiplied by "new size / old size" if the picture was enlarged; the lightmap's
   are not.
2. **Planes in pairs.** Source's engine skips the faces of a node unless the node uses the first plane of a pair. If it is the second, take the first and swap the children.
3. **Leaves to clusters.** GoldSrc's visibility counts visible leaves, from 1. Leaf *i* becomes cluster *i − 1*. Source also wants to know what can be *heard*: we take everything that is visible
   from any visible leaf.
4. **Solid leaves.** GoldSrc has one solid leaf for everything. Source needs one for each solid region, to hold its brush.
5. **Sky.** Leaves that see a sky face need the flag for it, or no sky is drawn. The faces get the material `tools/toolsskybox`. The six TGA files become `materials/skybox/<name>rt` and so on, unlit, without
   mipmaps, clamped.
6. **One light.** Without an entry in lump 15 Source takes the map for unlit and ignores all lightmaps. One light without any strength is enough.
7. **Physics.** Source does not start a map without a physics block. We hand the solid regions to Valve's own `vphysics.dll` in a small helper program and store what it returns.
8. **Limits.** Count at the end, and stop with a message if a table is larger than Source allows.

**Check:** compare the contents (solid, water, empty) at thousands of random points in both files, then load the map and compare traces.

### 6.6 Maps: light

**Formats.** GoldSrc: 3 bytes for each point, one point every 16 texels, up to four light styles a face. Source: the same grid and the same four styles, but linear light as 3 bytes and an exponent.

**Steps for each lit face**

1. **Size of the lightmap.** The file does not say it. Work it out from the corners: lowest and highest texture coordinate, divided by 16, rounded down and up. Use *single* precision, as the original does. With
   doubles some faces come out one point too large, and their light is skewed.
2. **What the original would show** for a byte *v*. At default settings its renderer does `min(1023, v * 264 * 338 / 16384) / 1023`: the style's strength ("m" is 264), a gamma factor, a limit. Read
   this from the renderer you compare with.
3. **Into linear light:** that value to the power of 2.2, times 255. Source multiplies light and texture in linear light, the original as they are on the screen, and this makes both come out the same.
4. **Pack** into 3 bytes and an exponent, with the largest colour above 127. Small numbers in dark places lose their steps otherwise.
5. **Average colours** of each style stand directly before the points, last style first.
6. A face without light is black in GoldSrc. Give it a black lightmap, or Source shows it fully bright.

Faces in the unlit render modes need no light at all, but need the flag that says so.

**Light for models.** GoldSrc lights a model by the floor under it. We keep the original's light data in the map and work it out at run time. For what that does not reach we fill Source's ambient cubes (lumps
52 and 56) with the same formula.

**Check:** photograph the running original and the port from the same fixed places with the same field of view and compare single points. Ours differ by 2 of 255 in the median.

### 6.7 Maps: collision

GoldSrc has *two* kinds of collision data. Shots and points go through the visible tree. Players and monsters go through the clipnodes: for each of three body sizes a tree in which the walls are already grown
by half the body, so that a box can be traced as a point. Walls made of the `clip` texture exist only there.

**For shots, sight and physics: brushes from the visible tree**

1. Begin with a box around the whole map.
2. Go down the tree and cut the box with the plane of each node ([convex.py](../tools/convert/convex.py)).
3. Each solid leaf leaves a convex piece: that is a brush. Its planes are the sides.
4. Add bevel planes (straight and slanted ones at the edges), or boxes catch on corners.
5. Look up which face lies on each side and give the side its texture, so that a shot knows what it hit.

The most we got was 2,470 in one map, of 8,192 allowed. The clip brushes for monsters, below, come on top.

**For the player: the original trees.** Store planes and clipnodes in a game lump of your own and trace them with GoldSrc's method ([gm_hull.cpp](../src/game/shared/gunman/gm_hull.cpp)). The hulls:

| Hull | Size | For |
|---|---|---|
| 0 | Point | Shots |
| 1 | 32 x 32 x 72 | Standing player, most monsters |
| 2 | 64 x 64 x 64 | Large monsters |
| 3 | 32 x 32 x 36 | Crouched player |

**For Source's monsters: clip brushes from hull 1.** Cut the box with the clipnodes as above. The pieces are already grown by the body, and Source grows brushes again while tracing. So move each plane back *inwards*
by the body's reach along it (`|nx| * 16 + |ny| * 16 + |nz| * 36`). A thin wall then becomes a brush that is inside out; that works, but only if it has more than six sides, because the engine turns
six straight ones into a box. We add a seventh.

Do this for one hull only. With the crouched one as well, four maps went over the limit.

**Check:** thousands of random moves in both, and a count of the differences. Grazing traces will differ a little.

### 6.8 Maps: entities

Hosted, there is nothing to do: the original text stays in the map and the original code reads it. Natively this is the largest piece of the map converter.

**The idea.** In GoldSrc an entity fires a *name*, and everything with that name has its `Use` function called, with "on", "off" or "toggle". In Source an entity has outputs that call a named *input*. So the
converter has to look up who has that name, and write the input that does what this class did when it was used.

An example, shortened:

```
original                               converted
{                                      {
"classname" "func_button"              "classname" "func_button"
"model"     "*12"                      "model"     "*12"
"angles"    "0 90 0"                   "movedir"   "0 90 0"
"target"    "gate"                     "spawnflags" "1024"
"delay"     "1"                        "OnIn"      "gate,Toggle,,1,-1"
"killtarget" "guard"                   "OnIn"      "guard,Kill,,1,-1"
}                                      }
```

**Steps**

1. **Table 1: what "use" does to each class.** One input, or three for on, off and toggle. Read it from the class's `Use` function.

| Class | Toggle | On | Off |
|---|---|---|---|
| `func_door`, `func_train` | `Toggle` | | |
| `func_button` | `Press` | | |
| `func_breakable` | `Break` | | |
| `ambient_generic` | `ToggleSound` | `PlaySound` | `StopSound` |
| `light`, `env_beam`, `monstermaker` | `Toggle` | `TurnOn` | `TurnOff` |
| `multi_manager`, `trigger_relay` | `Trigger` | | |
| `scripted_sentence` | `BeginSentence` | | |

2. **Table 2: classes that ignore being used.** Name them, so that "not in any table" is an error and not a shrug.
3. **Table 3: what each class fires, and when.** `OnIn` for a button, `OnFullyOpen` *and* `OnFullyClosed` for a door, `OnTrigger` for triggers, `OnBreak` for a crate.
4. **Keys.** Some have another name or meaning. A few that cost us time:

| Original | Source |
|---|---|
| `angles` as the direction of a door or button | `movedir` |
| `delay` of a `scripted_sentence`: wait before its target | How long the sentence lasts. Move it into the output |
| `duration` of a `scripted_sentence` | `delay` |
| Beam width in tenths of a unit, to either side | Full width: divide by 5 |
| Attenuation as a flag of `ambient_generic` | A radius |
| Origin of `info_player_start` in the middle of the body | At the feet: 36 lower |
| Volume of a train, 0 to 10 | 0 to 1 |

5. **Flags.** The same bit often means something else. Take them apart and put them together again. Doors in the original can only be used if a flag says so; Source's can always, unless a flag forbids it.
6. **Where Source's class is too different, write your own** and give it another name. We did for `func_train`, `path_corner`, `func_tracktrain`, `multisource`, `trigger_push`, `trigger_teleport` and
   others. That was quicker than bending Source's.
7. **Lights** without a name are already in the lightmaps. Leave them out. Those with one stay as switches of a light style.
8. **Order and time.** Source fires the outputs of one name from the last to the first: write them in reverse. It fires them at the end of a tick, so long chains run a few ticks later
   than in the original. Accept that, and allow for it in the tests.
9. **Several classes with one name.** An output reaches everybody who knows the input. If a door and a wall share a name and get `Toggle` and `Use`, one of them acts twice. Tell each input which classes it is for.
10. **Stop at anything unknown,** with a list of all of it. An option that goes on anyway is useful for test maps.

**Check:** a test map with one of everything, played with the original code and with yours, comparing at every tick where things are and what they do.

### 6.9 Models

**Two ways.** Decompile to SMD and QC and compile with `studiomdl`, or write the files yourself. The compiler may drop bones, change their order and pack the animation again. If the game code names sequences and body parts by
number, that breaks it. We write the three files directly; [MODEL_PORTING.md](MODEL_PORTING.md) has the reasons and the measurements.

| File | Holds |
|---|---|
| `.mdl` (v48) | Bones, sequences, animation, events, hitboxes, attachments, skins, names of the materials |
| `.vvd` (v4) | Vertices: position, normal, texture coordinate, bone weights; tangents |
| `.dx90.vtx` (v7) | Triangles, in groups the graphics card can draw at once |

All three carry the same checksum. Source refuses the model if they differ.

**Steps**

1. **Read it whole.** If a model has no textures of its own, they are in `<name>t.mdl`. Sequences can be in `<name>01.mdl`. Merge them.
2. **Textures.** To a power of two by *repeating the last row and column*, not by scaling. Textures in the same place of different skins share their coordinates, so they need the same new size.
   One material each, `VertexLitGeneric` with `$model 1`; a second one, unlit and additive, for render mode 5.
3. **Triangles.** The original has strips and fans, with vertex, normal and texture coordinate for each corner. Take them apart into triangles and make one new vertex for each different combination. The winding stays.
4. **Vertices stay relative to their bone.** GoldSrc gives each vertex exactly one bone and stores its place relative to it. Write a Source model whose reference pose has all bones at zero, and the numbers can be
   copied. A model with one bone gets a second, unused one, because Source stores no weights for it otherwise.
5. **Bones.** Name, parent, position, rotation and the six scales: copied. Rotation also as a quaternion.
6. **Animation.** Both engines store each channel as runs: a byte "values stored", a byte "frames covered", then 16-bit values. **Copy the bytes.** One exception: Source takes a first run of one value for one frame as "constant for ever". Pack such a channel again.
7. **Movement in a sequence** (`linearmovement`) becomes a movement record. The original also forces the position of the moving bone to zero on that axis; write that into the channel.
8. **Sequences** keep number, name, speed, loop flag, box and transition nodes. Anything you add goes *after* the last one.
9. **Events** keep number and options. Their frame becomes a part of the sequence: `frame / (frames - 1)`.
10. **Activities** keep their number and get their name (`ACT_RANGE_ATTACK1` and so on), because Source looks them up by name.
11. **Blends** (a monster that aims up and down) become a pose parameter from 0 to 1. Source sets a pose parameter that nobody touched to the *middle*, so always set it.
12. **Bone controllers and the mouth.** They add an angle to one axis of a bone. We make a pose parameter with the original's range and a hidden sequence for each that always plays on top, with a pose every 15 degrees.
13. **Hitboxes, attachments, body groups, skins** in the same order with the same numbers.
14. **The strip file.** At most 53 bones in one strip. Split a mesh that needs more.

**In the game**

| Original value | What to give Source |
|---|---|
| `frame`, 0 to 256 | Cycle = `frame / 256` |
| `blending[0]` | `blend0` = value / 255 |
| `controller[n]` | Pose parameter of that controller |
| `skin` that the model does not have | 0 |
| `angles`, pitch | Negated |

And change two lines in `bone_setup.cpp`: `QuaternionBlend` to `QuaternionSlerp` where frames and poses are mixed. Source's shortcut puts vertices up to 1.7 units off between two frames.

**What goes wrong**

- *The model is invisible.* A material names a shader that is not there, or the checksums differ.
- *A model without bones* (GoldSrc's `null.mdl`, for "show nothing") and boxes that are inside out. Source stops on both; make an exception.
- *Limbs that twist between two frames:* the mixing above.
- *A pose slightly wrong all the time:* a pose parameter that nobody set.

**Check:** read the files back with a second reader and compare every value. Then compile Valve's bone code and your copy of GoldSrc's into one test program, pose every frame of every sequence with both, and measure how far the vertices are
apart. Last, open every model in `hlmv`.

### 6.10 Chrome, flat shading, glow shell

Three looks that no shader of Source has. 55 of our 300 models use chrome.

- **Chrome:** the texture coordinate comes from the normal and the direction from the eye to the *bone*, not to the vertex.
- **Flat shading:** the same light for the whole part, whatever its normal.
- **Glow shell** (`renderfx` 19): the model a second time, a little larger, with a moving chrome picture, added.

One shader does all three ([source](../src/materialsystem/gunman)). To build your own:

1. Write the vertex and pixel shader (`.fxc`) and compile them with `fxc.exe` from the Windows SDK ([compile_shaders.py](../tools/build/compile_shaders.py)). We did not need Valve's Perl tools.
2. Build a DLL named `game_shader_dx9.dll` and put it into the mod's `bin`. The mod's folder must not have one of the names Valve uses.
3. Name it in the VMT. A material whose shader is missing is *not drawn at all*, so offer a conversion with Valve's shaders.

Source rounds normals to about 1/63. We store the exact normal in the texture coordinates, which chrome does not need, and a second one in the three bone weights: they all name the same bone, so any three that add up to 1 are right.

If you do not need the exact look, freeze chrome for one viewing direction into ordinary texture coordinates. Our `--no-shader` does that.

### 6.11 Sounds, sentences, music, texts

| Original | Where it goes | Note |
|---|---|---|
| `sound/**/*.wav` | `sound/`, lower case | Copied. 8 bits and 11 kHz are fine |
| `sound/sentences.txt` | `scripts/sentences.txt` | The format is the same |
| `titles.txt` | `scripts/titles.txt` | Same format |
| `sound/materials.txt` | Read by our own code | For footsteps and hits; look out for the changed texture names |
| `skill.cfg`, HUD lists, menu texts | A folder of their own (`original/`) | Source has files with the same names and other contents |
| CD tracks | MP3 | Played by our own code when the map asks for a track |

- **Volume over distance** differs, and walls muffle in Source: see the [cheat sheet](#10-cheat-sheet-goldsrc-to-source). On native maps `snd_obscured_gain_dB` is 0.
- **Room echo:** `env_sound` sends `room_type`. Not `SetPlayerDSP`: it lays the full echo over everything, the player's own sounds too.
- **Entities, channels:** sounds of one entity on one channel replace each other. On `CHAN_STATIC` a silent sound does not end a loop in Source; stop it.
- **Names put together at run time:** `UTIL_VarArgs` returns one shared buffer. A name in it was overwritten while it was looked up, and every such sound was silent. Copy it first.
- **Missing files:** list what the maps name and the game lacks. Mark them as known, or Source searches the disk for them every time.
- **Subtitles** (if you want them): a text file with a line for each sound, made with a speech recogniser and corrected by hand, then Source's own caption compiler.

**Check:** log every sound of the first seconds of each map in both versions: file, channel, volume, attenuation, pitch. How it *sounds* needs a person.

### 6.12 The player's movement

`pm_shared.c` holds all of it: walking, jumping, crouching, ladders, water, friction, stairs.

**Hosted:** compile the file as it is, in C, with x87 math.

**Native:** a class on Source's `CGameMovement`, rewritten function by function from `pm_shared.c`.

1. Move the origin. In the original it is in the middle of the body, 36 above the feet, 18 when crouched. Do it at the edges of your class and nowhere else.
2. Trace against the stored trees ([6.7](#67-maps-collision)), not against Source's brushes.
3. Take the constants from the file, not from HL2: jump `sqrt(2 * 800 * 45)`, 0.4 s to crouch, 580 for a safe fall, 1024 for a deadly one, ladders at 200.
4. Keep the odd things: the quick tap of the crouch key that lifts the player ("double duck"), acceleration when crouched, steering in the air with a leaning view.
5. Switch off the client's prediction (single-player), Source's physics body for the player, and HL2's sprinting.

**Check:** the best test of the whole project. Write a file of keys and viewing angles for each tick; play it through the retail DLL and through yours; compare position and speed after every tick. A run fails at the first difference
above 0.01 units.

### 6.13 Monsters

Source's `CAI_BaseNPC` is a descendant of GoldSrc's `CBaseMonster`: schedules, tasks and conditions are still there, often with the same names. That makes it look easier than it is.

**Once, before the first monster:** a base class of your own on `CAI_BaseNPC` that brings back the original's rhythm. Ours is [gn_monster.h](../src/game/server/gunman/native/gn_monster.h).

| In the original | In Source | In our base class |
|---|---|---|
| Thinks every 0.1 s | Rounds that to 0.105 s, and less often far from the player | `Think` |
| A thought ends with the task it ran | Goes on to the next task at once | `EndsThoughtWithTask` |
| Events and the end of an animation come up to 0.1 s early | On time | `DispatchAnimEvents`, `GetLastVisibleCycle` |
| Attacks are checked once a thought, one thought after the enemy is seen | At once, and again when a schedule ends | `FCanCheckAttacks`, `GatherConditions` |
| Every new enemy wakes it | Not one it knows already | `SelectSchedule` |
| A faster animation also walks faster | No | `GetIdealSpeed` |
| Relations from a table of classes | Its own list | `IRelationType` |

**Then, for each monster**

1. Read the original file from top to bottom. Note every `sic` or odd thing.
2. Make the class on your base class. Give it its kind and species, so that relations, blood, gibs and height of the eyes come from the tables.
3. `Precache`, `Spawn`: model, box, health from `skill.cfg`, capabilities. Take the hull of Source that fits its path points, not simply the one of the same name.
4. Schedules: copy the lists. `Task_t` arrays become `DEFINE_SCHEDULE` texts, interrupts become `COND_...` names.
5. `CheckMeleeAttack1` and its relatives become `MeleeAttack1Conditions` and return a condition.
6. `GetScheduleOfType` becomes `TranslateSchedule`, `GetSchedule` becomes `SelectSchedule`.
7. `HandleAnimEvent` keeps the event numbers, because the models kept them.
8. `StartTask`, `RunTask`: line by line.
9. Sounds with the original's channel, volume, attenuation and pitch.
10. `DECLARE_DATADESC` for every member that has to survive a save.

The [cricket](../src/game/server/gunman/native/gn_cricket.cpp) is a small complete example. A schedule looks like this:

```cpp
DEFINE_SCHEDULE( SCHED_GNC_JUMP,                    // CricketRAFast
    "   Tasks"
    "       TASK_STOP_MOVING        0"
    "       TASK_FACE_IDEAL         0"
    "       TASK_MELEE_ATTACK1      0"
    "       TASK_SET_ACTIVITY       ACTIVITY:ACT_IDLE"
    "   Interrupts"
    "       COND_ENEMY_OCCLUDED"
    "       COND_NO_PRIMARY_AMMO" )
```

- **Flying, swimming and fixed ones** that move themselves in the original (chopper, fish, turret) are better off with their own movement than with Source's AI.
- **Families:** find what they share first. Our robots, talking people and scenery each have a common base.
- **Paths:** the nodes come from the map. Make the `.ain` files ahead of time ([node_graphs.py](../tools/ingame/node_graphs.py)). Longer ways and the search for cover stay Source's, so a monster does not always go where the original's would.
- **Class names** have to be unique over all files. The linker mixes up two classes with the same name without a warning, and one monster then does what the other should.
- **Size:** expect about as many lines for a monster as the original has, and a quarter to a half for a weapon.
- **Shots at the player:** the original hits his model's hitboxes, HL2 a plain box.

**Check:** put the monster at several places before a player who stands still, in both versions. Compare when he is first hurt, how often and how much.

### 6.14 Weapons

1. **A table** with every weapon and ammunition: slot, position, maximum, what a pickup gives, id for the HUD.
2. **A base class** on `CBaseHLCombatWeapon` with what they share: drawing, empty clicks, settings, falling to the ground.
3. **A script** `scripts/weapon_<name>.txt` with model, slot and ammunition. Source does not make the weapon without it. The converter writes them from the table.
4. **Each weapon:** `PrimaryAttack`, `SecondaryAttack`, `WeaponIdle` and `Reload` keep their names. Check what `m_flNextPrimaryAttack` counts from: with `CLIENT_WEAPONS`, `UTIL_WeaponTimeBase()` is 0
   and the times are "from now"; in Source they are points in time. `SendWeaponAnim` takes a
   sequence number; ours sets the sequence directly.
5. **The client half.** What a shot shows (flash, shells, tracers, holes) is in the original's `client.dll`, in the event code. The server file is only half of the weapon.
6. **Shots that fly:** let them make their first step in the tick they are made in. Things without a size hit only body parts in the original, not the box around the body.
7. **The weapon in the hand:** the original's bob and no shift with the pitch, both once. Draw it in Source's own pass for view models, or it goes into walls.

**Check:** the same buttons at the same ticks in both, in front of a wall, a man and an animal. Compare ammunition, animation, damage, heat.

### 6.15 HUD and in-game menus

We did not port this. The original `client.dll` still runs, in both kinds of port, on a small engine of ours that gives it sprites, fonts, commands, settings and messages.

1. Build the original client code as a DLL, or take the retail one.
2. Fill in the table of engine functions it expects (`cdll_int.h`).
3. Draw what it asks for with Source's surface functions.
4. Send it the original's messages, byte for byte: `CurWeapon`, `AmmoX`, `Health`, `Damage`, `WeapPickup`. Natively, your code has to send what the original's `UpdateClientData` sent
   ([gn_hud.cpp](../src/game/server/gunman/native/gn_hud.cpp)).
5. VGUI 1 panels need the original `vgui.dll`.
6. Hide HL2's own HUD.

The alternative is to write the HUD again in VGUI 2. For a plain Half-Life HUD that is a fair choice; for *Gunman's* weapon menus it was not.

**Check:** run both client DLLs without a game and compare the pictures, pixel by pixel.

### 6.16 Light, water, sky and effects

What the original's renderer does is not in any file, so nothing can be converted. We tried Source's own features first for nearly everything and replaced them one after the other:

| Feature | Source's own | What we do | Where |
|---|---|---|---|
| Light on models | Even from all sides, far too bright | Light of the floor below; direction from four points around; or the sun, where the sky is in sight | `gm_light.cpp`, `gm_model.cpp` |
| Lamp, flashes, explosions | Other falloff, a cone with shading by angle | "Radius minus distance" on the lightmap, times the texture, drawn over the finished wall | `CGmLight::Walls` |
| Sky | No depth, so distant walls show | A box around the eye that hides what is farther away | `CGmLight::Sky` |
| Water | Not the original's waves | The surface in pieces of 64 units, two sine waves for the height, two for the texture | `CGmLight::Water` |
| Under water | HL2's fog | Colour and density from the texture's palette | `GM_WaterFog` |
| Glows, beams, trails, rings | Close, but visibly different | The rules of `hw.dll` | `gn_effects.cpp` |

How to do one of these: find the function in the disassembly, write its formula down with the address, apply it on the client, take pictures of both from the same place. Hook your drawing into Valve's code at a single point
(ours are in `viewrender.cpp`).

**Advice:** if exact looks are not your goal, begin with Source's versions and decide later, feature by feature. Light on models is the one that everybody notices.

### 6.17 Saves and level changes

**Native:** Source's own system works. Every member goes into the data description, times as `FIELD_TIME`, functions as `DEFINE_THINKFUNC` and so on. The landmark system is the same as in GoldSrc. Look out for:

- `trigger_auto` that fires again after loading, and closes doors that were open;
- things the original decides once at the start of a map, now decided again;
- lists of entities that are made while a map begins and are out of date a moment later;
- saves of an older version of a map: they keep the old wiring.

**Hosted:** the original writes its whole state into one block, and Source's save carries it. At a level change the engine layer stores the level, Source loads the next map, and the layer restores it.

**Check:** take every level change of the game and come back, by script. Save and load in a fight, on a train and in a vehicle.

### 6.18 Main menu, launcher, installer

- **Menu.** *Gunman's* is in its own `.exe`. We drew it again from pictures and machine code. If your mod used Half-Life's menu, Source's menu with your background is enough.
- **Startup.** Source shows HL2's pictures and films until you replace them: `materials/console/background01.vtf`, `startup_loading.vtf`, `media/StartupVids.txt`, title and icon in `gameinfo.txt`.
- **Keys.** Write `cfg/config_default.cfg` and `scripts/kb_act.lst` from the original's lists.
- **Launcher.** A small program that finds the SDK Base, starts the game and offers what is not original. Everything of that kind is off by default.
- **Installer.** It runs the converters on an installed copy of the game. Write it early: it also shows whether the conversion works from an empty folder. Compare its maps with yours byte for byte.

### 6.19 The hosted way: running the original server code

This replaces 6.8, 6.12, 6.13, 6.14 and 6.17. The branch [`old-port`](https://github.com/matieo33/gunman-chronicles-source/tree/old-port) is the finished example.

**The interface** is small: around 140 functions the game calls in the engine (`eiface.h`), about 50 the engine calls in the game.

1. **Build the original code** with today's compiler, on a copy ([build_logic.py](../tools/logic/build_logic.py)). What to watch is in the [table of traps](#9-traps-symptom-cause-cure).
2. **Write the engine side** without any Source code in it: entity slots and strings, precaching, traces, physics (`SV_Physics`), finding entities, messages, visibility, saves. Follow the disassembly of `hw.dll`,
   also for what happens *between* the calls.
3. **Run it in a test program** with the original maps, long before Source sees it. Load the retail DLL into the same program and compare the logs.
4. **Connect it to Source:** one frame of the layer for each tick, input in, sounds and messages out ([gm_host.cpp](../src/game/server/gunman/gm_host.cpp)).
5. **Show the entities.** Each one gets a Source entity without any behaviour: one kind for brushes, one for models, one for sprites.
6. **Make the Source player a puppet.** Its movement, health, weapons and HUD are off, and it stands where the original player stands. It has to stay alive in Source's eyes.
7. **Switch off** HL2's AI network and everything else that would look at the map by itself.

A mistake in the layer affects both DLLs and stays hidden in the comparison. Where you can, call the real `hw.dll` too: we load it without starting it and compare the trace against models with its own function.

### 6.20 Building old code, and changing Valve's

**The old code.** The 1998 code compiles with a current compiler if you handle a few things. See [build_logic.py](../tools/logic/build_logic.py) and
[vc6.h](../tools/logic/vc6.h).

- Never edit the reference code. Copy it, and apply a short list of replacements that fails if a text is not found exactly as often as expected.
- `abs()` was only `abs( int )` in Visual C++ 6. It cut off fractions, and fans, trains and timers depend on that. Today's overload changes the game without a word.
- Build with x87 math (`/arch:IA32`) if you want the same numbers as the original, tick for tick. This is one reason to stay 32-bit.
- `VectorNormalize` inside `MIN`, `MAX` or `clamp` runs twice. They are macros.
- The order in which arguments are evaluated is up to the compiler. Two random numbers in one expression can swap, and from then on every random
  event differs. Only a comparison with the retail DLL shows it.

**Valve's SDK.** Keep all changes to Valve's files as a list of "file, old text, new text" in the build script, applied to a clean checkout each time
([build_game.ps1](../tools/build/build_game.ps1)). A change that is removed from the list is then gone from the build too, your repository holds no copy of the SDK, and
the list with its reasons documents itself. Keep each change to a hook that calls your own file.

## 7. Testing: how to know that it is right

Details and results: [TESTING.md](TESTING.md).

### References, best first

1. The retail DLLs and the retail engine, running or called by a test program.
2. Source code, reconstructed or not, for exact values and order.
3. The running original, for looks and sound.
4. Memory and videos. They tell you where to look, never what is right.

### The tests that paid off

| Test | How | What it finds |
|---|---|---|
| **Runner** | Server DLL and engine layer without a game: touch every trigger, use everything, take every level change, save and load, on all maps. Once with the retail DLL, once with yours, fixed random numbers and clock | Most faults in the logic |
| **Movement replay** | The same input, compared every tick | Wrong constants at once: with a jump one unit too high, 4 of 120 runs still agreed |
| **File checkers** | Read the converted file with a *second* reader and compare every value | Silent losses in the converter |
| **HUD test program** | Client DLL without the game, writes pictures | HUD and menu differences to the pixel |
| **Hidden game** | [hidden.py](../tools/ingame/hidden.py) starts Source on a Windows desktop nobody sees, sends console commands, reads the console, takes pictures | Crashes, level changes, saves. Several at once |
| **Fight and weapon tests** (native) | Same situation in both, compare when it hurts, how much, how often | Rhythm and damage |
| **Memory checker** | AddressSanitizer, and local variables filled with garbage | Values the original never set. It has some |
| **A person playing** | With a list to fill in | What feels, sounds or looks wrong, and everything nobody thought of |

### Rules for tests

- **Test the test.** Put in an error on purpose and see that it is found. A check that has never failed proves nothing.
- **Read the first difference in a log, not the number of differences.** After it, both runs go their own ways because of random numbers.
- **When is a difference only rounding?** Move the original's start by a tiny amount and run it against itself. If it parts from itself at the same place, your difference
  there says nothing. If it does not, you have a fault.
- **Chance needs many cases.** For fights compare means over several places, and say how large a difference the test allows.
- **Run all maps again after a repair,** not only the ones that had failed. Faults that a repair had made in other maps were found only that way.
- **A test must not leave anything behind.** Ours once wrote mouse sensitivity 0 and no crosshair into the settings of the folder people played in. Use copies, and restore settings.
- **Say what a test does not show,** next to its result.
- **Reading is not testing.** Of the repairs that were made by reading code alone, several did not work the first time. Compute the case or run it.

### Three states, never mixed

| Say | Only when |
|---|---|
| Built | It is in the game and starts |
| Checked | A tool compared it with the original, and you can name the result |
| Confirmed in play | A person played it and said so |

## 8. Coordinating people and agents

### Roles

One person can have several of these, but each has to belong to somebody.

| Role | Does | Must be a person? |
|---|---|---|
| Owner | Goal, scope, decisions | Yes |
| Tester | Plays, hears, judges the feel | Yes |
| Converter work | Maps, models, sounds, with checkers | No |
| Engine layer or native code | Reads the original, writes, compares | No |
| Test rig | Runner, regression tests | No |
| Reader | Compares finished code with the original a second time, without having written it | No |

### Splitting the work

- Split by **files**, not by topics. Two workers never edit the same file. Maps, models and test rig separate well; "weapons" and "HUD" do not.
- One branch and one Git worktree each. Whoever builds also needs an own copy of the SDK and an own mod folder.
- Files outside Git (originals, reference code) are missing in a new worktree. Say where they are.
- Merge often. Small steps that work, not one large one at the end.
- Keep the playable version playable. Our native port was built beside it on a branch of its own, chosen per map, and every change to shared code had to leave the hosted maps as they were.

### Documents

Few files, each fact in one place, changed in the same commit as the code. We began with separate files for research, progress, roadmap and agent rules, and they
soon repeated each other and went out of date. What survived:

| File | Holds |
|---|---|
| Rules (`CLAUDE.md`, `AGENTS.md` or `CONTRIBUTING.md`) | Goal, rules, where to read |
| `STATUS.md` | Every feature with its state, known bugs, and *"not a bug: the original does it too"* |
| `TESTING.md` | What was compared, the result, and what it does not show |
| One file per area | Method, decisions with their alternatives, limits |
| Building instructions | Commands that a stranger can copy |

The list of "not a bug" saves the most time. Odd things of the original get reported again and again.

Write down **decisions with the rejected alternatives**. Otherwise the next person, or the next agent session, proposes them again.

### Working with AI agents

What worked:

- **A rules file that is read first,** short, with the goal, the "never" list, and a table "for this task read that file".
- **Give the reference, not the wish.** "Compare `CBaseDoor::Use` in the original with ours and list the differences" works. "Make the doors feel right" does not.
- **Ask for the source of each claim:** a file and line, an address in the DLL, or a test result. Ask for unproven causes to be marked as likely.
- **Let agents build the test first.** They can then work for a long time without a person, because the test tells them when they are wrong.
- **Make each step end in a state another session can take over:** committed, documents right, open ends listed.
- **Have finished code read a second time** by a session that did not write it, against the original.

What to watch for:

- An agent knows Half-Life and HL2 well and fills gaps from that knowledge. It sounds right and is wrong for your game.
- "Fixed" can mean "changed and compiled". Ask what was run.
- An agent does not hear and only sees single pictures. Sound, feel and motion stay with the tester.
- After two failed repairs by reading, insist on a measurement or a run.
- Keep the original files where no agent writes to them.

### The playtest loop

1. The tester plays a named build and map and writes down what is odd, one line each, with map, place and a save if possible.
2. For each line, first ask: **does the original do it too?** Check it with the retail DLL or the running game.
3. If so, it goes on the list of "not a bug". If not: cause, repair, how it was checked.
4. The answer to the tester says for each line: original's own, repaired and tested, or repaired but not run.
5. The tester confirms or not. Only then is it closed.

Things made by a converter stay in maps *and in saves*. Say when a map has to be started anew.

## 9. Traps: symptom, cause, cure

"H" concerns the hosted way, "N" the native one, "B" both.

### Starting and building

| Symptom | | Cause | Cure |
|---|---|---|---|
| Crash at the start, in `CSteamAPIContext::Init` | B | Default version of the SDK Base | The `upcoming` beta |
| Own shader is not loaded, model invisible | B | Mod folder has one of Valve's names, or the shader DLL is missing. A material without its shader is not drawn at all | Rename the folder; offer a conversion without the shader |
| Fans, trains and timers slightly wrong | H | `abs()` of today's compiler keeps fractions | Restore the old one |
| Random events differ from the start | H | Order of evaluation of two random calls | Fix the order after the retail DLL |
| Settings read at the start are empty for ever | B | A static `ConVarRef` was looked up before its variable existed | Look it up later |
| Changes to Valve's files stay after you removed them | B | Patches applied to an already patched file | Always start from the clean text |

### Player and view

| Symptom | | Cause | Cure |
|---|---|---|---|
| Player starts 36 units too high or low | B | Origin in the middle in GoldSrc, at the feet in Source | Move it at one single place |
| One can look through close walls | B | Near plane 7 in Source, 4 in the original | 4 |
| Everything looks slightly zoomed | B | HL2's field of view is 75 | 90 |
| Weapon jumps while walking or on steps | N | View bob added twice: Source's eyes already have it | Add it once |
| Weapon moves when looking up and down | N | HL2 shifts it with the pitch | Switch it off |
| Hands go through walls | B | Drawn with the depth of the world | Draw in Source's view model pass; look at it again after every change |
| Player is pushed out of slanted walls | N | Source's physics has another idea of the wall | No physics body for the player |
| Armour wears twice as fast | N | HL2's rule | The original's formula |

### Monsters and logic

| Symptom | | Cause | Cure |
|---|---|---|---|
| Monsters attack too fast or too early | N | Source goes on to the next task at once | End the thought with the task |
| An attack never comes | N | Checked twice in a thought, the second time its clock is already used up | Check once |
| Monsters stand still in the first second of a map | N | Source makes its path network | Make it ahead of time |
| A large monster never finds a way | N | Its body for paths does not fit at the path points | Compute with the map which box fits |
| Monster shoots from a wrong place when out of sight | N | Source does not pose what nobody sees | Always pose it |
| Shots miss beside the head | N | Source stops them at the box around the body | Trace against the hitboxes |
| Hit group does too little damage | N | Source only scales groups 1 to 7 | Handle the others yourself |
| Door goes twice, or stays shut | N | One name, several kinds of entity | Give each kind its own input |
| Things happen a few ticks late | N | Outputs run at the end of the tick | Accept it and allow for it in tests |
| A projectile flies along the X axis | N | Its angles were reset when it was made | Set direction after making it |
| A shot is seen at the eyes first | B | It does not move in the tick it is made in | Let it make its first step at once |
| Doors close after loading | N | `trigger_auto` fires again | Remove it after it fired |
| Thrown things slide for ever or stop dead | N | `FL_ONGROUND` has other effects in Source | Keep your own note |
| Dropped weapon hangs in the air | H | Angles that the original never set, a huge number | Clean them as the engine did |
| Crash after a wall broke, with ragdolls | N | The physics body outlived its entity | Remove both together |

### Picture and sound

| Symptom | | Cause | Cure |
|---|---|---|---|
| Sprite as a black square | B | Drawn as opaque | `kRenderTransTexture` |
| Effect or flash is missing, without a message | N | Not precached on the server | Precache it |
| Web or glass with a black background | B | Render mode changed in play, the material did not | Second copy of the brush |
| Glass too dark or too bright | B | Mixed in linear light | `$gammacolorread`, `$linearwrite` |
| Models too bright and flat | B | Source's ambient light | The original's formula |
| Far things show behind the sky | B | Source's sky has no depth | Draw a sky with depth |
| Limbs slightly off between frames | B | `QuaternionBlend` | `QuaternionSlerp` |
| Mouths flicker | N | The server's value replaces the client's | Set it right before the bones are placed |
| Screen black after loading | H | A "start dark" fade counted from loading, not from the start of the level | Use the level's own clock |
| Loop does not stop | N | On `CHAN_STATIC` a silent sound does not replace a running one | Stop it explicitly |
| Everything echoes | N | `SetPlayerDSP` | `room_type` |

## 10. Cheat sheet: GoldSrc to Source

SDK 2013 `singleplayer`. "Verified" values of `hw.dll` are from *Gunman's* retail version at default settings. Other versions can differ.

| Thing | GoldSrc | Source |
|---|---|---|
| Map file | BSP v30 | BSP v20 |
| Model | MDL v10, one file | MDL v48, VVD v4, VTX v7 |
| Textures | WAD3, 256-colour palette | VTF, VMT |
| Sprites | SPR v2 | VTF with frames, and a VMT |
| Player's origin | Middle, −36 to 36; crouched ±18 | Feet |
| Eyes | 28 above the origin | 64 above the feet, the same place |
| Animation | `frame` 0 to 256 | Cycle = `frame / 256` |
| Blend | 0 to 255 | Pose parameter = value / 255; always set it |
| Mouth | 0 to 64 | Pose parameter = value / 64, at most 1 |
| Pitch of models | Turned the other way | Negate it |
| Sprite in render mode "normal" | Blended by default | `kRenderTransTexture` |
| Time | Frames of variable length, `fps_max` 72 | Fixed ticks of 0.015 s |
| Monster's thought | 0.1 s | Rounded to ticks: 0.105 s |
| Health | Can have fractions | Whole numbers |
| Field of view, near plane | 90, 4 | 75 (HL2), 7 |
| Sound ends at | 1000 / attenuation units | Never quite |
| Light in lightmaps | `min(1023, light * 264 * 338 / 16384) / 1023`, on the screen | Linear light: convert with gamma 2.2 |
| Brushes, texinfos in a map | | At most 8,192 and 12,288 |

Movement constants and engine defaults: [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#3-differences-between-the-engines).

## 11. What we would do differently

- **Ask "can the original run as it is?" first.** We ported the movement alone before we saw that the whole DLL could run.
- **Strict converter and regression test before the first native map.** We made them after two trial maps. On their first run they found, among others, no acceleration
  while crouched, a missing crouch jump, and a third of the damage at one hitbox. Nobody had noticed any of it.
- **Repair the monsters' rhythm before writing monsters.** We found its rules one at a time, and a new rule in the base class touches every monster already made.
- **Have someone play the first native map at once,** not after the last step. Our first playtest
  came after the whole campaign was converted, and found a dead mouse, no crosshair, doubled sound and jumping hands.
- **Look at the original earlier.** Several of "our" bugs were the original's.
- **Write fewer documents from the start.**

What is still open with us: a full playthrough of either version, a comparison of loudness and timing by ear, other computers than the one it was made on.

## 12. What you can reuse from this repository

What each folder is for: [BUILDING.md](BUILDING.md#folders).

| Part | For another GoldSrc game |
|---|---|
| `tools/inventory/` | Inventory of maps, models, sounds and entities. The unpacker is for Gunman's installer only |
| `tools/convert/goldsrc.py`, `goldsrc_studio.py`, `vtf.py`, `convex.py`, `source_studio.py` | Readers and writers of the file formats. The most general part |
| `tools/convert/bsp_to_source.py`, `model_to_source.py`, `sprite_to_source.py`, `decals_to_source.py` | The converters. They contain names and a few rules of this port |
| `tools/convert/check_*.py`, `pose_check.cpp` | The checkers |
| `src/game/server/gunman/goldsrc/`, `src/game/client/gunman/goldsrc/` | The engine layer. Written after Gunman's `hw.dll`, against the interface of its SDK. Others need a comparison of `eiface.h` and `cdll_int.h`, and of entity variables, first |
| `src/game/shared/gunman/gm_hull.*` | Traces in GoldSrc collision trees, without Source code |
| `tools/logic/runner/`, `tools/client/harness/`, `tools/movement/` | The test programs |
| `tools/ingame/hidden.py` | Source games without a window |
| `tools/build/build_game.ps1`, `tools/sdk_spike/` | Building the SDK with a current compiler; the list of patches |
| `tools/convert/native_map.py`, `src/game/server/gunman/native/`, `tools/ingame/` | `native_map.py` (entities to inputs and outputs), `gn_monster.*` (a base class with GoldSrc's rhythm), the comparison tests |

**Not tried:** any of this with another game. Expect to adapt it.

## 13. Templates

### Rules file for a project

```markdown
# Rules

Goal: <one sentence. Example: a preservation port; nothing is added, removed or redesigned>.
Reference: <folder with the retail files, hashes in ...>. Code reference: <...>.

Read first: STATUS.md, then the file for your task: <table: task, file>.

Never: change the reference files; change gameplay silently; claim a test that was not run.

Always: find out what the original does before writing code, and note file and line or address;
update STATUS.md and TESTING.md in the same commit; say what was run, what was compared, what is unknown.
```

### Line in STATUS.md

```markdown
| Feature | State (Missing, Partial, Built, Checked, Confirmed in play) | What was compared, what is missing |
```

### Task for a person or an agent

```markdown
Task: <one thing, with the files that may be changed>
Original: <where it is in the reference: file and line, class, or address>
Now: <what ours does instead, how it was seen, map and place>
Done when: <a test with its limit, or what the tester has to see>
Not part of it: <what to leave alone>
Report: cause with source; what was changed; what was run and its result; what is not verified.
```

### Finding from a playtest

```markdown
Build: <commit>   Map and place: <...>   Save: <file, if any>
Seen or heard: <one sentence>   Expected: <one sentence, and why: memory, video, original>
Again after a restart of the map: yes / no
Answer: original's own | repaired and tested (how) | repaired, not run | open
```

### Decision

```markdown
### Decision: <what>
Why: <the deciding reason>. Costs: <what we give up>.
| Alternative | Why not |
```
