# Roadmap

Each milestone ends in something that can be run and compared with the original. Complexity is relative (S, M, L, XL);
there is not enough data yet for dates. The state of each single feature is in [STATUS.md](STATUS.md).

| # | Milestone | Needs | Size | State or main risk |
|---|---|---|---|---|
| M0 | Research, repository, inventory | | S | Done |
| M1 | **SDK spike**: build the unmodified SP branch, launch `mod_hl2`, test a save and a level transition | SDK Base, a compiler | S to M | Done, see [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md) |
| M2 | **Reference rig**: run the retail game, script input, record positions, timings and video | Runnable original | M | Partly done: the original runs and is photographed, input is played through its DLLs offline. No video or timings of the running game |
| M3 | **Asset pipeline**: textures, sprites, sounds, models | M1 | M | Models, sprites and textures done, see [MODEL_PORTING.md](MODEL_PORTING.md). Open: sound loops are not checked |
| M4 | **Map converter** on `city1a`, then all 72 maps | M1, M3 | **XL** | Done for all 72; open points in [MAP_PORTING.md](MAP_PORTING.md) |
| M5 | **Movement**: `pm_shared` | M1, M2; test map | M | Done; now runs inside the original server code (M6) |
| M6 | **Map logic**: the original server code runs in Source, with every entity | M1 | L | Built and checked offline on all 72 maps; tested in the game on some |
| M7 | **Vertical slice: the City chapter** (6 maps) with menu, HUD basics, scripts, saves | M3 to M6 | L | Built; the owner has played these maps in part |
| M8 | Weapons, HUD, effects and the customization menu: the server side runs since M6, the client side since 2026-12-23 | M5, M6 | L | Built; what the owner found is fixed and waits for a second look |
| M9 | Monsters: shown since 2026-12-23; bone positions since 2026-12-23; hitboxes since 2026-12-24; the AI itself runs since M6 | M3, M6 | L | Built |
| M10 | Tank: view and models; the driving code runs since M6 | M3, M6 | M | Built; largely fine for the owner |
| M11 | Chapters in order: Mayan, Rust, West, Rebar, End | M7 to M10 | XL | Next. Main risk: Rebar's branching state |
| M12 | Menus, intro, music, options, loading pictures, launcher and subtitles | M7 | M | Built since 2026-12-24 |
| M13 | Full playthroughs on three difficulties, discrepancy list closed | All | L | |

## Priorities now

1. The owner plays the campaign from start to end (M11, M13); what turns up is fixed.
2. Comparing more with the running original, photographed at fixed spots ([tools/compare](tools/compare)): sound volumes, timings, sky.
3. Setting up a mod folder and converting everything with one command.

## Risks

| Risk | Effect | Response |
|---|---|---|
| Source's own traces differ from the original's | AI and shots behave differently | Solved: the original code only sees the original collision trees |
| Fixed ticks change timing | Fire rates, AI, tank feel | The code runs as if the original were locked at 66.7 frames a second; measure in M2 whether that matters |
| Converted lighting looks different | Fails the visual goal | Compare screenshots at fixed cameras from the first map |
| Wrong reference data | Port of a modified campaign | Convert only from `original-retail/` |
| Licensing of ported code | Repository could be taken down | Private for now; decide before a public release |

## Open decisions

1. **Campaign baseline.** Retail is the default. The demo levels in `gamedata/` are not part of the retail campaign.
2. **Publishing the game code.** `gunman_logic.dll` is built from the reconstructed SDK, which derives from Rewolf's and Valve's work,
   and the source branch has no licence. The repository has been private since 2026-12-23. On 2026-12-24 the owner chose to publish the built DLLs in a download-only
   repository (the code stays private), once the installer is tried. Decide again before any
   public release.
3. **Multiplayer: not for now** (owner, 2026-12-24). The five multiplayer maps and the game rules exist. If it comes back: after the campaign, because the
   recommended branch targets single-player.

## Unresolved questions

- Do the MP3 files in `gamedata/` match the original CD audio?
- The 42 sounds that maps name but the disc lacks: nobody has listened in the running original whether something plays instead.
