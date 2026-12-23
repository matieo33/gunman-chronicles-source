"""Compare a converted map's brushes with the original GoldSrc collision trees at random points.

  python -I check_collision.py <original.bsp> <converted.bsp> [points per test]

The converted file is read back from disk, so this also covers how it was written. At each point the box
"is stuck" in Source when it overlaps every plane of a brush, with planes moved out by the box size.
"""
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import goldsrc

SOLID, PLAYERCLIP = 0x1, 0x10000


class SourceBsp:
    def __init__(self, path):
        raw = Path(path).read_bytes()
        lump = lambda i: struct.unpack_from("<ii", raw, 8 + 16 * i)
        table = lambda i, fmt: list(struct.iter_unpack(fmt, raw[lump(i)[0]:sum(lump(i))]))
        self.planes = [p[:4] for p in table(1, "<4fi")]
        self.nodes = table(5, "<i2i3h3hHHhh")
        self.leaves = table(10, "<ihH6hHHHHhh")
        self.leafbrushes = [b[0] for b in table(17, "<H")]
        self.brushes, self.sides = table(18, "<3i"), table(19, "<Hhhh")
        self.models = table(14, "<9f3i")

    def stuck(self, p, ext, mask, model=0):
        """Walk the tree with the box, as the engine does, and test the brushes of each leaf reached."""
        stack, seen = [self.models[model][9]], set()
        while stack:
            node = stack.pop()
            if node < 0:
                leaf = self.leaves[-1 - node]
                for b in self.leafbrushes[leaf[11]:leaf[11] + leaf[12]]:
                    if b not in seen:
                        seen.add(b)
                        if self.brushes[b][2] & mask and self.inside(b, p, ext):
                            return True
                continue
            a, b, c, d = self.planes[self.nodes[node][0]]
            dist = p[0] * a + p[1] * b + p[2] * c - d
            r = abs(a) * ext[0] + abs(b) * ext[1] + abs(c) * ext[2]
            if dist >= -r:
                stack.append(self.nodes[node][1])
            if dist <= r:
                stack.append(self.nodes[node][2])
        return False

    def inside(self, brush, p, ext):
        first, count, _ = self.brushes[brush]
        point = not any(ext)
        for num, _, _, bevel in self.sides[first:first + count]:
            if point and bevel:
                continue
            a, b, c, d = self.planes[num]
            if p[0] * a + p[1] * b + p[2] * c - d - abs(a) * ext[0] - abs(b) * ext[1] - abs(c) * ext[2] >= 0:
                return False
        return True


def near_surface(bsp, hull, p, model, r=0.06):
    """True when the original answer changes within a hair of the point; rounding decides those."""
    want = bsp.contents(hull, p, model) == goldsrc.SOLID
    return any((bsp.contents(hull, tuple(p[i] + (s if i == k else 0) for i in range(3)), model) == goldsrc.SOLID) != want
               for k in range(3) for s in (-r, r))


def main(old, new, count):
    a, b, rng = goldsrc.Bsp(old), SourceBsp(new), random.Random(1)
    tests = [("point traces", 0, SOLID), ("standing player, all brushes", 1, SOLID | PLAYERCLIP),
             ("standing player, hull brushes only", 1, PLAYERCLIP), ("crouched player, all brushes", 3, SOLID | PLAYERCLIP),
             ("large monster, solid brushes only", 2, SOLID)]
    failed = False
    verts = a.vertices
    for label, hull, mask in tests:
        ext, tally = goldsrc.HULL_EXTENTS[hull], {"agree": 0, "edge": 0, "extra": [], "missing": []}
        for i in range(count):
            model = 0 if i % 4 else rng.randrange(len(a.models))
            m = a.models[model]
            if i % 2 or model:                     # half anywhere in the bounds, half close to real geometry
                p = tuple(rng.uniform(m[k] - 40, m[3 + k] + 40) for k in range(3))
            else:
                v = rng.choice(verts)
                p = tuple(v[k] + rng.uniform(-48, 48) for k in range(3))
            want, got = a.contents(hull, p, model) == goldsrc.SOLID, b.stuck(p, ext, mask, model)
            if want == got:
                tally["agree"] += 1
            elif near_surface(a, hull, p, model):
                tally["edge"] += 1
            else:
                tally["extra" if got else "missing"].append((model, tuple(round(v, 1) for v in p)))
        bad = len(tally["extra"]) + len(tally["missing"])
        print(f"{label}: {tally['agree']} of {count} agree, {tally['edge']} on a surface, "
              f"{len(tally['extra'])} solid only in Source, {len(tally['missing'])} solid only in the original")
        for k in ("extra", "missing"):
            if tally[k]:
                print(f"   {k}: {tally[k][:4]}")
        # Our player movement will trace the hull brushes alone, so only these two must match. The other lines show what
        # stock Source traces would add: visible geometry blocks in places where GoldSrc's player hull is open.
        if bad and label in ("point traces", "standing player, hull brushes only"):
            failed = True
    return failed


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    sys.exit(main(sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 20000))
