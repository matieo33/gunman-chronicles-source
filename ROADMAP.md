# Roadmap

Each milestone ends in something that can be run and compared with the original. Complexity is relative (S, M, L, XL);
there is not enough data yet for dates. The state of each single feature is in [STATUS.md](STATUS.md).

| # | Milestone | Needs | Size | Main risk |
|---|---|---|---|---|
| M0 | Research, repository, inventory | | S | Done |
| M1 | **SDK spike**: build the unmodified SP branch, launch `mod_hl2`, test a save and a level transition | SDK Base, a compiler | S to M | Done, see [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md) |
| M2 | **Reference rig**: run the retail game, script input, record positions, timings and video | Runnable original | M | CD key prompt, old renderer |
| M3 | **Asset pipeline**: textures, sprites, sounds, models | M1 | M | Models, sprites and textures converted, checked offline and shown in the game, see [MODEL_PORTING.md](MODEL_PORTING.md). The chrome shader is built, not yet seen in the game. Open: sound loops |
| M4 | **Map converter** on `city1a`, then all 72 maps | M1, M3 | **XL** | Geometry, light and collision done for all 72; see [MAP_PORTING.md](MAP_PORTING.md) for open points |
| M5 | **Movement**: `pm_shared` | M1, M2; test map | M | Done; now runs inside the original server code (M6) |
| M6 | **Map logic**: the original server code runs in Source, with every entity | M1 | L | Built and checked offline on all 72 maps; needs testing in the game |
| M7 | **Vertical slice: the City chapter** (6 maps) with menu, HUD basics, scripts, saves | M3 to M6 | L | First real integration |
| M8 | Weapons, HUD, effects and the customization menu: **client side only**, the server side runs since M6. HUD, weapon choice, customization menu and the weapon in the hand and the effects are built since 2026-12-23; the owner's test of the effects is open | M5, M6 | L | Client effects, beam gun |
| M9 | Monsters: shown since 2026-12-23; bone positions since 2026-12-23; hitboxes since 2026-12-24; the AI itself runs since M6 | M3, M6 | L | Animation events, attachments |
| M10 | Tank: view and models; the driving code runs since M6 | M3, M6 | M | Camera, client effects |
| M11 | Chapters in order: Mayan, Rust, West, Rebar, End | M7 to M10 | XL | Rebar's branching state |
| M12 | Menus, intro, music, options: main menu, music and replaying the intro built since 2026-12-24. Open: the original's option pages, the intro at the start, loading pictures | M7 | M | No source for the launcher |
| M13 | Full playthroughs on three difficulties, discrepancy list closed | All | L | |

M2, M3 and M5 can run in parallel after M1. The City chapter comes first because it is the opening, has little combat, and
exercises movement, scripts, speech, transitions and the firing range.

## Priorities now

1. M2: without measurements, "faithful" cannot be shown. The original runs and can be photographed at fixed spots
   ([tools/compare](tools/compare)).
2. Playing the City maps in Source and fixing what turns up in the map logic (M6).
3. The owner's test of effects, hitboxes, music and main menu (M8, M9, M12).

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
   and the source branch has no licence. The repository has been private since 2026-12-23. Decide again before any
   public release.
3. **Multiplayer.** The five multiplayer maps and the game rules exist. Suggested: after the campaign, because the
   recommended branch targets single-player.

## Unresolved questions

- Does save/restore work on the `master` branch in practice?
- Do the MP3 files in `gamedata/` match the original CD audio?
- Are the 42 sounds missing from retail really silent in the original game?
