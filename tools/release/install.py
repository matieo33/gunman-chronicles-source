"""The installer of the public download: makes the game folder from the player's own copy of Gunman Chronicles.

  pythonw install.py                                     the window
  python install.py <game or INSTALL.EXE> <new folder>   without it, for testing (--steam also adds it to Steam's library)

It only reads the player's copy. tools/release/package.py puts it into the download, next to the folders it needs:
payload (our programs), tools, captions and docs/data.
"""
import csv
import ctypes
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import winreg
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TITLE = "Gunman Chronicles: Source"
SDK_NAME = "Source SDK Base 2013 Singleplayer"
MARKER = "gunman_install.txt"                       # in a folder that this installer made
PYTHON = str(Path(sys.executable).with_name("python.exe"))
QUIET = subprocess.CREATE_NO_WINDOW


class Problem(Exception):
    """Something the player can put right: shown as it is."""


SDK_APP = "243730"                                  # Steam's number of the SDK Base
LINK_NAME = "gunman_chronicles_source"              # the game's folder in Steam's sourcemods


def find_steam():
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam") as key:
            path = Path(winreg.QueryValueEx(key, "SteamPath")[0])
    except OSError:
        return None
    return path if path.is_dir() else None


def sdk_state():
    """(kind, folder, what to tell the player). kind: ok, beta, broken, missing or nosteam. The folder is given when its
    tools can convert the maps and subtitles, ready or not to play."""
    steam = find_steam()
    if not steam:
        return "nosteam", None, "Steam is not installed. You need it, and its SDK Base, to play."
    libraries = [steam]
    try:
        text = (steam / "steamapps/libraryfolders.vdf").read_text("utf-8", "replace")
        libraries += [Path(p.replace("\\\\", "\\")) for p in re.findall(r'"path"\s+"([^"]+)"', text)]
    except OSError:
        pass
    for library in libraries:
        base = library / "steamapps/common" / SDK_NAME
        if not (base / "hl2.exe").is_file():
            continue
        if not all((base / "bin" / name).is_file() for name in ("captioncompiler.exe", "vphysics.dll")):
            return "broken", None, "SDK Base 2013 is incomplete. In Steam: Properties, Installed Files, Verify integrity."
        try:
            manifest = (library / f"steamapps/appmanifest_{SDK_APP}.acf").read_text("utf-8", "replace")
        except OSError:
            manifest = ""
        beta = re.search(r'(?i)"betakey"\s+"([^"]*)"', manifest)
        if not beta or beta[1].lower() != "upcoming":
            return "beta", base, ('SDK Base 2013 needs its "upcoming" beta to play: Properties, Game Versions & Betas.')
        return "ok", base, "SDK Base 2013 is ready."
    return "missing", None, "SDK Base 2013 Singleplayer is not installed. It is free."


def library_link():
    """Where Steam's library entry for this game leads now, or None."""
    steam = find_steam()
    if steam:
        link = steam / "steamapps/sourcemods" / LINK_NAME
        if link.exists():
            return link.resolve()


def child(folder, name):
    """folder/name whatever the capitals, or None."""
    if folder.is_dir():
        for p in folder.iterdir():
            if p.name.lower() == name:
                return p


def campaign():
    """The maps that native_map.py converts: all but the five of multiplayer."""
    sys.path.insert(0, str(ROOT / "tools/convert"))         # -I leaves it out
    from native_map import NATIVE
    return NATIVE


def find_game(chosen):
    """('folder', the folder that holds "rewolf") or ('disc', the retail INSTALL.EXE)."""
    chosen = Path(chosen).resolve()
    if chosen.is_file() and chosen.name.lower() == "install.exe":
        return "disc", chosen
    for root in (chosen, chosen.parent):
        rewolf = child(root, "rewolf")
        if not rewolf:
            continue
        maps = child(rewolf, "maps")
        if maps and child(maps, "city1a.bsp") and child(root, "vgui.dll"):
            return "folder", root
        if installer := child(rewolf, "install.exe"):
            return "disc", installer
    raise Problem(f"No Gunman Chronicles was found in\n{chosen}\n\nChoose the folder of an installed game (it holds the folder "
                  '"rewolf" and vgui.dll), or the game\'s CD.')


