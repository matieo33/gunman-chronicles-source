# Progress

Updated 2026-12-23.

**Current milestone:** M0 (research) is done. Next is M1, the SDK spike. See [ROADMAP.md](ROADMAP.md).

| Area | Status |
|---|---|
| Environment audit | Done |
| Retail baseline and inventory | Done |
| SDK audit | Done: structure, completeness, provenance. Not rebuilt |
| Historical research | Done, except for the sources listed as unchecked in [RESEARCH.md](RESEARCH.md) |
| Branch recommendation | Made; to be confirmed by M1 |
| Source project, converters, game code | Not started |

## Development machine

| Item | State |
|---|---|
| Windows 10 Pro 19045 | OK |
| Git, Git LFS, Python 3.14, Node, FFmpeg | Installed. LFS is not needed so far |
| Visual Studio 2026 Build Tools | Only the v145 toolset. The SDK expects VS2013 (SP branch) or v143 (master) |
| Half-Life 2 with episodes | Installed, including Hammer, `vbsp`, `vvis`, `vrad`, `studiomdl`, `vtex` |
| Source SDK Base 2013 Singleplayer | **Not installed** |
| Visual C++ 6.0 | Not installed; only needed to rebuild the original DLLs |
| Crowbar, disassembler | Not installed or not found |
| Free space at the start | C: 10 GB, D: 88 GB, E: 37 GB |

## Log

- **2026-12-23:** Repository created. Retail installer unpacked and verified. Found that `gamedata/` contains a modified
  campaign. Inventory tools and first documentation written.
