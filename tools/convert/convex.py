"""Convex solids as lists of (outward plane, polygon). A plane is (nx, ny, nz, d) with n.x <= d inside."""
import math

EPS = 1e-3


def box(lo, hi):
    (x0, y0, z0), (x1, y1, z1) = lo, hi
    return [((-1, 0, 0, -x0), [(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)]),
            ((1, 0, 0, x1), [(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)]),
            ((0, -1, 0, -y0), [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)]),
            ((0, 1, 0, y1), [(x0, y1, z0), (x0, y1, z1), (x1, y1, z1), (x1, y1, z0)]),
            ((0, 0, -1, -z0), [(x0, y0, z0), (x0, y1, z0), (x1, y1, z0), (x1, y0, z0)]),
            ((0, 0, 1, z1), [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)])]


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def unit(v):
    k = dot(v, v) ** 0.5
    return (v[0] / k, v[1] / k, v[2] / k) if k > 1e-9 else None


def points(solid):
    return [p for _, poly in solid for p in poly]


def unique(pts):
    out = []
    for p in pts:
        if all(abs(p[0] - q[0]) + abs(p[1] - q[1]) + abs(p[2] - q[2]) > EPS for q in out):
            out.append(p)
    return out


def bounds(solid):
    pts = points(solid)
    return tuple(min(p[i] for p in pts) for i in range(3)), tuple(max(p[i] for p in pts) for i in range(3))


def split(solid, plane):
    """Cut a solid; returns (part in front, part behind), None where nothing is left."""
    n, d = plane[:3], plane[3]
    side = [dot(n, p) - d for p in points(solid)]
    if min(side) >= -EPS:
        return solid, None
    if max(side) <= EPS:
        return None, solid
    front, back, rim = [], [], []
    for pl, poly in solid:
        dist = [dot(n, p) - d for p in poly]
        f, b = [], []
        for i, p in enumerate(poly):
            q, dp, dq = poly[(i + 1) % len(poly)], dist[i], dist[(i + 1) % len(poly)]
            if dp >= -EPS:
                f.append(p)
            if dp <= EPS:
                b.append(p)
            if abs(dp) <= EPS:
                rim.append(p)
            elif dp * dq < 0 and abs(dq) > EPS:
                t = dp / (dp - dq)
                x = tuple(p[k] + t * (q[k] - p[k]) for k in range(3))
                f.append(x)
                b.append(x)
                rim.append(x)
        if len(f) >= 3 and max(dist) > EPS:
            front.append((pl, f))
        if len(b) >= 3 and min(dist) < -EPS:
            back.append((pl, b))
    cap = order(rim, n)
    if len(cap) < 3:
        return (solid, None) if max(side) > -min(side) else (None, solid)
    front.append(((-n[0], -n[1], -n[2], -d), cap[::-1]))
    back.append(((n[0], n[1], n[2], d), cap))
    return front, back


def order(pts, n):
    """Unique points of a planar convex rim, counter-clockwise seen from the tip of n."""
    out = unique(pts)
    if len(out) < 3:
        return out
    c = tuple(sum(p[i] for p in out) / len(out) for i in range(3))
    axis = min(range(3), key=lambda i: abs(n[i]))
    u = unit(cross(n, tuple(1.0 if i == axis else 0.0 for i in range(3))))
    v = cross(n, u)
    out.sort(key=lambda p: math.atan2(sum((p[i] - c[i]) * v[i] for i in range(3)),
                                      sum((p[i] - c[i]) * u[i] for i in range(3))))
    return out


def bevels(solid):
    """Extra planes that make a box trace treat the solid as its exact Minkowski sum (as vbsp does)."""
    lo, hi = bounds(solid)
    planes = [pl for pl, _ in solid]
    out = []

    def add(n, d):
        for q in planes + out:
            if dot(n, q) > 0.99999 and abs(q[3] - d) < 0.01:
                return
        out.append((n[0], n[1], n[2], d))

    for i in range(3):
        e = [0.0, 0.0, 0.0]
        e[i] = 1.0
        add(tuple(e), hi[i])
        e[i] = -1.0
        add(tuple(e), -lo[i])
    pts = points(solid)
    seen = set()
    for _, poly in solid:
        for i, p in enumerate(poly):
            q = poly[(i + 1) % len(poly)]
            e = unit((p[0] - q[0], p[1] - q[1], p[2] - q[2]))
            if not e or max(map(abs, e)) > 0.99999:
                continue
            for k in range(3):
                for s in (1.0, -1.0):
                    n = unit(cross(e, tuple(s if j == k else 0.0 for j in range(3))))
                    if not n:
                        continue
                    d = dot(n, p)
                    key = tuple(round(x, 4) for x in n) + (round(d, 2),)
                    if key in seen:
                        continue
                    seen.add(key)
                    if all(dot(n, r) <= d + 0.01 for r in pts):
                        add(n, d)
    return out