def different_maps(rewolf):
    """How many maps are not those of the retail disc, and which are not there at all."""
    with open(ROOT / "docs/data/retail_manifest.csv", newline="", encoding="utf-8") as f:
        want = {row["path"].lower(): row["sha256"] for row in csv.DictReader(f)}
    want = {k.split("/")[-1]: v for k, v in want.items() if k.startswith("rewolf/maps/") and k.endswith(".bsp")}
    have = {p.name.lower(): p for p in child(rewolf, "maps").iterdir()}
    missing = sorted(set(want) - set(have))
    return sum(hashlib.sha256(have[n].read_bytes()).hexdigest() != want[n] for n in want.keys() & have.keys()), missing


def run(log, script, *args, show=None):
    """Runs one converter. What it says goes into the log file, and line by line to show()."""
    said = []
    process = subprocess.Popen([PYTHON, "-I", "-u", str(ROOT / "tools" / script), *map(str, args)], stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, text=True, errors="replace", creationflags=QUIET)
    for line in process.stdout:
        said.append(line)
        if show:
            show(line.rstrip())
    log.write(f"\n> {script} {' '.join(map(str, args))}\n" + "".join(said))       # in one piece: steps run side by side
    log.flush()
    if process.wait():
        raise Problem(f"A step failed: {Path(script).name}\n\n{''.join(said).strip()[-600:]}")


def set_icon(exe, ico):
    """Puts the player's own copy of the original's icon into our launcher."""
    data = ico.read_bytes()
    count = struct.unpack_from("<H", data, 4)[0]
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.BeginUpdateResourceW.restype = ctypes.c_void_p
    kernel.UpdateResourceW.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_ushort, ctypes.c_char_p,
                                       ctypes.c_uint32]
    kernel.EndUpdateResourceW.argtypes = [ctypes.c_void_p, ctypes.c_int]
    update = kernel.BeginUpdateResourceW(str(exe), 0)
    if not update:
        return
    group = data[:6]
    for i in range(count):
        entry = data[6 + 16 * i:22 + 16 * i]
        size, at = struct.unpack_from("<II", entry, 8)
        kernel.UpdateResourceW(update, 3, i + 1, 1033, data[at:at + size], size)            # RT_ICON
        group += entry[:12] + struct.pack("<H", i + 1)
    kernel.UpdateResourceW(update, 14, 1, 1033, group, len(group))                           # RT_GROUP_ICON
    kernel.EndUpdateResourceW(update, 0)


def check_target(target, source):
    target = Path(os.path.abspath(target))              # not resolve(): a link in sourcemods stays where it is
    if target == source or source in target.parents or target in source.parents:
        raise Problem("Choose a folder apart from your original game: it is not to be changed.")
    if target.is_dir() and any(target.iterdir()) and not (target / MARKER).is_file():
        if target.parent.name.lower() == "sourcemods" and target.resolve() != Path(os.path.abspath(target)):
            raise Problem(f"Steam's library already has this game: it leads to {target.resolve()}.")
        raise Problem(f"{target}\nis not empty. Choose a new or empty folder.")
    if not str(target).isascii():
        raise Problem("Choose a folder whose name has only plain English letters: Source cannot read others.")
    return target


