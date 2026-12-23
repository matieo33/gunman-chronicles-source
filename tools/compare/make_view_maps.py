"""Make copies of an original map with the player start moved, to photograph fixed spots in the original engine.

  python -I make_view_maps.py <original.bsp> <views.txt> <maps folder of a CLONED install> [<Source cfg folder>]

views.txt: one "x y z pitch yaw" per line (GoldSrc player origin). Writes view1.bsp, view2.bsp and so on. The player
stands on an invisible copy of the map's first plain box, so nothing falls before the picture is taken. Optionally
writes view1.cfg and so on for Source, with the same eye position (28 above the origin; Source: 64 above the feet).

Original: gunman.exe -console -gl -window -windowed +map view1 +exec snap.cfg, where snap.cfg is about 120 "wait"
commands, then "snapshot" and "quit". Never run it in your only copy: it writes files there and changes its video
settings under HKCU\\Software\\Valve\\Gunman\\Settings.
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "convert"))
import goldsrc


def main(src, views, out, cfg=None):
    bsp, raw = goldsrc.Bsp(src), Path(src).read_bytes()
    entities = [dict(e) for e in bsp.entities]
    boxes = [i for i, m in enumerate(bsp.models) if i and m[15] == 6 and all(16 <= m[3 + k] - m[k] <= 512 for k in (0, 1))
             and any(e.get("model") == f"*{i}" and "origin" not in e for e in entities)]
    if not boxes:
        sys.exit("no box model to stand on")
    box = bsp.models[boxes[0]]
    for i, line in enumerate((l for l in Path(views).read_text().splitlines() if l.strip()), 1):
        x, y, z, pitch, yaw = map(float, line.split())
        text = ""
        for ent in entities:
            ent = dict(ent)
            if ent.get("classname") in ("env_fade", "trigger_auto"):
                continue
            ent.pop("gametitle", None)
            ent.pop("startdark", None)
            if ent.get("classname") == "info_player_start":
                ent.update(origin=f"{x:g} {y:g} {z:g}", angles=f"{pitch:g} {yaw:g} 0")
            text += "{\n" + "".join(f'"{k}" "{v}"\n' for k, v in ent.items()) + "}\n"
        o = x - (box[0] + box[3]) / 2, y - (box[1] + box[4]) / 2, z - 36.03 - box[5]
        text += ('{\n"classname" "func_wall"\n"model" "*%d"\n"origin" "%g %g %g"\n"rendermode" "2"\n"renderamt" "0"\n}\n'
                 % (boxes[0], *o))
        lump, new = text.encode("latin-1") + b"\0", bytearray(raw)
        new += b"\0" * (-len(new) % 4)
        struct.pack_into("<ii", new, 4, len(new), len(lump))
        (Path(out) / f"view{i}.bsp").write_bytes(new + lump)
        if cfg:
            (Path(cfg) / f"view{i}.cfg").write_text(f"fov 90\ncl_drawhud 0\nr_drawviewmodel 0\n"
                                                    f"setpos {x:g} {y:g} {z - 36:g}\nsetang {pitch:g} {yaw:g} 0\n")


if __name__ == "__main__":
    if len(sys.argv) not in (4, 5):
        sys.exit(__doc__)
    main(*sys.argv[1:])
