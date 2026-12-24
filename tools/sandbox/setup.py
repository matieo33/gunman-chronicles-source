"""EXPERIMENT hl2-sandbox: makes the folder that plays Half-Life 2 with Gunman's guns.

  python -I tools/sandbox/setup.py [from] [to]        default: C:\\Dev\\gunman_test  C:\\Dev\\gunman_sandbox

"from" is any working copy of the port (the test folder, or what the installer made). It is only read. Files of Half-Life 2 are
not copied but for its chapter list and menu texts: gameinfo.txt points to the player's own, found through Steam. Can be run again; saved games and keys stay.
"""
import re
import shutil
import sys
import winreg
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
SKIP = {"save", "screenshots", "downloadlists", "steam", "console.log", "stats.txt", "gamestate.txt", "demoheader.tmp", "voice_ban.dt",
        "modelsounds.cache", "play.bat", "launch.ini", "maps", "bin"}
KEEP = {"cfg/config.cfg", "cfg/screen.txt"}                 # the player's, once they are there
# The port's own versions of files that HL2's maps need as they are
HL2S_OWN = ["scripts", "resource/closecaption_english.*", "resource/ClientScheme.res", "cfg/chapter1.cfg", "materials/console/*",
            "materials/vgui/chapters", "models/crow.*", "models/player.*", "sound/ambience/wind1.wav", "sound/ambience/mechwhine.wav",
            "sound/buttons", "sound/doors", "sound/plats", "sound/items/medcharge4.wav", "sound/items/medshot4.wav", "sound/items/medshotno1.wav",
            "sound/items/smallmedkit1.wav", "sound/items/suitcharge*", "sound/player/geiger*", "sound/player/heartbeat1.wav"]
VPKS = ["misc", "pak", "textures", "sound_misc", "sound_vo_english"]
BINDS = {"g": "gunman_tool", "z": "+zoom", "c": "impulse 50", "ALT": "+walk", "F6": "save quick", "F9": "load quick"}


def steam_game(folder):
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam") as key:
        steam = Path(winreg.QueryValueEx(key, "SteamPath")[0])
    text = (steam / "steamapps" / "libraryfolders.vdf").read_text(encoding="utf-8", errors="replace")
    for library in [str(steam)] + [p.replace("\\\\", "\\") for p in re.findall(r'"path"\s+"([^"]+)"', text)]:
        found = Path(library) / "steamapps" / "common" / folder
        if found.is_dir():
            return found
    return None


def copy(source, target):
    count = 0
    for f in source.rglob("*"):
        name = f.relative_to(source)
        if f.is_dir() or name.parts[0].lower() in SKIP:
            continue
        to = target / name
        if name.as_posix().lower() in KEEP and to.exists():
            continue
        if to.exists() and to.stat().st_size == f.stat().st_size and to.stat().st_mtime >= f.stat().st_mtime:
            continue
        to.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(f, to)
        count += 1
    return count


def main(source, target):
    if not (source / "gameinfo.txt").exists() or not (source / "original").is_dir():
        sys.exit(f"{source} is not a working copy of the port")
    if source.resolve() == target.resolve():
        sys.exit("The normal game stays as it is: choose another folder")
    hl2, base = steam_game("Half-Life 2"), steam_game("Source SDK Base 2013 Singleplayer")
    if not hl2 or not (hl2 / "hl2" / "maps" / "d1_trainstation_01.bsp").exists():
        sys.exit("Half-Life 2 is not installed in Steam")
    if not base:
        sys.exit("Source SDK Base 2013 Singleplayer is not installed in Steam")
    target.mkdir(parents=True, exist_ok=True)
    print(f"{copy(source, target)} files copied")
    if not (target / "bin").exists():
        shutil.copytree(source / "bin", target / "bin")     # vgui.dll and the shaders; the rest comes from build_game.ps1
    for pattern in HL2S_OWN:
        for f in target.glob(pattern):
            shutil.rmtree(f) if f.is_dir() else f.unlink()

    # HL2 after the SDK Base's own files: before them, its newer shaders turn the world white
    info = (source / "gameinfo.txt").read_text(encoding="latin-1")
    lines = "".join(f'\t\t\tgame\t\t\t\t"{hl2}\\hl2\\hl2_{v}.vpk"\n' for v in VPKS) + f'\t\t\tgame\t\t\t\t"{hl2}\\hl2"\n'
    last = re.search(r"^.*\|all_source_engine_paths\|platform[ \t]*\r?\n", info, re.M)
    if not last:
        sys.exit("gameinfo.txt looks different than expected")
    info = info[:last.end()] + lines + info[last.end():]
    info = re.sub(r'^(\s*game\s+)".*?"', r'\1"Gunman Chronicles in Half-Life 2"', info, count=1, flags=re.M)
    (target / "gameinfo.txt").write_text(info, encoding="latin-1", newline="\r\n")

    # Source reads a game's texts from <name of its folder>_<language>.txt: HL2's chapters, "hold E" and so on
    # New Game shows only chapters whose .cfg lies in the game's own folder, and calls them #<name of its folder>_Chapter1_Title
    for f in (hl2 / "hl2" / "resource").glob("hl2_*.txt"):
        text = f.read_bytes().decode("utf-16")
        titles = re.sub(r'(?i)"HL2_(Chapter\w+_Title)"', rf'"{target.name}_\1"', "\n".join(
            line for line in text.splitlines() if re.match(r'(?i)\s*"HL2_Chapter\w+_Title"', line)))
        text = re.sub(r'(?i)("Tokens"\s*\{)', lambda m: m[1] + "\n" + titles + "\n", text, count=1)
        (target / "resource" / f.name.replace("hl2", target.name, 1)).write_bytes(text.encode("utf-16"))
    for f in (hl2 / "hl2" / "cfg").glob("chapter*.cfg"):
        shutil.copy(f, target / "cfg")

    (target / "launch.ini").write_text("[launch]\nmenu=0\nloading=0\nragdolls=0\ntesting=1\nsubtitles=1\ncaptions=0\n", newline="\r\n")
    (target / "cfg").mkdir(exist_ok=True)
    (target / "cfg" / "autoexec.cfg").write_text("// Written by tools/sandbox/setup.py\nsv_unlockedchapters 15\n" +
                                                 "".join(f'bind "{k}" "{v}"\n' for k, v in BINDS.items()), newline="\r\n")
    shutil.copy(REPO / "sandbox.bat", target)
    print(f"{target} is ready, with {hl2}")


if __name__ == "__main__":
    main(Path(sys.argv[1] if len(sys.argv) > 1 else r"C:\Dev\gunman_test"), Path(sys.argv[2] if len(sys.argv) > 2 else r"C:\Dev\gunman_sandbox"))
