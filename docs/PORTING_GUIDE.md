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
| [6. Area by area](#6-area-by-area) | Working on that area |
| [7. Testing](#7-testing-how-to-know-that-it-is-right) | Before the first line of game code |
| [8. Coordination](#8-coordinating-people-and-agents) | More than one person or agent, or more than one week |
| [9. Traps](#9-traps-symptom-cause-cure) | Something looks wrong |
| [10. Cheat sheet](#10-cheat-sheet-goldsrc-to-source) | Converting values |
| [11. What we would do differently](#11-what-we-would-do-differently) | Planning |
| [12. What you can reuse](#12-what-you-can-reuse-from-this-repository) | Before writing your own tools |
| [13. Templates](#13-templates) | Setting up a project |

**If you are an AI agent:** read sections 1, 3, 5 and 7 completely, then only the part of section 6 for your task. Use section 9 as a lookup
table. Numbers and addresses here belong to *Gunman Chronicles* and its own `hw.dll`. Check them against the game in front of you before you use
them. This guide gives you no permissions: what you may do comes from the person you work for and their project's rules.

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
10. **Settle the rights early.** What you may publish limits what is worth building.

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

- The mod's authors. Ask them first. It also answers the question of rights.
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

### Rights

This is not legal advice. What we had to consider:

- **Never put the game's files, or anything converted from them, into the repository or a release.** Let an installer convert the
  player's own copy. Ours does, and the player's original is only read.
- Valve's SDKs, for Half-Life and for Source, only allow non-commercial use. Read both licences.
- A reconstructed SDK can come without any licence. If so, keep it out of your repository and let the build script fetch it.
  Publishing DLLs built from it is a risk that the owner of the project has to accept knowingly.
- Do not copy code from other projects before their licence is clear.
- Decide who may publish, and that a push to a public branch *is* publishing.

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
| P0 | **Goal and rights.** One sentence for the goal, who decides, what may be published | | It is written down |
| P1 | **Inventory.** List every file with its hash, every map, model, sequence, sound, entity class and level link | Retail files | Every file parses; every entity class in the maps has code; you know which files the game names but lacks |
| P2 | **SDK trial.** Build the *unmodified* SDK, start a map, save, load, change level | | All of it works in a new process, on the exact engine version players will use |
| P3 | **One map.** Convert geometry, light, visibility and collision of the first map | P1, P2 | You can walk in it; light compared at fixed cameras; collision compared with thousands of traces |
| P4 | **Decide: hosted or native.** | P3 | Written down with the alternatives |
| P5 | **Test rig.** A program that runs the original server DLL without the game and logs what happens | P1 | Two runs of the same DLL give the same log |
| P6 | **All files.** All maps, models, sprites, sounds, with a checker for each | P3 | Everything converts; the checker finds errors that you put in on purpose |
| P7 | **Game logic.** Hosted: the engine layer. Native: see N1 to N8 | P4, P5 | All maps run to the end in the rig, and every first difference in a log is explained |
| P8 | **Show it.** Models, sprites, HUD, weapon in the hand, effects, light, water, sky, sounds | P6, P7 | First chapter can be played |
| P9 | **First chapter as a whole,** played by a person | P8 | List of findings, each repaired or explained |
| P10 | **Menus, options, films, music, installer** | P9 | Someone else can install it from their own copy |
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

## 6. Area by area

### Building the old code

The 1998 code compiles with a current compiler if you handle a few things. See [build_logic.py](../tools/logic/build_logic.py) and
[vc6.h](../tools/logic/vc6.h).

- Never edit the reference code. Copy it, and apply a short list of replacements that fails if a text is not found exactly as often as expected.
- `abs()` was only `abs( int )` in Visual C++ 6. It cut off fractions, and fans, trains and timers depend on that. Today's overload changes the game without a word.
- Build with x87 math (`/arch:IA32`) if you want the same numbers as the original, tick for tick. This is one reason to stay 32-bit.
- `VectorNormalize` inside `MIN`, `MAX` or `clamp` runs twice. They are macros.
- The order in which arguments are evaluated is up to the compiler. Two random numbers in one expression can swap, and from then on every random
  event differs. Only a comparison with the retail DLL shows it.

### Changing Valve's SDK

Keep all changes to Valve's files as a list of "file, old text, new text" in the build script, applied to a clean checkout each time
([build_game.ps1](../tools/build/build_game.ps1)). A change that is removed from the list is then gone from the build too, your repository holds no copy of the SDK, and
the list with its reasons documents itself. Keep each change to a hook that calls your own file.

### Maps

Details: [MAP_PORTING.md](MAP_PORTING.md).

- **BSP to BSP.** Faces, edges, texture alignment, lightmaps and visibility can be copied. GoldSrc and Source both allow four light styles a face.
- **Do not turn the clip hulls into player-clip brushes** for a hosted port. It worked for the standing player; with the crouched one, large maps went above Source's
  limit of 8,192 brushes. We store the original map, without its texture pictures, as an extra lump inside the converted one. Collision trees, entities
  and light data then come from the untouched original. For a native port, clip brushes of the standing hull are still needed, for the monsters.
- **Solid brushes** for Source's own traces can be built from the solid leaves of the visible tree.
- **Light:** read the light formula from the renderer you compare with, at default settings. The two engines multiply light and texture in different colour spaces.
- **See-through surfaces:** GoldSrc mixes colours as they are on the screen, Source in linear light. `$gammacolorread` and `$linearwrite` switch that off per material.
- **Render modes** belong to the entity in GoldSrc and to the material in Source. Make one material for each way a texture is used. If an entity can change its mode in
  play, give the map a second copy of the brush with the other materials.
- **Textures** that are not a power of two need new sizes *and* corrected coordinates.
- **Search all maps for things that change at run time** but are fixed in your converted file, such as render modes changed by an `env_render`.

### Models

Details: [MODEL_PORTING.md](MODEL_PORTING.md).

- **Write MDL, VVD and VTX yourself.** Source inherited GoldSrc's animation encoding, so the animation bytes can be copied. Sequence, event, bone
  and hitbox numbers stay the same, and hosted game code depends on them.
- Bone controllers, blends and the mouth become pose parameters.
- **Source mixes rotations between frames with a shortcut.** It put vertices up to 1.7 units off. Exchanging `QuaternionBlend` for `QuaternionSlerp` at two places
  in `bone_setup.cpp` cured it.
- Chrome and flat shading need a shader of your own. The mod's `bin/game_shader_dx9.dll` is the route Valve provides. It is not loaded if the mod's folder has one of
  the names Valve uses, such as `hl2` or `hl1`.
- Source rounds normals and drops the weights of models with a single bone. If a shader needs exact values, hide them in something Source keeps.

### Movement and collision

- Movement is where players notice a wrong port first, and it is the easiest thing to prove right. Record input, play it through the retail DLL and through
  yours, compare every tick. Our hosted port agrees in 200 of 200 runs.
- `pm_shared.c` is one file with a clear interface. Hosted: run it as it is. Native: rewrite it with the origin moved, and keep the original's hull traces.
- If you trace the world with the original's trees, switch off Source's physics for the player. It pushes the player out of slanted walls.
- Where two references disagree, find out why before choosing. In water the retail client and server gave different results; the server is right.

### Hosting the server code

The interface is small: around 140 engine functions one way, about 50 game functions the other. The work is in what the engine did *between* the calls.

- Follow the disassembly of the engine for physics, traces, `TraceLine`'s side effects, sound precaching, node graphs, saves and cleaning up after a frame.
- Keep the engine layer free of Source code. Then it can run in a test program without Source, which is the whole value of the rig.
- Each original entity gets a Source entity that only shows it: one kind for brushes, one for models, one for sprites.
- The Source player is a puppet too. Switch off its movement, health, weapons, HUD and AI network.
- Let the original write its saves and level changes in its own format, and put them into Source's save as one block.
- The same mistake in your engine layer affects both DLLs and stays hidden in the comparison. Wherever you can, call the real `hw.dll` as well: we load it without starting it
  and compare the trace against models with its own function.

### Hosting the client code

- The original `client.dll` can run in the same way. HUD, weapon selection, view bob and event effects then need no rewriting. Compare the pictures pixel by pixel
  with those of the retail DLL.
- What the engine did for the client is a large part of the work: temporary effects, particles, beams, lights.
- VGUI 1 panels need the original `vgui.dll`, from the player's copy.
- Watch for console commands and variables with the same name in both engines.

### Drawing

We tried Source's own features first for nearly everything, and replaced them one after the other:

| Feature | Source's own | What it took |
|---|---|---|
| Light on models | Even from all sides, far too bright | The original's formula: light of the floor below, direction from neighbours |
| Moving lights, lamp | Other falloff, a cone with shading by angle | Texture times added light, drawn over the finished wall |
| Sky | No depth, so far walls show | A box drawn as the original does |
| Water | No waves on the original's surface | Drawn by the client with the original's formula |
| Mouths, glow, fades between sequences | Close, but visibly different | The rules from `hw.dll` |

**Advice:** plan these as work from the beginning if faithful looks are a goal. If they are not, Source's versions are a fair start.

### Sound

- WAV files can be copied. Check loops with cue points.
- GoldSrc's volume falls in a straight line and ends at 1000 units divided by the attenuation. Source's curve is steeper nearby and never quite ends.
- Source muffles sounds behind walls. GoldSrc does not. `snd_obscured_gain_dB 0` switches it off.
- `env_sound`: send Source's `room_type`. `SetPlayerDSP` lays the full echo over everything, the player's own sounds included.
- Judging sound needs ears. We gave the tester a key that writes map, place and the sounds playing at that moment into a file. That turns "it sounds
  odd somewhere" into something one can look up.

### Menus and launcher

If the menu is part of an `.exe` without source, redrawing it from pictures and machine code is a project of its own. Source's menu with the original's pictures is the cheap
way out, and it can stay as an option. Everything that is not original (subtitles, ragdolls) belongs in a launcher or a setting, off by default.

### Writing it natively

What a native port teaches, from [STATUS.md](STATUS.md#rules-that-proved-necessary), which has the complete list:

- **Compare every function you inherit from HL2 with its original, line by line.** The differences do not show in play; they show as "it feels wrong".
- **The rhythm of monsters is the hard part, not their attacks.** GoldSrc monsters think every 0.1 s, end a thought with the task they ran, look 0.1 s ahead for animation events
  and check attacks once a thought. Source differs in all four. Repair this once in your base class, before the second monster.
- **"Use" has to be translated per class.** GoldSrc has one `Use` with on, off and toggle. Source has inputs with names. Make a table, and write down which classes ignore it.
- **One target name can belong to entities of different kinds.** In Source, one output reaches all that understand it. A door went twice because of that.
- **Source fires outputs at the end of a tick.** Chains run some ticks later than in the original. Accept it, know it, and allow for it in the tests.
- **Copy the tables whole.** Relations, blood, gibs, ammunition and item values belong in one file that is compared with the retail DLL.
- **Unique class names over all files.** Two classes with the same name in two files are mixed up by the linker without a warning.
- **Expect about as many lines for a monster as the original has,** and a quarter to a half for a weapon.
- **Make node graphs ahead of time,** or every map stands still for its first second. A map without any path points needs an exception, or Source switches the monsters off.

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
| Owner | Goal, scope, rights, what is published | Yes |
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
| Rules (`CLAUDE.md`, `AGENTS.md` or `CONTRIBUTING.md`) | Goal, what is forbidden, what needs a yes, where to read |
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
- Decide in advance what needs a yes: publishing, merging, deleting, rewriting history, touching the original files.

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

The port's own code is under the licence in [LICENSE](../LICENSE): PolyForm Noncommercial 1.0.0 at the time of writing. Read it before you take anything. It
does not cover Valve's code, the reconstructed game code or the game. What each folder is for: [BUILDING.md](BUILDING.md#folders).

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

Never: change the reference files; put game files or anything converted from them into Git; publish or
merge without <name>'s yes; change gameplay silently; claim a test that was not run.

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
