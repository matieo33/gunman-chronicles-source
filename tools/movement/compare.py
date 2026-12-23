"""Compare two movement logs tick by tick, run by run.

  python -I compare.py <test file> <reference log> <other log> [tolerance]

A run counts as equal when position and velocity never differ by more than the tolerance (default 0.01 units)
and the ground, crouch and movement-type flags are the same on every tick.
"""
import sys
from pathlib import Path


def main(test, first, second, tolerance):
    runs = []
    for line in Path(test).read_text().splitlines():
        if line.startswith("start"):
            runs.append([line, 0])
        else:
            runs[-1][1] += int(line.split()[0])
    a, b = ([[float(v) for v in l.split()] for l in Path(p).read_text().splitlines()] for p in (first, second))
    total = sum(n for _, n in runs)
    if (len(a), len(b)) != (total, total):
        print(f"expected {total} ticks, the logs have {len(a)} and {len(b)}")
    at = same_ticks = same_runs = exact = 0
    worst = 0.0
    for number, (name, n) in enumerate(runs):
        bad = None
        for i in range(at, min(at + n, len(a), len(b))):
            diff = max(abs(x - y) for x, y in zip(a[i][:6] + a[i][9:], b[i][:6] + b[i][9:]))
            if diff > tolerance or a[i][6:9] != b[i][6:9]:
                bad = i
                break
            worst = max(worst, diff)
            exact += a[i] == b[i]
            same_ticks += 1
        if bad is None:
            same_runs += 1
        else:
            print(f"run {number} ({name}) differs from tick {bad - at} of {n}:\n  {a[bad]}\n  {b[bad]}")
        at += n
    print(f"{same_runs} of {len(runs)} runs equal, {same_ticks} of {total} ticks before any difference, "
          f"{exact} bit for bit; largest difference within tolerance {worst:g}")
    return same_runs != len(runs) or len(a) != total or len(b) != total


if __name__ == "__main__":
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    sys.exit(main(*sys.argv[1:4], float(sys.argv[4]) if len(sys.argv) > 4 else 0.01))
