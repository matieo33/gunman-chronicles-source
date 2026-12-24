# Status of every feature

The one list of what is missing, what is done and what needs testing. Every change to a feature changes its line here, in the
same commit. Test results of the owner go in here too, with the date.

Updated 2026-12-24. Other files explain; this one only says where things stand.

| State | Meaning |
|---|---|
| **Missing** | Not there |
| **Partial** | Some of it works; the note says what does not |
| **Built** | In the game, but hardly or never tested |
| **Checked** | Compared by a tool with the original's files, code or DLLs. The game on screen may still be wrong |
| **Confirmed** | The owner played it and says it is right. Only the owner's word sets this |

**Nothing is confirmed yet.** The owner played `city2a` and `city2b` on 2026-12-23: "surprisingly fine" apart from bugs 6 to 11 below. A second round
the same day (`city1a`, `city2a`, `rebar2a`, tank and weapons): movement seems fine, `city1a` and the tank are largely fine; the rest is bugs 13 to 21.
A third round on 2026-12-24 (menu, level changes, weapons, `west3b`): bugs 24 to 28, more on 19 and 22. The owner also asked for a menu as wide as the screen
and a start with the films instead of a question for the map.
A fourth round the same day: bugs 29 to 36. Asked about and found right: how much ammunition each item gives.
After it the owner reported the water (bug 37) and called the game practically fully playable. Then, on the launcher and the new menus: bugs 41 to 43.
"Checked" is as far as agents can take a feature.

## Player and game rules

| Feature | State | Note | Test on |
|---|---|---|---|
| Running, jumping, crouching, ladders, swimming | Checked | 200 of 200 runs equal to the retail DLL, at 66.7 ticks a second. Eye height (64 units) and field of view (90) measured in the game; view bob and leaning are Built | any map; ladders `rust7b`, water `rust5a` |
| Damage, health, armour, death | Built | The original code decides. Dying and starting again from the last save tried in the game on 2026-12-24; no saving while dead | `rust1` |
| Difficulty | Built | Chosen on the menu's "New game" page; taken from Source's `skill` at the start of a level | New game |
| Saving and loading | Partial | Checked offline on 72 maps, tried once in the game. The runner still finds differences on some maps | `city1a` on the train, `rust1` in a fight |
| Level changes, maps remembering their state | Checked | Offline, all 72 maps. `rebar2k` to `rebar2e` is 1 unit off. In the game only `city1a` to `city1b` | `rust7a` and `rust7e`; the `rebar2` maps |
| Flashlight | Checked | Key `F`. Drawn with the formula of `hw.dll` on walls and models; on a wall in `city2b` it brightens as much and as far as the original's in photographs | dark places in `rust1` |

## Weapons

All eight weapons and the AI core run their original server code: damage, ammunition, timing, customization. With
`sv_cheats 1`, `gunman give weapon_shotgun` gives one. Details in [WEAPONS.md](WEAPONS.md).

