# Roadmap

Each milestone ends in something that can be run and compared with the original. Complexity is relative (S, M, L, XL);
there is not enough data yet for dates.

| # | Milestone | Needs | Size | Main risk |
|---|---|---|---|---|
| M0 | Research, repository, inventory | | S | Done |
| M1 | **SDK spike**: build the unmodified SP branch, launch `mod_hl2`, test a save and a level transition | SDK Base, a compiler | S to M | Done, see [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md) |
| M2 | **Reference rig**: run the retail game, script input, record positions, timings and video | Runnable original | M | CD key prompt, old renderer |
| M3 | **Asset pipeline**: textures, sprites, sounds, models | M1 | M | Animation events, special render modes |
| M4 | **Map converter** on `city1a`, then all 72 maps | M1, M3 | **XL** | Geometry, light and collision done for all 72; see [MAP_PORTING.md](MAP_PORTING.md) for open points |
| M5 | **Movement**: port `pm_shared` | M1, M2; test map | M | Works on `city1a`; `func_water`, pushes and view bob still open |
| M6 | Compatibility layer and core entities (triggers, doors, trains, breakables) | M1 | L | Firing order, saved state |
| M7 | **Vertical slice: the City chapter** (6 maps) with menu, HUD basics, scripts, saves | M3 to M6 | L | First real integration |
| M8 | Weapons and the customization menu | M5, M6 | L | Client effects, beam gun |
| M9 | AI core, then monsters in the order of [AI_REFERENCE.md](AI_REFERENCE.md) | M6, M8 | **XL** | Navigation, volume of work |
| M10 | Tank | M5, M6, M8 | L | Hand-written collision on Source traces |
| M11 | Chapters in order: Mayan, Rust, West, Rebar, End | M7 to M10 | XL | Rebar's branching state |
| M12 | Menus, intro, music, options | M7 | M | No source for the launcher |
| M13 | Full playthroughs on three difficulties, discrepancy list closed | All | L | |

M2, M3 and M5 can run in parallel after M1. The City chapter comes first because it is the opening, has little combat, and
exercises movement, scripts, speech, transitions and the firing range.

## Priorities now

1. M2: without measurements, "faithful" cannot be shown. The original runs and can be photographed at fixed spots
   ([tools/compare](tools/compare)).
2. M6: doors, triggers and trains, so that a level can be played through.

## Risks

| Risk | Effect | Response |
|---|---|---|
| Source's own traces differ from the original's | AI and shots behave differently | Player solved with the original trees; use them for AI too |
| Fixed ticks change timing | Fire rates, AI, tank feel | Measure in M2; test tick rates; keep original think times |
| Converted lighting looks different | Fails the visual goal | Compare screenshots at fixed cameras from the first map |
| Wrong reference data | Port of a modified campaign | Convert only from `original-retail/` |
| Licensing of ported code | Repository could be taken down | Private for now; decide before a public release |

## Open decisions

1. **Campaign baseline.** Retail is the default. The demo levels in `gamedata/` are not part of the retail campaign.
2. **Publishing ported game logic.** Code translated from the reconstructed SDK derives from Rewolf's and Valve's work,
   and the source branch has no licence. The repository has been private since 2026-12-23. Decide again before any
   public release.
3. **Multiplayer.** The five multiplayer maps and the game rules exist. Suggested: after the campaign, because the
   recommended branch targets single-player.

## Unresolved questions

- Does save/restore work on the `master` branch in practice?
- What did the original CD audio contain, and which track played where?
- Are the 42 sounds missing from retail really silent in the original game?
- Which parts of the menus live in `gunman.exe` only?
