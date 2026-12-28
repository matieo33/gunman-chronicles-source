# Source compatibility

## 1. Engine branch

**Decision: Source SDK 2013, `singleplayer` branch, running on Source SDK Base 2013 Singleplayer.** A test
build confirmed that it builds, runs, saves and changes level (below).

| | SDK 2013 `singleplayer` | SDK 2013 `master` (TF2 based) | Source 2006/2007, Alien Swarm, CS:GO |
|---|---|---|---|
| Single-player game projects | **Verified:** ships `mod_hl2` and `mod_episodic` | **Verified:** ships only `mod_tf` and `mod_hl2mp`; HL2 code is present | Not examined in detail |
| Saves, level transitions | What HL2 and the episodes are built on | Not tested: Mapbase's maintainer describes the TF2 SDK as lacking direct single-player support | |
| Stability | Frozen; game code last synced in 2015 | Changes with TF2, last on 2026-12-15 | Obsolete, or no full single-player base |
| Architecture | 32-bit | 64-bit | |
| Compiler | VS2013 by default; verified with VS2026 (v145) | VS2022 (v143), Windows SDK, Python 3.13 | |
| Map limits (`bspfile.h`) | 8,192 brushes, 12,288 texinfos | 32,768 of each | |

A 67-map campaign with persistent level transitions makes save/restore the deciding requirement. A frozen engine is
also an advantage for a preservation project.

**Costs**