| Feature | State | Note | Test on |
|---|---|---|---|
| Fists and knife, gauss pistol, shotgun, minigun, beam gun, DML, DML grenades, chemical gun | Partial | Offline, gauss pistol, shotgun, minigun, beam gun, DML and chemical gun hurt a bandit, tick for tick as with the retail DLL; fists (out of reach) and DML grenades (not thrown) are not tested. | any map, with `gunman give` |
| Weapon in the hand, its animations | Built | Placed and swayed by the original client code, drawn by Source. Seen with knife, gauss pistol, minigun and shotgun | knife in `city2b`; any map after `impulse 101` |
| Choosing a weapon: number keys, wheel, attack to choose, `hud_fastswitch` | Built | Original client code. A weapon that is picked up is drawn at once when the hand is empty or `hud_autoswitch` is 1, the original's default. That is done by the original's client, not its server | knife in `city2b` |
| Muzzle flashes, shells, beams, tracers, bullet holes, shot sounds from client events | Built | The original `ev_hldm.cpp` runs. Seen in the game: shells, sparks and impacts, scorch marks, the pistol's shot, rockets. The beam gun: hold the trigger, it charges for 0.73 s first; its beam is as thin as the original's since 2026-12-24. The fire at the muzzle since 2026-12-24 (bug 44), seen for pistol, shotgun and minigun; the pistol's is like the original's in pictures. Not yet looked at: fists | any map after `impulse 101` |
| Kick of the view when shooting | Built | The original client code turns the view; it was left out until 2026-12-24. Traced picture by picture: moves with each shot, dead still for 24 s without one | shotgun, minigun |
| Animation when the mode of a weapon changes | Built | Original code. Seen for shotgun, minigun, rocket launcher and chemical gun; the beam gun's only turns the hand a little. The pistol changes only to and from the sniper rifle | all weapons |
| Boxes to push and pull | Built | 70 of the 88 in the maps move offline, as with the retail DLL; the others are stuck there too. One pushed in the game (`city2b`) | `rust1`, `rust7e`, `city2b` |
| Customization menu | Built | Original client code, on the second mouse button. Seen for gauss pistol and shotgun | any map after `impulse 101` |
| Sniper zoom | Built | Messages and field of view arrive. Never tried | gauss pistol, setting SNIPER |
| Rockets, grenades, chemical blobs in flight | Built | Rockets with flare, trail, explosion and light seen, chemical blobs too; grenades not yet | any map, with `gunman give` |

## Monsters and characters

| Feature | State | Note | Test on |
|---|---|---|---|
| Behaviour of all monsters, allies and turrets | Checked | Original code; logs compared with the retail DLL on 72 maps, not identical on all of them | `rust1`, `west1`, `mayan1` |
| Models, animation, turning heads, attached parts | Built | Bones are Checked offline. Walking and turning glide as in the original since 2026-12-23. Since 2026-12-24 nothing hangs in the air any more after a scripted animation that ends elsewhere | `city2a`, `rust1`, `west1` |
| Positions of bones and attachments on the server | Checked | All models, offline. Decides where shots start and where a scripted animation leaves an actor | crawling soldier in `city2b` |
| Hitboxes: head shots, damage by body part | Checked | Rule and boxes from `hw.dll`, compared with its own trace function for every model placed in the maps. In the game a sniper shot took a bandit's head off, one in the leg did not kill. Head ×3 on easy, ×2 on medium and hard; arms ×1.5 and legs ×1.25, except on hard | bandits in `rebar2a`, `west1` |
| Paths of monsters (node graphs) | Checked | The original's own `.nod` files, for all 58 maps that have path nodes. Nothing to build by hand | |
| Speech and sentences | Built | The mouth is counted from the wave as in `hw.dll`: about 11 changes a second. Seen and measured on one speaker in `city2a` | `city1a`, `city2a` |
| Animation events on the client: flashes, sparks, sounds | Built | Run once per picture for every visible model (`hw.dll` 10072DF0) | gunmen in `rust1` |
| Blood, gibs | Built | Blood spray, stains on walls and splinters seen | `rust1` |
| Tank | Partial | Driving code runs. Largely fine for the owner on 2026-12-23, before its shots had effects. Now cannon (flash, smoke, explosion, mark), rocket and machine gun show. In `city3a` the map switches cannon and rockets off, only the machine gun (duck key) works there: the original's rule. Stand right next to it to get in | `west5b`, `end1`; `city3a` |

## Maps

