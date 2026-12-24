# Testing

A feature is faithful when it *matches a measurement of the original*, not when it works.

## References, in order

1. The retail game from the disc: `original-retail/gunman.exe`. Authoritative for everything.
2. The reconstructed code: exact game-logic values and order of operations.
3. The recompilation ([sp00nznet/gunman](https://github.com/sp00nznet/gunman)): instrumentable runs. Not for visuals.
4. Xash3D: convenience only. Never cite it for engine behaviour.

Record the version, map, difficulty and frame rate with every measurement. The original's behaviour can depend on frame
rate, so use its `fps_max` default of 72.

## Procedure

1. Write the test and the expected value, with its source (code line or measurement).
2. Run it in the original, then in the port.
3. Record both. Mark it **match**, **accepted deviation** (with the reason) or **open**.

## Measurements

Many are done by the runner or in photographs, see the results below. Open: projectiles, AI and sounds against the *running* original.

| Area | Measure | Expected (code or engine defaults) |
|---|---|---|
| Movement | Run speed, acceleration, stopping distance, step height | 320 maximum, 18-unit step |
| Jumping | Apex, air time | Launch speed `sqrt(2 * 800 * 45)` = 268.3 units/s |
| Falling | Damage by height | Safe to 580, fatal at 1024 units/s |
| Weapons | Shots per 10 s, spread, damage per range, ammo use | [WEAPONS.md](WEAPONS.md) |
| Projectiles | Position per frame, bounce, fuse | Code |
| AI | Time to notice, attack interval, path taken | Code |
| Animation | Length and event times | `docs/data/sequences.csv` |
| Maps | Screenshots at fixed cameras, collision probes | Original |
| Triggers | Order and time of fired targets | Code |
| Transitions | Position offset, carried entities, state on return | Original |
| Saves | Save and load during scripts, combat and tank driving | Original |

## Results

| Date | Test | Result |
|---|---|---|
| 2026-12-23 | Retail unpack against its manifest | 3,639 of 3,639 files identical |
| 2026-12-23 | Local DLLs against retail hashes | Both identical |
| 2026-12-23 | Parse all retail maps, models, sprites, WAVs, WADs | No errors |
| 2026-12-23 | `city1a`: 10,000 standing-player moves traced by Source against GoldSrc's algorithm | All agree within half a unit |
| 2026-12-23 | `city1a`: 10,000 point traces, same method | 9,999 agree; one grazing trace misses in Source. **Open** |
| 2026-12-23 | `city1a`: colour at 289 points in 4 views, original against Source | Median difference 2 of 255. A fifth view differs where the original hides distant rock behind its sky |
| 2026-12-23 | `city1a`, `mayan1`, `rust1`, `west1`, `rebar2a`, `end2`: solid or empty at 3,000 random points each | All agree (file check, not in the engine) |
| 2026-12-23 | All 72 retail maps converted: collision trees, and solid or empty at 1,000 points each | Trees identical, 72,000 of 72,000 points agree (file check) |
| 2026-12-23 | Player movement through our engine layer: our build against the retail server DLL, 200 runs on 5 maps | All 200 match on every tick; largest difference 0.0021 units |
| 2026-12-23 | Map logic of all 72 maps: our build against the retail server DLL | See below |
| 2026-12-23 | 282 arrivals through level changes, offline | Player lands exactly on the offset of the landmark in 281; `rebar2k` to `rebar2e` is 1 unit off. **Open** |
| 2026-12-23 | First start in the Source game: `city1a`, saving, loading, `rust1` | Ran without a crash; the opening train carries the player, goes on after loading, and leads into `city1b` |
| 2026-12-23 | All 300 models and 262 sprites converted: every stored value and pixel against the original | No differences (file check); details in [MODEL_PORTING.md](MODEL_PORTING.md#checks) |
| 2026-12-23 | Bone poses of all models at 419,523 samples, with the game's version of Valve's bone code | All within 0.01 units (offline, not in the game) |
| 2026-12-23 | All models opened in Valve's model viewer | 299 of 300 load; the empty `null.mdl` does not |
| 2026-12-23 | Models and sprites in the game: short launches of `city2a`, `rust1`, `west1` | No crash. Soldiers, monsters, crates and glow sprites appear and move, as bright as their surroundings by eye. **Not** compared with the original |
| 2026-12-23 | Light on a model at each placed entity of all 72 maps, offline | Runs, all values in range. Says nothing about whether they are right |
| 2026-12-23 | Shader for chrome, flat shading and glow shell: 11 pictures from Valve's viewer against pictures calculated from the original's rules (`check_shader.py`) | Mean difference at most 2.6 of 255. **Not** run in the game, **not** compared with the original's picture |
| 2026-12-23 | All 300 models converted again with the data for the shader | No differences (file check). All 299 with something to draw are drawn in Valve's viewer |
| 2026-12-23 | **Owner** plays `city2a` and `city2b` | Mostly fine. Bugs 6 to 11 in [STATUS.md](STATUS.md#known-bugs-and-open-differences) |
| 2026-12-23 | Bone and attachment positions for the server against the reference in `pose_check.cpp`: 295 models, 186,510 bones, 8,040 attachments | All within 0.0006 units (offline) |
| 2026-12-23 | `city2b` in the runner (`fire changerer,mss4 trooper1`), our DLL and the retail one | The soldier crawls from y -688 to -759, past the wall, and runs on to his next mark. The knife breaks four of four objects after `weapon_fists`, and does nothing before |
| 2026-12-23 | Short launches of `city2a`, `rust1` (before) and `city2b` (after) | Eyes 57 units above the floor before, 64.0 after; field of view 75 before, 90 after; view bob within 1.3 units; no message about node graphs |
| 2026-12-23 | Speed of a running soldier in `city2b` from frame to frame | Before: still for 0.1 s, then 26 units at once. After: half of the frames at 263 units a second, 95 % at or below 272. With Source's smoothing instead: up to 338 |
| 2026-12-23 | HUD offline: our build of the client code against the retail `client.dll`, on `city2b`, 640x480 and 1024x768. Picking up, choosing and swinging the knife; all weapons, menu, customization menu, firing | Logs and pictures identical |
| 2026-12-23 | Runner again after the messages (`touch`, `change`, `save`) | Same numbers as in the table below |
| 2026-12-23 | Short launches of `city2b`, `hud_autoswitch 0`: with the gauss pistol in the hand the knife is given, chosen with the key `1` and an attack, and swung | Health, menu, knife and swing on screen. The attack was a command, not a mouse click. The knife was given by command, **not** picked up in the map |
| 2026-12-23 | Short launches of `city2b`: `impulse 101`, weapon choice by key and wheel command, customization menu, save and load, screen 1024x768 to 1280x720, then `city3a` | HUD, ammunition and crosshair right after each step. Once an exit with code 1 (bug 12), four repeats without. **Not** compared with the original on screen |
| 2026-12-23 | `play.bat`: map as argument, Enter, `list`, `menu`, a wrong name, a game already running | Starts `city2b`, `city1a` and the main menu; refuses the last two with a message |
| 2026-12-23 | **Owner** plays `city1a`, `city2a`, `rebar2a`, tank and weapons | Movement, `city1a` and tank largely fine. Bugs 13 to 21 in [STATUS.md](STATUS.md#known-bugs-and-open-differences) |
| 2026-12-23 | Six weapons fired at a bandit offline (`hunt` in `hudtest`), our server DLL and the retail one | Same damage at the same ticks. The fists were out of reach and the DML grenades were not thrown: not tested |
| 2026-12-23 | Shotgun menu offline: from `impulse 101` and picked up in `rust1`, `west1`, `rebar2a`; four screen sizes | Pictures identical to the retail DLLs. That is why the missing text file only showed in the game |
| 2026-12-23 | `rebar2a` with `fire chag`, and `city2a`, with our DLLs and the retail ones | The bandit bursts at tick 200 at the same place; the HUD is switched at the same ticks |
| 2026-12-23 | Short launches of `rebar2a`, `rust1`, `city1b` with commands from outside | `impulse 101` works, also typed with the console open; shotgun menu with its words; three bandits solid and as bright as the room; the gunman of `city1b` tumbles; the shotgun stays in front of a wall at touching distance (a dark place) |
| 2026-12-23 | Flashlight on a dark wall of `rust1`, `mat_fullbright 2` | 13 without, 91 with it at the brightest point; the original's sum gives 93. Only that point was measured, **not** compared with the original on screen |
| 2026-12-23 | After these changes: runner `touch`, `change`, `save` on 72 maps; HUD of `city2b` at two sizes against the retail `client.dll` | Same numbers as in the table below; pictures identical |
| 2026-12-23 | Effects offline: four scripts (temporary effects; pistol, shotgun and minigun; beams, rings, trail; smoke, blood, splinters) on `west1`, the last also on `west5b`, with our client DLL and the retail one | Same drawing lists, lights and sounds except one rounding digit in 70,130 lines of the weapon script; its shotgun and minigun pictures differ in a few places, the other pictures of `west1` are identical. Both sides use our engine layer, so its own mistakes stay hidden |
| 2026-12-23 | Runner `touch`, `change`, `save` on 72 maps with the effects in the engine layer | All ran to the end; 52, 63 and 62 with the same log, as before |
| 2026-12-23 | Short launches with pictures: `west1`, `rust1`, `city2a`, `west6d`, `city3a`, `west5b`, `end1`, `rebar2a` | Seen: shells, sparks, flashes of distant gunmen, rockets, explosions, exploding crates with splinters, blood and its stains, map decals (also after loading a save), all three weapons of the tank, beam gun, chemical gun, level change from `west1` to `west2`. An explosion lights floor and creatures; the brightness was not compared with the original. Not looked at: grenades (none was thrown), beams of maps |
| 2026-12-23 | Texture scale of 370,835 faces in 72 maps, for the size of decals | 81% have one unit per pixel, where the size of our decals is right |
| 2026-12-23 | **Owner**: beam gun | Works; the trigger has to be held |
| 2026-12-24 | Hitboxes against the trace function of the retail `hw.dll` (runner, `hits`): 166 models of 72 maps in random poses, 2,964,000 shots, 1,816,809 of them hits | 30 differ in what is hit. The 20 of them that were read graze an edge or meet two boxes at the same distance. All others within 0.04 units |
| 2026-12-24 | One pistol shot at each hit group of one monster of each kind per map (runner, `shoot`), our DLL and the retail one, easy: 633 shots, 32 kinds | Same damage, but for one shot in `RUST5A`, where falling meteors have already set the two runs apart. Head 28.5, arm 14.25, leg 11.88, body 9.5; before the change always 9.5 in the two maps tried |
| 2026-12-24 | Runner `touch`, `change`, `save`, `300`; effects scripts on `west1` against the retail `client.dll` | Table below; `REBAR2K` is new in the list for `touch`: random numbers after an explosion. Effects as on 2026-12-23 |
| 2026-12-24 | Short launch of `rebar2a`: the sniper setting at a bandit's head, then at another's leg | The first loses the head and falls; the second bleeds and runs away |
| 2026-12-24 | All 300 models converted with the third set of skins, then `check_models.py` with poses | 300 of 300 models and 262 of 262 sprites without a difference, 723 shell materials right; poses as before |
| 2026-12-24 | Shader pictures again (`check_shader.py`) | First run 10 of 11: `endboss_` with the shell 2.04, limit 2. Second run 11 of 11, `endboss_` 2.00: right at the limit |
| 2026-12-24 | Glow shell and "explode" on a small test map, original and port side by side | Same by eye |
| 2026-12-24 | Main menu against photographs of the original (`menutest`), 640x480 | New game, configuration texts and quit question: 0 pixels differ. Main page 233 (version text), without the film and the buttons, which the photograph lacks. Load page 372, nearly all rounding. Readme 1,614 (letter spacing) |
| 2026-12-24 | Main menu in the game, by test command: every page, new game "Difficult", save, load, delete, resume, options window, quit | All work; `skill` 3 arrives; the other saved games unchanged. Not tried with a real mouse |
| 2026-12-24 | Music in the game: `city1a` to `city2a`, menu, another window in front | Track 5 goes on over the level change and pauses for the other two. Read from the console, not heard |
| 2026-12-24 | Opening movie from the menu: Esc, and quitting while it plays | Esc returns to the menu. Quitting crashes in `binkw32.dll`, also with Source's own menu (debugger): bug 23 |
| 2026-12-24 | Runner `touch`, `change`, `save`, `300`, and HUD and effects scripts on `west1`, after these changes | Same numbers as in the table below. Effects as before: three scripts identical, in the fourth a last digit and two pictures differ |
| 2026-12-24 | **Owner's third test** (menu, `city2a`, `city2b`, `west3b`, weapons) | Sounds go on in the menu; gone after changing the audio settings; no HUD after `city2b` to `city2a`; no kick when shooting; beam gun's beam huge; pistol shots too high; actors jump after scripted animations |
| 2026-12-24 | View angles traced picture by picture: idle, and with five weapons | Kick with each shot. Still for 9 s in `city2b` and 24 s in `west1` without shots. The owner saw the view shake during these runs: the test script holds the trigger, and a monster was biting |
| 2026-12-24 | Sound level (Windows' meter, no recording): menu opened and closed, speakers changed twice, with loops and with music | Silent in the menu, back after it; loops and music come back after the change |
| 2026-12-24 | Runner `walk`: `city1a`, `1b`, `2a`, `2b`, back to `2a` | HUD stays on, same as the retail DLL. Started at `city2b` it goes off for good in both |
| 2026-12-24 | Pictures in the game: beam gun and pistol in `west1`, gunmen from the trapdoors in `west4a` (18 pictures across the end of the animation) | Thin beam from the tip; single shot from the gun, charged shot flies off at once; nobody hangs in the air. The trapdoors of `west3b` itself were not photographed |
| 2026-12-24 | Start with films, photographed every 1.5 s, with the sound level; then Esc, click, Esc | Valve, Sierra, opening movie, all with sound. Each key press or click ends one film; after the third the menu. The movie was not played to its end |
| 2026-12-24 | Main menu at 1920x1080: start a new game, menu during the game; `menutest` at 640x480 | Fills the screen, works, `city1a` starts. 640x480 unchanged: same numbers as above. Clicks by test command, not with a mouse |
| 2026-12-24 | Runner `touch`, `change`, `save`, `300`, and HUD and effects scripts on `west1`, after these fixes | Same numbers as in the table below; three scripts identical, the fourth as before |
| 2026-12-24 | **Owner**, after the fourth test, with two pictures | The water flickers and shows its sides. Otherwise the game seems practically fully playable |
| 2026-12-24 | Original, water of `mayan6` photographed with opacity 0, 50, 128 and 255 | At 50 it covers 0.33 to 0.40, at 128 0.74 to 0.79. Drawn once that would be 0.20 and 0.50, drawn twice 0.35 and 0.75: it is drawn twice |
| 2026-12-24 | Port, the same picture with and without brush entities, against the original's formula: `west5b`, `mayan3a` (added), `mayan6` (blended) | Within 1 of 255 in every colour. Sides and bottom are gone |
| 2026-12-24 | All 72 maps converted again; `check_collision.py` on `mayan6`, `rust8a`, `west2`, `rebar2k` | 22 map files changed, those with water entities; the other 50 are the same byte for byte. Collision: no difference |
| 2026-12-24 | Pictures of windows and screens in `city2a` (against the original), world water in `mayan8` | The same by eye. Not looked at: the surface from under water, and water while it moves |
| 2026-12-24 | **Owner** | The water is good |
| 2026-12-24 | Waves: pictures in `mayan3a` (against the original), `rust5a`, `mayan6`, `west5b`, `mayan8` | Same pattern by eye as in the original; the lava of `rust5a` changes shape between two pictures. 1291 pictures a second in `mayan8`. Not looked at: from under water, and liquids that rise or sink |
| 2026-12-24 | Flashlight on the box in `city2b`, off and on | The box gets brighter |
| 2026-12-24 | View under water, original and port, in `rebar3d`, `west2` and `rebar2d` | The original has a fog. Port: average colours of seven places are within 8 of 255 of the original's; the darkest points are up to 14 darker. No fog above the water (`west2`). Lava not looked at |
| 2026-12-24 | **Owner's fourth test**, first findings | Game quits when switching away from the menu; the view sinks by itself. The crash report (06:32:35) shows a division by zero in `CGmMenuPanel::OnThink` |
| 2026-12-24 | HUD and effects scripts on `west1` after fixing both (bugs 29, 30) | Same as before. These scripts do not cover the two bugs; the owner tests them |
| 2026-12-24 | **Owner's fourth test**, the rest | Mouths too fast; flashlight weak; boxes cannot be moved; asks whether ammunition is right and whether weapons had an animation when changing mode; charged shot throws the view up; one sees through angled walls. While watching: HL2's health display |
| 2026-12-24 | Runner `push`: walks against all 88 boxes of 22 maps from four sides and pulls them, our DLL and the retail one | Before the fix nearly none moved, in both. After it 70 move, and the same 18 stay in both. Some end a few units apart |
| 2026-12-24 | Runner `ammo`: every ammunition item, weapon and item picked up twice, our DLL and the retail one | 0 lines differ. Pistol 25, shotgun 16, minigun 20, beam gun 20, rockets 6 and 1, chemicals 15; at most 150, 90, 200, 100, 6 and 50 (from the code; the runner did not fill them up) |
| 2026-12-24 | Kick of the charged shot: photographs of the original in `rebar2a`, about 0.17 s apart, against our logged view | Original 9.5, 7.1, 5.1, 3.1, 1.4, 0 degrees up. Ours 10 degrees, zero after 0.8 s, on the same curve |
| 2026-12-24 | Flashlight in `city2b`, original and port: how much brighter the wall is at 0, 22, 44, 66 and 88 units from the middle | Original 2.78, 2.49, 2.06, 1.58, 1.15; port 2.79, 2.57, 2.17, 1.75, 1.11. Three other maps the same by eye. About 295 pictures a second with and without lights |
| 2026-12-24 | Mouth of a speaker in `city2a` for 7 s | Source 16.4 changes a second, ours 11.0. Not compared with the original on the screen |
| 2026-12-24 | Weapons photographed while their mode changes, a box pushed in `city2b`, a rocket's explosion in `rust1` | Animations are shown; the box moves; the explosion lights the walls. The view through angled walls was not looked at |
| 2026-12-24 | Runner `touch`, `change`, `save`, `300`, and HUD and effects scripts on `west1`, after these fixes | Same numbers as in the table below; three scripts identical, two lines differ in the fourth |
| 2026-12-24 | Option pages against photographs of the original (`menutest`), pixels that differ | Content control and Video options 0 (without the line for the software renderer), Advanced 406, Audio 3356 (words that are grey here), Video 738 (shorter text), Video modes 753, Controls 509 outside the texts of the list |
| 2026-12-24 | Options in the game, with test clicks and real key presses | Jump put on another key and saved; password typed twice and content control on; sensitivity, music and look strafe saved. Before the fix no key arrived (bug 39). Not tried: a real mouse, changing the video mode |
| 2026-12-24 | Content control on, a bandit shot in `west1` | No blood. Original death animation with ragdolls off |
| 2026-12-24 | Loading screens photographed by the game itself: from the menu, again after `disconnect`, and `west1` to `west2` | The original's pictures. 295 pictures a second with them, 293 without. Start of the program: no City 17 any more |
| 2026-12-24 | Launcher: every box clicked on and off, "Start game" twice; all three choices at Source's side | `launch.ini` as clicked, the game starts and closes with exit code 0; Source's menu shows |
| 2026-12-24 | Ragdolls: bandit, gunman, raptor, small scorpion, xenome in `west1`, a bandit on a floor that is an entity in `rebar2d` | All fall and lie on the ground, joints at most 1.6 units apart. Angles: most within the limits, between 2 of 63 and 23 of 93 more than 5 degrees over, at most 40 |
| 2026-12-24 | Quitting during a film, by command and by the title bar; from the menu | Exit code 0 each time. Before: 0xC0000005 (bug 23) |
| 2026-12-24 | Runner `touch`, `change`, `save`; HUD script on `west1`, our `client.dll` against the retail one, after these changes | 51, 63 and 62 of 72 maps with the same log, as before; four HUD pictures identical |
| 2026-12-24 | Owner: black behind the small LOADING, one has to click into the console before writing, settings seem not to be saved | Bugs 41 to 43. The black square was photographed at 1920x1080 full screen, and is gone after the fix |
| 2026-12-24 | 13 settings changed by clicks in the menu, game stopped by force 2.5 s later, started again | All 13 kept, gamma too. The size of the screen was not changed in the menu this time |
| 2026-12-24 | Console opened with its key or by command, then written into without a click: in the menu twice, in a game, in the menu during a game. Key messages were sent to the game's window, not typed by hand | The text arrived in all four |
| 2026-12-24 | Game closed in four ways, started by `Gunman.exe` in full screen: title bar during a film and in the menu, `quit` in `west1`, title bar in a window | Exit code 0 each time. The owner's crash (bug 40) could not be repeated before the fix either |
| 2026-12-24 | Mod folder copied to `C:\Dev` with spaces and Polish letters, then renamed, then with Russian and Japanese letters: start by `Gunman.exe`, gamma and size of the window from `cfg/screen.txt`, `west1`, save, quit | All worked. `Gunman.exe` alone in an empty folder names the folder and the missing file. **Not** tried on another computer |
| 2026-12-24 | Subtitles in `cinematic1` with the times written to the console | Each part 0.01 to 0.02 s after the calculated time; HL2's box then waits 0.25 s, as in HL2. All voices logged in the first 53 s had their text. Colors, italics and a radio sentence seen in `west1` with `gunman_caption` |
| 2026-12-24 | `gscientist/mask4_gs.wav` (laughter, words, laughter) in `west1`, once with subtitles, once with closed captions | Only "Go and fetch!" in the first, all three parts in the second |
| 2026-12-24 | All 686 subtitle texts by a script: reading speed, length, order of the times against the length of the sound, form | None faster than 24 letters a second, three phrases a little over 120 letters. Whether the words are right was judged by reading two transcriptions, **not** by listening |
| 2026-12-24 | Train ride in `city1a` with closed captions, for 36 s | The news came in parts, each on time. A message begun by the General and taken over by the computer changes its color |
| 2026-12-24 | `tools/convert/check_assets.py`: all 72 maps, sounds and models against the original | All 2,286 WAV files are there; 5,691 texture names of the maps checked, only Source's own invisible tool textures not in our folder. 42 files named by maps and 19 sounds named by models were never on the original's disc |
| 2026-12-24 | `console.log` (140,000 lines, all sessions so far) searched for missing files | No game texture or model. Missing sounds are missing in the original too, except `demoman/demo_kick.wav`, which exists but is only loaded where a demoman is, as in the original's code. Unexplained: one "Bad SetLocalAngles" on a model, right before a session ended |
| 2026-12-24 | After the clean-up: build, `city1a` in the runner and in the game, start by `Gunman.exe` into `west1` and quit | All run; exit code 0 |
| 2026-12-24 | `hl2.exe -steam -game <link in sourcemods> -novid`, as Steam starts a mod; then Enter in the launcher and `quit` | The first game ends at once, the launcher stands in front, "Start game" runs the game without `-steam` and with `-novid`; its window is named "Gunman Chronicles: Source". `config.cfg`, `screen.txt` and `launch.ini` unchanged. **Not** started from Steam's library itself, and the icons not seen on screen |
| 2026-12-24 | Shots in the game, pictures of frames in slow time (`host_framerate`): minigun and shotgun on `west1`, all modes but the sniper rifle's of the pistol, minigun on a metal wall in `city2b` | Fire at the muzzle in each, also impact rings, sparks and holes |
| 2026-12-24 | The same with the running original (`snapshot`) for the pistol's single and rapid shot on `west1`, standing, and the rapid one while walking sideways | By eye the same: fire, start of the beam, place of the shots, trail. Shotgun and minigun were not compared with the original on screen |
| 2026-12-24 | HUD test program on `city2b`, minigun and pistol firing, our `client.dll` against the retail one | Pictures and log identical. The program does not run the animation of the hand, so it says nothing about the muzzle |
| 2026-12-24 | `closecaption 0` during the speech at the start of `city1a` | Crash three times out of three (`client.dll`, `CHudCloseCaption::ProcessAsyncWork`); after the change the same run ends with exit code 0 |
| 2026-12-24 | Source's New Game page: opened, then Enter | Picture and title are there, also with Steam in Polish; `city1a` starts. Tried with the folder `gunman_test`, not with its name in Steam |
| 2026-12-24 | `cinematic4` to `west1` in the running original, the player's flags and place read from its memory, frame time 0.05 s | Held until 46.05 s; the floor goes at 43.00 s, he falls only from 46.05 s; free on arrival at 2090 -1260 -425. Then about 5 s black, 5 s fading in |
| 2026-12-24 | The same in the runner (new mode `follow`), our DLL and the retail one | Before: both arrive held and cannot walk, so it was our engine layer. After: free at 46.03 s, same place, can walk. `cinematic1` to `cinematic3` followed into the next levels: both DLLs alike, nobody stays held |
| 2026-12-24 | The same in the game, with pictures | Black, fade, view and ship as in the original; the player walks. `city1a` starts black, then its own fade takes over |
| 2026-12-24 | Runner `touch`, `change`, `save` after these changes | 51, 63 and 62 of 72 maps with the same log, as before |
| 2026-12-24 | All 72 maps in the runner built with AddressSanitizer (`touch`, `change`, `save`), and `hudtest` on 3 maps with weapons firing; the compiler's `/analyze` over our C++ files | No memory errors; the serious-looking warnings were false alarms |
| 2026-12-24 | In the game, `rust1`: save, `kill`, save again, attack key; cheats on, then a load, and `cinematic4` to `west1` | "Can't savegame with a dead player"; the last save loads with 100 health; `god`, `noclip` and `notarget` go off at the first try. The fade from black also comes after the load |
| 2026-12-24 | Runner `touch`, `change`, `save` after these changes | 51, 63 and 62 of 72 maps with the same log, as before |
| 2026-12-24 | Random input with AddressSanitizer: 6 `hudtest` runs with 2,000 random effect messages each, 12 `menutest` runs with 260 random actions and 30 saves each, most of them damaged | No crash and no memory error. Pictures of very many effects take `hudtest` long; that is its own drawing |
| 2026-12-24 | The installer's package, run without its window on `original-retail` into an empty folder; compared with `C:\Dev\gunman_test`; started, menu and `city1a` | 1 min 40 s. All 72 maps and 10,500 shared files the same, but for the launcher (its own icon step) and the folder's name in one text. Missing: music and films, which this copy lacks, `readme.txt`, and 9 old liquid materials that the tools no longer write. The window opens; three wrong choices are refused. Not tried: the CD's `INSTALL.EXE`, a clean PC, the window by hand, adding to Steam |

### Map logic without the game

[tools/logic/runner](tools/logic/runner) plays each original map through our engine layer. It touches every trigger, uses
every button, takes every level change, and saves and loads. It does this with our build and with the retail DLL, and logs every entity,
sound, message and console variable.

| Mode | Runs to the end | Same log |
|---|---|---|
| `touch`: triggers, and what a player can press | 72 of 72 | 51 |
| `300`: also uses what a player cannot | 71 of 72 | 32 |
| `change`: every level change and back | 72 of 72 | 63 |
| `save`: save, load, go on | 72 of 72 | 62 |

- `rust6a` crashes in mode `300`, in both DLLs at the same place: something is used there that no player can use.
- For the other logs the first difference was read. Most are the last digit of a number, the sign of a zero, or random numbers drawn in
  another order, after which the two runs drift apart. That is what another compiler causes.
- **Open:** in `rust7d` the player starts with another animation sequence (0 in our build, 2 in the retail DLL), and some weapons have
  meaningless angles, in one DLL or the other. Neither is explained.
- Mode `fire <names> <actor>` uses the entities with these names and writes down where an actor goes, then tries the knife.
- All four were run again after the hitboxes (2026-12-24). `300` gave 35 just before them; the three maps that are new in its list differ by random
  numbers or the last digit.
- Mode `hits <hw.dll>` compares our trace against models with the retail engine's own function; mode `shoot` fires at every hit group.
- The converted maps give byte-identical logs to the original ones in mode `touch`.

What this does not show:

- The engine layer is the same on both sides, so a mistake in it stays hidden. It follows the disassembled `hw.dll`, but except for
  the trace against models (mode `hits`) nothing in it has been compared with the original engine at work.
- What Source shows and plays: brush positions, sounds, texts, fades.
- Later differences in a log, once it has drifted apart.

### Movement test

`tools/movement/reference.cpp` plays scripted and random input through the retail `client.dll`: running, stopping, jumping,
crouching, falls, ladders and water. The runner's mode `play` plays the same input through the server DLL. Every 15 ms tick is compared; a
run fails at the first difference above 0.01 units.

On maps with water the two references themselves differ: the original server slows a swimming player once more, which its
client does not know. There the retail server DLL is the one to compare with.

The original runs at up to 72 frames per second, Source at 66.7 ticks. Any effect of frame length is not measured.

### To check by playing

What to try and on which map is in [STATUS.md](STATUS.md). The owner does this; agents check code and data and only make short
launches to see that something starts. In the console, `sv_cheats 1` first, then `notarget` keeps monsters quiet.

### Limits of the trace test

The collision expectations of the `city1a` trace test come from our Python version of GoldSrc's trace, not from traces recorded in the running original.
