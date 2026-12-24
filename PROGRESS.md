# Progress

Updated 2026-12-24.

The diary of the project and the state of the development machine. The state of each feature is in [STATUS.md](STATUS.md), the
milestones in [ROADMAP.md](ROADMAP.md).

**Where it stands:** everything up to M10 and M12 is built. Next is playing the whole campaign (M11, M13).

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
| The port, playable | `C:\Dev\gunman_test` (not in Git), started by its `Gunman.exe` |
| Original, playable copy | `C:\Dev\gunman_original` (not in Git) |
| Speech recogniser for the subtitles | `C:\Dev\tools\speech` (faster-whisper). It runs on the processor: the graphics card gets too hot |
| Crowbar, disassembler | Not installed or not found; Crowbar is not needed |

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
- **2026-12-23:** [CLAUDE.md](CLAUDE.md) and [STATUS.md](STATUS.md) added, so that every agent starts from the same rules and the same list.
- **2026-12-23:** Own shader for chrome, flat shading and the glow shell. It needs a new build step and newly converted models. Reasons and
  results in [MODEL_PORTING.md](MODEL_PORTING.md#chrome-flat-shading-and-the-glow-shell).
- **2026-12-23:** The owner's first test (`city2a`, `city2b`). Fixed: view height and field of view, stuttering monsters, the soldier
  crawling back, overlapping texts, HL2's node graph message. Most of it was something `hw.dll` does and our layer did not, which the
  comparison of the two DLLs cannot show. What remained was the HUD. Results in [TESTING.md](TESTING.md).
- **2026-12-23:** HUD, weapon selection, customization menu and the weapon in the hand. The original client code runs as its own DLL, as
  the server code does. Reasons in [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#decision-run-the-original-client-code-too).
  Merged into `main` with the owner's word.
- **2026-12-23:** The owner's second test. Fixed: weapon through walls, `impulse 101`, see-through and bright enemies, the words of the
  customization menus; the flashlight was added. Two findings are the original's own behaviour. What is left of them are the effects
  (flashes, tracers, explosions), which are not there yet. List in [STATUS.md](STATUS.md#known-bugs-and-open-differences).
- **2026-12-23:** Effects: flashes, shells, tracers, beams, explosions, smoke, blood, decals and moving lights. The original client code
  decides, the part of `hw.dll` was written after its disassembly. Results in [TESTING.md](TESTING.md), differences in
  [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#decision-run-the-original-client-code-too) and [MAP_PORTING.md](MAP_PORTING.md#decals).
- **2026-12-24:** Hitboxes. A shot now meets the boxes on a model's bones, so head shots and damage by body part work. For the first time
  the engine layer was compared with the retail engine itself: `hw.dll` is loaded without being started and its trace function called.
  Results in [TESTING.md](TESTING.md).
- **2026-12-24:** Glow shell, "explode" effect, music and the original's main menu. The menu is redrawn after the machine code of `gunman.exe` and
  compared with photographs of it. Reasons and limits in [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#decision-draw-the-main-menu-ourselves),
  results in [TESTING.md](TESTING.md).
- **2026-12-24:** The owner's third test. Fixed: sound in the menu and after changing the audio settings, the kick when shooting, the beam gun's width,
  shots hanging before the eyes, actors hanging in the air after a script. The HUD that stays away is the original's own behaviour when
  the game is started in the middle. By the owner's wish the menu fills a wide screen, and `play.bat` starts with the films and the menu.
- **2026-12-24:** Two faults of the last change fixed at once: a crash when switching away from the full-screen menu, and the view turning to level by itself.
- **2026-12-24:** The owner's fourth test. Fixed: boxes that cannot be pushed, mouths, the flashlight and with it all moving lights on walls, seeing through
  near walls, HL2's health display. Right as they were: ammunition and the charged shot's kick. Two new modes of the runner, `push` and `ammo`.
- **2026-12-24:** Water: only the surface, drawn twice as in the original, and see-through walls mix their colours as the original does. On see-through
  entities Source ignores the flag for "do not draw", so the material has to say it.
- **2026-12-24:** Waves. The client now draws all liquids itself with the original's formula, so the doubled faces of the step before are gone again.
- **2026-12-24:** The fog under water, with the original's colours and distances.
- **2026-12-24:** The original's option pages and loading screens, and a launcher with the choice between them and Source's, and between the original's death animations and
  ragdolls. The crash when closing the game during a film is fixed. Multiplayer is put aside. Reasons in [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#decision-a-launcher-for-what-is-not-original).
- **2026-12-24:** The owner's findings on the launcher and the menus (bugs 40 to 43), the game folder can lie anywhere with all its settings, and subtitles in the manner
  of HL2. Reasons in [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#decision-subtitles-by-sources-own-system).
- **2026-12-24:** Texts for all voices, closed captions as a second choice in the launcher, and a tool that compares the port's files with the original's.
- **2026-12-24:** Clean-up: outdated statements removed from the documents, old test output deleted.
- **2026-12-24:** The game in Steam's library under the name "Gunman Chronicles: Source", with the original's icon; started there it still shows the launcher.
- **2026-12-24:** The owner's last two points: fire at the muzzle of the weapon in the hand, and one chapter on the New Game page of Source's menu. On the way a crash of
  Valve's captions was found and fixed. The pistol's shots were compared with pictures of the running original.
- **2026-12-24:** The crash landing (bugs 47, 48). Found by reading the running original's memory during the level change. The freeze was in our engine layer, not in the
  game code. A saved game made in `west1` before this fix keeps the player held.
- **2026-12-24:** Read our own code for faults and fixed three: saving while dead, cheats out of step (bugs 50, 51), and `build_game.ps1`
  installing old DLLs of the original code and the client engine when their source had changed.
- **2026-12-24:** Built the installer for a public download (`tools/release/`), not published. The owner decided to ship it with
  the DLLs, the subtitles and the chapter picture, knowing that the reconstructed code has no licence.
