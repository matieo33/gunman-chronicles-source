# Building the port

You only need this to work on the port. To play, follow the [README](../README.md).

## The short way

Install [Git](https://git-scm.com), [Python](https://www.python.org) 3.12 or newer (with tcl/tk),
[PowerShell 7](https://aka.ms/powershell) and Visual Studio 2026 Build Tools with "Desktop development with C++" (which
brings the Windows SDK). Then, in a copy of this repository:

```powershell
python tools/release/build.py
```

It says what is missing, fetches the reconstructed game code and Valve's SDK, builds everything and puts the installer in
`build/release/GunmanChroniclesSource-Setup.zip`. The first run needs about 1.5 GB of disk. You need a copy of the game to
install and play, not to build. The chapter picture is a screenshot of the game and not in the repository, so your build
shows a plain one.

The rest of this page does the same one step at a time. Run all commands from the root of the repository.

## Folders

| Path | In Git | Content |
|---|---|---|
| `src/` | yes | The port's code |
| `tools/` | yes | Converters, build scripts, installer, tests |
| `captions/` | yes | The texts of the subtitles |
| `docs/data/` | yes | Lists made from the original game: names, counts, hashes. The installer uses `retail_manifest.csv` |
| `build/` | no | What the tools build and write |
| `original-retail/` | no | The game, unpacked from the CD's installer |
| `sdk-decomps-gunman-chronicles/` | no | [FWGS/sdk-decomps](https://github.com/FWGS/sdk-decomps), branch `gunman-chronicles`, commit `44166ef` |

Game files, original or converted, don't belong in Git. `.gitignore` keeps them out.

The commands below use `C:\Dev\source-sdk-2013-sp` for Valve's SDK and `C:\Dev\gunman_test` for the mod folder, which are
also the defaults of most scripts (`package.py` and `play.bat` have others). Other folders work if you pass them.

This builds the port as it is since Beta 1.3. The one before is on the branch `old-port`, with its own copy of this page.

## Setup

```powershell
git clone --branch gunman-chronicles https://github.com/FWGS/sdk-decomps.git sdk-decomps-gunman-chronicles
```

```powershell
python -I tools/inventory/verify_retail.py "<disc>/rewolf/install.exe" docs/data/retail_manifest.csv --extract=original-retail
```

This should report `3667 streams, 3639 files, 0 trailing bytes`. The lists in `docs/data` can be made again with:

```powershell
python -I tools/inventory/gunman_inventory.py original-retail/rewolf sdk-decomps-gunman-chronicles docs/data
```

## The Source SDK

Needs the C++ tools of Visual Studio 2026, and Source SDK Base 2013 Singleplayer from Steam with the `upcoming` beta
selected (Properties, Game Versions & Betas). The first command clones and builds Valve's SDK; the second opens the
game and checks saves and level changes.

```powershell
pwsh -File tools/sdk_spike/build_sdk.ps1 -Sdk C:\Dev\source-sdk-2013-sp
```

```powershell
pwsh -File tools/sdk_spike/test_save_transition.ps1 -Sdk C:\Dev\source-sdk-2013-sp
```

## The game

The first command builds the original server code as `gunman_logic.dll`, the second the original client code as
`gunman_client.dll` with its engine side `gunman_clientengine.dll`. The third builds Source's own `server.dll` and
`client.dll` and copies all five. It also applies the port's changes to Valve's files, so don't edit the SDK copy by hand;
new source files go into the lists in that script.

```powershell
python -I tools/logic/build_logic.py
```

```powershell
python -I tools/client/build_client.py
```

```powershell
pwsh -File tools/build/build_game.ps1 -Out C:\Dev\gunman_test\bin
```

Some model materials use a shader of the port. Build it into the same folder, or convert the models with `--no-shader`:

```powershell
pwsh -File tools/build/build_shaders.ps1 -Out C:\Dev\gunman_test
```

`build_game.ps1` also builds the launcher, `Gunman.exe`; alone: `tools/launcher/build.ps1`. It keeps its choices in
`launch.ini`.

## Converting the game's files

**Maps.** The first command builds a small helper, once. The second writes what all maps share; it needs `scripts/propdata.txt` of Valve's empty mod
(`game/mod_hl2` of the SDK) in the mod folder. The third writes a map, `maps/city1a_native.bsp`, and its textures. Several maps can be converted at the same time, after the second command.

```powershell
pwsh -File tools/convert/physics/build.ps1
```

```powershell
python -I tools/convert/native_map.py --data C:\Dev\gunman_test
```

```powershell
python -I tools/convert/native_map.py original-retail/rewolf city1a C:\Dev\gunman_test "C:\Program Files (x86)\Steam\steamapps\common\Source SDK Base 2013 Singleplayer\bin"
```

For comparisons, a map of the [old port](OLD_PORT_STATUS.md), which can lie in the same folder, and the check of its collision:

```powershell
python -I tools/convert/bsp_to_source.py original-retail/rewolf city1a C:\Dev\gunman_test "C:\Program Files (x86)\Steam\steamapps\common\Source SDK Base 2013 Singleplayer\bin"
```

```powershell
python -I tools/convert/check_collision.py original-retail/rewolf/maps/CITY1A.bsp C:\Dev\gunman_test\maps\city1a.bsp 3000
```

**Models, sprites and decals.** Each command converts all of them. How to check the result is in
[MODEL_PORTING.md](MODEL_PORTING.md#checks).

```powershell
python -I tools/convert/model_to_source.py original-retail/rewolf C:\Dev\gunman_test
```

```powershell
python -I tools/convert/sprite_to_source.py original-retail/rewolf C:\Dev\gunman_test
```

```powershell
python -I tools/convert/decals_to_source.py original-retail/rewolf C:\Dev\gunman_test
```

**Sounds, texts, HUD and menu files.** This also copies `vgui.dll` and writes the standard keys: the original's, except
for what `MODERN` and `MOUSE` in the script change. The last folder
holds the music and the two films, which the CD's installer lacks; leave it out and the game runs without them. The menu's
readme page needs `readme.txt` from an installed game, in the mod's `original` folder.

```powershell
python -I tools/convert/copy_data.py original-retail/rewolf C:\Dev\gunman_test <folder with music and films>
```

**Subtitles.** The texts are in `captions/english.txt` and are edited by hand. After a change:

```powershell
python -I tools/convert/captions.py captions/english.txt original-retail/rewolf C:\Dev\gunman_test
```

**Chapter picture** for the New Game page of Source's menu, from any 16:9 screenshot:

```powershell
python -I tools/convert/chapter.py build/ship/chapter1.tga C:\Dev\gunman_test
```

This lists files that the port lacks and the original has:

```powershell
python -I tools/convert/check_assets.py
```

## Steam library and installer

This links the mod folder into `steamapps\sourcemods` and draws pictures for the game's page into the folder's `steam`
folder. Restart Steam afterwards. The pictures have to be set by hand ("Set custom artwork" in the right-click menu).

```powershell
pwsh -File tools/build/steam.ps1
```

With the game, the shaders and `physbuild.exe` built, this puts the installer together. It takes our programs from the mod folder; without the options it looks in
`C:\Dev\gunman_native` and `C:\Dev\source-sdk-native`:

```powershell
python -I tools/release/package.py --mod C:\Dev\gunman_test --sdk C:\Dev\source-sdk-2013-sp
```

## Testing in the game

`play.bat` starts the game with console and cheats. `play.bat city2b` starts at a map (`city2b_native`), `play.bat list` shows them all. The
build script copies it into the mod folder.

The original reads `sv_cheats` when a map starts, so set it before `map`, as `play.bat` does, or `impulse 101` and `give` do
nothing. `noclip`, `god`, `notarget` and `kill` work as usual. The commands for native maps are in [NATIVE_TRIAL.md](NATIVE_TRIAL.md). The port also adds these; the first four only do
something on maps of the old port:

| Command | What it does |
|---|---|
| `gunman <command>` | Gives the original code a console command, for example `gunman give weapon_shotgun` |
| `gunman_ents [text]` | Lists the original's entities, and says which are shown elsewhere than they are |
| `gunman_setpos x y z` | Moves the player (`setpos` does not) |
| `gunman_fire <name>` | Sets off everything with that target name |
| `gunman_caption <folder/file.wav>` | Shows the subtitles of a sound; `!name` those of a sentence |
| `gunman_menu <x> <y>` | Clicks at a place of the 640 x 480 menu |
| `gunman_loadingshot <n>` | Before a load: writes `screenshots/loading<n>.tga` |
| `gunman_dolls` | Lists the joints of all ragdolls |

The start option `-sourcemenu` brings back Source's own menu.

## Recording and replaying

Source's own recording works, with a free camera for pictures. `record <name>` and `stop` in the console make `<name>.dem` in
the game folder, `playdemo <name>` plays it.

| Command | What it does |
|---|---|
| `cl_demoviewoverride 0.5` | Free camera: movement keys and mouse. The number is the speed, 0 goes back to the player's view |
| `demo_togglepause`, `demo_timescale 0.2` | Pause, slow motion |
| `cl_drawhud 0; r_drawviewmodel 0` | Hides the HUD and the weapon |
| `startmovie <name> jpg`, `endmovie` | Saves every frame as a picture. `jpeg` and `screenshot` write nothing during a replay |

A recording only plays in a folder with the same name as the one it was made in. In a freshly started game the HUD of a replay
stays empty until its values change.

## Testing without the game

**Game code.** The runner plays every map through the engine layer twice, with the port's build of the code and with the
retail DLL, and compares the logs. Run it after every change to the engine layer. The modes are described at the top of
`tools/logic/runner/runner.cpp`.

```powershell
pwsh -File tools/logic/runner/build.ps1
```

```powershell
python -I tools/logic/runner/run_all.py touch change save
```

**HUD and effects.** Runs server and client code together and writes pictures. Give it `gunman_client.dll` or the retail
`client.dll`; the script commands are at the top of `tools/client/harness/hudtest.cpp`.

```powershell
pwsh -File tools/client/harness/build.ps1
```

**Main menu.** Draws the menu into pictures and compares them with photographs of the original. The commands are at the
top of `tools/client/menutest/menutest.cpp`.

```powershell
pwsh -File tools/client/menutest/build.ps1
```

**Movement.** Records input played through the retail client, plays the same through the engine layer, and compares.
`C:\Dev\gunman_original` is an installed copy of the original.

```powershell
pwsh -File tools/movement/build.ps1
```

If this checkout lacks the reconstructed code, add `-Original <its folder>`.

```powershell
python -I tools/movement/make_test.py original-retail/rewolf/maps/CITY1A.bsp C:\Dev\gunman_test\city1a.mt
```

```powershell
build\reference.exe C:\Dev\gunman_original original-retail/rewolf/maps/CITY1A.bsp C:\Dev\gunman_test\city1a.mt build\city1a.log
```

```powershell
build\runner.exe build\gunman_logic.dll original-retail city1a build\city1a.play play C:\Dev\gunman_test\city1a.mt
```

```powershell
python -I tools/movement/compare.py C:\Dev\gunman_test\city1a.mt build\city1a.log build\city1a.play.txt
```

**The game without a window.** `tools/ingame/hidden.py` lets a script play: it starts the game on a Windows desktop nobody
sees, gives it console commands and reads the console. How to use it is described at its top.

### Testing the native maps

```
python -I tools/ingame/native_test.py C:\Dev\gunman_native C:\Dev\gunman_native_t1 C:\Dev\gunman_native_t2 C:\Dev\gunman_native_t3
```

The first folder is the mod with the new build and maps, the others are copies of it that the test plays in, all at once, one for each map. It takes about a minute and shows no
window. It needs `build\reference.exe` and `build\runner.exe` (above), `build\gunman_logic.dll` and `original-retail/`; `--main` names the checkout that has them,
`--original` the installed original. It also needs two maps with water, `mayan6` and `rust6c`. The console commands that do the work are in `gn_test.cpp`: `gunman_native_move`, `_shots`, `_tables`, `_relations`, `_pickups`, `_suit` and `_bursts`. `gunman_native_where` also
says what the player is stuck in.

```
python -I tools/ingame/logic_test.py C:\Dev\gunman_native C:\Dev\gunman_native_t1 C:\Dev\gunman_native_t2
```

plays a test map of paths, trains, triggers, spawners, explosions and lights, and one with a chopper, with the original code and with the native code and compares
them. It takes about 90 seconds, needs the same files and also has `--main`. The runner has to be built from this checkout, because of its modes `watch` and `outline`; without the reconstructed code in
it: `pwsh -File tools/logic/runner/build.ps1 -Original <its folder>`.

```
python -I tools/ingame/fight_test.py C:\Dev\gunman_native C:\Dev\gunman_native_t1 C:\Dev\gunman_native_t2
```

compares fights the same way: where shots meet the player, and the attacks of 21 kinds of monsters. It shares its cases
among the copies, which takes seven to nine minutes with four. `--only rl` plays some of them, by their letters (`--help`).

```
python -I tools/ingame/weapon_test.py C:\Dev\gunman_native C:\Dev\gunman_native_t1 C:\Dev\gunman_native_t2 C:\Dev\gunman_native_t3 C:\Dev\gunman_native_t4
```

compares the weapons: the runner (mode `arsenal`) and the game (`gunman_native_play`) press the same buttons at the same ticks. It shares its 44 parts among the copies, which takes
about 70 seconds with four. `--only <part>` plays some of them, `--show` prints both sides, `--judge` looks at the last run again. Tests that use the same
copy cannot run at once. A schedule may also say `use <classname>` (the
player uses the first one, for example to get into the tank) and `view <pitch> <yaw>`.

For subtitles the native mod needs a folder `resource`, filled with `captions.py` as [above](#the-game).

After converting, make the monsters' networks of paths, or Source does it at the first start of each map and monsters stand still for a second:

```
python -I tools/ingame/node_graphs.py C:\Dev\gunman_native C:\Dev\gunman_native_t1 C:\Dev\gunman_native_t2 C:\Dev\gunman_native_t3 C:\Dev\gunman_native_t4 --check
```

It only does the maps whose network is missing or older than the map, in hidden windows of the test copies, so not beside a test. `--check` starts each map again to see that Source takes the file.

To try a map that is not complete yet, convert it with `native_map.py ... --incomplete`; it then lists as `LOST` what is missing.
