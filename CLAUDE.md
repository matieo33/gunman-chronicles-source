# Rules for agents

Gunman Chronicles (2000) on the Source engine: a **pure preservation port**. Not a remaster. Nothing is added, removed or
redesigned; the original's quirks and bugs stay where that is technically possible.

- The original game is the specification. `original-retail/` holds it and is **the reference for all conversion work**;
  `gamedata/` is a modified copy.
- The retail `hw.dll` and the other original programs are the reference for behaviour.
- `sdk-decomps-gunman-chronicles/` is the reconstructed game code. The owner vouches for it. Tests against the retail DLL are in
  [TESTING.md](TESTING.md).

## Read first

1. [STATUS.md](STATUS.md): every feature, its state, known bugs. **Start here.**
2. [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md), section 2: how the port is built and why.
3. What the task needs:

| Task | File |
|---|---|
| Set up, convert, build, run the tools | [README.md](README.md) |
| Maps, light, collision | [MAP_PORTING.md](MAP_PORTING.md) |
| Models, sprites | [MODEL_PORTING.md](MODEL_PORTING.md) |
| Weapons, monsters, entities | [WEAPONS.md](WEAPONS.md), [AI_REFERENCE.md](AI_REFERENCE.md), [ENTITY_REFERENCE.md](ENTITY_REFERENCE.md) |
| Test methods and results | [TESTING.md](TESTING.md) |
| Milestones, open decisions | [ROADMAP.md](ROADMAP.md) |
| Diary, development machine | [PROGRESS.md](PROGRESS.md) |
| Original files, earlier projects | [GAME_INVENTORY.md](GAME_INVENTORY.md), [RESEARCH.md](RESEARCH.md) |

## Never

- Change, overwrite or delete the original game data: `original-retail/`, `gamedata/`, `sdk-decomps-gunman-chronicles/`.
- Put game files, or anything converted from them, into Git or anywhere public. The repository is private; keep it so.
  The owner's one exception for Git: the subtitle texts in `captions/english.txt`.
  The owner's exception for the public download (2026-12-24, `tools/release/package.py`): our built DLLs, the subtitle texts
  and the chapter picture. No other game content, and each publication still needs the owner's approval.
- Write down, print or publish the CD key in the Windows registry.
- Force-push, or rewrite or discard history, without the owner's approval.
- Delete important files without a clear reason.
- Change gameplay silently. A deviation that cannot be avoided is written down with its reason.
- Download or run files without checking that they are safe.
- Take over code or dependencies from other projects before licence, feasibility and use are clear.
- Present an assumption as a fact, or claim a test that was not run.

## Always

- **Find out what the original does before writing code.** Read the code or the machine code of the retail DLLs and put the address
  or line in a comment. Do not guess from Half-Life or HL2.
- Prefer running or copying the original over imitating it.
- Document larger decisions with their alternatives and consequences. If one could affect how faithful the port is, look at the
  alternatives first. The open decisions in ROADMAP.md belong to the owner.
- Say what was inspected, what was run, what was verified and what is unknown. The labels are in the
  [README](README.md#evidence-labels).

## Keep the documents right

In the same commit as the change:

1. **STATUS.md:** the state and note of each feature touched, new bugs, closed bugs.
2. **TESTING.md:** each test that was run, with date and result.
3. **PROGRESS.md:** one entry in the diary per larger step.
4. The file of the area, if a method, limit or decision changed. Remove what is no longer true; one fact stands in one place.

"Confirmed" in STATUS.md is only set when the owner says so. When the owner reports a test, good or bad, enter it at once.

## Work and permissions

- The owner plays and tests the game. Agents proofread, compare and test offline. A short launch to see that something starts is
  fine; say that you did it.
- Allowed without asking: installing development tools, building, running tests, starting the original and the port, using C: for tools
  and builds, committing and pushing finished work.
- Ask first: merging a side branch, publishing anything, and everything under "Never" that names approval.
- Write for the owner in plain language.

## Practical

- Build and check: see [README.md](README.md#building-the-game). The build script applies all changes to Valve's files itself. Add
  new source files to its lists, and never edit the SDK copy by hand.
- The engine layers in `src/game/server/gunman/goldsrc/` and `src/game/client/gunman/goldsrc/` contain no Source code. `src/game/shared/gunman/gm_hull.*` and
  `src/game/client/gunman/gm_light.*` don't either, so that tools can use them.
- After a change to a converter, convert again; after a change to the format of the maps, all 72.
- After a change to the engine layer, run the offline runner; after a change to its client half, the HUD test program ([README.md](README.md#checking-the-hud-without-the-game)).
- Several agents: one branch and one worktree each, a separate SDK copy and test mod for each that builds, and no two on the same files.
  A new worktree lacks the folders that are not in Git (originals, reconstructed code, `build/`); read those from the main folder.
- Run Python that reads game data with `python -I`. Run several conversions at once instead of one after the other.