- 32-bit, and old compiler defaults. [Mapbase](https://github.com/mapbase-source/source-sdk-2013) is built on this
  branch and its build scripts handle VS2015 to VS2022. Mapbase itself
  is not used: it changes gameplay behaviour and adds features.
- Players must select the SDK Base's `upcoming` Steam beta. **Verified:** on the default branch (build 267858) the game
  crashes in `CSteamAPIContext::Init`, because that `steam_api.dll` lacks interfaces the SDK code asks for. Build 397216
  (`upcoming`) works.
- Smaller brush and texinfo limits, which direct map conversion may hit (section 4).

**Result of the test build**

Commit `77567eb`, built with VS2026 v145 and run on SDK Base build 397216. Scripts: [tools/sdk_spike](../tools/sdk_spike).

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

The port exists in two forms, in the same DLLs. Each map says which one it uses.

| | Server | Client |
|---|---|---|
| **Native**, the port since Beta 1.3 | Movement, weapons, monsters and map logic as Source classes in `src/game/server/gunman/native/`: [NATIVE_TRIAL.md](NATIVE_TRIAL.md) | The original client DLL for HUD and menus; view, effects and the weapon in the hand by Source and `native/` |
| **Hosted**, up to Beta 1.2, now the reference | The original server code, on a copy of its engine | The original client DLL |

### Decision: the native form is the main one

The hosted port plays the original code, but its world is closed to Source: Source's saves, AI, physics and map tools do not know what is in it. The native port is a
real Source game. It was built system by system and each one compared with the retail DLLs and with the hosted port ([TESTING.md](TESTING.md#native-maps)).

| Alternative | Why not |
|---|---|
| The hosted port stays the main one | Closer to the original by itself, but a dead end for everything made with Source |
| Two versions side by side for players | Two sets of maps and saves, and every report needs the question which one |

What it costs: faithfulness has to be earned function by function, small differences in timing stay ([list](NATIVE_TRIAL.md#known-differences)), and it has been played less. The hosted
port stays available on the branch `old-port`.

### How the hosted form works

The original server code runs as it is, on a small copy of the engine it was written for, and Source shows what it does. The decisions below about the server concern only this form;
those about the client code, menu, keys and launcher concern both.

```
gunman_logic.dll             the reconstructed server code, with one bug fixed (tools/logic/build_logic.py)
   |  the original engine interface (eiface.h)
src/game/server/gunman/
    goldsrc/                 our engine layer: edicts, traces, physics, movement, visibility, saves; no Source code in it
    gm_host.cpp              connects it to Source: frames, input, level changes, saved games, sounds, messages
    gm_proxy.cpp             one Source entity per original entity on screen, a puppet without behaviour: brush models here,
    gm_model.cpp             studio models,
    gm_sprite.cpp            and sprites
src/game/shared/gunman/      collision trees, host for the player movement
src/game/client/gunman/      view, texture animation, models with their light, sprites
    goldsrc/                 gunman_clientengine.dll: the client half of the engine, no Source code in it
    gm_hud.cpp               connects it to Source: messages, commands, settings, input, view
    gm_hud_draw.cpp          draws its pictures
   |  the original engine interface (cdll_int.h)
gunman_client.dll            the reconstructed client code (tools/client/build_client.py), with the original vgui.dll
```

### Decision: run the original server code as its own DLL

The original talks to its engine only through two function tables. `goldsrc/` fills them in, following the machine code of the
retail `hw.dll`, so every entity, trigger, monster, weapon and the tank run their original code.

| Alternative | Why not |
|---|---|
| HL2's entities of the same name | Different order of firing, blocking, timing and flags; hundreds of small differences to find one by one |
| Rewriting the code as Source classes | Well over 100,000 lines where every changed line can change behaviour, and nothing to compare it with. With the hosted port as that reference it became possible, and was done: see above |
| Compiling it into `server.dll` | Hundreds of class names collide with HL2's; the 1998 code needs its own compiler settings |

What it gives:

- The retail DLL fits the same socket. Both can play the same input, and any difference is a bug in the rebuild or in the test.
- Bugs of the original stay in, including those nobody has noticed.
- Saved games and level transitions are written by the original code into its own format; Source's saved game carries them as one block.

What it costs:

- Two worlds. Source's physics, AI, triggers and damage do not know the original's entities. Anything new made with Source's tools
  would need a bridge.
- The Source player is a puppet too: Source's own movement, health and weapons are switched off on converted maps.
- Whatever `hw.dll` did has to be right in our layer. A mistake there affects both DLLs in the comparison and stays hidden.
- The reconstructed code stays outside Git, so building needs it.
- 32-bit only, as the rest.

**Simplified in the engine layer**

| Original | Port |
|---|---|
| At most 900 entities and 512 models | 2,048 each. Only matters where the original would stop with an error |
| Fatal errors end the game | Printed |

### One change to the original code

A weapon that is dropped looks every 0.1 s whether it has landed (`CBasePlayerItem::FallThink`). If the player takes it between the landing and that look,
it is made touchable again in his hands, counts as a second one of itself and is deleted while he still holds it. The game crashes. The retail DLL does
the same when it runs in our engine layer; it was not tried in the original engine. `tools/logic/build_logic.py` makes the look do nothing for a weapon that is
already held. Nothing else in play changes.

| Alternative | Why not |
|---|---|
| Leave it, as a quirk of the original | It ends the game, and nobody would miss it |
| Catch it in our engine layer | The layer would have to know about weapons |

### Decision: run the original client code too

HUD, weapon selection, customization menu, view bob and the place of the weapon in the hand come from the original `cl_dll`, built as its
own DLL. `goldsrc/` in the client folder gives it sprites, fonts, commands, settings and messages, following `hw.dll`. The server's
messages reach it byte for byte.

| Alternative | Why not |
|---|---|
| Rewriting `ammo.cpp`, `health.cpp` and the rest as Source HUD elements | About as much work, every line can differ, and nothing to compare with |
| Rewriting the panels (customization menu, heat gauge, health frame) in Source's VGUI2 | They are VGUI 1 code; layout and fonts would have to be imitated |

What it gives: the retail `client.dll` fits the same socket. Offline, both draw the same pictures, pixel by pixel.

What it costs:

- The original `vgui.dll` is needed. `copy_data.py` takes it from the player's copy; it is never in Git.
- The panels are laid out once for a screen size. When it changes, the client DLL is started again and told what it knew.
- Commands and settings with the same name as Source's belong to the original while it runs. HL2's cheat settings keep their own value.
- HL2's own HUD is hidden. If one of the DLLs is missing, a warning is printed and HL2's behaviour stays.
- Effects: the original client code decides what a shot or an event shows. What `hw.dll` did for it (temporary effects, particles, beams, lights) is written
  after the disassembly in `src/game/client/gunman/goldsrc/gm_clienteffects.cpp` and `gm_clientdraw.cpp`; `gm_effects.cpp` shows it in Source. The client asks
  `server.dll` directly for entities and traces (`gm_link.h`), which works because both run in one process.
- The view is turned by the original client code (kick, leaning, punch) instead of by Source, which knew nothing of the kick.
- Source stops every sound when the speaker setting changes. The server remembers the original's running loops and starts them again.
- Effects are drawn in one go after Source's see-through things. So one behind glass or water can show in front of it.
- The original skips pixels with alpha up to 0.25, after mixing. Ours skips them in the texture and whole sprites that are fainter.
- Left out: spectator and multiplayer parts.

### Decision: draw the main menu ourselves

The menu lives in `gunman.exe`, for which there is no source. `gm_menu.cpp` draws its 640 x 480 picture with the original's art, texts
(`hl_res.dll`, `strings.lst`) and Windows' own fonts, following the program's machine code. `gm_menu_panel.cpp` shows it in place of Source's menu.

| Alternative | Why not |
|---|---|
| Source's menu with the original's pictures | Other layout, fonts and behaviour |
| Running `gunman.exe` as the menu | It starts its own engine and cannot control Source |

Differences from the original:

- **Options:** each setting changes what plays its part in Source. Shown grey, because nothing does: brightness, screen size, high quality sound, A3D, EAX and
  joystick look. Mouse look cannot be changed during a game.
- **No choice of renderer** (software, OpenGL, Direct3D) and nothing that belongs to it: Source only draws with Direct3D 9.
- Content control keeps a short checksum of the password, not the password. It hinders a child, not someone who opens `config.cfg`.
- Shown but switched off: Multiplayer (not in the port), Previews and Update (they need services outside the game).
- **Width:** on a wide screen the background and the galaxy are stretched across it, and the rest stays in the middle in its own shape; the two
  buttons and Rewolf's sign stand at the right edge. The original has black bars there (4:3). Alternatives: keeping the bars (the original's
  look), or stretching everything, which makes letters and buttons a third too wide. A 4:3 screen shows the original's picture unchanged.
- **Films at the start:** the original shows `sierra.avi`, then `rewolf.bik` (`gunman.exe` 004278A0). Here Valve's film from Source comes first.
  Unlike in the original, the Sierra film can be skipped, and `-console` does not leave the films out. `-novid`, `-nosierra`, `+map` and `+load` do.
- Esc on a page during a game closes the menu: Source takes the key first. It opens on the main page again.
- Tab and Alt letters do nothing; the arrow keys only work in lists. The readme's letters stand slightly differently.
- Music, films and the readme come from an installed game: the disc's installer has none of them.

### Decision: today's standard keys

A deviation from the original, by choice: WASD and mouse stay, and the arrow keys step sideways instead of turning, C crouches (it swam down), X swims down, F5 saves and F9
loads quickly (F6 and F7 in the original), F12 takes a picture, and the keys for looking by keyboard have no function. The mouse is read directly from the device, without
Windows' acceleration. Customizing weapons stays on the second mouse button: the original has no second attack. The original's own list is still in `kb_def.lst`, and every
key can be changed in the menu. Only a new installation and "Use defaults" are affected, not settings that exist.

### Decision: a launcher for what is not original

A window before the game offers the choices. `tools/launcher` builds it as `Gunman.exe`, drawn by the same code as the menu. It writes
`launch.ini` in the mod folder, which the game reads when it starts. Without that file, or without the launcher, the game is the original in all of them.

Steam's library starts a mod by itself, with `-steam` and without asking the launcher. A game started that way opens `Gunman.exe` and ends on the
spot, before it could write settings it has not read (`gm_loading.cpp`); Steam's launch options go along. The alternative, a launch option typed into
Steam by every player, would not be a default. The cost is a window that may flash for a moment. The name "Gunman Chronicles: Source" was chosen
for the port; the icon is the original's `rewolf.ico`, which `gunman.exe` carries too.

| Choice | If changed |
|---|---|
| Original menu | Source's own menu and options |
| Original loading screen | Source's loading window |
| Source ragdolls (off) | Bodies fall by Source's physics instead of the original's death animation |
| Subtitles (off) | What is said is written at the bottom of the screen |
| Closed captions (off) | The same, and voices without words: `*laughter*`, `*scream*` |

- **Ragdolls** are made from the original's hit boxes and bones; how far a joint bends is measured in the model's own animations. The alternative, ragdolls made by
  hand for each model, would be new content. They exist only on the screen: the original code still plays its animation, and shots and gibs meet the body there.
  So a body can lie beside the place where it is hit. Machines keep their animation, and so do bodies that already lay there when a level or a saved game starts.
- **Loading screen:** the pictures are the original's (`cached.wad`, `gfx.wad`).
- **Films and quitting:** Source's film player needs the sound device, which the engine closes first. The client now ends all films when `quit`, `exit` or
  the window's close button is used.

### Decision: subtitles by Source's own system

`hud_closecaption.cpp` of HL2 shows them, unchanged: a color for each kind of speaker and no names, voices from loudspeakers in italics, 0.25 s after the
voice begins and until 1 s after its end, long lines in parts. Our part is `gm_caption.cpp` (server), which knows from the original's sound commands what is
said, and `gm_subtitles.cpp` (client), which shows HL2's box although the rest of HL2's HUD is hidden.

- HL2 splits a long line with `<delay>` inside one text, by the clock. Here each part is sent on its own when its time has come: so it waits when the game is
  paused, and it stays away when the speaker is interrupted.
- A voice too far away to be heard gets no text. The radio sentences of `sentences.txt` get the texts of the files they are made of, with their speed.
- Voices without words are marked as HL2 marks its sound effects, so "subtitles" leaves them out. Cries of the dying have no text; HL2 has none either.
  Doors, shots and creatures have none so far.
- `tools/convert/captions.py` makes the files from `captions/english.txt`. The list was made with a speech recogniser
  (`tools/speech/transcribe.py`: faster-whisper, large-v3), then corrected by hand. Not all of it has been checked by ear.

### Decision: everything in one folder

The mod folder can lie anywhere. `Gunman.exe` and `play.bat` use the folder they are in and find the Source SDK Base through Steam. Source writes saves, keys
and most settings into the folder by itself, but size of the screen, gamma and the like into the registry, under the name of the folder. The game copies those
into `cfg/screen.txt` and the launcher gives them to Source before it starts. The registry stays in use: the engine has no other way.
Whoever starts `hl2.exe` without the launcher gets the settings of the registry. If the name of the folder has letters that Source cannot read, the launcher
uses its short Windows name.

The SDK Base itself is not in the folder. Valve lets a mod that is released on Steam bring the engine along
([rules](https://partner.steamgames.com/doc/sdk/uploading/distributing_source_engine)); that would be a separate decision.

### Decision: the original movement code, unmodified

The DLL's own `pm_shared.c` moves the player. Rewriting it as a `CGameMovement` class or adjusting HL2's movement would change
the feel: jumping, crouching, ladders and edge friction work differently. It is built with x87 math, like the retail DLL.
Client prediction is off; it has no use in a single-player game. Maps without original data use HL2's movement.

### Decision: keep the original collision trees

GoldSrc maps hold one collision tree per player size, with clip brushes included. The converter copies them unchanged,
and `gm_hull.cpp` traces them with GoldSrc's algorithm.

- **Player-clip brushes** made from the trees worked for the standing player. Adding the crouched size gave 8,838 to 12,559
  brushes on `west1`, `west2`, `rust5a` and `frontier`, above Source's limit of 8,192. Merging pieces saved too little.
- **Consequences:** exact for every size, with no map near a limit, and the same data serves monsters, shots and triggers.
  Source's own systems do not see clip brushes.

The other changes to Valve's files are values and hooks, listed with their reasons in
[build_game.ps1](../tools/build/build_game.ps1).

## 3. Differences between the engines

| Area | Original | Source | State |
|---|---|---|---|
| Time step | Variable frames; `fps_max` 72 | Fixed ticks; SDK default `DEFAULT_TICK_INTERVAL` (0.015 s) | The original code runs at 66.7 frames a second; whether that can be felt is not measured |
| Gravity and movement | See below | HL2 defaults differ | Solved: the original code moves everything |
| Collision | Precomputed clipnode hulls | Swept boxes against brushes | Solved: original trees kept |
| Hull origin | Player origin at the centre (−36 to 36, eyes at +28) | Origin at the feet | Solved in the layer between |
| Lighting | Lightmaps, overbright, texture gamma | Different gamma and lightmap encoding | Solved: median difference 2 of 255 in `city1a` |
| Rendering | Palette textures, additive sprites, no HDR | Shader-based. | Own shader for chrome and flat-shaded models. No match for the sprites' alpha cutoff of 0.25 |
| Animation | Bone controllers, two-way blends, events by frame | Pose parameters, events by cycle; a shortcut for mixing rotations | Data solved: same numbers kept, original mixing restored ([MODEL_PORTING.md](MODEL_PORTING.md)) |
| Sound | Engine attenuation, `env_sound` room types, sentences | Soundscapes, DSP presets, sentences still exist | Works; volume, distance and echo not compared |
| Client events | `.sc` events handled in `client.dll` | Temp entities and effect dispatch | Solved: the original client code runs |
| Menus and launcher | Custom `gunman.exe` and VGUI1 | GameUI and VGUI2 | Solved: launcher menu redrawn, in-game panels run the original client code and `vgui.dll`. The option pages are redrawn too |
| Save/restore | `TYPEDESCRIPTION`, including wrong field types | Data descriptions | Solved: the original writes its own block |

Verified engine defaults, read from cvar tables in retail `hw.dll`: `sv_gravity` 800, `sv_maxspeed` 320,
`sv_accelerate` 10, `sv_airaccelerate` 10, `sv_wateraccelerate` 10, `sv_waterfriction` 1, `edgefriction` 2,
`sv_friction` 4, `sv_stopspeed` 100, `sv_stepsize` 18, `sv_maxvelocity` 2000, `sv_bounce` 1, `sv_rollangle` 2.0, `sv_rollspeed` 200,
`fps_max` 72. Most were also read from the running game's console. Configuration or code can override any of these at run time.

From `pm_shared.c`: jump velocity is `sqrt(2 * 800 * 45)`, a constant that ignores the current gravity; ducking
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

Running the original code keeps all of them.
