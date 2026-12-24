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
import queue
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import winreg
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TITLE = "Gunman Chronicles: Source"
SDK_NAME = "Source SDK Base 2013 Singleplayer"
MARKER = "gunman_install.txt"                       # in a folder that this installer made
PYTHON = str(Path(sys.executable).with_name("python.exe"))
QUIET = subprocess.CREATE_NO_WINDOW


class Problem(Exception):
    """Something the player can put right: shown as it is."""


def find_sdk():
    """The folder of Source SDK Base 2013 Singleplayer, after checking that it is ready."""
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam") as key:
            steam = Path(winreg.QueryValueEx(key, "SteamPath")[0])
    except OSError:
        raise Problem("Steam is not installed. Install Steam first.")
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
        try:
            manifest = (library / "steamapps/appmanifest_243730.acf").read_text("utf-8", "replace")
        except OSError:
            manifest = ""
        beta = re.search(r'(?i)"betakey"\s+"([^"]*)"', manifest)
        if not beta or beta[1].lower() != "upcoming":
            raise Problem(f'{SDK_NAME} is installed, but not its "upcoming" beta.\n\nIn Steam: right-click it, Properties, '
                          'Game Versions & Betas, choose "upcoming", wait for the update, then try again.')
        for name in ("captioncompiler.exe", "vphysics.dll"):
            if not (base / "bin" / name).is_file():
                raise Problem(f"{SDK_NAME} is incomplete (bin\\{name} is missing). In Steam: Properties, Installed Files, "
                              "Verify integrity.")
        return base
    raise Problem(f'{SDK_NAME} is not installed.\n\nIn Steam: Library, show "Tools", install it, then right-click it, '
                  'Properties, Game Versions & Betas and choose "upcoming".')


def child(folder, name):
    """folder/name whatever the capitals, or None."""
    if folder.is_dir():
        for p in folder.iterdir():
            if p.name.lower() == name:
                return p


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


def run(log, script, *args):
    log.write(f"\n> {script} {' '.join(map(str, args))}\n")
    log.flush()
    done = subprocess.run([PYTHON, "-I", str(ROOT / "tools" / script), *map(str, args)], stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, errors="replace", creationflags=QUIET)
    log.write(done.stdout)
    log.flush()
    if done.returncode:
        raise Problem(f"A step failed: {Path(script).name}\n\n{done.stdout.strip()[-600:]}")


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
    target = Path(target).resolve()
    if target == source or source in target.parents or target in source.parents:
        raise Problem("Choose a folder apart from your original game: it is not to be changed.")
    if target.is_dir() and any(target.iterdir()) and not (target / MARKER).is_file():
        raise Problem(f"{target}\nis not empty. Choose a new or empty folder.")
    if not str(target).isascii():
        raise Problem("Choose a folder whose name has only plain English letters: Source cannot read others.")
    return target


def install(chosen, target, steam, say):
    """say(text, done, of) tells the player what is going on. Returns notes for the end."""
    say("Checking Steam and the SDK Base", 0, 1)
    base = find_sdk()
    kind, game = find_game(chosen)
    target = check_target(target, game if kind == "folder" else game.parent)
    target.mkdir(parents=True, exist_ok=True)
    (target / MARKER).write_text("Made by the installer of Gunman Chronicles: Source.\n")
    notes = []
    with open(target / "install.log", "w", encoding="utf-8") as log, tempfile.TemporaryDirectory() as tmp:
        if kind == "disc":
            say("Reading the game from the disc", 0, 1)
            extracted = Path(tmp) / "game"
            run(log, "inventory/verify_retail.py", game, Path(tmp) / "manifest.csv", f"--extract={extracted}")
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
        music = bool(media and child(media, "track 2.mp3"))
        if not music:
            notes.append("Your copy has no music files (on the CD it was audio tracks), so the game plays without music.")

        say("Copying sounds and game files", 0, 1)
        run(log, "convert/copy_data.py", rewolf, target, *([media] if media else []))
        say("Converting models", 0, 1)
        run(log, "convert/model_to_source.py", rewolf, target)
        say("Converting sprites", 0, 1)
        run(log, "convert/sprite_to_source.py", rewolf, target)
        say("Converting signs and bullet holes", 0, 1)
        run(log, "convert/decals_to_source.py", rewolf, target)

        maps = sorted(p.stem for p in child(rewolf, "maps").iterdir() if p.suffix.lower() == ".bsp")
        with ThreadPoolExecutor(max(1, min(8, (os.cpu_count() or 2) - 1))) as pool:
            jobs = [pool.submit(run, log, "convert/bsp_to_source.py", rewolf, m, target, base / "bin") for m in maps]
            for i, job in enumerate(jobs):
                say(f"Converting maps ({i + 1} of {len(maps)})", i, len(maps))
                job.result()

        say("Subtitles and menu", 0, 1)
        run(log, "convert/captions.py", ROOT / "captions/english.txt", rewolf, target, base)
        run(log, "convert/chapter.py", ROOT / "payload/chapter1.tga", target)
        if icon := child(game, "rewolf.ico"):
            set_icon(target / "Gunman.exe", icon)

        if steam:
            say("Adding it to Steam's library", 0, 1)
            done = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(ROOT / "tools/build/steam.ps1"),
                                   "-Mod", str(target), "-Original", str(game)], capture_output=True, text=True, errors="replace",
                                  creationflags=QUIET)
            log.write(done.stdout + done.stderr)
            notes.append("Restart Steam to see the game in your library." if not done.returncode else
                         "It could not be added to Steam's library (another copy may be there already). See install.log.")
    say("Done", 1, 1)
    return notes


