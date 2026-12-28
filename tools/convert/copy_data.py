"""Copy the original's sounds and data files into a Source mod.

  python -I copy_data.py <original-retail/rewolf> <mod folder> [<gamedata/rewolf/media>]

Nothing is converted but one picture. Sounds, the sentences and the texts go where Source looks for them. The files that the original
game code reads itself go into the mod's folder "original": Source has files with the same names but other formats.
Source's dialog for the keys gets the original's list of commands. The standard keys are the original's with today's habits (MODERN).

The third folder is for what original-retail lacks: the music ("Track 2.mp3" to "Track 12.mp3"), which was sound on the CD
and not files, and the opening movie. Without it the game runs without them. See GAME_INVENTORY.md, "Music".
"""
import re
import shutil
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import vtf


# What differs from the original's standard keys, by the user's wish. None: no key. The second mouse button stays "+custom": the original has
# no other second attack.
MODERN = {"LEFTARROW": "+moveleft", "RIGHTARROW": "+moveright", "c": "+duck", "x": "+movedown", "F5": "save quick", "F6": None, "F7": None,
          "F9": "load quick", "F12": "snapshot", ",": None, ".": None, "'": None, "/": None, "PGUP": None, "PGDN": None, "END": None,
          "ALT": None, "INS": None, ";": None, "ENTER": None}
# The mouse as it comes from the device, without Windows' acceleration
MOUSE = {"cl_mouselook": "1", "m_rawinput": "1", "m_filter": "0", "m_customaccel": "0", "m_mouseaccel1": "0", "m_mouseaccel2": "0", "sensitivity": "3", "crosshair": "1"}


def keys(source, target, shell):
    """The standard keys as a file for Source, which reads it when there are no settings yet, and as kb_modern.lst for "Use defaults"."""
    pairs = dict(re.findall(r'^\s*"([^"]+)"\s+"([^"]+)"', source.read_text("latin-1"), re.M)) | MODERN
    pairs = [(k, c) for k, c in pairs.items() if c]
    shell.mkdir(parents=True, exist_ok=True)
    (shell / "kb_modern.lst").write_text("".join(f'"{k}"\t"{c}"\n' for k, c in pairs), "latin-1", newline="\n")
    # Source has no keys "~" and "+": they are the same as "`" and "=", which are in the list too
    names = {";": "SEMICOLON"}
    commands = {"escape": "cancelselect", "snapshot": "jpeg"}
    lines = [f'bind "{names.get(k, k)}" "{commands.get(c, c)}"' for k, c in pairs if k not in "~+"]
    target.parent.mkdir(parents=True, exist_ok=True)
    lines += [f'{name} "{value}"' for name, value in MOUSE.items()]
    target.write_text("unbindall\n" + "\n".join(lines) + "\n", newline="\n")
    (target.parent.parent / "scripts").mkdir(exist_ok=True)
    text = (source.parent / "kb_act.lst").read_text("latin-1").replace('"snapshot"', '"jpeg"')
    (target.parent.parent / "scripts" / "kb_act.lst").write_text(text, "latin-1")


