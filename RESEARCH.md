# Research

Researched 2026-12-23. Evidence labels are defined in the [README](README.md#evidence-labels).

## 1. The game code reference

`sdk-decomps-gunman-chronicles/` is the project's specification for game logic.

- **Verified:** it is identical to [FWGS/sdk-decomps](https://github.com/FWGS/sdk-decomps), branch
  `gunman-chronicles`, commit `44166ef` (2026-11-26), ignoring line endings.
- **Verified:** the local `gunman.dll` and `client.dll` have the SHA-256 values FWGS lists for retail, and match the
  retail disc.
- **Reported:** that commit rebuilds both DLLs byte for byte with Visual C++ 6.0. We did not rebuild them (no VC6 here).
- The bundled `Runtime-DSP-HUD-Notes.md` mentions 49 differing client bytes. It dates from 2026-10-30 and is
  outdated; the client became identical on 2026-11-26.

**Provenance.** FWGS describes the repository as "LLM assisted decomps", reconstructed from the shipped binaries on
top of Valve's Half-Life SDK. We found no evidence of a release by the original developers. This does not weaken it as a
behavioural reference, but it matters in two ways:

- Names, comments and dead code are the reconstructors', not Rewolf's. The client contains 57 placeholder functions
  and one unused enum that were fitted to match the binary (documented by FWGS).
- The branch has no licence file, and its files carry Valve's SDK notice. We therefore do not republish it, and any
  code ported from it needs a licensing decision (see [ROADMAP.md](ROADMAP.md#open-decisions)).

It covers the two game DLLs only. Engine behaviour (`hw.dll`, `sw.dll`), the launcher and its menus are **not** in it.

## 2. Gunman Chronicles: Source, later Gunman Reloaded

One project under two names, never released.

| Date | Event | Source |
|---|---|---|
| 2006 | Started by a French modding studio; stalled for lack of members | [Steam group](https://steamcommunity.com/groups/gunman-reloaded) |
| Late 2009 to 2010 | Restarted by Nuclear Mind Studios with PhenXDesign's permission; old page archived | [ModDB, old page](https://www.moddb.com/mods/gunman-chronicles-source) |
| Jan 2011 | Website gunmansource.com opens (its DNS had failed by March 2015) | Steam group |
| Jul 2011 | Progress update with models by Deki Dobrosavljevic | [ModDB](https://www.moddb.com/mods/gunman-source) |
| Apr 2012 | Last article: Steam petition, interview with Herb Flower | ModDB |
| Jul 2015 | A comment says a video came out in June 2015 and the mod is alive | Steam group |

- **Goal:** "significantly improving and expanding" the original, so its design direction is the opposite of ours.
- **Files:** both ModDB pages list **0 files** (checked 2026-12-23). No source, maps or models were found.
- **Why it stopped:** no statement found. The 2012 update describes a break, a shortage of artists, animators and
  voice actors, and plans to redesign maps rather than keep the original scale.
- The URL in the project brief, `moddb.com/mods/gunman-reloaded`, returns 404. The live page is `/mods/gunman-source`.

**Useful to us:** Flower's advice to rebuild one favourite map first, which the roadmap follows as a vertical slice,
and his statement that textures were mostly photographed clay sculptures. Nothing technical is reusable.

**Not checked:** the Wayback Machine (blocked for the fetch tool used), the ModDB image and video galleries, YouTube,
Reddit, and direct contact with former members.

## 3. Gunman Chronicles recompilation

The brief's URL (`sp00nznet/gunman-recomp`) returns 404; the project is
[sp00nznet/gunman](https://github.com/sp00nznet/gunman). We read its documentation and `tools/`, but did not build or
run it.

- **Reported:** alpha and playable. `gunman.exe`, `vgui.dll`, `sw.dll`, `client.dll` and `gunman.dll` are lifted to C
  (21,990 functions).
- Generated code is not distributed; you produce it from your own disc.
- Its own code is MIT. The licence explicitly excludes the game, the engine and anything lifted from them.

| Question from the brief | Answer |
|---|---|
| Validate the reconstructed SDK? | Little to add: byte-identical rebuilding is stronger evidence than lifted code |
| Understand executable behaviour? | **Yes.** It covers the engine and launcher, which the SDK does not |
| Find missing functions? | Engine side only |
| Reference for undocumented systems? | **Yes:** menus, engine physics, sound, save files; it also offers scripted input and import tracing |
| Compare executable and code? | Yes, as an instrumentable build next to the untouched retail one |

**Decision:** a research and test instrument, never a dependency, and no lifted code in this repository. Its widescreen
and filtering additions make it unsuitable as the *visual* reference. We used its description of the installer format
for `verify_retail.py`.

## 4. Other projects

| Project | Relevance |
|---|---|
| [hammermaps/halflife-updated-gunman](https://github.com/hammermaps/halflife-updated-gunman) | Gunman logic on the updated Half-Life SDK, modern compilers. Active; not reviewed yet |
| [FreeGunman](https://github.com/eukara/freegunman) | Clean-room QuakeC version. Reported ISC licence, incomplete |
| [Xash3D FWGS](https://github.com/FWGS/xash3d-fwgs) | GoldSrc-compatible engine, useful for convenient running, not authoritative for engine behaviour |
| [GameChaos/goldsrctosource](https://github.com/GameChaos/goldsrctosource) | MIT converter, GoldSrc BSP to Source BSP or VMF. Unfinished; see [MAP_PORTING.md](MAP_PORTING.md) |
| [Internet Archive: prototypes](https://archive.org/details/gunman-chronicles-prototypes) | Reported prototype builds; not opened |

No other Source engine port was found.
