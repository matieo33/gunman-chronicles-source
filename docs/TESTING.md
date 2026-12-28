# Testing

A feature is faithful when it matches a measurement of the original, not when it works.

## References, in order

1. The retail game from the disc.
2. The reconstructed code: exact game-logic values and order of operations.
3. The recompilation ([sp00nznet/gunman](https://github.com/sp00nznet/gunman)): runs that can be instrumented. Not for visuals.

The original's behaviour can depend on frame rate, so use its `fps_max` default of 72 and note version, map, difficulty and
frame rate with every measurement.

The port since Beta 1.3 is native: its results are under [Native maps](#native-maps). The sections before that concern the [old port](OLD_PORT_STATUS.md) ("hosted"), which is the reference
for it, and what both share: files, light, models, HUD and menus.

## What has been checked

| What | Result |
|---|---|
| Retail unpack, game DLLs, parsing of all maps, models, sprites, WAVs, WADs | All 3,639 files and both DLLs match; no parse errors |
| Collision: all 72 maps converted | Trees identical, 72,000 of 72,000 random points agree. In the engine on `city1a`: 10,000 player moves within half a unit; 9,999 of 10,000 point traces |
| Colour and light | `city1a`: median difference 2 of 255 at 289 points. Water, waves, under-water fog, see-through walls and the flashlight close to photographs of the original |
| Player movement against the retail server DLL | 200 runs on 5 maps match on every tick, within 0.0021 units |
| Level changes | 282 arrivals outside the game: 281 exact |
| Models and sprites | 300 and 262 without a difference in stored values and pixels; details in [MODEL_PORTING.md](MODEL_PORTING.md#checks) |
| Sounds and textures of all maps and models | Nothing missing that the original's disc has |
| Hitboxes and damage by body part | Against the retail `hw.dll` and DLL: 2,964,000 shots, 30 edge cases differ; 633 pistol shots, one differs |
| Weapons, pickups, pushable boxes | Damage, ammunition and boxes as with the retail DLLs |
| HUD and effects against the retail `client.dll` | HUD pictures identical; effect logs identical but for rounding in one script |
| Main menu and options against photographs | Main page, new game and quit question nearly or fully identical; other pages differ in text rendering and greyed entries |
| Memory errors and random input (AddressSanitizer) | See [Memory errors](#memory-errors) |
| Installer into an empty folder | All 67 native maps; the 63 whose original is the disc's are the same, byte for byte, as converted by hand (the copy used has 4 changed maps). The result started, saved, loaded and quit in a hidden window. Not tried: the CD's `INSTALL.EXE`, a clean PC |
| `tools/release/build.py` on a fresh clone, in a folder with a space | All built from nothing, game installed from its download and started. On a PC that already had the tools |

## Map logic without the game

[tools/logic/runner](../tools/logic/runner) plays each original map through the engine layer. It touches every trigger, uses
every button, takes every level change, and saves and loads. It does this with the port's build and with the retail DLL, and
logs every entity, sound, message and console variable.

| Mode | Runs to the end | Same log |
|---|---|---|
| `touch`: triggers, and what a player can press | 72 of 72 | 51 |
| `300`: also uses what a player cannot | 71 of 72 | 32 |
| `change`: every level change and back | 72 of 72 | 63 |
| `save`: save, load, go on | 72 of 72 | 62 |
| `melee`: fists, knife, DML grenades | 72 of 72 | 49 |

- `rust6a` crashes in mode `300`, in both DLLs at the same place: something is used there that no player can use.
- For the other logs the first difference was read. Most are the last digit of a number, the sign of a zero, or random numbers
  drawn in another order, after which the two runs drift apart. That is what another compiler causes.
- Open: in `rust7d` the player starts with another animation sequence (0 in the port's build, 2 in the retail DLL).
- Mode `grab <weapon> <ticks>` lets a weapon fall and puts the player on it that many ticks after it has landed. Four weapons,
  1 to 10 ticks each: all 40 are kept. Without the change to `FallThink`, 24 of the 40 vanish from the player's hands; the
  retail DLL crashes at `gunman.dll` 10042A57 (tried with the shotgun).
- Mode `fire <names> <actor>` uses the entities with these names and writes down where an actor goes, then tries the knife.
- Mode `hits <hw.dll>` compares the trace against models with the retail engine's own function; mode `shoot` fires at every hit group.
- The converted maps give byte-identical logs to the original ones in mode `touch`.

What this does not show:

- The engine layer is the same on both sides, so a mistake in it stays hidden. It follows the disassembled `hw.dll`, but except
  for the trace against models (mode `hits`) nothing in it has been compared with the original engine at work.
- What Source shows and plays: brush positions, sounds, texts, fades.
- Later differences in a log, once it has drifted apart.

## Memory errors

Done with special builds: the memory checker of Visual C++ (`/fsanitize=address`), and a build of the server code that fills
the memory for local variables with a chosen number at the start of every function. All 72 maps, in all modes of the runner,
and the client code in the HUD test program. Nothing was found that had to be changed.

- The checker does find the crash behind the change to `FallThink` when that change is taken out.
- Angles that the original never sets: `weapon_gausspistol`, `weapon_SPchemicalgun`, `weapon_minigun`, `ammo_dmlsingle`,
  `demoman_mine`. `GM_GetEntityInfo` cleans them as `hw.dll` does.
- A script used after it was deleted (`cinematic1`, `mayan4`, `rust6a`, `west4a`, only in mode `300`; this is the crash in
  `rust6a`): a script that is not repeatable is started a second time while the script before it still runs. The mistake is in
  the original's code. By the entities of the maps, nothing in play starts such a script that way.
- `CScientist::FriendNumber` reads a fourth friend past the end of a list of three. It never finds one, in either DLL.
- The HUD's setup reads pictures that `hud.txt` does not have, and a fifth team colour. They are for parts that Gunman never draws.

Source's half of the port (`gm_host.cpp`, `gm_proxy.cpp`, the client's drawing) did not run under the checker.

## In the game

`tools/ingame/hidden.py` starts the port on a Windows desktop of its own, sends it console commands and reads its console.
Done with it:

- **Level changes:** each of the 138 `trigger_changelevel` in the campaign maps. 135 arrive. `mayan0a` to `city3b` and `rust7c`
  to `rust7b` can only be used by name and have none, so they never go off. `rust4c` is a scene that goes on to `rust5a` by
  itself, so its way back to `rust4b` is out of reach.
- **Save and load:** in fights, on the train, on a lift and beside a tank the same entities are there before and after; only
  what was moving had moved on. In a tank the player sits in it again, and it drives and shoots.
- **Black views:** maps with `startdark` are black only in their first seconds, also after loading or coming back. The original
  counts from the start of the level (`hw.dll` 10097530, 1000CF90, 10011E16).
- **Cutscenes:** `cinematic1` to `cinematic4`, the arrivals in `rust1` and `west1`, and `end2` with its credits, from start to
  end. `end2` stays on Rewolf's logo after the last credit: the map has nothing that ends it.
- **View of the player:** crouching, standing up and the kick of the pistol's charged shot, written down for every picture.
  The view is at most one server step (15 ms) behind.
- **Brushes that change their way of drawing:** in all 12 maps with such brushes the second models have the right materials, and
  one trigger each (two in `rust4a`) ran without an error.

This does not show sound, how the game feels, or whether the timing is that of the running original.

The native maps ([STATUS.md](STATUS.md)) were started many times in a hidden window and checked by screenshots and
console, before the regression test [below](#native-maps) existed:

- `west4b`: running, jumping, a ladder, all three kinds of shot, a fight with both bandits, a head shot, the gun at the window. This map
  was also played once.
- Both maps: saving and loading, and the way from one to the other and back with health and ammunition.
- `west4a`: the four bandits climb out of their pits and fight; the demoman lays his mine, fires homing rockets, throws grenades, kicks and
  shoots; mines go off near the player and hurt; scorpions charge, sting, die by shots and underfoot; bodies stay; a box is pushed, pulled
  and shot open; armour is picked up; the piano sounds.
- DML launcher in `west4b`: guided, homing and spiral flight, timed and tripped detonation and clusters, each fired from the same place in
  the hosted game too. The rockets' places agree within a few units until they hit; clusters scatter at random. A tripmine is still there after
  loading and goes off when one walks through its beam. The settings survive saving and the level change.
- The original's HUD and its menus for pistol and launcher, the flash of a hit, weapon selection. A dead demoman left a rocket in 3 of 14 cases.
- The hosted `west4a` with this branch's DLLs: launcher, menu, saving and loading as before.
- With the tables: a fight with two bandits, bursting monsters and the HUD in `west4a`; the hosted `west4a` and `west3b` start as before.
- Not tried: how the suit's voice sounds, the prisoner whose death sets something off, `func_monsterclip`. Nobody has played `west4a` through.

`west4a`, `west4b` and `city1a` for the normal port convert to the same bytes as before.

## Movement test

`tools/movement/reference.cpp` plays scripted and random input through the retail `client.dll`: running, stopping, jumping,
crouching, falls, ladders and water. The runner's mode `play` plays the same input through the server DLL. Every 15 ms tick is
compared; a run fails at the first difference above 0.01 units.

On maps with water the two references themselves differ: the original server slows a swimming player once more, which its
client does not know. There the retail server DLL is the one to compare with.

The original runs at up to 72 frames per second, Source at 66.7 ticks. Any effect of frame length is not measured.

## Native maps

`tools/ingame/native_test.py` ([BUILDING.md](BUILDING.md#testing-the-native-maps)) starts `west3b`, `west4a` and `west4b` unseen and checks:

| Part | Result |
|---|---|
| Movement, 60 runs a map, the input of the movement test above | `west4b`: all 60 equal to the retail DLL within 0.01 units. `west4a` and `west3b`: 55 of 60 |
| The same in water (`mayan6`) and lava (`rust6c`): swimming up and down, against walls, at the surface, out over edges | `mayan6`: all 60. `rust6c`: 59 of 60 |
| Tables: who is at odds with whom, values of the kinds of monster, items | All 441 pairs and all 27 kinds as in the bytes of the retail `gunman.dll`; the 29 items as in the messages of the original code |
| What the monsters of the map think of each other, through Source's functions | All pairs as in the table |
| Ammunition picked up when empty, almost full and full; `player_giveitems` | Amounts and limits of the original |
| Suit, at the start, after loading and after level changes | Worn, with its voice; the original's light; no sprinting, zoom or HUD of HL2; `sv_maxvelocity` 2000 |
| Bursting of a monster of each class | Number of pieces and blood as the original's tables say |
| The pistol's single shot at every part of the bandit, demoman, scorpion and unarmed man | Damage and ammunition as in `skill.cfg` and in the original code |
| Saving and loading | Position, health and ammunition the same |
| Level change through the real triggers, there and back | Same place against the landmark, health and ammunition the same |

The other runs, five each of `west4a` and `west3b` and one of `rust6c`, are listed in the script (`ROUNDING`); a difference in any other run is a fault. In three of those of `west4a` the hosted port, which
runs the original code, parts from the retail `client.dll` too. In the other two the paths part after a difference of less than 0.001 units. Those of `west3b` and
`rust6c` are rounding: the original parts from itself at that place when it starts 0.00004 to 0.002 units away. What follows the
first difference in such a run says nothing.

With the jump one unit too high (46 instead of 45) the test fails on both maps: only 4 of 120 runs still agree. With one changed relation (bandits
and the player), and with HL2's sprinting, zoom and light let through, it fails too.

The test leaves out moving brushes and monsters in the way. It does not cover fights, rockets, sounds or the look of anything.

Tried in hidden windows:

| Part | Seen |
|---|---|
| Drowning in `mayan6`, with 60 health | After 12 s one loses 3, 4, 5 and then 5 points each second; at the surface it all comes back, 10 every two seconds |
| Lava in `rust6c` | Kills within a few tenths of a second |
| Armour | Of 7 points of damage 1 goes to health and 2.8 to the armour, of 20 points 4 to health, as in the original's formula |
| Death in `west4a` | The view falls to the floor and tips over; the weapon goes; after a key the last saved game loads |
| Flashlight | Lights walls and brush entities; its battery is on the HUD |
| Opening of `city1a`, credits, fade, HUD off and on, subtitles; the chapter's title in `rust5a` | Shown. `gametitle` shows nothing in the original either: `titles.txt` has no `GAMETITLE` |

Not tried: slime, `player_weaponstrip`, how drowning and the flashlight sound.

What the player's tests found, all repaired: armour took twice the wear (HL2's); a player stuck in a wall was moved out by small steps that the original only
tests; a dead player could not go on; HL2 holds the player for three seconds after a new game.

`tools/ingame/logic_test.py` compares the world's logic. It makes a map from the walls of `west4b` with its own list of entities, plays 31 seconds of
it with the original code (in the runner) and with the native code, and compares every tick where 46 things are and what they do: trains, a lift
and a press with the player under it, monsters and ammunition from spawners, boxes beside explosions, two cameras, the player pushed, thrown,
teleported and hurt, and 32 lights whose style shows who was used, how and when.

| Part | Result |
|---|---|
| All 46 things, from the start | Agree within 5 ticks and 2.5 units (4.5 for the fastest train, 4 for the player, 3.5 for the press), 6 points of health |
| The same with saving and loading at 14 s | Agree within 12 ticks. A trigger that fires every second under the player: 17, see below |
| Death of a spawner's monster | Up to 40 ticks earlier or later: that depends on Source's animation |

After loading, such a trigger once waits 6 to 8 ticks (0.1 s) longer, in all 11 to 14 ticks later than the original; the same with saves at 13.6, 14.05, 14.19 and 14.6 s.

With trains that ignore being used it fails. What it found, all repaired: explosions and shots did the wrong damage to
boxes; explosions did not reach what the original's reach; a push with a direction pushed from a turned box; a push that works once did not;
teleporting lost the speed; the unarmed man's eyes were 20 units too low.

It also flies a chopper through `west3b` for 46 seconds. For the first 9.5 seconds place, direction and health agree as above. After that it has to be
where the original comes by within 120 ticks and 130 units: the original itself strays that far when it starts 2 units lower.

`tools/ingame/fight_test.py` compares what fights do to a player who stands still in `west3b`:

| Part | Original | Native |
|---|---|---|
| Player's outline for shots, 41 x 49 lines from the front, standing and crouched, looking four ways | 445 to 594 hit | The same but for 2 to 35 lines |
| Raptor, three places | First hurt after 7.3, 8.2 and 6.6 s; a bite every 0.62 to 0.63 s, 5 points | After 7.0, 7.9 and 6.6 s; a bite every 0.63 to 0.66 s, 5 points |
| Large scorpion, three places | After 7.4, 8.0 and 7.0 s; every 0.48 s, 5 or 7 points | After 7.3, 7.7 and 6.9 s; every 0.45 to 0.51 s, 5 or 7 points, see below |
| Microraptor, three places | After 6.9, 8.7 and 6.6 s; every 0.70 s, 3 or 5 points | After 6.9, 8.5 and 6.6 s; every 0.69 to 0.70 s, 3 or 5 points |
| Cricket | Harmless | Harmless |
| Sentry, three places | Dead at the first burst, after 2.0 to 2.5 s | The same, after 2.0 to 2.4 s |
| Bandit, points in a fight of 14 s, mean of six places | 18 | 24 |
| Chopper's hits in a main burst of 12, mean of 12 places | 4.2 | 4.7 |

The large scorpion does not always sting for 7 points. When it comes to stand 64 to 80 units away it could charge and strike, charges, and has lost the blow. The original
does that too: at 4 of 16 starting places, 4 units apart. The test therefore only asks for no other damage than the original's.

Aim and spread are random in both, so the number of hits of one place says little; the test allows 2 hits of the chopper and 9 points of the bandit between the means.

What it found, all repaired: raptors bit every 0.53 seconds; the bandit's fast shots flew in a wrong direction and never hit; shots hit beside the head,
because the box around the player stopped them; monsters did not wake up at a new enemy, so the bandit shot before he dodged and others came too early;
bandits found no way round a post and hid.

Looked at in hidden windows in `west3b`: the scripted start of the chopper, its flight, smoke, fall, crash and pieces; the raptor's bite, wound and death; the
first two raptors switch their two screens and beeps when shot; the crate's spawner makes its raptor. Not tried: a raptor that flees or eats.

The monsters of the other chapters, four fights each (the endboss eight, at his place in `end1`), harm to a player who stands still, 100 at most:

| Part | Original | Native |
|---|---|---|
| Beak | 56, first after 6.6 to 8.6 s | 59, after 6.5 to 8.7 s |
| Xenome | 22 | 24 |
| Critter | 35 | 33 |
| Gator | 40 | 42 |
| Alien tube | 25 | 25 to 48 in four runs |
| Rustbit | 24 | 35 |
| Rustbot | 66 | 66 |
| Rust gunner | 74 (85 over 40 fights) | 82 |
| Hostile scientist | 95 | 100 |
| Maggot | 9 | 10 |
| Ourano | 0 | 0 |
| Endboss | 88; stomp after 7.3 s, first rocket after 10.3 to 15 s | 92; after 7.1 s, 9.8 to 14.7 s |
| Rust flier in `rust2b` and `cinematic3`, place along its path | | At most 26 and 2 units off |
| Hatchetfish in the water of `rebar3b`, 8 places | 65 units a second, 8 bites | 67 to 68 units a second, 3 to 8 bites in four runs |

The test allows 30 points between the means, 40 units for the flier and 10 units a second for the fish. Chance decides much in these fights, so it finds a wrong attack,
damage or rhythm, but not a small shift in how often something hits.

What it found, all repaired: the xenome's dart did 8 points instead of 3 (two classes with one name); every attack with its own clock was lost when it became ready as the monster
woke or as a schedule ended, so the endboss walked before it fired and stomped twice; monsters took three thoughts to wake instead of one.

**The whole campaign.** All 67 maps convert without a loss, start in a hidden window and stay up. From `city1a` on, every map was entered by a level change from the one before,
95 changes in all, and each left the game running. That was done from the console, not on foot, and shows neither that a chapter can be played through nor that its scenes work.
Source reports a few things as stuck in a wall (furniture in `cinematic1`, `mayan0a`, `rebar2f`, `rebar2g` and `rebar2j`, a gunman in `mayan1`, a bandit in `west6a`); that was not looked into.

The rest of the West chapter:

- **Tank:** driven with the same keys in the original (retail DLL) and natively. Its place is at most 0.03 units off, 3 where it scrapes along walls and when it fires.
- **Level changes:** all eleven links between the twelve maps, both ways, on foot; `west5b` and `west6e` also in the tank. Saving and loading in the tank.
- **Manta and target rocket** (`west3a`, `west3b`): the manta flies the same way (0.13 s behind); its bombs kill a player under its path at the same moment (16.6 s).
  The rocket hits after 4.71 s (original 4.65 s) for 80 points, as in the original.
- **Rotating brushes** (`west6b`): at the end 2.4 degrees off at most.
- **Health charger** (`west6e`): gives its 50 points and is empty.
- **Pictures** of the hosted and the native maps beside each other: the same scenery.

**The duel in `end1`.** The retail DLL in the runner, with a player who is moved from place to place to lead the General on (three runs):

- The General only follows while he sees the player, otherwise he stands. Led west he goes from 320 -1759 by 225 -885 to -226 -417, or by 113 -389 to -21 -180.
- The mainframe's gunner sets out when he is called, waits about 20 s at the gate until it has risen, and stands at -1344 -193 about a minute after setting out.
- Once they see each other the gunner stays where he is and fires one volley after another. Undisturbed he lost no health in the whole duel. When xenomes attack him he turns to them,
  walks about and loses health: from 75 to 30 in one run, to 59 in another.
- The hit boxes, bones and attachments of the converted `endboss.mdl` (64 boxes) and `aigunner.mdl` (11) are the original's, and the kata gun's boxes stay when it is shot off, as in the original.

Natively only the ways were computed, with the graph and the collision of the map: the places above can be reached by both. The fight itself has not been run.

**Weapons on the tables of `city3a`.** The retail DLL in the runner, with the map's own managers fired: minigun and shotgun end at -540.97, the gauss pistol at -539.97, the DML launcher at -363.97.
The native rule, computed outside the game with the collision trees of the converted map, gives the same four heights. The holograms of the same map play at random with the retail DLL too:
the beaks seven animations, the tubes four.

**Networks of paths, all 67 maps.** Made ahead of time with `node_graphs.py`: each holds as many points as its map, and Source took each as it is when the map was started again.

**Sounds, all 67 maps.** For the first seconds of each map the sounds of the native code were compared with those of the original code in the runner: file, channel, volume, reach and pitch.
What is left is chance (which of several sounds, who sees whom first, where a meteor falls) and what the runner lacks, the client. Two sounds that
`rebar2l` and `city3b` name without `.wav` are silent, as in the original: its loader (`hw.dll` 10077F25) takes the name as it is and doesn't find them. Repaired: the gators' wading, idle sounds heard twice, a rocket fired under water that splashed. How it sounds was not judged by ear.
Since then sounds behind walls are no longer muffled, and the tools for listening are new ([NATIVE_TRIAL.md](NATIVE_TRIAL.md#finding-out-where-the-sound-is-wrong)). Neither was run.

**Things to pick up, all 67 maps.** All 789 lie where they do in the original. Things that begin inside something solid sink slowly in both. Repaired: a clip in `rebar3b` came to
lie on the floor instead of sinking through it; in `rebar3d` the four crates in the water sank and a clip with them. They float now, on the same course as in the original
(same height at the same tick in the first dip, 0.03 units at rest; one touches the ground 6.5 units higher when it dips), and the clip hangs where the original's does. A clip fell through the crate it lies on in `west1`,
and weapons that fall past a wall hung in the air (`rust4a`, `rebar3d`). Saved and loaded in `west1`, `mayan6`, `rust4a` and `rebar3b`: all are there again, a clip saved in the
middle of its fall falls on at the same speed, and what lies there can be taken.

**Looked at in hidden windows:** four views of each of the 67 maps beside the hosted port (in `west4a`, `west4b` and `end1` some of the hosted ones could not be used); laser spot and rocket at a near wall; bubbles in `mayan6`; the flash with `god`;
the fade at the start of `rust1`, `west1` and `rust4a`; the white shell of the AI girl and the purple one of the rust flier when hit; blood of a bandit. Heard: both sounds of "use".
Not seen: blood of a scorpion on a wall, the pieces of breakables and ricochets beside the original.

Not tried: that a sentry is hurt by the tank's guns only, speakers and CD music, playing the chapter through.

`tools/ingame/weapon_test.py` compares the weapons. The original code (in the runner) and the native code get the same buttons at the same ticks, in front of a wall, a
man and a raptor, in 44 parts: every weapon with its settings, 14 mixtures of the chemical gun, tripmines, overheating, coolers, picking up.

| Compared | Allowed difference |
|---|---|
| Ammunition, each time and its amount | 2 ticks (30 ms) |
| Animation of the weapon, except the idle ones and the sniper shot, which chance can replace | 4 ticks |
| Damage to wall, man and raptor, each time and its amount | 2 ticks, 1 point (2 for up to three hits); of long series of fumes the first five hits and the number, within 4 % |
| Damage to the player | 2 ticks, 6 points; from an overheated beam gun 8 ticks |
| Heat of minigun and beam gun | 1; beam gun 6, as it heats in steps |
| Flight of blobs: start and end | 2 and 4 ticks, 16 units; 40 where the pressure spreads them |
| Speed the player gets from his own shots and explosions | 25 units/s |
| Shotgun and DML grenades, whose pellets and pieces are chance | Ammunition as above; the damage of the whole part within 60 points or 60 %; flight, heat and animations are not judged |
| Ball lightning (`beam 413`) | Only that it flies and does damage, and that the player loses nothing but the 40 points of overheating |

All 44 agree. The clusters of a grenade live 0.8 to 4 seconds by chance; their parts of the test wait for them. The bouncing blob (`chemicals 1355`) has wider limits: it starts a tick later and so meets the floor elsewhere.

What it found, all repaired: a hand grenade slid on over the floor instead of coming to rest; the damage of one's own fumes pushed the player; a weapon one already
has gave its ammunition piece by piece; the chemical gun without chemicals used the settings of the last mixture.

Looked at in hidden windows: every weapon in the hand and firing, the sniper's zoom, bullet holes, grenade explosions, the three kinds of beam with ball lightning, blobs, splashes and
stains. Not judged: how the weapons sound and feel.

Not in these tests: the target of a `trigger_hurt`, sounds, how lightning, camera view and lights look. Seen in hidden windows: the three cameras of `mayan8` show their view and
give it back; a named light in `rust2a` and one in `rebar2e` goes out on the wall and on a man beside it. The hosted `city1a`, `rust2a` and `west4a` start with the same DLLs.

What `native_test.py` found when it was new, all repaired: no acceleration when ducked, when walking slowly and in many directions when running; the ducked jump
without crouching ("double duck") was missing; steering in the air ignored the leaning view; the world stopped the player up to 3 units
too early at slanted walls and held them in the air at some places; Source's physics pushed the player away from such walls; hits on the demoman's
second head box did a third of the damage; the player started 36 units too high.

**Bodies, retail DLL in the runner, `rebar2a`.** How a bandit falls depends on where he is hit: chest or stomach from the front `diebackwards`, from behind `dieforwards` (`diesimple` without 64 units
of room), from the side `diesimple`, in the head `dieheadshot`. Three of the five bandits (at 1308 96, 1432 744 and 840 1080) have the flag 512: they fade and are gone 5 to 6 seconds after their death.
The other two and the scientists stay. An ordinary bandit drops two pistols, one with a minigun drops that.

**Lock of `rebar2a`, retail DLL.** The button of the lock switches on `smacka` for 5 seconds, a `trigger_hurt` of 1000 over the whole lock that only hurts monsters. A bandit in it is torn to pieces after 6 ticks; without the button he lives.

**Explosives of `rebar2a`, retail DLL.** Two crates of 200 points and 500 units each stand together, and one sets off the other. What a shot at them costs a player without armour:

| Distance (units) | 122 | 221 | 271 | 321 | 374 | 438 |
|---|---|---|---|---|---|---|
| Damage | 319 | 241 | 201 | 161 | 114 | 68 |

With 100 armour it is 80 instead of 279 at 171 units. The native rule is the same one (`GN_RadiusDamage`); worked out, it gives a little less.

**Memory in saves, retail DLL.** A bandit who had seen the player goes on towards him after loading, although the player is far away by then; one who had not stays where he is. The original saves the enemy, where he
was last seen and the state (`CBaseMonster::m_SaveData`). A native save holds the state too.

**Spread.** The cones of the player's weapons, and of bandits, chopper, tank and rust flier, were compared with the original's code: the same numbers and the same distribution (`GN_Spread`).

## Not measured yet

Projectiles, AI, sounds and timings against the running original. The collision expectations of the `city1a` trace test come
from a Python version of GoldSrc's trace, not from traces recorded in the running original.
