"""Copy the original's sounds and data files into a Source mod.

  python -I copy_data.py <original-retail/rewolf> <mod folder>

Nothing is converted. Sounds, the sentences and the texts go where Source looks for them. The files that the original
game code reads itself go into the mod's folder "original": Source has files with the same names but other formats.
"""
import shutil
import sys
from pathlib import Path


def main():
    game, mod = Path(sys.argv[1]), Path(sys.argv[2])
    if not (mod / "gameinfo.txt").is_file():
        sys.exit(f"{mod} is not a mod folder")
    jobs = [(p, mod / "sound" / p.relative_to(game / "sound").as_posix().lower())
            for p in (game / "sound").rglob("*") if p.suffix.lower() == ".wav"]
    jobs += [(game / "sound" / "sentences.txt", mod / "scripts" / "sentences.txt"),
             (game / "titles.txt", mod / "scripts" / "titles.txt")]
    data = [p for pattern in ("models/**/*.mdl", "sprites/**/*.spr", "maps/graphs/*", "sound/*.txt",
                                     "sprites/*.txt", "gfx/vgui/**/*", "*_textscheme.txt", "text/*.txt")
            for p in game.glob(pattern, case_sensitive=False) if p.is_file()]
    data += [game / "skill.cfg", game / "titles.txt", game / "decals.wad", game / "gfx.wad", game / "fonts.wad"]
    jobs += [(p, mod / "original" / p.relative_to(game).as_posix().lower()) for p in data]
    # The library that draws the panels of the original HUD. It lies next to the game folder.
    jobs.append((game.parent / "vgui.dll", mod / "bin" / "vgui.dll"))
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