def install(chosen, target, steam, say, line=lambda text: None):
    """say(text, done, of) tells the player what is going on, line(text) is for the log on screen.
    Returns (notes for the end, whether the game is complete and can be played)."""
    say("Checking Steam and the SDK Base", 0, 1)
    state, base, about = sdk_state()
    line(about)
    kind, game = find_game(chosen)
    target = check_target(target, game if kind == "folder" else game.parent)
    target.mkdir(parents=True, exist_ok=True)
    (target / MARKER).write_text("Made by the installer of Gunman Chronicles: Source.\n")
    notes = []
    with open(target / "install.log", "w", encoding="utf-8") as log, tempfile.TemporaryDirectory() as tmp:
        log.write(about + "\n")
        if kind == "disc":
            say("Reading the game from the disc", 0, 1)
            extracted = Path(tmp) / "game"
            run(log, "inventory/verify_retail.py", game, Path(tmp) / "manifest.csv", f"--extract={extracted}", show=line)
            game = extracted
        rewolf = child(game, "rewolf")
        say("Checking your copy of the game", 0, 1)
        other, missing = different_maps(rewolf)
        if missing:
            raise Problem(f"Your copy lacks {len(missing)} maps, such as {missing[0]}. It cannot be converted.")
        if other:
            notes.append(f"{other} maps differ from the retail disc. This port was only tested with the disc's own.")

        shutil.copytree(ROOT / "payload/mod", target, dirs_exist_ok=True)
        for name in ("maps", "cfg", "save"):
            (target / name).mkdir(exist_ok=True)
        media = child(rewolf, "media")
        if not (media and child(media, "track 2.mp3")):
            notes.append("Your copy has no music files (on the CD it was audio tracks), so the game plays without music.")

        run(log, "convert/native_map.py", "--data", target, show=line)      # before the maps, which run side by side

        jobs = {}                                           # job -> what to tell when it is done
        with ThreadPoolExecutor(min(16, os.cpu_count() or 2)) as pool:          # side by side: the maps take longest
            for text, script in (("Sounds and game files", "copy_data"), ("Models", "model_to_source"),
                                 ("Sprites", "sprite_to_source"), ("Signs and bullet holes", "decals_to_source")):
                extra = [media] if script == "copy_data" and media else []
                jobs[pool.submit(run, log, f"convert/{script}.py", rewolf, target, *extra, show=line)] = text + " done"
            if base:
                names = campaign()
                maps = [p for p in child(rewolf, "maps").iterdir() if p.suffix.lower() == ".bsp" and p.stem.lower() in names]
                for p in sorted(maps, key=lambda p: -p.stat().st_size):         # big ones first: no long tail
                    jobs[pool.submit(run, log, "convert/native_map.py", rewolf, p.stem.lower(), target, base / "bin")] = (
                        f"Map {p.stem.lower()} converted")
            say("Converting", 0, len(jobs))
            try:
                for i, job in enumerate(as_completed(jobs)):
                    job.result()
                    line(jobs[job])
                    say(f"Converting ({i + 1} of {len(jobs)})", i + 1, len(jobs))
            except BaseException:
                pool.shutdown(cancel_futures=True)          # one failed: do not start the rest
                raise
        if base:
            say("Subtitles", 1, 1)
            run(log, "convert/captions.py", ROOT / "captions/english.txt", rewolf, target, base, show=line)
        run(log, "convert/chapter.py", ROOT / "payload/chapter1.tga", target, show=line)
        if icon := child(game, "rewolf.ico"):
            set_icon(target / "Gunman.exe", icon)

        if steam and find_steam():
            say("Adding it to Steam's library", 0, 1)
            leads = library_link()
            if leads and leads != target.resolve():
                notes.append(f"Not added to Steam's library: it already has this game, leading to {leads}.")
            else:
                done = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
                                       str(ROOT / "tools/build/steam.ps1"), "-Mod", str(target), "-Original", str(game)],
                                      capture_output=True, text=True, errors="replace", creationflags=QUIET)
                log.write(done.stdout + done.stderr)
                notes.append("Restart Steam to see the game in your library." if not done.returncode else
                             "It could not be added to Steam's library. See install.log.")
        if not base:
            notes.insert(0, "NOT FINISHED: the maps and subtitles need SDK Base 2013. Install it, then press Install again "
                            "with the same folder.")
        elif state != "ok":
            notes.insert(0, about)
        for note in notes:
            log.write("NOTE: " + note + "\n")
    say("Done" if base else "Done, but for the maps and subtitles", 1, 1)
    return notes, state == "ok"


if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if a != "--steam"]
    if not args:
        sys.path.insert(0, str(Path(__file__).resolve().parent))       # -I leaves the script's folder out
        import window
        window.show(sys.modules[__name__])
    else:
        try:
            for note in install(args[0], args[1], "--steam" in sys.argv, lambda text, *_: print(text, flush=True))[0]:
                print("NOTE:", note)
        except Problem as problem:
            sys.exit(str(problem))
