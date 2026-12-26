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

## What has been checked

The state as of 2026-12-26; the dated log of single runs is in the Git history. Enter a test here when it says something new,
and replace what it makes outdated.

| What | Result |
|---|---|
| Retail unpack, game DLLs, parsing of all maps, models, sprites, WAVs, WADs | All 3,639 files and both DLLs match; no parse errors |
| Collision: all 72 maps converted | Trees identical, 72,000 of 72,000 random points agree. In the engine on `city1a`: 10,000 player moves within half a unit; 9,999 of 10,000 point traces (bug 1) |
| Colour and light | `city1a`: median difference 2 of 255 at 289 points. Water, waves, under-water fog, see-through walls and the flashlight close to photographs of the original |
| Player movement against the retail server DLL | 200 runs on 5 maps match on every tick, within 0.0021 units |
| Level changes | 282 arrivals offline: 281 exact (bug 2). The crash landing into `west1` as in the running original |
| Models and sprites | 300 and 262 without a difference in stored values and pixels; details in [MODEL_PORTING.md](MODEL_PORTING.md#checks) |
| Sounds and textures of all maps and models | Nothing missing that the original's disc has |
| Hitboxes and damage by body part | Against the retail `hw.dll` and DLL: 2,964,000 shots, 30 edge cases differ; 633 pistol shots, one differs |
| Weapons, pickups, pushable boxes | Damage, ammunition and boxes as with the retail DLLs. Fists, knife and DML grenades (3 triggers, 3 payloads): on `west2` all 4,621 lines of the log are the same, flight included; on `rebar2a` 4 of 4,586 differ |
| HUD and effects against the retail `client.dll` | HUD pictures identical; effect logs identical but for rounding in one script |
| Main menu and options against photographs | Main page, new game and quit question nearly or fully identical; other pages differ in text rendering and greyed entries |
| Memory errors and random input (AddressSanitizer) | None found: 72 maps in the runner, random effect messages, random menu input and damaged saves |
| In the game | Started, played in part, saved, loaded, menu, options, launcher, subtitles, films, quitting, a moved and renamed mod folder |
| Installer into an empty folder | 42 s on 12 threads; same maps (byte for byte) and files as the working folder. Through its window with SDK Base, and pretending it is missing. The user's own run of the first version went through. Missing where the copy lacks them: music, films, `readme.txt`. Not tried: the CD's `INSTALL.EXE`, a clean PC, adding to Steam, `sourcemods`, the Steam buttons |
| `tools/release/build.py` on a fresh clone, in a folder with a space | All built from nothing, game installed from its download and started (menu, `city1a`). On the development PC, whose tools were already installed |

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
| `melee`: fists, knife, DML grenades | 72 of 72 | 49 |

- `rust6a` crashes in mode `300`, in both DLLs at the same place: something is used there that no player can use.
- For the other logs the first difference was read. Most are the last digit of a number, the sign of a zero, or random numbers drawn in
  another order, after which the two runs drift apart. That is what another compiler causes.
- **Open:** in `rust7d` the player starts with another animation sequence (0 in our build, 2 in the retail DLL), and some weapons have
  meaningless angles, in one DLL or the other. The first is not explained; the second comes from the original's code, which never sets them
  (see [Garbage values and bad pointers](#garbage-values-and-bad-pointers)).
- Mode `melee` tries fists, knife and all kinds of DML grenades on a bandit.
- Mode `grab <weapon> <ticks>` lets a weapon fall and puts the player on it that many ticks after it has landed. Four weapons, 1 to 10 ticks each:
  he keeps all 40. Without our change to `FallThink` 24 of the 40 vanish from his hands; the retail DLL crashes at `gunman.dll` 10042A57
  (tried with the shotgun).
- Mode `fire <names> <actor>` uses the entities with these names and writes down where an actor goes, then tries the knife.
- Mode `hits <hw.dll>` compares our trace against models with the retail engine's own function; mode `shoot` fires at every hit group.
- The converted maps give byte-identical logs to the original ones in mode `touch`.

What this does not show:

- The engine layer is the same on both sides, so a mistake in it stays hidden. It follows the disassembled `hw.dll`, but except for
  the trace against models (mode `hits`) nothing in it has been compared with the original engine at work.
- What Source shows and plays: brush positions, sounds, texts, fades.
- Later differences in a log, once it has drifted apart.

### Garbage values and bad pointers

Done on 2026-12-26 with special builds that are not in the repository: the memory checker of Visual C++ (`/fsanitize=address`), and a build of the
server code that fills the memory for local variables with a chosen number at the start of every function. It found nothing that had to be changed.

| Check | Runs | Result |
|---|---|---|
| Memory checker, server code and engine layer: modes `touch`, `300`, `change`, `save`, `melee`, `shoot`, `ammo`, `push` | 72 maps each | Two kinds of report, both below |
| Memory checker, client code and its engine layer: HUD test program, five weapon slots, both fire buttons | 72 maps | Four places in the setup of the HUD, below |
| Variables that were never set, filled with huge numbers and with "not a number"; same modes | 72 maps each, twice | Only the angles of dropped or spawned things |
| The same runs: every value that goes to Source (place, angles, size, colour, frame, scale, speed; the player's; places and volumes of sounds; places of decals) | as above | Nothing else out of range. The odd numbers of beams are how the original stores them |

- The checker finds the crash in the first Mayan map when our change to `FallThink` is taken out, and nothing with it. So it does see such mistakes.
- **Angles never set:** `weapon_gausspistol`, `weapon_SPchemicalgun`, `weapon_minigun`, `ammo_dmlsingle`, `demoman_mine`. `GM_GetEntityInfo` cleans them as `hw.dll` does.
- **A script used after it was deleted** (`cinematic1`, `mayan4`, `rust6a`, `west4a`, only in mode `300`; this is the crash in `rust6a`): a
  script that is not repeatable is started a second time while the script before it still runs, and is deleted under the monster. The mistake is
  in the original's code. By the entities of the maps, no other trigger starts such a script while the one before it runs. In `rust2a` the map itself deletes
  a script; its scientist was killed and hurt at several moments during it, without a report.
- **A fourth friend past the end of a list of three** (`CScientist::FriendNumber`): `gunman.dll` finds a 0 there (10120844), our build
  something else that is no class name. Neither finds a friend.
- **The HUD's setup** reads pictures that `hud.txt` does not have (`bucket1`, `suit_empty`, `suit_full`, `flash_*`) and a fifth team colour. The
  values are for parts that Gunman never draws.

What this does not show: Source's half of the port (`gm_host.cpp`, `gm_proxy.cpp`, the client's drawing) did not run under the checker, and no
map was played through.

### In the game, without a window

`tools/ingame/hidden.py` starts the port on a Windows desktop of its own, sends it console commands and reads its console, so that tests run
beside other work. Done with it on 2026-12-26. The console showed no errors but two missing pictures of Source's server list, and the game always ended with exit code 0:

- **Level changes:** each of the 138 `trigger_changelevel` in the campaign maps, by putting the player into it. 135 arrive. `mayan0a` to
  `city3b` and `rust7c` to `rust7b` can only be used by name and have none, so they never go off. `rust4c` is a scene that goes on to
  `rust5a` by itself, so its way back to `rust4b` is out of reach, and would end in the rock there.
  Some triggers overlap the one that leads back. That does not matter in play: lifts and relays set them off while the player stands
  elsewhere. Tried the way the map does it for `rebar2b`, `rebar2i` and `rust2b`: he arrives and stays.
- **Save and load:** in fights, on the train, on a lift and beside a tank the same entities are there before and after; only what was moving had
  moved on. After the level changes only the place of the player was compared. In a tank he sits in it again, and it drives and shoots.
- **Black views:** loading in a map with `startdark`, or coming back to one, turned the screen black for 5 seconds. The original counts them
  from the start of the level (`hw.dll` 10097530, 1000CF90, 10011E16). Fixed; measured on four maps for a new start, an early
  and a late save, and on `rust1` for coming back.
- **Cutscenes:** `cinematic1` to `cinematic4`, the arrivals in `rust1` and `west1`, and `end2` with its credits, from start to end,
  two pictures a second. `end2` stays on Rewolf's logo after the last credit: the map has nothing that ends it.

- **View of the player** (`city2b`), written down for every picture: crouching on the spot goes from 64 to 30 units and stays there, standing up is
  one step of 16 units and 0.12 s for the rest, as the original's client code smooths a stair. The pistol's charged shot kicks the view up by 10 degrees and it comes
  back to 0. The view is at most one server step (15 ms) behind.
- **Mouse ship in `city1b`:** its flight ends on the last picture of the animation. Before, it was drawn at its start again for 3 or 4 pictures.
- **Gun on a rising table (`city3a`):** from the moment the gun is lifted, the distance between the two does not change (measured to 0.01 units).
- **Things shown elsewhere than they are:** `gunman_ents` says so. With a meaningless angle forced on every weapon, 3 of the 4 in `city3a` hung where they
  had appeared; now none. The user's own log had four such angles in one session. Not yet seen: a bandit's gun after a real kill.
- **Brushes that change their way of drawing:** the crate's door in `mayan8` photographed while it closes, before and after the change: see-through, then
  solid. In all 12 maps with such brushes the second models have the right materials, and one trigger each (two in `rust4a`) ran without an error.
- **"Saved...":** photographed after `save`; not there after `autosave`.

Not shown by this: sound (it was off), how it feels, and whether the timing is that of the running original.

### Movement test

`tools/movement/reference.cpp` plays scripted and random input through the retail `client.dll`: running, stopping, jumping,
crouching, falls, ladders and water. The runner's mode `play` plays the same input through the server DLL. Every 15 ms tick is compared; a
run fails at the first difference above 0.01 units.

On maps with water the two references themselves differ: the original server slows a swimming player once more, which its
client does not know. There the retail server DLL is the one to compare with.

The original runs at up to 72 frames per second, Source at 66.7 ticks. Any effect of frame length is not measured.

### To check by playing

What to try and on which map is in [STATUS.md](STATUS.md). Playing is the user's part; agents check code and data and only make short
launches to see that something starts. In the console, `sv_cheats 1` first, then `notarget` keeps monsters quiet.

### Limits of the trace test

The collision expectations of the `city1a` trace test come from our Python version of GoldSrc's trace, not from traces recorded in the running original.
