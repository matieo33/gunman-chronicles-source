# Source compatibility

## 1. Engine branch

**Recommendation: Source SDK 2013, `singleplayer` branch, running on Source SDK Base 2013 Singleplayer.** The M1
spike on 2026-12-23 confirmed that it builds, runs, saves and changes level (below).

| | SDK 2013 `singleplayer` | SDK 2013 `master` (TF2 based) | Source 2006/2007, Alien Swarm, CS:GO |
|---|---|---|---|
| Single-player game projects | **Verified:** ships `mod_hl2` and `mod_episodic` | **Verified:** ships only `mod_tf` and `mod_hl2mp`; HL2 code is present | Not examined in detail |
| Saves, level transitions | What HL2 and the episodes are built on | **Open:** Mapbase's maintainer describes the TF2 SDK as lacking direct single-player support | |
| Stability | Frozen; game code last synced in 2015 | Changes with TF2, last on 2026-12-15 | Obsolete, or no full single-player base |
| Architecture | 32-bit | 64-bit | |
| Compiler | VS2013 by default; **verified** with VS2026 (v145) | VS2022 (v143), Windows SDK, Python 3.13 | |
| Map limits (`bspfile.h`) | 8,192 brushes, 12,288 texinfos | 32,768 of each | |

A 67-map campaign with persistent level transitions makes save/restore the deciding requirement. A frozen engine is
also an advantage for a preservation project.

**Costs, stated plainly**

