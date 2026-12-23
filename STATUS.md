# Status of every feature

The one list of what is missing, what is done and what needs testing. Every change to a feature changes its line here, in the
same commit. Test results of the owner go in here too, with the date.

Updated 2026-12-23. Other files explain; this one only says where things stand.

| State | Meaning |
|---|---|
| **Missing** | Not there |
| **Partial** | Some of it works; the note says what does not |
| **Built** | In the game, but hardly or never tested |
| **Checked** | Compared by a tool with the original's files, code or DLLs. The game on screen may still be wrong |
| **Confirmed** | The owner played it and says it is right. Only the owner's word sets this |

**Nothing is confirmed yet.** Agents have only made short launches. "Checked" is as far as they can take a feature.

## Player and game rules

| Feature | State | Note | Test on |
|---|---|---|---|
| Running, jumping, crouching, ladders, swimming | Checked | 200 of 200 runs equal to the retail DLL, at 66.7 ticks a second. View bob and leaning are Built | any map; ladders `rust7b`, water `rust5a` |
| Damage, health, armour, death | Built | The original code decides. No sign of it on screen without the HUD. Starting again after death not tried | `rust1` |
| Difficulty | Built | Taken from Source's `skill` at the start of a level. No menu for it that fits the game | |
| Saving and loading | Partial | Checked offline on 72 maps, tried once in the game. The runner still finds differences on some maps | `city1a` on the train, `rust1` in a fight |
| Level changes, maps remembering their state | Checked | Offline, all 72 maps. `rebar2k` to `rebar2e` is 1 unit off. In the game only `city1a` to `city1b` | `rust7a` and `rust7e`; the `rebar2` maps |
| Flashlight | Missing | The original code switches it, no light is drawn | dark places in `rust1` |

## Weapons

All eight weapons and the AI core run their original server code: damage, ammunition, timing, customization. With
`sv_cheats 1`, `gunman give weapon_shotgun` gives one. Details in [WEAPONS.md](WEAPONS.md).

| Feature | State | Note | Test on |
|---|---|---|---|
| Fists and knife, gauss pistol, shotgun, minigun, beam gun, DML, DML grenades, chemical gun | Partial | Server side Built, never tried in the game. Hits are tested against a monster's bounding box, not its hitboxes: no head shots | any map, with `gunman give` |
| Weapon in the hand, its animations | Missing | | |
| Choosing a weapon with the number keys or the wheel | Missing | Needs the original's HUD. `gunman weapon_shotgun` in the console is meant to do it; untested | |
| Muzzle flashes, shells, beams, tracers, bullet holes, shot sounds from client events | Missing | The original's `ev_hldm.cpp`; events are dropped at present | |
| Customization menu | Missing | The server accepts its commands (`cust_...`) | |
| Sniper zoom | Missing | The message `SetFOV` is dropped | |
| Rockets, grenades, chemical blobs in flight | Built | Model and path only; no trail, no explosion | any map, with `gunman give` |

## Monsters and characters

| Feature | State | Note | Test on |
|---|---|---|---|
| Behaviour of all monsters, allies and turrets | Checked | Original code; logs compared with the retail DLL on 72 maps, not identical on all of them | `rust1`, `west1`, `mayan1` |
| Models, animation, turning heads, attached parts | Built | Bones are Checked offline. Three short launches | `city2a`, `rust1`, `west1` |
| Hitboxes, positions of bones and attachments on the server | Missing | Bounding box and origin instead. Affects where shots hit and start | |
| Speech and sentences | Built | Never listened to. Mouth movement not looked at | `city1a`, `city2a` |
| Animation events on the client: flashes, sparks, sounds | Missing | | |
| Blood, gibs | Partial | Gibs are ordinary models and should show; blood is Missing | `rust1` |
| Tank | Partial | Driving code runs. Camera, turret display and effects Missing. Never tried in the game | `city3a`, `west5b`, `end1` |

## Maps

| Feature | State | Note | Test on |
|---|---|---|---|
| Geometry, textures, light | Checked | All 72 files. Colours compared with the original on `city1a` only | every chapter |
| Collision | Checked | All 72; the original trees are used | |
| Doors, buttons, lifts, trains, breakables, triggers, scripts | Checked | Original code, compared offline. Seen in the game only on the first maps | City maps |
| Animated, scrolling and see-through textures | Built | | `rebar2a` to `rebar2l` |
| Moving water | Built | Surface is flat; the original's waves are Missing, and so is the tint under water | `rust5a`, `mayan8` |
| Sky | Partial | The original hides everything behind its sky box; here distant rock shows. The sky pictures themselves are converted | `city1a`, `west1` |
| Cameras, fades, screen texts, shaking | Built | | `cinematic1` to `cinematic4`, `end2` |
| Flickering and switchable lights | Built | | |
| Decals placed in maps (1,057) | Missing | | |
| The five multiplayer maps | Partial | Converted. Multiplayer itself: see [ROADMAP.md](ROADMAP.md#open-decisions) | |

## Drawing

| Feature | State | Note | Test on |
|---|---|---|---|
| Light on models | Built | The original's formula; approximate on slanted surfaces | `city2a`, `rust1`, `west1` |
| Sprites and glows | Built | | `city2a`, `rust1` |
| Chrome and flat shading | Built | Own shader; compared pixel by pixel in Valve's viewer, not run in the game. Flat parts too dark in slanted light | `city2a` |
| Glow shell | Partial | Material and shader are ready ([how to use them](MODEL_PORTING.md#chrome-flat-shading-and-the-glow-shell)); the game code does not draw it yet | |
| "Explode" effect | Missing | | |
| Beams, lasers | Missing | | |
| Explosions, sparks, smoke, blood, other temporary effects | Missing | | |
| Moving lights (flashes, explosions) | Missing | On walls and on models | |

## Sound

| Feature | State | Note | Test on |
|---|---|---|---|
| Effects and ambient sounds | Built | Volume and distance not compared with the original | any map |
| Loops with cue points (321 files) | Built | Not checked | |
| Room echo (`env_sound`) | Built | Not compared | `rust` maps |
| Music | Missing | Which track belongs where is unknown: [GAME_INVENTORY.md](GAME_INVENTORY.md#music) | |

## HUD, menus, installation

| Feature | State | Note |
|---|---|---|
| HUD: health, armour, ammunition, heat gauge, pickups, lock-on, tank | Missing | The original's messages are dropped |
| Main menu, options, loading pictures, intro | Missing | No source for the launcher |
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

**Closed**

| # | What | Fixed |
|---|---|---|
| | None yet | |

Questions about the original that nobody has answered yet are in [ROADMAP.md](ROADMAP.md#unresolved-questions).
