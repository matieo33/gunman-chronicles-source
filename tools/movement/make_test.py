"""Write a movement test for a map: random and scripted input from many places.

  python -I make_test.py <original.bsp> <output file> [places]
"""
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "convert"))
import goldsrc

ATTACK, JUMP, DUCK, FORWARD, BACK, USE, LEFT, RIGHT = 1, 2, 4, 8, 16, 32, 512, 1024


def step(ticks, buttons, pitch, yaw, speed=400.0, up=0):
    """One line of input. The speeds are what the client sends for these keys."""
    forward = speed * (bool(buttons & FORWARD) - bool(buttons & BACK))
    side = speed * (bool(buttons & RIGHT) - bool(buttons & LEFT))
    return f"{ticks} {buttons} {forward:g} {side:g} {up} {pitch:.3f} {yaw:.3f}"


def main(path, out, places):
    bsp, rng, lines = goldsrc.Bsp(path), random.Random(7), []
    m = bsp.models[0]

    def inside(p):
        node = m[9]
        while node >= 0:
            n = bsp.nodes[node]
            a, b, c, d = bsp.planes[n[0]]
            node = n[1] if p[0] * a + p[1] * b + p[2] * c >= d else n[2]
        leaf = bsp.leaves[-1 - node]
        return leaf[0] in (-1, -3) and leaf[1] >= 0 and bsp.contents(1, p) == -1

    spots = []
    # In front of every ladder and in the water, if there are any
    for e in bsp.entities:
        keys = dict(e)
        if keys.get("classname") == "func_ladder":
            b = bsp.models[int(keys["model"][1:])]
            mid = [(b[i] + b[3 + i]) / 2 for i in range(3)]
            for dx, dy, yaw in ((40, 0, 180), (-40, 0, 0), (0, 40, 270), (0, -40, 90)):
                p = (mid[0] + dx, mid[1] + dy, mid[2])
                if inside(p):
                    spots.append((p, yaw))
    ladder_spots = len(spots)
    wet = [l for l in bsp.leaves[1:m[13] + 1] if l[0] == -3]
    for l in rng.sample(wet, min(len(wet), 12)):
        p = tuple((l[2 + i] + l[5 + i]) / 2 for i in range(3))
        if inside(p):
            spots.append((p, None))
    pools = [bsp.models[int(dict(e)["model"][1:])] for e in bsp.entities if dict(e).get("classname") == "func_water"]
    for k in range(len(pools) and 200):            # the same for water that is an entity: in it and at its surface
        b, more = pools[k % len(pools)], k % 3 == 0
        p = (*(rng.uniform(b[i], b[3 + i]) for i in (0, 1)), b[5] + rng.uniform(-10, 30) if more else rng.uniform(b[2], b[5]))
        if inside(p) and len(spots) < places * 2 // 3:
            spots.append((p, None))
    wet_spots = len(spots)
    while len(spots) < places:
        p = tuple(rng.uniform(m[i], m[3 + i]) for i in range(3))
        if not inside(p):
            continue
        if rng.random() < 0.7:                     # near the floor, else a fall from where it is
            low = p[2]
            while inside((p[0], p[1], low - 8)) and p[2] - low < 3000:
                low -= 8
            p = (p[0], p[1], low)
        spots.append((p, None))

    for k, (p, ladder_yaw) in enumerate(spots):
        lines.append("start %.3f %.3f %.3f" % p)
        yaw = rng.uniform(-180, 180) if ladder_yaw is None else ladder_yaw
        if k < ladder_spots:                       # climb up, down, sideways, then jump off
            lines += [step(60, FORWARD, -60, yaw), step(40, FORWARD, 60, yaw), step(20, RIGHT, -20, yaw),
                      step(30, BACK, -40, yaw), step(30, FORWARD, -60, yaw), step(5, JUMP, 0, yaw), step(30, 0, 0, yaw)]
        elif k < wet_spots and k % 2:              # swim: up and down, against walls, out over edges
            for _ in range(14):
                yaw += rng.uniform(-60, 60)
                keys = rng.choice((FORWARD, FORWARD, FORWARD, FORWARD | LEFT, BACK, RIGHT, 0)) | JUMP * (rng.random() < 0.3) | DUCK * (rng.random() < 0.1)
                lines.append(step(rng.randint(10, 60), keys, rng.uniform(-89, 89), yaw, up=rng.choice((0, 0, 0, 320, -320))))
        elif k % 4 == 0:                           # run, stop, jump, crouch, crouch-jump, stand up, walk
            lines += [step(30, 0, 0, yaw), step(60, FORWARD, 0, yaw), step(40, 0, 0, yaw), step(50, FORWARD | JUMP, 0, yaw + 180),
                      step(30, FORWARD, 0, yaw + 180), step(50, FORWARD | DUCK, 0, yaw), step(20, DUCK | JUMP, 0, yaw),
                      step(20, DUCK, 0, yaw), step(40, 0, 0, yaw), step(6, FORWARD | JUMP, 0, yaw), step(30, FORWARD | DUCK, 0, yaw),
                      step(40, FORWARD, 0, yaw), step(40, FORWARD, 0, yaw + 90, 120.0), step(20, FORWARD | USE, 0, yaw + 90)]
        else:
            for _ in range(14):
                yaw += rng.uniform(-120, 120)
                keys = rng.choice((FORWARD, FORWARD, FORWARD | LEFT, FORWARD | RIGHT, BACK, LEFT, RIGHT, 0))
                keys |= JUMP * (rng.random() < 0.3) | DUCK * (rng.random() < 0.25) | USE * (rng.random() < 0.05)
                lines.append(step(rng.randint(3, 50), keys, rng.uniform(-60, 60), yaw))
    Path(out).write_text("\n".join(lines) + "\n")
    print(f"{len(spots)} places ({ladder_spots} at ladders), {sum(int(l.split()[0]) for l in lines if l[0] != 's')} ticks")


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 40)
