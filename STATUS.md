# Status of every feature

The one list of what is missing, what is done and what needs testing. Every change to a feature changes its line here, in the
same commit, and so does every test result from playing.

**The game is practically fully playable.** A complete playthrough is still to come. Other files explain; this one only says where things stand.

| State | Meaning |
|---|---|
| **Missing** | Not there |
| **Partial** | Some of it works; the note says what does not |
| **Built** | In the game, but hardly or never tested |
| **Checked** | Compared by a tool with the original's files, code or DLLs. The game on screen may still be wrong |
| **Confirmed** | Played and found right. Only the user's word sets this |

Nothing is confirmed yet. "Checked" is as far as agents can take a feature.

## Player and game rules

| Feature | State | Note | Test on |
|---|---|---|---|
| Running, jumping, crouching, ladders, swimming | Checked | 200 of 200 runs equal to the retail DLL, at 66.7 ticks a second. Eye height (64 units) and field of view (90) measured in the game; view bob and leaning are Built. The view no longer stays down or up after crouching on the spot since 2026-12-26: reported by the user, measured in the game, waits for a look | any map; ladders `rust7b`, water `rust5a` |
| Damage, health, armour, death | Built | The original code decides. Dying and starting again from the last save tried in the game on 2026-12-24; no saving while dead | `rust1` |
| Difficulty | Built | Chosen on the menu's "New game" page; taken from Source's `skill` at the start of a level | New game |
| Saving and loading | Checked | Offline on 72 maps; the runner still finds differences on some. In the game on 2026-12-26: in fights (`rust1`, `west2`), on the train (`city1a`) and on a lift no entity was lost or misplaced; driving a tank (`west5b`, `end1`, `city3a`) goes on after loading. "Saved..." appears after a quick save or a save from the menu, not after an autosave, as in the original | in the middle of scripted scenes |
| Level changes, maps remembering their state | Checked | Offline, all 72 maps; `rebar2k` to `rebar2e` is 1 unit off. In the game on 2026-12-26: 135 of 138 level changes arrive; the other three cannot be reached in play: [TESTING.md](TESTING.md#in-the-game-without-a-window) | `rust7a` and `rust7e`; the `rebar2` maps |
| Flashlight | Checked | Key `F`. Drawn with the formula of `hw.dll` on walls and models; on a wall in `city2b` it brightens as much and as far as the original's in photographs | dark places in `rust1` |

## Weapons

All eight weapons and the AI core run their original server code: damage, ammunition, timing, customization. With
`sv_cheats 1`, `gunman give weapon_shotgun` gives one. Details in [WEAPONS.md](WEAPONS.md).

| Feature | State | Note | Test on |
|---|---|---|---|
| Fists and knife, gauss pistol, shotgun, minigun, beam gun, DML, DML grenades, chemical gun | Checked | Offline all of them hurt a bandit as with the retail DLL, tick for tick; the fists, the knife and all kinds of grenades, tripmines included, since 2026-12-26. The crash when a dropped weapon was picked up just as it landed (`mayan0a`, reported by the user) is fixed; the original has it too: [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#one-change-to-the-original-code) | `mayan0a`; any map, with `gunman give` |
| Weapon in the hand, its animations | Built | Placed and swayed by the original client code, drawn by Source. Seen with knife, gauss pistol, minigun and shotgun | knife in `city2b`; any map after `impulse 101` |
| Choosing a weapon: number keys, wheel, attack to choose, `hud_fastswitch` | Built | Original client code. A weapon that is picked up is drawn at once when the hand is empty or `hud_autoswitch` is 1, the original's default. That is done by the original's client, not its server | knife in `city2b` |
| Muzzle flashes, shells, beams, tracers, bullet holes, shot sounds from client events | Built | The original `ev_hldm.cpp` runs. Seen in the game: shells, sparks and impacts, scorch marks, the pistol's shot, rockets. The beam gun: hold the trigger, it charges for 0.73 s first; its beam is as thin as the original's since 2026-12-24. The fire at the muzzle since 2026-12-24 (bug 44), seen for pistol, shotgun and minigun; the pistol's is like the original's in pictures. Not yet looked at: fists | any map after `impulse 101` |
| Kick of the view when shooting | Built | The original client code turns the view; it was left out until 2026-12-24. Traced picture by picture: moves with each shot, dead still for 24 s without one. The pistol's charged shot, after which the view stayed up (reported by the user), goes back to 0 since 2026-12-26 | gauss pistol in charge mode, shotgun, minigun |
| Animation when the mode of a weapon changes | Built | Original code. Seen for shotgun, minigun, rocket launcher and chemical gun; the beam gun's only turns the hand a little. The pistol changes only to and from the sniper rifle | all weapons |
| Boxes to push and pull | Built | 70 of the 88 in the maps move offline, as with the retail DLL; the others are stuck there too. One pushed in the game (`city2b`) | `rust1`, `rust7e`, `city2b` |
| Customization menu | Built | Original client code, on the second mouse button. Seen for gauss pistol and shotgun | any map after `impulse 101` |
| Sniper zoom | Built | Seen on 2026-12-26: the rifle, the zoom while attack is held, the shot, back again, 20 rounds. How fast it zooms was not compared with the original | gauss pistol, setting SNIPER |
| Rockets, grenades, chemical blobs in flight | Built | Rockets with flare, trail, explosion and light seen, chemical blobs, a thrown grenade and its explosion too | any map, with `gunman give` |

## Monsters and characters

| Feature | State | Note | Test on |
|---|---|---|---|
| Behaviour of all monsters, allies and turrets | Checked | Original code; logs compared with the retail DLL on 72 maps, not identical on all of them | `rust1`, `west1`, `mayan1` |
| Models, animation, turning heads, attached parts | Built | Bones are Checked offline. Walking and turning glide as in the original since 2026-12-23. Since 2026-12-24 nothing hangs in the air any more after a scripted animation that ends elsewhere. Since 2026-12-26 the mouse ship of `city1b` no longer jumps back to its start for a moment at the end of its flight; probably the ship the user saw "fling". Also since then the guns a bandit drops no longer sometimes leave a picture of themselves in the air (reported by the user) | `city1b`, `city2a`, `rust1`, `west1` |
| Positions of bones and attachments on the server | Checked | All models, offline. Decides where shots start and where a scripted animation leaves an actor | crawling soldier in `city2b` |
| Hitboxes: head shots, damage by body part | Checked | Rule and boxes from `hw.dll`, compared with its own trace function for every model placed in the maps. In the game a sniper shot took a bandit's head off, one in the leg did not kill. Head ×3 on easy, ×2 on medium and hard; arms ×1.5 and legs ×1.25, except on hard | bandits in `rebar2a`, `west1` |
| Paths of monsters (node graphs) | Checked | The original's own `.nod` files, for all 58 maps that have path nodes. Nothing to build by hand | |
| Speech and sentences | Built | The mouth is counted from the wave as in `hw.dll`: about 11 changes a second. Seen and measured on one speaker in `city2a` | `city1a`, `city2a` |
| Animation events on the client: flashes, sparks, sounds | Built | Run once per picture for every visible model (`hw.dll` 10072DF0) | gunmen in `rust1` |
| Blood, gibs | Built | Blood spray, stains on walls and splinters seen | `rust1` |
| Tank | Partial | Driving code runs. Largely fine when played on 2026-12-23, before its shots had effects. Now cannon (flash, smoke, explosion, mark), rocket and machine gun show. In `city3a` the map switches cannon and rockets off, only the machine gun (duck key) works there: the original's rule. Touch it and press use to get in, jump to get out. In `west5b` it has no fuel: get in once, then fetch the can and get in again. Tried there on 2026-12-26, before and after loading | `west5b`, `end1`; `city3a` |

## Maps

| Feature | State | Note | Test on |
|---|---|---|---|
| Geometry, textures, light | Checked | All 72 files. Colours compared with the original on `city1a` only | every chapter |
| Collision | Checked | All 72; the original trees are used | |
| Doors, buttons, lifts, trains, breakables, triggers, scripts | Checked | Original code, compared offline. Seen in the game only on the first maps. The guns on the rising tables of the training range (`city3a`) sank 2.6 units into them while these moved (reported by the user); measured in the game since 2026-12-26: they lie on them | training range in `city3a` |
| Animated, scrolling and see-through textures | Built | Brushes that an `env_render` makes solid or see-through in play do so since 2026-12-26 (30 brushes in 12 maps). Before, the crate's door at the end of `mayan8` closed see-through (reported by the user); photographed before and after. The others were set off in the game without an error, not looked at | crate at the end of `mayan8`; `rebar2a` to `rebar2l`, `rebar3b`, `west3b` |
| Water and lava | Checked | The original's waves, ripples and strength (`hw.dll` 1003754C), and its fog under water in the colour of the liquid (1002EF81) | `rust5a`, `mayan3a`, `rebar3d`, `west2` |
| Sky | Checked | Since 2026-12-26 drawn as the original draws it (`hw.dll` 100387F6 to 10038A66): a box that hides what is farther away. In `city1a` the same things are hidden as in a photograph of the original. Also ends the black sky that Source showed in places of `west6a`: [MAP_PORTING.md](MAP_PORTING.md#sky) | `city1a`, `west1`, `west6a` |
| Cameras, fades, screen texts, shaking | Built | The crash landing compared with the running original on 2026-12-24 (bugs 47, 48). On 2026-12-26 `cinematic1` to `cinematic4` and `end2` were filmed from start to end: cameras, fades, the white flash and the credits come and go. Maps with a black start (`startdark`) are black only in their first 10 seconds, no longer after each loading or return | `cinematic1` to `cinematic4`, `end2` |
| Flickering and switchable lights | Built | | |
| Decals placed in maps (1,057) | Built | Also after saving and loading. Seen in `city2a`. Bullet holes and blood stains are gone after loading or a level change. Limits in [MAP_PORTING.md](MAP_PORTING.md#decals) | signs in `city1a`, `city2a`, `rebar2a` |
| The five multiplayer maps | Partial | Converted. Multiplayer itself is left out for now (decided 2026-12-24): [ROADMAP.md](ROADMAP.md#open-decisions) | |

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
| Music | Built | The original code picks the track; goes on over level changes, pauses in the menu, and goes on after a change of the speakers. Files come from `gamedata/`; according to the user they match the CD's: [GAME_INVENTORY.md](GAME_INVENTORY.md#music). Not heard by an agent | `city1a` (track 5), then `city2a` |

## HUD, menus, installation

| Feature | State | Note |
|---|---|---|
| HUD: health, armour, ammunition, heat gauge, pickups, lock-on, tank | Built | The original client code draws it. Checked offline against the retail `client.dll`: same pictures for all but lock-on and tank, which were never shown. With `map` typed in the console, ammunition of the weapon held before stays on screen: the original's code does that |
| Main menu | Built | The original's pages and pictures, compared with photographs of the original. As wide as the screen since 2026-12-24 by request. New game, load, save, delete, readme, resume and quit tried in the game. Limits: [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#decision-draw-the-main-menu-ourselves) |
| Options | Built | All the original's pages, in its look: controls, advanced controls, audio, video options, video modes, content control. Each change is written down half a second later; all settings were still there after the game was stopped by force. What Source has no counterpart for is shown grey; the choice between software, OpenGL and Direct3D is left out. Limits: [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#decision-draw-the-main-menu-ourselves) |
| Films at the start | Built | Valve's film from Source, the original's Sierra film, then the opening movie, which begins with Rewolf's logo. Esc, Space, Enter or a click ends one of them. "Replay Intro" shows the opening movie. Playing it to its very end not tried |
| Loading pictures | Built | A new or loaded game from the menu shows the original's dark clouds with a large LOADING; a level change keeps the last picture of the game with a small LOADING in the middle. Source's picture of City 17 at the start is replaced by the menu's background. Not photographed: loading a saved game during a game |
| Launcher (`Gunman.exe` in the mod folder) | Built | Not of the original. Original or Source's menu, original or Source's loading screen, ragdolls or the original's death animations, subtitles, closed captions, console and cheats. If something is missing it says what, and in which folder it looked. Without a choice everything is as in the original. Also comes up when the game is started from Steam's library. Named "Gunman Chronicles: Source" and carries the original's icon. How: [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#decision-a-launcher-for-what-is-not-original) |
| In Steam's library (`tools/build/steam.ps1`) | Built | A link in `sourcemods` leads to the game folder. Tried with the command line Steam uses, **not** from Steam's library itself: Steam has to be restarted first. Name and icon there come from `gameinfo.txt`, not seen yet; the three pictures for the game's page are drawn into the `steam` folder and are set by hand |
| Ragdolls (off unless chosen) | Built | Bandit, gunman, raptor, small scorpion and xenome fell and stayed together in the game. Joints can bend up to 40 degrees further than in the animations. Not tried: bodies on lifts and trains, all other monsters. The body only looks different: what one hits stays where the original has it |
| Game folder works anywhere | Built | Copied, renamed and moved to folders with spaces, Polish, Russian and Japanese letters: starts, saves, keeps its settings. Everything the game writes is in the folder; the settings of the screen, which Source keeps in the registry, have a copy there. The Source SDK Base stays in Steam. Not tried on another computer. How: [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#decision-everything-in-one-folder) |
| Subtitles, closed captions (off unless chosen) | Built | Not of the original. Closed captions also show `*laughter*` and the like. In the form of HL2's, shown by HL2's own code. Seen in the opening scene (`cinematic1`), where every line logged came in time. 686 sounds have a text, all folders with voices. Written down by a speech recogniser and corrected by reading, not by ear, so single words may be wrong. Three loudspeaker announcements of `city2a` (`ambience/fem1` to `fem3`) have gaps ("...") where nothing could be understood, `fem4` only says `*loudspeaker announcement*` (decided 2026-12-24); "animus" in `bandit/trapper` is uncertain. The films have none. Heard on the opening scene: "The loudness is good for that one for sure". How: [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#decision-subtitles-by-sources-own-system) |
| Installer (`tools/release/`) | Built | Makes the game folder from the player's own copy and converts everything. Window in the menu's colours with a log; without SDK Base it does all but maps and subtitles and says how to finish; can install straight into `sourcemods`. Played through once by the user from the first version. Not tried: the CD's `INSTALL.EXE`, a clean PC, adding to Steam, installing into `sourcemods`, the Steam buttons. Public as release 1.0.0 since 2026-12-24 |
| Running without Source SDK Base 2013 | Missing | Not investigated |

## Known bugs and open differences

Give each a number that is never used again. Move it to "Closed" with date and commit when it is fixed.

| # | What | Found by |
|---|---|---|
| 1 | One grazing trace in 10,000 misses in Source on `city1a`. Only affects Source's own traces | Tool |
| 2 | `rebar2k` to `rebar2e`: the player arrives 1 unit off | Runner |
| 3 | `rust7d`: the player starts with another animation sequence than in the retail DLL (0 instead of 2) | Runner |
| 4 | Some dropped weapons, `ammo_dmlsingle` and `demoman_mine` have meaningless angles, in our DLL or in the retail one: the original never sets them. Harmless on screen now | Runner |
| 5 | `rust6a` crashes in the runner when things are used that no player can use. The retail DLL does the same: not ours to fix | Runner |
| 12 | One launch of `city2b` ended with exit code 1 around a change of the screen size, without a crash report. The mouse was moved in that window, so it may have been closed by hand. Four repeats were fine | Tool |
| 19 | Gauss pistol: shots start higher than the gun. The original does the same: the single shot's beam starts at the gun, rapid and charged shots at eye height, 5 units to the right (`gausspistol.cpp`). Compared on 2026-12-24 with pictures of the running original, single and rapid shot, the rapid one also while walking sideways: same place, same trail. Two things did differ and are fixed: Source held the shots before the eyes for 0.1 s, and the fire at the muzzle was missing (44). Waits for a look in the game | Playing |

**Not bugs: the original does it too**

| # | What | How it was checked |
|---|---|---|
| 49 | `west1`: the crashed ship is not in sight on arrival. It lies on the cliff above and behind the player, who looks at the opposite wall | Pictures of the running original: same place, same view, same ship on the same ledge |
| 57 | `city3b`: the dropship flies off without a flame at its engines | The retail server DLL sends no sprite and no effect during the take-off; the model has no flame texture, no events and no attachment points. Not filmed in the running original, which does not start on a hidden desktop |
| 18 | `rebar2a`: an enemy near the lift always bursts. The map's trigger `chag` closes doors and a hurting field on him | Same tick, same place with the retail DLL |
| 22 | `city2a`: the HUD goes away after a second when the map is started directly. The map switches it over; coming from `city1a`, where it was switched off, it goes on. For the same reason it goes away for good when the game is started at `city2b` and `city2a` is entered from there. Start with "New game", or load the map again with `map` | Same messages with the retail server and client DLLs; `city1a` to `city2b` and back to `city2a` keeps it on in both |

Fixed bugs are in the Git history; their numbers are not used again (the highest so far is 57).

Questions about the original that nobody has answered yet are in [ROADMAP.md](ROADMAP.md#unresolved-questions).
