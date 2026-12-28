# Gunman Chronicles: Source

This is *Gunman Chronicles*, the Half-Life total conversion that Rewolf Software turned into a full game in 2000, running
on the Source engine.

It's a port, not a remake. The maps, models, sounds and lighting are the original ones, converted. Since Beta 1.3 the game
itself is native Source code: player, weapons, enemies and map logic were written anew after the original's code and
compared with it. They are meant to behave the way they did in 2000, odd bits included.

Up to Beta 1.2 the original game code ran inside Source instead. That version is kept on the branch
[`old-port`](https://github.com/matieo33/gunman-chronicles-source/tree/old-port).


## What to expect

- The whole single-player campaign, on all three difficulties.
- All the weapons with their customization menus, the tank, and the original HUD and main menu.
- Saves, level changes, the intro movie and the music (if your copy of the game has it, see below).

Nobody has played the native version from start to finish yet, and it's new, so expect bugs. Keep a few saves. What changed
is in the [release notes for Beta 1.3](docs/RELEASE_NOTES_BETA_1.3.md).

### What's different from the original

- `Gunman.exe` opens a small launcher first, with a few options that weren't in the original: subtitles, closed captions,
  Source ragdolls, and a console with cheats. They're all off unless you turn them on. You can also switch to Source's
  own menu or loading screen there.
- The main menu fills a widescreen monitor instead of having black bars.
- There's no choice between software, OpenGL and Direct3D, and a few old options (A3D, EAX, brightness and so on) are
  greyed out because Source has nothing to match them.
- Valve's Source intro plays before the Sierra one. Esc, Space, Enter or a click skips each film.
- The standard keys follow today's habits: C crouches, F5 and F9 save and load quickly, the arrow keys step sideways. You
  can change them all in the menu.
- Small differences in timing that come with Source: [the list](docs/NATIVE_TRIAL.md#known-differences).
- No multiplayer.

## What you need

- Windows. I've only tested it on my own Windows 10 PC.
- Your own copy of Gunman Chronicles, either installed or on CD. The installer converts the files from it.
- Steam, with **Source SDK Base 2013 Singleplayer**. It's free, and it's in your library under Tools.
- About 1 GB of free space.

## Installing

1. In Steam, install **Source SDK Base 2013 Singleplayer**.
2. Right-click it, choose **Properties**, then **Game Versions & Betas**, and pick **upcoming**. Don't skip this: on the
   normal version the game crashes when it starts.
3. Download the setup archive from the [Releases page](https://github.com/matieo33/gunman-chronicles-source/releases)
   and extract all of it somewhere.
4. Run `Setup.bat`.
5. Under "Your copy of the game", pick the folder Gunman Chronicles is installed in (the one with the `rewolf` folder
   and `vgui.dll` in it), or your CD drive.
6. Pick a new, empty folder to install to. Stick to plain English letters in the path. If you want the game in your
   Steam library, tick the box for it.
7. Press **Install** and wait for it to finish. Your original game is only read, never changed.

To play, start Steam and run `Gunman.exe` in the new folder. If you added the game to your library, restart Steam once
and it will show up there.

### If something goes wrong

- **"Not finished: the maps and subtitles need SDK Base 2013".** Install the SDK Base, then press Install again with the
  same folder.
- **It crashes right at the start.** Check that the SDK Base is on the `upcoming` beta.
- **There's no music.** The original played it straight off the CD as audio tracks. The installer looks for MP3s called
  `Track 2.mp3` to `Track 12.mp3` in the `rewolf\media` folder of your copy. Without them you play without music.
- **The intro movie is missing.** It's `rewolf.bik`, and the installer looks for it in that same `media` folder.
- **"Maps differ from the retail disc".** Your copy has been modified. It may still work, but I've only tested with the
  maps from the disc.
- **Anything else.** Look at `install.log` in the folder you installed to, and
  [open an issue](https://github.com/matieo33/gunman-chronicles-source/issues) with what it says.

### Uninstalling

Everything, saves included, is in the folder you picked, so delete that. If you added the game to Steam, also delete
the `gunman_chronicles_source` link in `steamapps\sourcemods`.

## Known issues

- The first time a map starts, its monsters stand still for about a second while Source works out their paths.
- Saves from Beta 1.2 and earlier don't carry over into the native campaign.
- Monsters may sometimes glide while they stand.
- Distant sounds fade differently from the original.
- Some signs and stains on walls can be turned or sized a little differently from the original.
- Some shiny or flat-shaded parts of models are a bit too dark in slanted light.
- Subtitles were first written down by speech recognition and then corrected by hand, so there may be wrong words. A few
  station announcements have gaps where nobody could make out what's said. The films have no subtitles.
- Installing from the CD hasn't been tested much. An installed copy is the safer choice.

The full list, feature by feature, is in [docs/STATUS.md](docs/STATUS.md).

## Building it yourself

You don't need this to play. If you want to build it or poke around in the code, start with
[docs/BUILDING.md](docs/BUILDING.md). The rest of `docs/` is about how it works:

- [NATIVE_TRIAL.md](docs/NATIVE_TRIAL.md): how the native version works, and where it differs from the original
- [SOURCE_COMPATIBILITY.md](docs/SOURCE_COMPATIBILITY.md): the choice of engine and the big decisions, with their alternatives
- [OLD_PORT_STATUS.md](docs/OLD_PORT_STATUS.md): the version up to Beta 1.2, now the reference for tests
- [MAP_PORTING.md](docs/MAP_PORTING.md) and [MODEL_PORTING.md](docs/MODEL_PORTING.md): converting maps, models and sprites
- [WEAPONS.md](docs/WEAPONS.md) and [MONSTERS.md](docs/MONSTERS.md): numbers from the original's code
- [GAME_INVENTORY.md](docs/GAME_INVENTORY.md): what's in the original game's files
- [TESTING.md](docs/TESTING.md): how the port is compared with the original
- [PORTING_GUIDE.md](docs/PORTING_GUIDE.md): what we learned, for anyone who wants to port another GoldSrc game

## Credits

- **Rewolf Software** made *Gunman Chronicles*, and **Sierra On-Line** published it. The maps, models, sounds, music, art
  and story are all theirs.
- **Valve** made Half-Life, the Source engine and the SDKs this is built on.
- [FWGS/sdk-decomps](https://github.com/FWGS/sdk-decomps) reconstructed the game's code. This port wouldn't exist
  without it.
- [sp00nznet/gunman](https://github.com/sp00nznet/gunman) worked out the format of the retail installer.
- The port was made by me, but with heavy assistance of AI.

## Legal

This is an unofficial, non-commercial fan project. It isn't affiliated with or endorsed by Valve, Rewolf Software,
Sierra or whoever holds the rights today. *Gunman Chronicles*, *Half-Life*, *Source* and *Steam* belong to their owners,
and I don't claim any of it as mine.

My own code in this repository is under the [PolyForm Noncommercial License 1.0.0](LICENSE): you can use, change and share it
for any noncommercial purpose, as long as you pass the licence terms along with it. That only covers what's mine to give away.
It doesn't cover:

- **Source SDK code**, which is under Valve's
  [Source 1 SDK License](https://github.com/ValveSoftware/source-sdk-2013/blob/singleplayer/LICENSE). It only allows free
  distribution, so a built version of this port can't be sold.
- **The reconstructed game code** from FWGS, which comes without a licence of its own.
- **Anything from the game itself**, including the dialogue in `captions/english.txt`.
- **Python**, which the installer includes. Its licence is in the download.

It comes as is, with no warranty. If you hold rights to something here and want it changed or removed, please open an
issue.
