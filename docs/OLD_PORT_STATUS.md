# Status of the old port

Up to Beta 1.2 the original game code ran in a copy of its engine and Source displayed it (the *hosted* port). The finished state of that version is on the
branch [`old-port`](https://github.com/matieo33/gunman-chronicles-source/tree/old-port). Its code is still in the same DLLs here, because the native port is compared with it and shares its HUD, menus,
light and drawing. A map converted with `bsp_to_source.py` runs this way. The port that players get is described in [STATUS.md](STATUS.md).

| State | Meaning |
|---|---|
| **Missing** | Not there |
| **Partial** | Some of it works; the note says what does not |
| **Built** | In the game, but not compared closely with the original |
| **Checked** | Compared by a tool with the original's files, code or DLLs. The game on screen may still be wrong |

## Player and game rules

| Feature | State | Note |
|---|---|---|
| Running, jumping, crouching, ladders, swimming | Checked | 200 of 200 test runs equal to the retail DLL, at 66.7 ticks a second. View bob and leaning are Built |
| Damage, health, armour, death | Built | The original code decides. No saving while dead |
| Difficulty | Built | Chosen on the menu's "New game" page |
| Saving and loading | Checked | On all 72 maps outside the game, with small differences on some. In the game tried in fights, on a train, on a lift and in a tank. "Saved..." appears after a quick save or a save from the menu, not after an autosave, as in the original |
| Level changes, maps remembering their state | Checked | 135 of 138 level changes arrive; the other three cannot be reached in play: [TESTING.md](TESTING.md#in-the-game) |
| Flashlight | Checked | Drawn with the original's formula on walls and models |

## Weapons

All eight weapons and the AI core run their original server code: damage, ammunition, timing, customization. Details in
[WEAPONS.md](WEAPONS.md).

| Feature | State | Note |
|---|---|---|
| Fists and knife, gauss pistol, shotgun, minigun, beam gun, DML, DML grenades, chemical gun | Checked | All of them hurt a bandit as with the retail DLL, tick for tick. One crash of the original is fixed: [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#one-change-to-the-original-code) |
| Weapon in the hand, its animations | Built | Placed and swayed by the original client code, drawn by Source |
| Choosing a weapon: number keys, wheel, `hud_fastswitch` | Built | Original client code. A weapon that is picked up is drawn at once when the hand is empty or `hud_autoswitch` is 1, the original's default |
| Muzzle flashes, shells, beams, tracers, bullet holes, shot sounds | Built | Original client code. The beam gun charges for 0.73 s before it fires |
| Kick of the view when shooting | Built | Original client code |
| Animation when the mode of a weapon changes | Built | Original client code |
| Boxes to push and pull | Built | 70 of the 88 in the maps move, as with the retail DLL; the others are stuck there too |
| Customization menu | Built | Original client code, on the second mouse button |
| Standard keys | Built | Changed on purpose: [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md#decision-todays-standard-keys) |
| Sniper zoom | Built | How fast it zooms was not compared with the original |
| Rockets, grenades, chemical blobs in flight | Built | |

## Monsters and characters

| Feature | State | Note |
|---|---|---|
| Behaviour of all monsters, allies and turrets | Checked | Original code; logs compared with the retail DLL on 72 maps, not identical on all of them |
| Models, animation, turning heads, attached parts | Built | The bones are Checked |
| Positions of bones and attachments on the server | Checked | All models |
| Hitboxes: head shots, damage by body part | Checked | Rule and boxes from `hw.dll`. Head x3 on easy, x2 on medium and hard; arms x1.5 and legs x1.25, except on hard |
| Paths of monsters (node graphs) | Checked | The original's own `.nod` files |
| Speech and sentences | Built | The mouth moves with the sound as in the original |
| Animation events on the client: flashes, sparks, sounds | Built | |
| Blood, gibs | Built | |
| Tank | Partial | Drives and shoots, also after loading a save. Played less than the rest. In `city3a` only the machine gun works and in `west5b` it needs fuel first: the original's rules. Touch it and press use to get in, jump to get out |

## Maps

| Feature | State | Note |
|---|---|---|
| Geometry, textures, light | Checked | All 72 files. Colours compared with the original on `city1a` only |
| Collision | Checked | All 72; the original collision trees are used |
| Doors, buttons, lifts, trains, breakables, triggers, scripts | Checked | Original code |
| Animated, scrolling and see-through textures | Built | |
| Water and lava | Checked | The original's waves, ripples and strength, and its fog under water |
| Sky | Checked | Drawn as the original draws it: [MAP_PORTING.md](MAP_PORTING.md#sky) |
| Cameras, fades, screen texts, shaking | Built | All cutscenes run from start to end |
| Flickering and switchable lights | Built | |
| Decals placed in maps (1,057) | Built | Bullet holes and blood stains are gone after loading or a level change. Limits in [MAP_PORTING.md](MAP_PORTING.md#decals) |
| The five multiplayer maps | Partial | Converted, but there is no multiplayer |

## Drawing

| Feature | State | Note |
|---|---|---|
| Light on models | Built | The original's formula; approximate on slanted surfaces |
| Sprites and glows | Built | |
| Chrome and flat shading | Built | Own shader; compared pixel by pixel in Valve's model viewer. Flat parts too dark in slanted light |
| Glow shell | Built | Same as in the original side by side on a test map, by eye |
| Beams, lasers | Built | |
| Explosions, sparks, smoke, blood, other temporary effects | Built | Drawn after all see-through things of the world and not sorted among them. How they look was not compared with the running original |
| Moving lights (flashes, explosions) | Built | The original's formula. Bullet holes and stains under such a light look a little too bright; conveyor belts are left out |

## Sound

| Feature | State | Note |
|---|---|---|
| Effects and ambient sounds | Built | Volume and distance not compared with the original |
| Loops with cue points (321 files) | Built | Not checked |
| Room echo (`env_sound`) | Built | Not compared |
| Music | Built | The original code picks the track; goes on over level changes and pauses in the menu. Needs the tracks as MP3: [GAME_INVENTORY.md](GAME_INVENTORY.md#music) |

HUD, menus, launcher and installation are the same in both ports: [STATUS.md](STATUS.md#hud-menus-installation).

## Known bugs and open differences

| # | What |
|---|---|
| 1 | One grazing trace in 10,000 misses in Source on `city1a`. Only affects Source's own traces, not the game's |
| 2 | `rebar2k` to `rebar2e`: the player arrives 1 unit off |
| 3 | `rust7d`: the player starts with another animation sequence than in the retail DLL (0 instead of 2) |

**Not bugs: the original does it too**

| What | How it was checked |
|---|---|
| Gauss pistol: rapid and charged shots start higher than the gun, at eye height | Code, and pictures of the running original |
| `west1`: the crashed ship is not in sight on arrival. It lies on the cliff above and behind the player | Pictures of the running original |
| `city3b`: the dropship flies off without a flame at its engines | The retail server DLL sends no effect during the take-off |
| `rebar2a`: an enemy near the lift always bursts. The map closes doors and a hurting field on him | Same tick, same place with the retail DLL |
| `city2a`: the HUD goes away after a second when the map is started directly from the console. Start with "New game" | Same messages with the retail DLLs |
| Some dropped weapons have meaningless angles: the original never sets them. Not visible in the port | Runner |