| Feature | State | Note | Test on |
|---|---|---|---|
| Geometry, textures, light | Checked | All 72 files. Colours compared with the original on `city1a` only | every chapter |
| Collision | Checked | All 72; the original trees are used | |
| Doors, buttons, lifts, trains, breakables, triggers, scripts | Checked | Original code, compared offline. Seen in the game only on the first maps | City maps |
| Animated, scrolling and see-through textures | Built | | `rebar2a` to `rebar2l` |
| Water and lava | Checked | The original's waves, ripples and strength (`hw.dll` 1003754C), and its fog under water in the colour of the liquid (1002EF81) | `rust5a`, `mayan3a`, `rebar3d`, `west2` |
| Sky | Partial | The original hides everything behind its sky box; here distant rock shows. The sky pictures themselves are converted | `city1a`, `west1` |
| Cameras, fades, screen texts, shaking | Built | The crash landing compared with the running original on 2026-12-24 (bugs 47, 48). Texts are drawn by the original client code since 2026-12-23, not looked at since | `cinematic1` to `cinematic4`, `end2` |
| Flickering and switchable lights | Built | | |
| Decals placed in maps (1,057) | Built | Also after saving and loading. Seen in `city2a`. Bullet holes and blood stains are gone after loading or a level change. Limits in [MAP_PORTING.md](MAP_PORTING.md#decals) | signs in `city1a`, `city2a`, `rebar2a` |
| The five multiplayer maps | Partial | Converted. Multiplayer itself is left out for now, by the owner's decision of 2026-12-24: [ROADMAP.md](ROADMAP.md#open-decisions) | |

## Drawing

| Feature | State | Note | Test on |
|---|---|---|---|
| Light on models | Built | The original's formula; approximate on slanted surfaces | `city2a`, `rust1`, `west1` |
| Sprites and glows | Built | | `city2a`, `rust1` |
| Chrome and flat shading | Built | Own shader; compared pixel by pixel in Valve's viewer, not in the game. Flat parts too dark in slanted light | `city2a` |
| Glow shell | Built | Looks the same as in the original side by side on a test map, by eye | |
| "Explode" effect | Built | Same check. Only `monster_gargantua` uses it, and no map has one, so it never shows in play | |
| Beams, lasers | Built | Beams, rings and trails give the same drawing list with the retail `client.dll`. In the game only the beam gun was looked at, not the beams of maps | |
| Explosions, sparks, smoke, blood, other temporary effects | Built | Written after `hw.dll`. Drawn after all see-through things of the world and not sorted among them. How they look was not compared with the running original | explosive crates in `city3a` |
| Moving lights (flashes, explosions) | Built | The original's formula, on walls and models. Bullet holes and stains under such a light look a little too bright; conveyor belts (`scroll...`) are left out | explosions in the dark, `west6d` |

## Sound

| Feature | State | Note | Test on |
|---|---|---|---|
| Effects and ambient sounds | Built | Pause in the menu and come back after a change of the audio settings. Volume and distance not compared with the original | any map |
| Loops with cue points (321 files) | Built | Not checked | |
| Room echo (`env_sound`) | Built | Not compared | `rust` maps |
| Music | Built | The original code picks the track; goes on over level changes, pauses in the menu, and goes on after a change of the speakers. Files come from `gamedata/`, whether they match the disc is unknown: [GAME_INVENTORY.md](GAME_INVENTORY.md#music). Not heard by an agent | `city1a` (track 5), then `city2a` |

## HUD, menus, installation

| Feature | State | Note |
|---|---|---|
| HUD: health, armour, ammunition, heat gauge, pickups, lock-on, tank | Built | The original client code draws it. Checked offline against the retail `client.dll`: same pictures for all but lock-on and tank, which were never shown. With `map` typed in the console, ammunition of the weapon held before stays on screen: the original's code does that |
| Main menu | Built | The original's pages and pictures, compared with photographs of the original. As wide as the screen since 2026-12-24, by the owner's wish. New game, load, save, delete, readme, resume and quit tried in the game. Limits: [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#decision-draw-the-main-menu-ourselves) |
| Options | Built | All the original's pages, in its look: controls, advanced controls, audio, video options, video modes, content control. Each change is written down half a second later; all settings were still there after the game was stopped by force. What Source has no counterpart for is shown grey; the choice between software, OpenGL and Direct3D is left out by the owner's wish. Limits: [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#decision-draw-the-main-menu-ourselves) |
| Films at the start | Built | Valve's film from Source (the owner's wish), the original's Sierra film, then the opening movie, which begins with Rewolf's logo. Esc, Space, Enter or a click ends one of them. "Replay Intro" shows the opening movie. Playing it to its very end not tried |
| Loading pictures | Built | A new or loaded game from the menu shows the original's dark clouds with a large LOADING; a level change keeps the last picture of the game with a small LOADING in the middle. Source's picture of City 17 at the start is replaced by the menu's background. Not photographed: loading a saved game during a game |
| Launcher (`Gunman.exe` in the mod folder) | Built | Not of the original, by the owner's wish. Original or Source's menu, original or Source's loading screen, ragdolls or the original's death animations, subtitles, closed captions, console and cheats. If something is missing it says what, and in which folder it looked. Without a choice everything is as in the original. Also comes up when the game is started from Steam's library. Named "Gunman Chronicles: Source" and carries the original's icon, by the owner's wish. How: [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#decision-a-launcher-for-what-is-not-original) |
| In Steam's library (`tools/build/steam.ps1`) | Built | By the owner's wish. A link in `sourcemods` leads to the game folder. Tried with the command line Steam uses, **not** from Steam's library itself: Steam has to be restarted first. Name and icon there come from `gameinfo.txt`, not seen yet; the three pictures for the game's page are drawn into the `steam` folder and are set by hand |
| Ragdolls (off unless chosen) | Built | Bandit, gunman, raptor, small scorpion and xenome fell and stayed together in the game. Joints can bend up to 40 degrees further than in the animations. Not tried: bodies on lifts and trains, all other monsters. The body only looks different: what one hits stays where the original has it |
| Game folder works anywhere | Built | Copied, renamed and moved to folders with spaces, Polish, Russian and Japanese letters: starts, saves, keeps its settings. Everything the game writes is in the folder; the settings of the screen, which Source keeps in the registry, have a copy there. The Source SDK Base stays in Steam. Not tried on another computer. How: [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#decision-everything-in-one-folder) |
| Subtitles, closed captions (off unless chosen) | Built | Not of the original, by the owner's wish. Closed captions also show `*laughter*` and the like. In the form of HL2's, shown by HL2's own code. Seen in the opening scene (`cinematic1`), where every line logged came in time. 686 sounds have a text, all folders with voices. Written down by a speech recogniser and corrected by reading, not by ear, so single words may be wrong. Three loudspeaker announcements of `city2a` (`ambience/fem1` to `fem3`) have gaps ("...") where nothing could be understood, `fem4` only says `*loudspeaker announcement*` (owner's decision 2026-12-24); "animus" in `bandit/trapper` is uncertain. The films have none. Owner on the opening scene: "The loudness is good for that one for sure". How: [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#decision-subtitles-by-sources-own-system) |
| Setting up a mod folder | Missing | No script; `C:\Dev\gunman_test` was made by hand |
| Converting everything with one command | Missing | One script each for maps, models, sprites, data |
| Running without Source SDK Base 2013 | Missing | Not investigated |

## Known bugs and open differences

Give each a number that is never used again. Move it to "Closed" with date and commit when it is fixed.

| # | What | Found by |
|---|---|---|
| 1 | One grazing trace in 10,000 misses in Source on `city1a`. Only affects Source's own traces | Tool |
| 2 | `rebar2k` to `rebar2e`: the player arrives 1 unit off | Runner |
| 3 | `rust7d`: the player starts with another animation sequence than in the retail DLL (0 instead of 2) | Runner |
| 4 | Some weapons have meaningless angles, in our DLL or in the retail one | Runner |
| 5 | `rust6a` crashes in the runner when things are used that no player can use. The retail DLL does the same: not ours to fix | Runner |
| 12 | One launch of `city2b` ended with exit code 1 around a change of the screen size, without a crash report. The mouse was moved in that window, so it may have been closed by hand. Four repeats were fine | Tool |
| 19 | Gauss pistol: shots start higher than the gun. The original does the same: the single shot's beam starts at the gun, rapid and charged shots at eye height, 5 units to the right (`gausspistol.cpp`). Compared on 2026-12-24 with pictures of the running original, single and rapid shot, the rapid one also while walking sideways: same place, same trail. Two things did differ and are fixed: Source held the shots before the eyes for 0.1 s, and the fire at the muzzle was missing (44). Waits for the owner's look | Owner |
| 21 | A gunman early on should tumble in zero gravity. In `city1a` the only one stands and salutes, also with the retail DLL. The tumbling one is in `city1b` (`gunman30`) and does tumble in the port. Which one was meant is open | Owner |

**Closed**

| # | What | Fixed |
|---|---|---|
| 6 | No HUD in `city2a`, and the knife from `city2b` cannot be chosen with the keys. The original client code runs now; the owner has not tried it yet | 2026-12-23 |
| 7 | View too low: 57 units above the floor instead of 64, no view bob, and HL2's narrower field of view | 2026-12-23 |
| 8 | Monsters stutter. After its first script a monster jerked ten times a second for the rest of the map; before that Source's smoothing was uneven | 2026-12-23 |
| 9 | "Node Graph out of Date. Rebuilding...": HL2's own AI, which nothing uses here. Switched off | 2026-12-23 |
| 10 | `city2b`: the soldier who crawls under the wall ends up in front of it again | 2026-12-23 |
| 11 | Two screen texts on top of each other | 2026-12-23 |
| 13 | The weapon in the hand goes through walls: Source sorted it among the ordinary models again every frame | 2026-12-23 |
| 14 | `impulse 101` does nothing. The original reads `sv_cheats` only when a map starts (`world.cpp:509`), and what was typed in the open console was lost because the console pauses the game. `play.bat` now sets `sv_cheats 1` before the map | 2026-12-23 |
| 15 | Enemies see-through or too bright: bandits ask for a skin their model lacks. The original then takes skin 0 (`hw.dll` 1007342F); ours showed one of the added see-through skins | 2026-12-23 |
| 16 | No flashlight | 2026-12-23 |
| 17 | Shotgun, beam gun and chemical gun cannot be customized: the menu opened without its words, because `text/configtext.txt` was not copied into the mod | 2026-12-23 |
| 20 | Guns, tank and explosive props show no flashes, tracers, smoke or explosions | 2026-12-23 |
| 24 | Sounds go on in the menu | 2026-12-24 |
| 25 | Sound is gone for good after changing the audio settings: Source stops everything and starts nothing again. Loops now start again; single sounds that were playing do not | 2026-12-24 |
| 26 | No kick of the view when shooting | 2026-12-24 |
| 27 | The beam gun's beam is huge: width and speed arrive ten times too large (`delta.lst`) | 2026-12-24 |
| 28 | After a scripted animation (gunmen jumping out of trapdoors, `west3b`) they hang in the air for a moment, then jump to their place | 2026-12-24 |
| 29 | Switching away from the full-screen game in the menu crashes it. The screen is 0 x 0 then, and the new menu width divided by that. Came with e34dd45 | 2026-12-24, not tried in the game |
| 30 | The view slowly turns to level, so it sinks when looking up. That is the original's own centring, which its mouse look keeps off; here Source moves the mouse, so it was never kept off. Came with the kick (e34dd45) | 2026-12-24, not tried in the game |
| 31 | Boxes cannot be pushed. Our layer made every brush entity one unit larger twice, so they stood in the floor | 2026-12-24 |
| 32 | Mouths move too fast. Source steps through the sound in its own way: 16 changes a second instead of 11 | 2026-12-24 |
| 33 | Flashlight too weak. As strong in the middle, but only in a spot of a few units; the original's fades evenly over 80 units | 2026-12-24 |
| 34 | One sees through walls that are close and at an angle. Source leaves out what is nearer than 7 units, the original 4 (`hw.dll` 1002F297). Now 4 | 2026-12-24, not seen in the game |
| 35 | HL2's health display on top of the original's, after `give item_suit` (HL2's own command). It was only hidden because the player had no suit; now it always is | 2026-12-24 |
| 36 | The pistol's charged shot throws the view up. No fault: the original does it, 10 degrees up and back in 0.8 s, measured in both. Where one aims stays the same. With bug 30 the view may have sunk as well | Original's own |
| 37 | Water flickers, and its sides and bottom can be seen. Of a water entity the original only draws the top (`hw.dll` 10031F8F), we drew every surface. Its strength was wrong too, and so were the colours of all see-through walls and windows: Source mixes them in another way | 2026-12-24 |
| 38 | Flashlight and explosions did not light doors, boxes and other walls that can move: Source has no position ready for what never moved | 2026-12-24 |
| 23 | Closing the game while a film plays ended in a crash. The engine closes the sound first and Source's film player still used it; films now end as soon as the game is told to quit | 2026-12-24 |
| 39 | The menu got no keys at all from the keyboard but Esc: Source's own menu, hidden behind it, took them. Found while testing the new option pages | 2026-12-24 |
| 40 | Crash while closing, in both of the owner's last sessions (Windows' log: `client.dll_unloaded`, `engine.dll_unloaded`). The fix of bug 23 had put itself in the place of the window's own procedure, and that was still called when the DLL was gone. It now only listens. The crash could not be repeated, so the cause is a conclusion; closing in four ways ends cleanly | 2026-12-24 |
| 41 | Black square behind the small LOADING: the holes of the picture were drawn | 2026-12-24 |
| 42 | One had to click into the console before writing. The menu took the keyboard back (came with bug 39) | 2026-12-24 |
| 43 | Settings not kept. They were only written at the very end, where bug 40 struck; gamma and screen size are written last of all | 2026-12-24 |
| 44 | No fire at the muzzle of the pistol, shotgun and minigun. It is an event of the weapon's animation; the port ran those of every model except the one in the hand (hw.dll 1002E890 does, before the world is drawn). With it came the short light of a shot on the weapon | 2026-12-24 |
| 45 | The New Game page of Source's menu was empty. It has one chapter now, the beginning of the game (`tools/convert/chapter.py`) | 2026-12-24 |
| 46 | Crash when captions were switched off in Source's options while someone spoke: a fault in Valve's `hud_closecaption.cpp`, patched by the build script. Found by a tool, three times in a row; gone in the same run after the change | 2026-12-24 |
| 47 | After the crash landing (`cinematic4` to `west1`) the player could not move. While a camera holds him, the original's engine lets no time pass for him (`hw.dll` 1008F478): when the floor goes he hangs in the air until the camera ends, then falls into the level change. In the port he fell at once and arrived still held | 2026-12-24 |
| 48 | No fade from black at the start of `city1a`, `mayan0a`, `rust1`, `rust4a`, `rust5a` and `west1` (the maps' `startdark`): black for 5 seconds, then clear within 5 (`hw.dll` 10097530). Nothing read the setting | 2026-12-24 |
| 50 | The game could be saved while dead, which could overwrite a good quicksave; starting again then loaded the dead one. The original refuses (`hw.dll` 10041AC8). Source's player never counted as dead. Found by reading the code | 2026-12-24 |
| 51 | `god`, `noclip` and `notarget` stayed on over a level change or a load, but Source thought they were off, so they had to be typed twice. Found by reading the code | 2026-12-24 |

**Not bugs: the original does it too**

| # | What | How it was checked |
|---|---|---|
| 49 | `west1`: the crashed ship is not in sight on arrival. It lies on the cliff above and behind the player, who looks at the opposite wall | Pictures of the running original: same place, same view, same ship on the same ledge |
| 18 | `rebar2a`: an enemy near the lift always bursts. The map's trigger `chag` closes doors and a hurting field on him | Same tick, same place with the retail DLL |
| 22 | `city2a`: the HUD goes away after a second when the map is started directly. The map switches it over; coming from `city1a`, where it was switched off, it goes on. For the same reason it goes away for good when the game is started at `city2b` and `city2a` is entered from there. Start with "New game", or load the map again with `map` | Same messages with the retail server and client DLLs; `city1a` to `city2b` and back to `city2a` keeps it on in both |

7 to 11, 13 to 17, 20, 24 to 30 41 to 45, 47 and 48 were found by the owner and are waiting for the owner's second look.

Questions about the original that nobody has answered yet are in [ROADMAP.md](ROADMAP.md#unresolved-questions).