def startup(source, folder):
    """Source shows a picture of Half-Life 2 while the program starts, before there is a menu: the menu's own background instead.
    The engine reads these files by their names, without materials."""
    target = folder / "background01.vtf"
    if target.exists() and target.stat().st_mtime >= source.stat().st_mtime:
        return
    d = source.read_bytes()
    at, w, h, bits = struct.unpack_from("<I", d, 10)[0], *struct.unpack_from("<2i", d, 18), struct.unpack_from("<H", d, 28)[0]
    size = struct.unpack_from("<I", d, 14)[0]
    assert d[:2] == b"BM" and h > 0 and bits in (8, 24)
    row, colors = (w * bits // 8 + 3) & ~3, d[14 + size:]
    rgb = bytearray()
    for y in range(h - 1, -1, -1):
        line = d[at + y * row:at + y * row + w * bits // 8]
        if bits == 8:
            line = b"".join(colors[4 * i:4 * i + 3] for i in line)
        line = bytearray(line)
        line[0::3], line[2::3] = line[2::3], line[0::3]
        rgb += line
    folder.mkdir(parents=True, exist_ok=True)
    flags = vtf.CLAMP_S | vtf.CLAMP_T
    vtf.write(target, 1024, 512, [vtf.resize(w, h, bytes(rgb), 3, 1024, 512)], flags=flags, mips=False)
    shutil.copyfile(target, folder / "background01_widescreen.vtf")
    vtf.write(folder / "startup_loading.vtf", 64, 16, [bytes(64 * 16 * 4)], alpha=True, flags=flags, mips=False)    # its small "Loading..." sign: nothing


def icons(source, folder):
    """The original's icon as Source and Steam want it: resource/game.ico for the window (engine.dll looks for that name), and
    24-bit TGA pictures of 16 and 32 points, game.tga and game_big.tga, for Steam's library ("icon" in gameinfo.txt)."""
    ico = source.read_bytes()
    images = []
    for i in range(struct.unpack_from("<H", ico, 4)[0]):
        at = struct.unpack_from("<I", ico, 6 + 16 * i + 12)[0]
        size, wide, tall, _, bits = struct.unpack_from("<IiiHH", ico, at)
        if wide != 32 or tall != 64 or bits not in (4, 8):
            continue
        colours = struct.unpack_from("<I", ico, at + 32)[0] or 1 << bits
        palette = [ico[at + size + 4 * c:at + size + 4 * c + 3] for c in range(colours)]
        xor = at + size + 4 * colours
        mask = xor + 32 * 4 * bits
        rows = []                                               # bottom up, as in the TGA
        for y in range(32):
            row = ico[xor + y * 4 * bits:xor + (y + 1) * 4 * bits]
            points = [row[x] if bits == 8 else row[x // 2] >> (0 if x & 1 else 4) & 15 for x in range(32)]
            hole = int.from_bytes(ico[mask + 4 * y:mask + 4 * y + 4], "big")
            rows.append([bytes(3) if hole >> (31 - x) & 1 else palette[c] for x, c in enumerate(points)])
        images.append((bits, rows))
    rows = max(images)[1]                                       # the one with the most colours
    folder.mkdir(exist_ok=True)
    shutil.copyfile(source, folder / "game.ico")
    for name, step in (("game_big.tga", 1), ("game.tga", 2)):
        side = 32 // step
        points = b"".join(bytes(sum(rows[y + b][x + a][c] for a in range(step) for b in range(step)) // step ** 2 for c in range(3))
                          for y in range(0, 32, step) for x in range(0, 32, step))
        (folder / name).write_bytes(struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, side, side, 24, 0) + points)


def main():
    game, mod = Path(sys.argv[1]), Path(sys.argv[2])
    media = Path(sys.argv[3]) if len(sys.argv) > 3 else None
    if not (mod / "gameinfo.txt").is_file():
        sys.exit(f"{mod} is not a mod folder")
    jobs = [(p, mod / "sound" / p.relative_to(game / "sound").as_posix().lower())
            for p in (game / "sound").rglob("*") if p.suffix.lower() == ".wav"]
    jobs += [(game / "sound" / "sentences.txt", mod / "scripts" / "sentences.txt"),
             (game / "titles.txt", mod / "scripts" / "titles.txt")]
    data = [p for pattern in ("models/**/*.mdl", "sprites/**/*.spr", "maps/graphs/*", "sound/*.txt",
                                     "sprites/*.txt", "gfx/vgui/**/*", "*_textscheme.txt", "text/*.txt",
                                     "gfx/shell/*", "media/*.wav", "media/logo.avi")
            for p in game.glob(pattern, case_sensitive=False) if p.is_file()]
    data += [game / "skill.cfg", game / "titles.txt", game / "decals.wad", game / "gfx.wad", game / "fonts.wad", game / "cached.wad"]
    jobs += [(p, mod / "original" / p.relative_to(game).as_posix().lower()) for p in data]
    jobs += [(p, mod / "sound" / "media" / p.name.lower()) for p in (game / "media").glob("launch_*.wav")]     # of the menu
    if (readme := game.parent / "readme.txt").is_file():        # lies in the folder of an installed game
        jobs.append((readme, mod / "original" / "readme.txt"))
    # The library that draws the panels of the original HUD. It lies next to the game folder.
    jobs.append((game.parent / "vgui.dll", mod / "bin" / "vgui.dll"))
    if (icon := game.parent / "rewolf.ico").is_file():
        jobs.append((icon, mod / "original" / "rewolf.ico"))    # the launcher shows it
    if media:
        jobs += [(media / name, mod / "media" / name) for name in [f"Track {i}.mp3" for i in range(2, 13)] + ["rewolf.bik"] if (media / name).is_file()]
        if (media / "sierra.avi").is_file():
            jobs.append((media / "sierra.avi", mod / "original" / "media" / "sierra.avi"))    # the menu plays this one
    # What Source plays before the menu. Without a list of its own the mod would get the one of Half-Life 2.
    (mod / "media").mkdir(exist_ok=True)
    (mod / "media" / "StartupVids.txt").write_text("\n")
    # Source writes the title from this file over the menu; the original's menu has its name in the picture
    text = (mod / "gameinfo.txt").read_text("latin-1")
    new = re.sub(r'(?mi)^(\s*title2?\s+)"[^"\n]*"', r'\1""', text)
    new = re.sub(r'(?mi)^(\s*game\s+)"[^"\n]*"', r'\1"Gunman Chronicles: Source"', new, count=1)
    if (icon := game.parent / "rewolf.ico").is_file():
        icons(icon, mod / "resource")
        if not re.search(r'(?mi)^\s*icon\s', new):
            new = re.sub(r'(?mi)^(\s*game\s+"[^"\n]*"[^\n]*\n)', lambda m: m[1] + '\ticon\t\t"resource/game"\n', new, count=1)
    if new != text:
        (mod / "gameinfo.txt").write_text(new, "latin-1", newline="")
    keys(game / "gfx/shell/kb_def.lst", mod / "cfg" / "config_default.cfg", mod / "original" / "gfx" / "shell")
    startup(game / "gfx/shell/splash.bmp", mod / "materials" / "console")
    copied = 0
    for source, target in jobs:
        info = source.stat()
        if target.exists() and target.stat().st_size == info.st_size and target.stat().st_mtime == info.st_mtime:
            continue
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, target)
        copied += 1
    print(f"{len(jobs)} files, {copied} copied")


main()
