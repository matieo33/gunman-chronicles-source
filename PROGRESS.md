# Progress

Updated 2026-12-23.

**Current milestone:** M0 (research) and M1 (SDK spike) are done. All 72 maps convert (M4,
geometry only), and the original player movement runs in Source (M5). Next are M2 (reference rig) and M6 (core entities). See [ROADMAP.md](ROADMAP.md).

| Area | Status |
|---|---|
| Environment audit | Done |
| Retail baseline and inventory | Done |
| SDK audit | Done: structure, completeness, provenance. Not rebuilt |
| Historical research | Done, except for the sources listed as unchecked in [RESEARCH.md](RESEARCH.md) |
| Source branch | `singleplayer`, confirmed by M1: builds, runs, saves and changes level |
| Map converter | All 72 maps convert, without most entities; `city1a` checked against the original, nine others loaded |
| Player movement | Original code running in Source; 199 of 200 test runs equal to the retail DLL |
| Model and sound converters, other game code | Not started |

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
| Crowbar, disassembler | Not installed or not found |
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
