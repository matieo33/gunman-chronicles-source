"""The one chapter on the New Game page of Source's menu: the beginning of the game.
usage: python -I tools/convert/chapter.py <picture.tga> <mod folder, e.g. C:/Dev/gunman_test>

Source lists cfg/chapter<n>.cfg there, with a picture and a title. The original has no chapters, only skill settings; the page starts
the map that its New Game starts (startmap of liblist.gam). The title is the one that the original shows at the start of that map
(titles.txt, TITLE).

The picture is game content and does not go to Git. Any 16:9 screenshot will do; the console command screenshot makes a TGA. The one in
use shows the ship that takes off beside the tram, taken in the port in slow motion:
    sv_cheats 1; map city1a      then, in the tram, into the trigger that starts the ship, and out to look at it:
    cl_drawhud 0; closecaption 0; gunman_setpos 704 100 -660      and at once
    noclip; host_timescale 0.12; gunman_setpos 780 -740 -700; setang 0 209 0; screenshot      when the ship is before the star
"""
import pathlib, struct, sys
sys.path.insert(0, str(pathlib.Path(__file__).parent))
import vtf

TITLE = "GUNMAN CHRONICLES"
WIDE, TALL, SHOWN_WIDE, SHOWN_TALL = 256, 128, 152, 86          # as HL2's: the page shows the upper left corner, unscaled
STEAM_NAME = "gunman_chronicles_source"                          # the folder's name in Steam: tools/build/steam.ps1


def load(path):
    d = pathlib.Path(path).read_bytes()
    w, h, bits, how = struct.unpack_from("<HHBB", d, 12)
    if d[2] != 2 or bits not in (24, 32):
        sys.exit("needs an uncompressed TGA, as the console command screenshot makes it")
    n, start = bits // 8, 18 + d[0]
    rows = [d[start + y * w * n:start + (y + 1) * w * n] for y in range(h)]
    return w, h, n, rows if how & 0x20 else rows[::-1]


def shrink(w, h, n, rows):
    """The mean of all points that fall on each new one; what is too wide or too tall is cut off evenly."""
    scale = min(w / SHOWN_WIDE, h / SHOWN_TALL)
    left, top = (w - SHOWN_WIDE * scale) / 2, (h - SHOWN_TALL * scale) / 2
    out = bytearray(WIDE * TALL * 3)
    for y in range(SHOWN_TALL):
        ys = range(int(top + y * scale), max(int(top + (y + 1) * scale), int(top + y * scale) + 1))
        for x in range(SHOWN_WIDE):
            x0 = int(left + x * scale)
            x1 = max(int(left + (x + 1) * scale), x0 + 1)
            for c in range(3):
                total = sum(sum(rows[r][x0 * n + 2 - c:x1 * n:n]) for r in ys)
                out[(y * WIDE + x) * 3 + c] = total // (len(ys) * (x1 - x0))
    return bytes(out)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    mod = pathlib.Path(sys.argv[2])
    if not (mod / "gameinfo.txt").is_file():
        sys.exit(f"{mod} is not a mod folder")
    pictures = mod / "materials" / "vgui" / "chapters"
    pictures.mkdir(parents=True, exist_ok=True)
    vtf.write(pictures / "chapter1.vtf", WIDE, TALL, [shrink(*load(sys.argv[1]))], flags=vtf.NOMIP | vtf.NOLOD | vtf.CLAMP_S | vtf.CLAMP_T, mips=False)
    (pictures / "chapter1.vmt").write_text('"UnlitGeneric"\n{\n\t"$baseTexture" "vgui/chapters/chapter1"\n\t"$vertexalpha" 1\n'
                                           '\t"$gammaColorRead" 1\n\t"$linearWrite" 1\n}\n')
    hosted = (mod / "maps/city1a.bsp").is_file() and not (mod / "maps/city1a_native.bsp").is_file()     # a folder of the old port
    (mod / "cfg" / "chapter1.cfg").write_text("map city1a\n" if hosted else "map city1a_native\n")
    # The menu asks for a title by the name of the game's folder. It has two: its own and the one in Steam.
    names = sorted({mod.resolve().name.lower(), STEAM_NAME})
    tokens = "".join(f'"{name}_Chapter1_Title"\t"{TITLE}"\n' for name in names)
    for name in names:
        (mod / "resource" / f"{name}_english.txt").write_text(f'"lang"\n{{\n"Language" "English"\n"Tokens"\n{{\n{tokens}}}\n}}\n', "utf-16")
    print("chapter 1 written")


main()
