"""Copy the original's sounds and data files into a Source mod.

  python -I copy_data.py <original-retail/rewolf> <mod folder> [<gamedata/rewolf/media>]

Nothing is converted. Sounds, the sentences and the texts go where Source looks for them. The files that the original
game code reads itself go into the mod's folder "original": Source has files with the same names but other formats.
Source's dialog for the keys gets the original's list of commands and the original's standard keys.

The third folder is for what original-retail lacks: the music ("Track 2.mp3" to "Track 12.mp3"), which was sound on the CD
and not files, and the opening movie. Without it the game runs without them. See GAME_INVENTORY.md, "Music".
"""
import re
import shutil
import sys
from pathlib import Path


def keys(source, target):
    """The original's standard keys as a file for Source, which reads it when there are no settings yet, and for "Use defaults"."""
    pairs = re.findall(r'^\s*"([^"]+)"\s+"([^"]+)"', source.read_text("latin-1"), re.M)
    # Source has no keys "~" and "+": they are the same as "`" and "=", which are in the list too
    names = {";": "SEMICOLON"}
    commands = {"escape": "cancelselect", "snapshot": "jpeg"}
    lines = [f'bind "{names.get(k, k)}" "{commands.get(c, c)}"' for k, c in pairs if k not in "~+"]
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text("unbindall\n" + "\n".join(lines) + "\n", newline="\n")
    text = (source.parent / "kb_act.lst").read_text("latin-1").replace('"snapshot"', '"jpeg"')
    (target.parent.parent / "scripts" / "kb_act.lst").write_text(text, "latin-1")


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
    data += [game / "skill.cfg", game / "titles.txt", game / "decals.wad", game / "gfx.wad", game / "fonts.wad"]
    jobs += [(p, mod / "original" / p.relative_to(game).as_posix().lower()) for p in data]
    jobs += [(p, mod / "sound" / "media" / p.name.lower()) for p in (game / "media").glob("launch_*.wav")]     # of the menu
    if (readme := game.parent / "readme.txt").is_file():        # lies in the folder of an installed game
        jobs.append((readme, mod / "original" / "readme.txt"))
    # The library that draws the panels of the original HUD. It lies next to the game folder.
    jobs.append((game.parent / "vgui.dll", mod / "bin" / "vgui.dll"))
    if media:
        jobs += [(media / name, mod / "media" / name) for name in [f"Track {i}.mp3" for i in range(2, 13)] + ["rewolf.bik"]]
        jobs.append((media / "sierra.avi", mod / "original" / "media" / "sierra.avi"))        # the menu plays this one
    # What Source plays before the menu. Without a list of its own the mod would get the one of Half-Life 2.
    (mod / "media").mkdir(exist_ok=True)
    (mod / "media" / "StartupVids.txt").write_text("\n")
    # Source writes the title from this file over the menu; the original's menu has its name in the picture
    text = (mod / "gameinfo.txt").read_text("latin-1")
    new = re.sub(r'(?mi)^(\s*title2?\s+)"[^"\n]*"', r'\1""', text)
    new = re.sub(r'(?mi)^(\s*game\s+)"[^"\n]*"', r'\1"Gunman Chronicles"', new, count=1)
    if new != text:
        (mod / "gameinfo.txt").write_text(new, "latin-1", newline="")
    keys(game / "gfx/shell/kb_def.lst", mod / "cfg" / "config_default.cfg")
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