def window():
    import tkinter as tk
    from tkinter import filedialog, messagebox, ttk

    root = tk.Tk()
    root.title(f"{TITLE} - Setup")
    root.resizable(False, False)
    frame = ttk.Frame(root, padding=16)
    frame.grid()
    source, target = tk.StringVar(), tk.StringVar(value=r"C:\Games\Gunman Chronicles Source")
    steam, status = tk.BooleanVar(value=True), tk.StringVar(value="Steam must be installed, with " + SDK_NAME + " (upcoming beta).")
    ttk.Label(frame, text="This unofficial fan project needs your own copy of Gunman Chronicles. Your copy is only read.",
              wraplength=520).grid(row=0, column=0, columnspan=3, sticky="w", pady=(0, 10))

    def folder(variable):
        if chosen := filedialog.askdirectory(initialdir=variable.get() or None):
            variable.set(os.path.normpath(chosen))

    ttk.Label(frame, text="Your game (folder or CD):").grid(row=1, column=0, sticky="w")
    ttk.Entry(frame, textvariable=source, width=52).grid(row=1, column=1, padx=6, pady=3)
    ttk.Button(frame, text="Browse...", command=lambda: folder(source)).grid(row=1, column=2)
    ttk.Label(frame, text="Install into:").grid(row=2, column=0, sticky="w")
    ttk.Entry(frame, textvariable=target, width=52).grid(row=2, column=1, padx=6, pady=3)
    ttk.Button(frame, text="Browse...", command=lambda: folder(target)).grid(row=2, column=2)
    ttk.Checkbutton(frame, text="Add to my Steam library", variable=steam).grid(row=3, column=1, sticky="w")
    bar = ttk.Progressbar(frame, length=520, maximum=1)
    bar.grid(row=4, column=0, columnspan=3, pady=(10, 4))
    ttk.Label(frame, textvariable=status, wraplength=520).grid(row=5, column=0, columnspan=3, sticky="w")
    news = queue.Queue()
    busy = [False]

    def work(chosen, to, add):
        try:
            news.put(("done", install(chosen, to, add, lambda *a: news.put(("say", a))), to))
        except Problem as problem:
            news.put(("failed", str(problem)))
        except Exception as error:
            news.put(("failed", f"Unexpected error: {error!r}"))

    def start():
        if not source.get() or not target.get():
            return messagebox.showinfo(TITLE, "Choose your game and the folder to install into.")
        busy[0] = True
        button.state(["disabled"])
        threading.Thread(target=work, args=(source.get(), target.get(), steam.get()), daemon=True).start()

    def poll():
        while not news.empty():
            item = news.get()
            if item[0] == "say":
                text, done, of = item[1]
                status.set(text + "...")
                bar["value"] = done / of
                continue
            busy[0] = False
            button.state(["!disabled"])
            if item[0] == "failed":
                status.set("Not installed.")
                messagebox.showerror(TITLE, item[1])
            else:
                status.set("Installed.")
                text = "\n\n".join(["The game is installed. Start Steam, then play now?"] + item[1])
                if messagebox.askyesno(TITLE, text):
                    os.startfile(Path(item[2]) / "Gunman.exe")
                    root.destroy()
                    return
        root.after(100, poll)

    def close():
        if not busy[0] or messagebox.askyesno(TITLE, "Stop the installation? The folder will be incomplete."):
            root.destroy()

    button = ttk.Button(frame, text="Install", command=start)
    button.grid(row=6, column=2, sticky="e", pady=(10, 0))
    root.protocol("WM_DELETE_WINDOW", close)
    poll()
    root.mainloop()


if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if a != "--steam"]
    if not args:
        window()
    else:
        try:
            for note in install(args[0], args[1], "--steam" in sys.argv, lambda text, *_: print(text, flush=True)):
                print("NOTE:", note)
        except Problem as problem:
            sys.exit(str(problem))
