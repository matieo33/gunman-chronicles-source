# Gunman Chronicles: Source, Beta 1.3

**The whole campaign now exists as a native Source version.** Up to Beta 1.2 the original game code ran inside a layer
that imitated the old engine, and Source only displayed the result. For Beta 1.3 the player, weapons, monsters, vehicles and map logic
were rewritten as real Source code, with the original as the specification and compared against it by automatic tests.

It is still a preservation port: nothing was redesigned, and the original's quirks stay where that is possible.

**Please read before playing:** all 67 campaign maps are there and connected, but nobody has played the native campaign from start to
finish yet, and some of the latest fixes have not been confirmed in the game. Keep several saves.

---

# Part 1: What's new since Beta 1.2

## The native campaign

- All 67 single-player maps, from `city1a` to `end2`, converted and linked to each other. "New game" starts it.
- Saving, loading and level changes use Source's own systems. Health, ammunition, weapons and their settings go along, and so does the tank.
- The installer makes the native campaign from your own copy of the game, as before.
- Saves from Beta 1.2 don't carry over into the native campaign.
- The version up to Beta 1.2 is kept on the branch [`old-port`](https://github.com/matieo33/gunman-chronicles-source/tree/old-port).
- The original HUD, weapon customization menus and main menu are kept.
- Subtitles, captions and Source ragdolls remain optional in the launcher.

## Player

- Movement on land, on ladders and in water follows the original, compared step by step with the original game's DLL, including the
  ducked jump and steering in the air.
- The player collides with the world through the original's own collision data.
- Water, slime and lava with their look, waves and fog; drowning, getting the health back, and burning.
- Armour, damage, death view and loading after death by the original's rules.
- Flashlight with its battery.
- "Use" reaches as far as in the original and makes its two sounds.
- Room echo, screen messages, chapter titles, fades and dark starts.

## Weapons

- All of them, with every setting: gauss pistol (single, bolt, rapid, sniper), shotgun, minigun with coolers, fists and knife, beam gun,
  DML rocket launcher, DML grenades with tripmines, and chemical gun.
- Damage, firing rhythm, ammunition, overheating and animations of the gauss pistol, shotgun, minigun, fists, beam gun, grenades and
  chemical gun were compared with the original code in 44 test cases. The launcher's flight paths were compared with the previous version.
- Mounted guns, muzzle flashes, tracers, shells, bullet marks, rocket trails, and bubbles from shots under water.

## Monsters and characters

- **People:** bandits (also with miniguns), demomen, Gunmen, scientists, the hostile scientist, unarmed men, the AI girl, and the General as the final boss.
- **Animals and aliens:** raptors, microraptors, scorpions of both sizes, crickets, beaks and their birther, xenomes and embryos, critters,
  maggots, gators, ouranos, renesaurs, alien tubes and their queen, hatchetfish, manta, eagle, dragonflies.
- **Machines:** rustbits, rustbots, their friendly kinds, training bots, rust gunners, friendly gunners, sentries, chopper, rust flier,
  dart trap, target rockets, and the scripted tank.
- Who attacks whom, blood, gibs, field of view and hit boxes come from the original's own tables.
- Monsters think, wake up, animate and attack in the original's rhythm. Fights with 21 kinds of monsters were compared with the original.

## Tank

- Driving, shell, rocket, guns, fuel, HUD, getting in and out. Its course matches the original's almost exactly.
- It goes along through level changes and saves.

## World

- Trains, lifts, doors, triggers, cameras, spawners, scripted scenes, switched lights, conveyors, rotating brushes, chargers, meteors,
  holograms and the decoration of every chapter.
- Crates can be pushed, pulled and broken, and float where they float in the original.
- All 789 things to pick up lie where they do in the original.
- Models are lit by the original's formula, including lights that are switched or move.
- Walls no longer muffle sounds on native maps, as in the original.

## Controls (changed on purpose)

New standard keys, closer to today's habits. They apply to new installations and "Use defaults"; existing settings are kept.

| Key | Now | Original |
|---|---|---|
| Left and right arrow | Step sideways | Turn |
| C | Crouch | Swim down |
| X | Swim down | |
| F5 / F9 | Quick save / quick load | F6 / F7 |
| F12 | Screenshot | F5 |

- The keys for looking around by keyboard no longer do anything by default.
- The mouse is read directly, without Windows' acceleration.
- Weapon customization stays on the right mouse button. Every key can be changed in the menu.

## Menu, loading and replays

- The original loading picture now also shows when you use Source's own menu, and no longer sits on a black background.
- Mouths follow the right sound when a character makes two at once.
- **Free camera in replays:** `cl_demoviewoverride 0.5` flies through a recorded demo with the movement keys and mouse; the number is the speed.
- Replays no longer start with a tipped-over view.

## For reporting bugs

- `gunman_mark <words>` notes the place, direction and everything that is playing in `gunman_marks.txt`. Useful on a key:
  `bind F8 gunman_mark`.
- `gunman_sounds 1` or `2` lists sounds as they are heard; `gunman_sounds_now` lists what is playing. No cheats needed.

## Licence and documents

- The port's own code is now under the **PolyForm Noncommercial License 1.0.0** instead of 0BSD.
- New [guide to porting other GoldSrc games to Source](https://github.com/matieo33/gunman-chronicles-source/blob/main/docs/PORTING_GUIDE.md).

## Known issues

- The first time a map starts, its monsters stand still for about a second while Source works out their paths.
- Not played through from start to finish. Rarely tried or never seen at work: the end after the final boss's death, the rust flier's crash, the
  dart trap, the scripted tank's rocket, the small sentry, the renesaur and the tube queen.
- Monsters may still glide while standing. The likely cause is fixed, but not proven. With cheats on, the console then says `GN GLIDES`; please report that line.
- Distant sounds fade differently from the original, and some can be heard that would be silent there.
- Things set off by triggers come 15 to 75 ms later than in the original, a little more after loading.
- Over long distances and when looking for cover, monsters use Source's paths and may go another way than in the original.
- At slanted sides of some moving objects the player stands up to a unit higher or lower.
- No multiplayer.

---

# Part 2: Full development log

Everything between Beta 1.2 and Beta 1.3, in order. Many of the faults listed here arose and were fixed while the native version was being built,
so they were never in a public release.

## Replays

- Free camera with the movement keys and mouse; no tipped view at the start of a replay.

## First native maps

- `west4b` on Source's own movement, weapons and AI: the gauss pistol and the bandits.
- `west4a`: demoman, scorpions, unarmed man, grenades, mines, rockets, crates to push, items, and the level change between both maps.
- Models lit without Source's slow blending.
- DML rocket launcher with every launch, flight, detonation and payload setting.
- The original HUD and menus connected to the native code; rocket ammunition, the demoman's drop, and trails drawn as in the original.

## Safety net and foundations

- Automatic test that plays native maps and compares movement, damage, saving and level changes with the original.
- The map converter stops and lists anything it would lose.
- The original's collision data stored in the maps and used for the player.
- Fixed: no acceleration when ducked or walking slowly, the missing ducked jump, steering in the air, damage to one hit group, the player
  starting 36 units too high.
- The original's tables for relations, monster values, items and ammunition. Nobody attacks those whom they only fear.
- The suit is worn from the start, without Half-Life 2's sprinting, zoom, light and HUD.

## World logic

- Paths, trains, triggers, spawners, explosions, cameras and switched lights, compared with the original code.
- Fixed: explosion and shot damage to crates, the reach of explosions, the direction of pushes, speed lost when teleporting, the unarmed man's eye height.

## `west3b`

- Raptor and chopper with their behaviour, flight, fire and crash.
- Shots meet the player in the original's pose and hit boxes.
- Monsters think at the original's pace and play animations to their end; named ones stay calm for their first 5 seconds.

## All weapons

- Shotgun, minigun, fists and knife, beam gun, DML grenades, chemical gun and the sniper shot.
- Fixed: hand grenades that slid on, being pushed by one's own fumes, ammunition taken piece by piece from a weapon one already has, the
  chemical gun using the last mixture when empty.

## Player and presentation basics

- Movement in water, slime and lava, and the look of liquids.
- Drowning, burning, armour, flashlight, death view and loading after death.
- Messages, fades, dark starts, the HUD switch and subtitles.
- Fixed: armour wore off twice as fast, a player stuck in a wall was moved out, a dead player could not go on, the player was held for three
  seconds after a new game.

## The West chapter

- All twelve maps from `west1` to `west6e`, on foot and in the tank.
- Tank, sentry, large scorpion, cricket, microraptor, manta and target rockets.
- Monsters go around obstacles as in the original.
- Fixed: shots stopped at the box around a body instead of hitting its parts, the bandit's fast shots flew the wrong way, raptors bit too fast,
  monsters did not wake up at a new enemy.

## The whole campaign

- The remaining chapters: all 67 maps complete and connected, with all their monsters, robots, characters, the General, holograms, meteors and decoration.
- Fixed: attacks that were ready were lost, so the General walked before he fired and stomped twice; the xenome's dart did 8 points instead of 3;
  monsters took three thoughts to wake up instead of one.

## Sound and picture

- Sounds, breakables, glow, blood, rocket fire, bubbles, shells of light and the flash of damage in god mode as in the original.
- The laser spot shines past what is near it. The reach of bites and sight through fences follow the original.
- Fixed: idle animations cut short and heard twice, silent wading monsters, rockets fired under water that splashed.
- Fixed: clips fell through crates (`west1`), weapons hung in the air (`rust4a`, `rebar3d`), floating crates sank (`rebar3d`).

## First playtest

- Launcher support, the new standard keys and direct mouse input.
- Fixed: the full echo lay over every sound; the weapon in the hand shifted when looking up and down.

## Second playtest

- Maps start without a weapon, and `city2a` begins with the right HUD.
- Fixed: hands bobbed twice, mouth movement, a jump or old pose after scripted scenes, missing shotgun and minigun flashes, shots that were first
  seen at the eyes.
- Fixed: dialogue timing in `city2a`; weapons left in the shaft of the rising tables in `city3a`.
- Walls no longer muffle sounds. New commands to list sounds and mark places.

## Third playtest

- Fixed: wrong pose of the ships in `city1a` between scripts, flickering mouths, the tables of `city3a` again, the train stopping on the way into `city1b`,
  doors of `city3b` closing after loading.
- Fixed: fists, knife, cries and steps in water were silent.
- Fixed: crash when a Gunman was hit.
- Fixed: Gunmen, bandits and demomen bent down while shooting, and their shots raised purple dust.

## Fourth playtest

- Marked bandits in `rebar2a` carry a minigun and drop one minigun instead of two pistols.
- The monster in the tank of `rebar2b` can break away.
- Bodies no longer burst too easily, and pieces of bodies come to rest.
- Monsters should no longer glide while they stand (likely cause fixed, not proven).
- Fixed: missing flash at the barrel, the sniper beam that stayed, the pickup distance, cut-off shadows under models.
- The ragdoll option and the original loading picture work with the native maps.

## Fifth playtest

- Fixed: crash with ragdolls on after a wall or crate broke.
- Checked and left alone because the original does the same: the deadly lock and the two strong explosive crates in `rebar2a`, enemies that keep hunting
  the player after loading, and the spread of the weapons.

## Sixth playtest

- `end1`: the General and the mainframe's gunner find their ways, so that their duel can take place.
- Fixed: the General's kata gun and the beam gun's balls flew in the wrong direction.
- Mounted guns can be used (`rebar3b`), let go beyond the original's distance and turn with the view.
- Fixed: the flooded doors of `rebar3d` stayed shut, and other things that share a name with something of another kind.
- Fixed: black background on the webs of `rebar3b`.
- Fixed: healing stations, rotating objects, holograms, the manta and the beam gun could be heard for ever.
- The large creature of `rebar0a` moves; the flashlight no longer shines from inside the tank; monsters are no longer switched off after loading maps
  without path points.

## Last steps

- A tool that makes the monsters' path networks ahead of time, for development. The installer doesn't use it yet.
- The native port became the main version, the installer makes it, and the old port moved to its own branch.
- New licence, PolyForm Noncommercial 1.0.0, and the guide to porting other GoldSrc games.
