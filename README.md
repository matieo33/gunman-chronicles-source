# Gunman Chronicles: Source Engine port

A preservation project: the original *Gunman Chronicles* (Rewolf Software / Sierra, 2000), running on Valve's
Source engine. It is not a remaster or a reimagining. The original game is the specification, its executable is the
behavioural reference, and its quirks are kept.

**Status: the game is practically fully playable. A complete playthrough is still to come.** Every feature with its state is in
[STATUS.md](STATUS.md). To play, double-click `Gunman.exe` in the mod folder, with Steam running.

## Credits and legal notice

*Gunman Chronicles* was developed by Rewolf Software and published by Sierra On-Line. Half-Life, the Source engine, the
Source SDK and Steam belong to Valve Corporation. All names, trademarks, code and game content belong to their
respective owners.

This is an unofficial, non-commercial fan project, made for preservation, research and entertainment. It is not
affiliated with, endorsed by or sponsored by Valve, Rewolf Software, Sierra or any current rights holder. No money is
made with it and no ownership of the original work is claimed. No rights to third-party material are granted here. It is
provided "as is", without warranty of any kind. Source SDK code stays under Valve's non-commercial Source 1 SDK License. A rights holder who wants something changed or removed is asked to open
an issue.

Thanks to [FWGS/sdk-decomps](https://github.com/FWGS/sdk-decomps) for the reconstructed game code, and to
[sp00nznet/gunman](https://github.com/sp00nznet/gunman) for the facts about the retail installer's format.

## Build it yourself

Install [Git](https://git-scm.com), [Python](https://www.python.org) 3.12 or newer (with tcl/tk),
[PowerShell 7](https://aka.ms/powershell) and Visual Studio 2026 Build Tools with "Desktop development with C++" (which
brings the Windows SDK). Then, in a copy of this repository:

```powershell
python tools/release/build.py
```

It says what is missing, fetches the reconstructed game code and Valve's SDK, builds everything and puts the installer in
`build/release/GunmanChroniclesSource-Setup.zip`. A copy of the game is needed to install and play, not to build. The
chapter picture is game content and not in the repository, so your build shows a plain one.

The rest of this page is for working on the port, one step at a time.

## The installer

`python -I tools/release/package.py` puts together the public download, `build/release/GunmanChroniclesSource-Setup.zip`:
our built programs, the converters, a Python to run them and `Setup.bat`. Build the game, the shaders and `physbuild.exe`
first. The player needs their own game, Steam and the SDK Base with the `upcoming` beta; the installer warns when these
are missing (maps and subtitles need the SDK Base's tools; pressing Install again finishes them),
reads the game (a folder or the CD's `INSTALL.EXE`) and converts it into a new folder.

## Local layout

| Path | In Git | Content |
|---|---|---|
| `src/` | yes | The port's code |
| `tools/` | yes | Our tools |
| `captions/` | yes | The texts of the subtitles |
| `build/` | **no** | What the tools build and write; can be made again |
| `docs/data/` | yes | Generated metadata: names, counts, hashes. No game content |
| `original-retail/` | **no** | Clean unpack of the retail installer. **The reference for all conversion work** |
| `gamedata/` | **no** | The supplied game folder. Not pristine: see [GAME_INVENTORY.md](GAME_INVENTORY.md) |
| `sdk-decomps-gunman-chronicles/` | **no** | Game code reference: [FWGS/sdk-decomps](https://github.com/FWGS/sdk-decomps), branch `gunman-chronicles`, commit `44166ef` |

## Setup

Python 3.12 or newer, standard library only. From the repository root:

```powershell
git clone --branch gunman-chronicles https://github.com/FWGS/sdk-decomps.git sdk-decomps-gunman-chronicles
```

```powershell
python -I tools/inventory/verify_retail.py "<disc>/rewolf/install.exe" docs/data/retail_manifest.csv --extract=original-retail
```

```powershell
python -I tools/inventory/gunman_inventory.py original-retail/rewolf sdk-decomps-gunman-chronicles docs/data
```

The second command should report `3667 streams, 3639 files, 0 trailing bytes`.

## Building and testing the Source SDK

Needs the C++ tools of Visual Studio 2026, and Source SDK Base 2013 Singleplayer from Steam with the `upcoming` beta
selected (Properties, Game Versions & Betas). The first command clones and builds Valve's SDK; the second opens the
game and checks saves and level transitions.

```powershell
pwsh -File tools/sdk_spike/build_sdk.ps1 -Sdk C:\Dev\source-sdk-2013-sp
```

```powershell
pwsh -File tools/sdk_spike/test_save_transition.ps1 -Sdk C:\Dev\source-sdk-2013-sp
```

## Converting a map

The first command builds a small helper, once. The second writes the map and its textures into a Source mod folder.

```powershell
pwsh -File tools/convert/physics/build.ps1
```

```powershell
python -I tools/convert/bsp_to_source.py original-retail/rewolf city1a C:\Dev\gunman_test "C:\Program Files (x86)\Steam\steamapps\common\Source SDK Base 2013 Singleplayer\bin"
```

```powershell
python -I tools/convert/check_collision.py original-retail/rewolf/maps/CITY1A.bsp C:\Dev\gunman_test\maps\city1a.bsp 3000
```

Several maps can be converted at the same time.

## Converting models and sprites

Both commands convert everything, in a few seconds. How to check the result is in [MODEL_PORTING.md](MODEL_PORTING.md#checks).

```powershell
python -I tools/convert/model_to_source.py original-retail/rewolf C:\Dev\gunman_test
```

```powershell
python -I tools/convert/sprite_to_source.py original-retail/rewolf C:\Dev\gunman_test
```

Some model materials use our own shader. Build it into the same folder, or convert the models with `--no-shader`:

```powershell
pwsh -File tools/build/build_shaders.ps1 -Out C:\Dev\gunman_test
```

The game loads them at the start of each level. What it does with them is in the same document.

## Building the game

Needs the built SDK from above and the reconstructed SDK in `sdk-decomps-gunman-chronicles`. The first command builds the
original server code as `gunman_logic.dll`, the second the original client code as `gunman_client.dll` with its engine side
`gunman_clientengine.dll`, the third Source's own `server.dll` and `client.dll`, and copies all five.

```powershell
python -I tools/logic/build_logic.py
```

```powershell
python -I tools/client/build_client.py
```

```powershell
pwsh -File tools/build/build_game.ps1 -Out C:\Dev\gunman_test\bin
```

```powershell
python -I tools/convert/decals_to_source.py original-retail/rewolf C:\Dev\gunman_test
```

The command above converts signs, bullet holes and blood stains. The next one copies the original's sounds, texts, HUD and menu files and
`vgui.dll` into the mod, writes the original's standard keys, and puts the menu's
background in the place of Source's first picture. The last folder holds the music and the two films, which the
retail installer lacks; without it they stay away.

```powershell
python -I tools/convert/copy_data.py original-retail/rewolf C:\Dev\gunman_test gamedata/rewolf/media
```

The menu's readme page needs `readme.txt` from an installed game, in the mod's `original` folder. A mod that has been played keeps its old keys
until "Use defaults" is chosen in the options.

The texts of the subtitles are in `captions/english.txt`, an agreed exception to "nothing of the game in Git". It is edited by hand; afterwards:

```powershell
python -I tools/convert/captions.py captions/english.txt original-retail/rewolf C:\Dev\gunman_test
```

The New Game page of Source's menu has one chapter, the beginning of the game. Its picture is a screenshot; how it was taken stands at the top of the script.

```powershell
python -I tools/convert/chapter.py build/ship/chapter1.tga C:\Dev\gunman_test
```

`Gunman.exe` in the mod folder asks for the few things that can differ from the original, keeps the answers in `launch.ini` and starts
the game. `build_game.ps1` builds it; alone: `tools/launcher/build.ps1`.

To have the game in Steam's library, run this and restart Steam. It links the folder into `steamapps\sourcemods` and draws pictures for the
game's page into the folder's `steam` folder; Steam takes those by hand ("Set custom artwork" and its neighbours in the right-click menu).

```powershell
pwsh -File tools/build/steam.ps1
```

For testing there is `play.bat`, with console and cheats: films, then the main menu. `play.bat city2b` starts at a map, `play.bat list` shows them all. Steam has to be running. The building
script copies it into the mod folder; from another place it uses `C:\Dev\gunman_test`. The mod folder can be copied or moved as a whole.
`gunman_caption <folder/file.wav>` shows the subtitles of a sound, `!name` those of a sentence.

This looks for files that the port lacks and the original has:

```powershell
python -I tools/convert/check_assets.py
```

In the game, with `sv_cheats 1`: `gunman_ents [text]` lists the entities of the original code and says which are shown elsewhere than they are, and `gunman <command>` gives it
a console command, for example `gunman give weapon_shotgun`; `gunman_setpos x y z` moves the player (`setpos` does not); `gunman_fire <name>` sets off everything with that
target name. For pictures of a loading screen, `gunman_loadingshot <n>` before the load writes `screenshots/loading<n>.tga`; `gunman_dolls` lists the joints of all ragdolls.
The original reads `sv_cheats` when a map starts: set it before `map`, as `play.bat` does, or `impulse 101` and `give` do nothing. `noclip`, `god`, `notarget` and `kill` work as usual.

### Checking the game code without the game

The runner plays every map through our engine layer twice, with our build of the code and with the retail DLL, and compares
the logs. Mode `walk` goes through given triggers and level changes, to follow a route. The modes are described at the top of `tools/logic/runner/runner.cpp`.

```powershell
pwsh -File tools/logic/runner/build.ps1
```

```powershell
python -I tools/logic/runner/run_all.py touch change save
```

### Running the game without a window

`tools/ingame/hidden.py` lets a script play: it starts the game on a Windows desktop nobody sees, gives it console commands and reads what the
console prints. How to use it stands at its top.

### Checking the HUD without the game

Runs server and client code together and writes pictures of the HUD and the effects. Give it our `gunman_client.dll` or the retail `client.dll`;
the script commands are described at the top of `tools/client/harness/hudtest.cpp`.

```powershell
pwsh -File tools/client/harness/build.ps1
```

### Checking the main menu without the game

Draws the menu into pictures and compares them with photographs of the original. The commands are described at the top of
`tools/client/menutest/menutest.cpp`. In the game, `gunman_menu <x> <y>` clicks at a place of the 640 x 480 picture, and the start
option `-sourcemenu` brings back Source's own menu.

```powershell
pwsh -File tools/client/menutest/build.ps1
```

### Comparing movement with the retail game

```powershell
pwsh -File tools/movement/build.ps1
```

```powershell
python -I tools/movement/make_test.py original-retail/rewolf/maps/CITY1A.bsp C:\Dev\gunman_test\city1a.mt
```

```powershell
build\reference.exe C:\Dev\gunman_original original-retail/rewolf/maps/CITY1A.bsp C:\Dev\gunman_test\city1a.mt build\city1a.log
```

Then play the same input through our engine layer and compare:

```powershell
build\runner.exe build\gunman_logic.dll original-retail city1a build\city1a.play play C:\Dev\gunman_test\city1a.mt
```

```powershell
python -I tools/movement/compare.py C:\Dev\gunman_test\city1a.mt build\city1a.log build\city1a.play.txt
```

## Documents

- [STATUS.md](STATUS.md): **every feature: missing, built, checked or confirmed, where to test it, known bugs**
- [CLAUDE.md](CLAUDE.md): rules for AI agents that work here
- [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md): branch decision, architecture, GoldSrc versus Source
- [MAP_PORTING.md](MAP_PORTING.md), [MODEL_PORTING.md](MODEL_PORTING.md): maps, models and sprites
- [WEAPONS.md](WEAPONS.md), [AI_REFERENCE.md](AI_REFERENCE.md), [docs/data/entities.csv](docs/data/entities.csv): weapons, monsters, entities
- [GAME_INVENTORY.md](GAME_INVENTORY.md): files, formats, how the supplied copy differs from retail
- [TESTING.md](TESTING.md), [ROADMAP.md](ROADMAP.md)

## Development machine

| Item | State |
|---|---|
| Windows 10 Pro 19045; Git, Git LFS, Python 3.14, Node, FFmpeg | Installed |
| Visual Studio 2026 Build Tools | Only the v145 toolset; builds the SP branch through [tools/sdk_spike](tools/sdk_spike) |
| Half-Life 2 with episodes | Installed, including Hammer, `vbsp`, `vvis`, `vrad`, `studiomdl`, `vtex` |
| Source SDK Base 2013 Singleplayer | On C:, `upcoming` beta, build 397216 |
| Valve's SDK source | `C:\Dev\source-sdk-2013-sp`, commit `77567eb` |
| WinDbg | `cdbX86.exe` debugs the 32-bit game |
| The port, playable | `C:\Dev\gunman_test` (not in Git), started by its `Gunman.exe` |
| Original, playable copy | `C:\Dev\gunman_original` (not in Git) |
| Speech recogniser for the subtitles | `C:\Dev\tools\speech` (faster-whisper). It runs on the processor: the graphics card gets too hot |

### Evidence labels

| Label | Meaning |
|---|---|
| **Verified** | Checked here, against files or tool output |
| **Code** | Read in the reconstructed game code |
| **Reported** | Stated by a third party, not checked here |
| **Hypothesis** | Our expectation, untested |
| **Open** | Unknown |
