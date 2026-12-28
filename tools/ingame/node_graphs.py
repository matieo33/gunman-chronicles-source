"""Makes the monsters' networks of paths (maps/graphs/*.ain) of the native maps ahead of time.

  python -I node_graphs.py <mod> <test copy 1> [<test copy 2> ...] [--only <map> ...] [--check]

Without them Source makes one when a map starts for the first time, and for that second no monster thinks. Every map whose network is missing
or older than the map is started once in a hidden window, in the test copies, and the finished file is copied into <mod>.
--check: starts each of these maps a second time and looks whether Source takes the network as it is. Run this after every conversion.
"""
import argparse, shutil, struct, subprocess, sys, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from hidden import Game, K

OLD = "Node Graph out of Date"                                          # CAI_NetworkManager::DelayedInit


def graph(mod, name):
    return mod / "maps/graphs" / f"{name}.ain"


def old(mod, name):
    file = graph(mod, name)
    return not file.exists() or file.stat().st_mtime <= (mod / "maps" / f"{name}.bsp").stat().st_mtime


def fault(mod, name):
    """What is wrong with a network: it has to belong to this version of the map and hold as many points as the map."""
    if old(mod, name):
        return "missing or old"
    bsp, data = (mod / "maps" / f"{name}.bsp").read_bytes(), graph(mod, name).read_bytes()
    at, size = struct.unpack_from("<ii", bsp, 8)
    points = sum(bsp[at:at + size].count(b'"classname" "%s"' % c) for c in (b"info_node", b"info_node_air", b"info_node_hint", b"info_node_air_hint", b"info_node_climb"))
    _, version, count = struct.unpack_from("<iii", data)
    if version != struct.unpack_from("<i", bsp, 8 + 64 * 16)[0]:
        return "of another version of the map"
    return None if count == points else f"{count} points, the map has {points}"


def play(copy, names, check):
    start = lambda: Game(str(copy.resolve()).replace("\\", "/"))
    g, refused = start(), 0
    for name in names:
        for _ in range(2):
            if not g.alive():
                g.end()
                g = start()
            graph(copy, name).unlink(missing_ok=True)
            g.do(f"developer 1;map {name}", 40)
            end = time.time() + 40
            while time.time() < end and g.alive() and old(copy, name):
                time.sleep(0.2)
            if not old(copy, name):
                break
            if g.alive():
                K.TerminateProcess(g.h, 9)
                time.sleep(1)
        if check and g.alive() and not old(copy, name):
            at = len(g.new())
            g.do(f"map {name}", 40)
            end = time.time() + 10
            while time.time() < end and g.alive() and "Done version checks" not in g.new()[at:]:
                time.sleep(0.1)
            time.sleep(1)                                               # Source says that a network is old in the first thought of the map
            said = g.new()[at:]
            if OLD in said or "Done version checks" not in said:
                refused += 1
                print(f"FAIL {name}: Source does not take the network", flush=True)
    g.end()
    sys.exit(bool(refused))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("mod", type=Path)
    p.add_argument("copies", type=Path, nargs="+")
    p.add_argument("--only", nargs="+", default=[])
    p.add_argument("--check", action="store_true")
    p.add_argument("--play", action="store_true", help=argparse.SUPPRESS)
    a = p.parse_args()
    if a.play:
        return play(a.copies[0], a.only, a.check)
    every = sorted(f.stem for f in a.mod.glob("maps/*_native.bsp"))
    todo = [n for n in every if (n in a.only or n.removesuffix("_native") in a.only or not a.only) and old(a.mod, n)]
    todo.sort(key=lambda n: -(a.mod / "maps" / f"{n}.bsp").stat().st_size)
    print(f"{len(todo)} of {len(every)} maps need a network")
    runs = []
    for i, copy in enumerate(a.copies):
        names = todo[i::len(a.copies)]
        if not names:
            continue
        for f in [*a.mod.glob("bin/*.dll"), *a.mod.glob("scripts/*.txt"), *(a.mod / "maps" / f"{n}.bsp" for n in names)]:
            shutil.copy2(f, copy / f.relative_to(a.mod))
        shutil.copytree(a.mod / "materials", copy / "materials", dirs_exist_ok=True)
        (copy / "maps/graphs").mkdir(exist_ok=True)
        runs.append((copy, names, subprocess.Popen([sys.executable, "-I", __file__, str(a.mod), str(copy), "--play", *(["--check"] if a.check else []), "--only", *names])))
    (a.mod / "maps/graphs").mkdir(exist_ok=True)
    failed = 0
    for copy, names, run in runs:
        failed += run.wait() != 0
        for n in names:
            wrong = fault(copy, n)
            if wrong:
                print(f"FAIL {n}: {wrong}")
                failed += 1
            else:
                shutil.copy(graph(copy, n), graph(a.mod, n))            # copy, not copy2: it has to be newer than the map
    left = [n for n in every if old(a.mod, n)]
    print(f"{len(every) - len(left)} of {len(every)} maps have their network" + (f"; without: {' '.join(left)}" if left else ""))
    sys.exit(bool(failed))


if __name__ == "__main__":
    main()
