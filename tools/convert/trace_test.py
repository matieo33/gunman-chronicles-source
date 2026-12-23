"""Compare Source's own collision traces with GoldSrc's algorithm on the original map.

  python -I trace_test.py make  <original.bsp> <mod folder>     writes tracein.txt (20,000 short moves near geometry)
  (run the converted map in Source with trace_command.cpp built in, and enter gunman_trace)
  python -I trace_test.py check <original.bsp> <mod folder>     compares traceout.txt

Half of the moves are point traces against solid brushes, half are standing-player moves against the hull brushes.
"""
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import goldsrc

SOLID, DIST_EPSILON = -2, 0.03125


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


class Tracer:
    def __init__(self, bsp, hull):
        self.bsp, self.hull, self.root = bsp, hull, bsp.models[0][9 + hull]
        self.nodes = bsp.clipnodes if hull else bsp.nodes

    def leaf(self, num):
        return num if self.hull else self.bsp.leaves[-1 - num][0]

    def contents(self, num, p):
        while num >= 0:
            n = self.nodes[num]
            plane = self.bsp.planes[n[0]]
            num = n[1] if dot(plane, p) - plane[3] >= 0 else n[2]
        return self.leaf(num)

    def move(self, a, b):
        self.fraction, self.all_solid = 1.0, True
        self.check(self.root, 0.0, 1.0, a, b)
        return self.fraction

    def check(self, num, f1, f2, p1, p2):
        """SV_RecursiveHullCheck, as in the published Quake and Half-Life tools and engine sources."""
        if num < 0:
            if self.leaf(num) != SOLID:
                self.all_solid = False
            return True
        n = self.nodes[num]
        plane = self.bsp.planes[n[0]]
        t1, t2 = dot(plane, p1) - plane[3], dot(plane, p2) - plane[3]
        if t1 >= 0 and t2 >= 0:
            return self.check(n[1], f1, f2, p1, p2)
        if t1 < 0 and t2 < 0:
            return self.check(n[2], f1, f2, p1, p2)
        f = min(1.0, max(0.0, (t1 + DIST_EPSILON if t1 < 0 else t1 - DIST_EPSILON) / (t1 - t2)))
        at = lambda k: [p1[i] + k * (p2[i] - p1[i]) for i in range(3)]
        near, far = (n[2], n[1]) if t1 < 0 else (n[1], n[2])
        mid, fm = at(f), f1 + (f2 - f1) * f
        if not self.check(near, f1, fm, p1, mid):
            return False
        if self.contents(far, mid) != SOLID:
            return self.check(far, fm, f2, mid, p2)
        if self.all_solid:
            return False
        while self.contents(self.root, mid) == SOLID:
            f -= 0.1
            if f < 0:
                break
            mid, fm = at(f), f1 + (f2 - f1) * f
        self.fraction = fm
        return False


def make(bsp, folder):
    rng, moves, world = random.Random(7), [], bsp.models[0]
    faces = [f for f in bsp.faces[world[14]:world[14] + world[15]] if bsp.textures[bsp.texinfo[f[4]][8]][0].lower() != "sky"]
    while len(moves) < 20000:
        pts = bsp.face_points(rng.choice(faces))
        w = [rng.random() for _ in pts]
        a = [sum(p[i] * k for p, k in zip(pts, w)) / sum(w) + rng.uniform(-70, 70) for i in range(3)]
        hull, reach = len(moves) & 1, rng.choice((16, 64, 256))
        if bsp.contents(hull, a, 0) == SOLID and rng.random() < 0.9:
            continue
        moves.append(f"{hull} " + " ".join(f"{v:.3f}" for v in a + [v + rng.uniform(-reach, reach) for v in a]))
    (folder / "tracein.txt").write_text("\n".join(moves) + "\n")


def check(bsp, folder):
    moves = [l.split() for l in (folder / "tracein.txt").read_text().splitlines()]
    answers = [l.split() for l in (folder / "traceout.txt").read_text().splitlines()]
    if len(moves) != len(answers):
        sys.exit(f"{len(moves)} moves but {len(answers)} answers")
    failed = 0
    for hull, label in ((0, "point"), (1, "standing player")):
        tracer, count, blocked, bad = Tracer(bsp, hull), 0, 0, []
        for move, answer in zip(moves, answers):
            if int(move[0]) != hull:
                continue
            count += 1
            a, b = [float(v) for v in move[1:4]], [float(v) for v in move[4:]]
            inside = tracer.contents(tracer.root, a) == SOLID
            if inside or answer[0] == "1":
                if inside != (answer[0] == "1"):
                    bad.append((a, b, "start"))
                continue
            f = tracer.move(a, b)
            blocked += f < 1
            gap = (float(answer[1]) - f) * sum((x - y) ** 2 for x, y in zip(a, b)) ** 0.5
            if abs(gap) > 0.5:
                bad.append((a, b, round(gap, 2)))
        print(f"{label}: {count - len(bad)} of {count} agree within half a unit ({blocked} blocked)", *bad[:5])
        failed += len(bad)
    return failed > 0


if __name__ == "__main__":
    if len(sys.argv) != 4 or sys.argv[1] not in ("make", "check"):
        sys.exit(__doc__)
    sys.exit({"make": make, "check": check}[sys.argv[1]](goldsrc.Bsp(sys.argv[2]), Path(sys.argv[3])))
