# Progress

Updated 2026-12-23.

**Current milestone:** M6 (map logic). The complete original server code runs inside Source, checked offline on all 72 maps
and started briefly in the game (`city1a`, `city1b`, `rust1`); testing by playing comes next. Models and sprites (M3) are
converted and visible in the game. See [ROADMAP.md](ROADMAP.md).

| Area | Status |
|---|---|
| Environment audit | Done |
| Retail baseline and inventory | Done |
| SDK audit | Done: structure, completeness, provenance. Not rebuilt |
| Historical research | Done, except for the sources listed as unchecked in [RESEARCH.md](RESEARCH.md) |
| Source branch | `singleplayer`, confirmed by M1: builds, runs, saves and changes level |
| Map converter | All 72 maps convert, with all entities; `city1a` checked against the original, nine others loaded with the first version |
| Map logic, AI, weapons (server side) | Original code running in Source; compared with the retail DLL offline |
| Player movement | Part of the above; 200 of 200 test runs equal to the retail DLL |
| Sounds, texts, fades | Played by Source; not yet compared with the original by ear or eye |
| Model and sprite converters | All 300 models and 262 sprites convert; no differences in the offline check. Chrome does not move with the view |
| Models and sprites in the game | Monsters, items, scenery and sprites are drawn, animated and lit after the original renderer. Seen in three short launches, not compared with the original |
| Beams, effects, decals, HUD, weapon in the hand | Nothing is shown yet |

## Development machine

| Item | State |
|---|---|
| Windows 10 Pro 19045 | OK |
| Git, Git LFS, Python 3.14, Node, FFmpeg | Installed. LFS is not needed so far |
| Visual Studio 2026 Build Tools | Only the v145 toolset; builds the SP branch through [tools/sdk_spike](tools/sdk_spike) |
| Half-Life 2 with episodes | Installed, including Hammer, `vbsp`, `vvis`, `vrad`, `studiomdl`, `vtex` |
| Source SDK Base 2013 Singleplayer | Installed on C:, `upcoming` beta, build 397216 |
| Valve's SDK source | `C:\Dev\source-sdk-2013-sp`, commit `77567eb` |
| Visual C++ 6.0 | Not installed; only needed to rebuild the original DLLs |
| WinDbg | Installed; `cdbX86.exe` debugs the 32-bit game |
| Test mod and original clone | `C:\Dev\gunman_test`, `C:\Dev\gunman_original` (not in Git) |
| Crowbar, disassembler | Not installed or not found; Crowbar is not needed |
| Free space at the start | C: 10 GB, D: 88 GB, E: 37 GB |

## Log

- **2026-12-23:** Repository created. Retail installer unpacked and verified. Found that `gamedata/` contains a modified
  campaign. Inventory tools and first documentation written.
- **2026-12-23:** M1 done. The unmodified SDK builds with VS2026 and passes the save and transition tests. The
  repository was made private.
- **2026-12-23:** Map converter prototype. `city1a` compared with the running original at fixed cameras; light formula
  read from the original renderer. Results in [TESTING.md](TESTING.md), method in [MAP_PORTING.md](MAP_PORTING.md).
- **2026-12-23:** Movement. The original `pm_shared.c` runs unmodified in the Source game on the original collision trees.
  Reasons in [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md), results in [TESTING.md](TESTING.md).
- **2026-12-23:** Map logic. The original server code runs unmodified as its own DLL on an engine layer written after `hw.dll`;
  Source shows the result. This replaced the separate movement port of the same day. Reasons in
  [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md), results in [TESTING.md](TESTING.md).
- **2026-12-23:** Models and sprites. Source files are written directly, with the original animation bytes. Method, limits and
  results in [MODEL_PORTING.md](MODEL_PORTING.md).
- **2026-12-23:** Models and sprites appear in the game. Animation, glow and light follow the machine code of `hw.dll`. The converted
  maps now keep the original light data for this, so all 72 were converted again.