- 32-bit, and old compiler defaults. [Mapbase](https://github.com/mapbase-source/source-sdk-2013) is built on this
  branch and its build scripts handle VS2015 to VS2022. We can study those scripts, but should not adopt Mapbase itself:
  it changes gameplay behaviour and adds features.
- Players must select the SDK Base's `upcoming` Steam beta. **Verified:** on the default branch (build 267858) the game
  crashes in `CSteamAPIContext::Init`, because that `steam_api.dll` lacks interfaces the SDK code asks for. Build 397216
  (`upcoming`) works.
- Smaller brush and texinfo limits, which direct map conversion may hit (section 4).

**M1 spike result (2026-12-23)**

Commit `77567eb`, built with VS2026 v145 and run on SDK Base build 397216. Scripts: [tools/sdk_spike](tools/sdk_spike).

| Check | Result |
|---|---|
| `client.dll` and `server.dll` build, load and run a map | Pass |
| Save and load restore position, health, weapon and an entity's value | Pass |
| Level transition moves the player by the landmark offset and carries the weapon and a physics prop | Pass |
| A save made after a transition loads in a new process, and the first map still remembers its state | Pass |

Not covered: characters crossing a transition, scripted scenes, large maps, long play sessions, other machines, and
the same tests on `master`. HL2's own maps were not run; the SDK Base does not include them.

Building with v145 needs these changes, all applied by `build_sdk.ps1`:

- `Panel.h`: one base class made public. Newer compilers enforce the access rule; the memory layout is the same.
- `memoverride.cpp`: Valve's version from `master`, because the C runtime internals it hooks changed in VS2015.
- Outside the source: warnings not treated as errors, a `typeinfo.h` shim, `legacy_stdio_definitions.lib`,
  `/SAFESEH:NO`, a new assembler path, and `/FORCE:MULTIPLE` on the client for a duplicate `hypot` in Valve's
  prebuilt `particles.lib`.

The prebuilt libraries come from older compilers, so crashes inside particles, `matsys_controls` or `choreoobjects` should
first be checked against this mix. VS2013 remains the fallback but needs a Microsoft account to download.
**Way out:** keep game code independent of the branch. Mapbase's open pull request 558 builds SP and MP from one code
base, so moving later is plausible if Valve updates single-player.

Sources: [Valve SDK](https://github.com/ValveSoftware/source-sdk-2013),
[issue 844](https://github.com/ValveSoftware/source-sdk-2013/issues/844),
[Mapbase PR 558](https://github.com/mapbase-source/source-sdk-2013/pull/558).

## 2. Architecture

Port the original logic onto a thin GoldSrc compatibility layer. Do not re-express it with HL2's gameplay classes:
HL2's AI, weapons and movement each bring their own behaviour, and removing it is harder than not inheriting it.

```
src/game/shared/gunman/    movement (from pm_shared), weapons, game rules
src/game/server/gunman/
    compat/                think timing, activator semantics, damage, traces, sound
    ai/                    CBaseMonster schedules and tasks, node graph
    monsters/ entities/ vehicles/
src/game/client/gunman/    HUD, client events, customization menu, view
```

| System | Approach | Reason |
|---|---|---|
| Movement | The original `pm_shared.c`, unmodified, behind a `CGameMovement` class | See below |
| Monsters | Port `CBaseMonster` over `CBaseCombatCharacter`, not `CAI_BaseNPC` | Schedules, conditions, node use and timing differ |
| Physics | GoldSrc push, toss and bounce rules; no VPhysics for gameplay | The original has no rigid bodies |
| Weapons | Own base class; keep HL2 weapon code out | The customization menu and `Customize()` are unique |
| Triggers and logic | Reimplement `SUB_UseTargets`, `multi_manager`, masters, `killtarget` | Source I/O has different ordering and activators |
| Tank | Port `vehicletank*.cpp`; not `CPropVehicleDriveable` | It is hand-written collision and slide code |

### Decision: compile the original movement code unmodified

`pm_shared.c` reaches its engine only through one structure, `playermove_t`. We fill in that structure
(`gm_pmhost.cpp`) and call the original function.

- **Rewriting it as a `CGameMovement` class** would be more usual in Source, but every changed line could change the feel.
- **Adjusting HL2's movement** would never match: jumping, crouching, ladders and edge friction work differently.
- **Consequences:** the file stays outside Git, so building needs the reconstructed SDK. It is built with x87 math, like
  the retail DLL. Maps without the original collision data fall back to HL2's movement.

### Decision: keep the original collision trees

GoldSrc maps hold one collision tree per player size, with clip brushes included. The converter copies them unchanged,
and `gm_hull.cpp` traces them with GoldSrc's algorithm.

- **Player-clip brushes** made from the trees worked for the standing player. Adding the crouched size gave 8,838 to 12,559
  brushes on `west1`, `west2`, `rust5a` and `frontier`, above Source's limit of 8,192. Merging pieces saved too little.
- **Consequences:** exact for every size, with no map near a limit, and usable for monsters later. Source's own systems do
  not see clip brushes, so anything that must respect them has to trace through our code.

The other changes to Valve's files are values and hooks, listed with their reasons in
[build_game.ps1](tools/build/build_game.ps1).

## 3. Differences that must be handled

| Area | Original | Source | Risk |
|---|---|---|---|
| Time step | Variable frames; `fps_max` 72 | Fixed ticks; SDK default `DEFAULT_TICK_INTERVAL` (0.015 s) | **High:** think timing, fire rates, tank |
| Gravity and movement | See below | HL2 defaults differ | Medium, well specified |
| Collision | Precomputed clipnode hulls | Swept boxes against brushes | Solved for the player: original trees kept |
| Hull origin | Player origin at the centre (−36 to 36, eyes at +28) | Origin at the feet | Medium: affects every offset |
| Lighting | Lightmaps, overbright, texture gamma | Different gamma and lightmap encoding | **High** for appearance |
| Rendering | Palette textures, additive sprites, no HDR | Shader-based | Medium |
| Animation | Bone controllers, two-way blends, events by frame | Pose parameters, events by cycle | Medium |
| Sound | Engine attenuation, `env_sound` room types, sentences | Soundscapes, DSP presets, sentences still exist | Medium |
| Client events | `.sc` events handled in `client.dll` | Temp entities and effect dispatch | Medium |
| Menus and launcher | Custom `gunman.exe` and VGUI1 | GameUI and VGUI2 | **High:** no source for the launcher |
| Save/restore | `TYPEDESCRIPTION`, including wrong field types | Data descriptions | Medium |

**Verified** engine defaults, read from cvar tables in retail `hw.dll`: `sv_gravity` 800, `sv_maxspeed` 320,
`sv_accelerate` 10, `sv_airaccelerate` 10, `sv_wateraccelerate` 10, `sv_waterfriction` 1, `edgefriction` 2,
`sv_friction` 4, `sv_stopspeed` 100, `sv_stepsize` 18, `sv_maxvelocity` 2000, `sv_bounce` 1, `sv_rollangle` 2.0, `sv_rollspeed` 200,
`fps_max` 72. Most were also read from the running game's console. Configuration or code can override any of these at run time.

**Code**, `pm_shared.c`: jump velocity is `sqrt(2 * 800 * 45)`, a constant that ignores the current gravity; ducking
takes 0.4 s; the maximum safe fall speed is 580 and the fatal one 1024; the climb speed cap is 200.

## 4. Capacity check

Worst retail maps against Source limits.

| Resource | Worst case | Limit (SP branch) | |
|---|---|---|---|
| Entities that are not lights, nodes, decals or the world | 643 (`city3a`) | 2,048 edicts, runtime spawns included | Fits |
| Brush models | 191 (`rebar2l`) | 1,024 | Fits |
| Faces | 9,924 (`rust4a`) | 65,536 | Fits before any subdivision |
| World extent | ±4,064 units | ±16,384 | Fits |
| Textures in one map | 171 (`rust4a`) | 2,048 | Fits |
| Brushes, from solid leaves | 2,470 (`rust4a`) | 8,192 | Fits |
| Texinfos | 5,141 (`frontier`) | 12,288 | Fits |

## 5. Quirks to keep

The code marks 183 server and 36 client places of odd retail behaviour with `// sic` (FWGS's count). Examples:

- `gamerules.cpp:169`: beak health is read from `sk_tube_h`, so the `sk_beak_h*` values in `Skill.cfg` do nothing.
- `func_tank.cpp:1295`: a chained assignment sets the global game time to 1.0.
- `hatchetfish.cpp:170`: a missing `break` plays the second sight sound right after the first.
- `darttrap.cpp:315`: a random pick of 0 to 2 is tested against cases 1 to 3.

Each needs a decision when ported: reproduce it exactly, or reproduce its *effect* where Source cannot survive the
original operation (the global time write, for example). Record deviations in [TESTING.md](TESTING.md).
