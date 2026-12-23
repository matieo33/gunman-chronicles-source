"""Write two small linked test maps (m1_a, m1_b) as VMF files.

Usage: python -I make_test_maps.py <output folder>

Both rooms hold the same landmark at different world positions, so a correct
transition must move the player by exactly the landmark offset.
"""
import sys
from pathlib import Path

LANDMARK = {"m1_a": (0, 0, 16), "m1_b": (512, 256, 16)}
WALL = "DEV/DEV_MEASUREGENERIC01B"
_id = 0


def nid():
    global _id
    _id += 1
    return _id


def solid(lo, hi, mat):
    (x0, y0, z0), (x1, y1, z1) = lo, hi
    planes = [
        ((x0, y1, z1), (x1, y1, z1), (x1, y0, z1), "[1 0 0 0] 0.25", "[0 -1 0 0] 0.25"),
        ((x0, y0, z0), (x1, y0, z0), (x1, y1, z0), "[1 0 0 0] 0.25", "[0 -1 0 0] 0.25"),
        ((x0, y1, z1), (x0, y0, z1), (x0, y0, z0), "[0 1 0 0] 0.25", "[0 0 -1 0] 0.25"),
        ((x1, y1, z0), (x1, y0, z0), (x1, y0, z1), "[0 1 0 0] 0.25", "[0 0 -1 0] 0.25"),
        ((x1, y1, z1), (x0, y1, z1), (x0, y1, z0), "[1 0 0 0] 0.25", "[0 0 -1 0] 0.25"),
        ((x1, y0, z0), (x0, y0, z0), (x0, y0, z1), "[1 0 0 0] 0.25", "[0 0 -1 0] 0.25"),
    ]
    out = ['solid\n{\n"id" "%d"\n' % nid()]
    for a, b, c, u, v in planes:
        pts = " ".join("(%g %g %g)" % p for p in (a, b, c))
        out.append('side\n{\n"id" "%d"\n"plane" "%s"\n"material" "%s"\n"uaxis" "%s"\n"vaxis" "%s"\n'
                   '"rotation" "0"\n"lightmapscale" "16"\n"smoothing_groups" "0"\n}\n'
                   % (nid(), pts, mat, u, v))
    return "".join(out) + "}\n"


def entity(cls, origin=None, outputs=(), body="", **kv):
    s = 'entity\n{\n"id" "%d"\n"classname" "%s"\n' % (nid(), cls)
    if origin is not None:
        s += '"origin" "%g %g %g"\n' % tuple(origin)
    s += "".join('"%s" "%s"\n' % i for i in kv.items())
    if outputs:
        s += "connections\n{\n" + "".join('"%s" "%s"\n' % o for o in outputs) + "}\n"
    return s + body + "}\n"


def build(name, other):
    cx, cy, _ = LANDMARK[name]
    at = lambda x, y, z: (cx + x, cy + y, z)
    r, h, t = 256, 256, 16
    walls = [((-r - t, -r - t, -t), (r + t, r + t, 0)), ((-r - t, -r - t, h), (r + t, r + t, h + t)),
             ((-r - t, -r - t, 0), (-r, r + t, h)), ((r, -r - t, 0), (r + t, r + t, h)),
             ((-r, -r - t, 0), (r, -r, h)), ((-r, r, 0), (r, r + t, h))]
    s = 'world\n{\n"id" "%d"\n"mapversion" "1"\n"classname" "worldspawn"\n"skyname" "sky_day01_01"\n' % nid()
    s += "".join(solid(at(*a), at(*b), WALL) for a, b in walls) + "}\n"
    s += entity("info_player_start", at(-128, 0, 1), angles="0 0 0")
    s += entity("light", at(0, 0, 200), _light="255 255 255 300")
    s += entity("info_landmark", LANDMARK[name], targetname="lm")
    s += entity("trigger_changelevel", at(236, 0, 64), map=other, landmark="lm", spawnflags="2",
                targetname="exit", body=solid(at(224, -64, 0), at(248, 64, 128), "TOOLS/TOOLSTRIGGER"))
    # Numbers cannot be sent as commands, so logic_case turns the expected values into log lines.
    s += entity("point_servercommand", at(0, 100, 64), targetname="cmd")
    s += entity("math_counter", at(0, 120, 64), targetname="cnt", startvalue="0", min="0", max="0",
                outputs=[("OnGetValue", "say_cnt,InValue,,0,-1")])
    s += entity("logic_playerproxy", at(0, 140, 64), targetname="proxy",
                outputs=[("PlayerHealth", "say_hp,InValue,,0,-1")])
    for tag, a, b in (("cnt", 7, 3), ("hp", 70, 50)):
        s += entity("logic_case", at(0, 160, 64), targetname="say_" + tag, Case01=a, Case02=b,
                    outputs=[("OnCase01", f"cmd,Command,echo {tag}={a},0,-1"),
                             ("OnCase02", f"cmd,Command,echo {tag}={b},0,-1"),
                             ("OnDefault", f"cmd,Command,echo {tag}=other,0,-1")])
    if name == "m1_a":
        s += entity("prop_physics", at(-60, 60, 32), targetname="barrel",
                    model="models/props_c17/oildrum001.mdl")
    return s


out = Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)
for n, o in (("m1_a", "m1_b"), ("m1_b", "m1_a")):
    (out / f"{n}.vmf").write_text(build(n, o), encoding="ascii")
    print("wrote", out / f"{n}.vmf")
