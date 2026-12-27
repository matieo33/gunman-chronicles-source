"""Test of the native maps' fights against the original game code: where shots meet the player, the attacks of the smaller
monsters, the fire of sentry, bandit and chopper.

  python -I fight_test.py <mod> <test copy 1> <test copy 2> ... [--main <folder>]

The player stands under the rocks of west3b with the pistol. The runner plays each case with the original game code, the native port
plays it unseen, and what happens to the player's health is compared. Takes two to three minutes with four copies; exit code 0 if both agree. The folders are
those of logic_test.py. Aim and spread are random in both games, so the bandit's and the chopper's hits are compared by their mean over many places.
"""
import argparse
import re
import shutil
import subprocess
import sys
import time
from os import environ
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.dont_write_bytecode = True
sys.path[:0] = [str(HERE), str(HERE.parent / "convert")]
from logic_test import flight, make_map, read  # noqa: E402

POSES = [(pitch, duck) for duck in (0, 4) for pitch in (0, -30, -60, 60)]       # degrees down, IN_DUCK
CELLS = 40                                          # of about 560 that may differ: edges between two parts, and the moment of the pose
BEASTS = {"r": ("monster_raptor", [(60, 260), (30, 560), (20, 90)]), "l": ("monster_largescorpion", [(60, 260), (30, 560), (20, 90)]),   # from the player
          "m": ("monster_microraptor", [(60, 260), (30, 560), (20, 90)]), "k": ("monster_cricket", [(20, 90)]),
          "s": ("monster_sentry", [(60, 260), (30, 560), (0, 400)]),
          "b": ("monster_human_bandit", [(60, 260), (30, 560), (0, 400), (100, 330), (-60, 480), (40, 220)])}
WAIT, RHYTHM = 0.7, 0.04                            # seconds: until it comes; between two bites
CHOPPER = [(-480, -330), (-480, -420), (-480, -500), (-460, -560), (-500, -460), (-520, -400), (-540, -520), (-500, -600), (-450, -380),
           (-450, -450), (-520, -560), (-470, -640)]                            # the player's places
HARM = 9.0                                          # of the bandit's shots, 3 each, on average: he dodges and spreads them by chance
HITS = 2.0                                          # of 12 shots, on average; the error of the mean is 0.8
SECONDS = {"c": 19}                                 # and 14 for the others
SENTRY = 0.35                                       # how much its harm in all may differ: the spread is random


def beast(which):
    kind, i = which
    dx, dy = BEASTS[kind][1][i]
    return [{"classname": "info_player_start", "origin": "-480 -420 -170", "angles": "0 90 0"},
            {"classname": BEASTS[kind][0], "targetname": "w_beast", "spawnflags": "32" if kind == "s" else "0", "origin": f"{-480 + dx} {-420 + dy} -205", "angles": "0 270 0"}], {}


def chopper(i):
    ents, lamps = flight()
    next(e for e in ents if e["classname"] == "info_player_start")["origin"] = "%d %d -140" % CHOPPER[i]
    return ents, lamps


CASES = {f"gn_{k}{i}": (beast, (k, i)) for k in BEASTS for i in range(len(BEASTS[k][1]))} | {f"gn_c{i}": (chopper, i) for i in range(len(CHOPPER))}


def seconds(name):
    return SECONDS.get(name[3], 14)


def shared(share):
    """The cases of one copy, from "0/4" on; the first one also has the poses."""
    i, n = map(int, share.split("/"))
    return list(CASES)[i::n]


def losses(path):
    """When the player's health fell, and by how much."""
    player, last, out = read(path)["player"], None, []
    for t in sorted(player):
        health = player[t][6]
        if last is not None and health < last:
            out.append((t * 0.015, last - health))
        last = health
    return out


def attack(path):
    lost = losses(path)
    bites = [t for t, _ in lost[1:]]
    return lost[0][0] if lost else None, (bites[-1] - bites[0]) / (len(bites) - 1) if len(bites) > 2 else None, {round(h) for _, h in lost}


def burst(path):
    """The hits of the first burst after the first pass."""
    late = [(t, h) for t, h in losses(path) if t > 9]
    return sum(round(h / 10) for t, h in late if t < late[0][0] + 3)


def outline(text):
    return dict(re.findall(r"OUTLINE (-?\d+) (\S+)", text))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("mod", type=Path)
    p.add_argument("copies", type=Path, nargs="+")
    p.add_argument("--main", type=Path, default=ROOT)
    p.add_argument("--only", help="play only some, by their letters: r raptor, l large scorpion, m microraptor, k cricket, s sentry, b bandit, c chopper")
    p.add_argument("--share", help=argparse.SUPPRESS)
    p.add_argument("--convert", help=argparse.SUPPRESS)
    a = p.parse_args()
    for name in [n for n in CASES if a.only and n[3] not in a.only]:
        del CASES[name]
    if a.convert:
        from native_map import NativeConverter
        NativeConverter(a.main / "original-retail/rewolf", a.convert, a.copies[0], "C:/Program Files (x86)/Steam/steamapps/common/Source SDK Base 2013 Singleplayer/bin").convert()
        return 0
    work = a.mod.resolve() / "logic_test"
    if a.share is not None:
        return play(work, a.copies[0], a.share, not a.only)
    start = time.time()
    (work / "game/maps").mkdir(parents=True, exist_ok=True)
    maps = {name: make_map(a.main, work / "game/maps", name, "west3b", lambda: entities(i))[0] for name, (entities, i) in CASES.items()}

    def original(name, log, *how):
        return subprocess.Popen([ROOT / "build/runner.exe", a.main / "build/gunman_logic.dll", a.main / "original-retail", name, work / log, *how],
                                env={**environ, "GM_MAPS": str(work / "game/maps")}, stdout=subprocess.DEVNULL)

    jobs = [(name, f"{name}.log", "watch", str(seconds(name)), "weapon_gausspistol") for name in CASES]
    jobs += [("gn_c0", f"gn_pose{pitch}_{duck}.log", "outline", str(pitch), str(duck)) for pitch, duck in POSES if not a.only]
    for k in range(0, len(jobs), 10):
        if any(r.wait(120) for r in [original(*job) for job in jobs[k:k + 10]]):
            sys.exit("the runner stopped")
    from native_map import materials
    todo = [(name, copy) for i, copy in enumerate(a.copies) for name in shared(f"{i}/{len(a.copies)}")]
    for k in range(0, len(todo), 10):
        if any(r.wait() for r in [subprocess.Popen([sys.executable, "-I", __file__, a.mod, copy, "--main", a.main, "--convert", maps[name]]) for name, copy in todo[k:k + 10]]):
            sys.exit("a map was not converted")
    for copy in a.copies:
        for f in [*a.mod.glob("bin/*.dll"), *a.mod.glob("scripts/weapon_*.txt")]:
            shutil.copy2(f, copy / f.relative_to(a.mod))
        materials(copy)
    for log in work.glob("gn_*_native.log"):
        if log.name[:-11] in CASES:
            log.unlink()
    runs = [subprocess.Popen([sys.executable, "-I", __file__, a.mod, copy, "--share", f"{i}/{len(a.copies)}", *(["--only", a.only] if a.only else [])]) for i, copy in enumerate(a.copies)]
    failed = sum(r.wait() != 0 for r in runs)

    for name in [n for n in CASES if n[3] in "rlmk"]:
        (first, rhythm, harm), (first2, rhythm2, harm2) = attack(work / f"{name}.log"), attack(work / f"{name}_native.log")
        good = harm == harm2 and all(x is y is None or None not in (x, y) and abs(x - y) < most for x, y, most in ((first, first2, WAIT), (rhythm, rhythm2, RHYTHM)))
        failed += not good
        print(f"{'ok  ' if good else 'FAIL'} {BEASTS[name[3]][0][8:]} {name[4:]}: comes after {first2} s, bites every {rhythm2} s for {harm2}; original {first}, {rhythm}, {harm}")
    for name in [n for n in CASES if n[3] == "s"]:
        ours, theirs = (losses(work / f"{name}{end}.log") for end in ("_native", ""))
        (first, all1), (first2, all2) = ((x[0][0] if x else None, sum(h for _, h in x)) for x in (ours, theirs))
        good = None not in (first, first2) and abs(first - first2) < WAIT and abs(all1 - all2) < SENTRY * all2
        failed += not good
        print(f"{'ok  ' if good else 'FAIL'} {BEASTS[name[3]][0][8:]} {name[4:]}: hits after {first} s, {all1:.0f} harm in all; original {first2}, {all2:.0f}")
    harm = [[round(sum(h for _, h in losses(work / f"{n}{end}.log"))) for n in CASES if n[3] == "b"] for end in ("_native", "")]
    if harm[0]:
        ours, theirs = (sum(h) / len(h) for h in harm)
        good = abs(ours - theirs) < HARM
        failed += not good
        print(f"{'ok  ' if good else 'FAIL'} bandit: {ours:.1f} harm in a fight {harm[0]}, original {theirs:.1f} {harm[1]}")
    ours, theirs = ([burst(work / f"{n}{end}.log") for n in CASES if n[3] == "c"] for end in ("_native", ""))
    if ours:
        good = abs(sum(ours) - sum(theirs)) / len(ours) < HITS
        failed += not good
        print(f"{'ok  ' if good else 'FAIL'} chopper: {sum(ours) / len(ours):.1f} hits a burst {ours}, original {sum(theirs) / len(theirs):.1f} {theirs}")
    print(f"{'FAILED' if failed else 'passed'} in {time.time() - start:.0f} s")
    return failed


def play(work, copy, share, poses):
    from hidden import Game
    g, failed = Game(str(copy.resolve()).replace("\\", "/")), 0

    def until(when):
        end = time.time() + 40
        while time.time() < end:
            m = re.search(r"GNTEST time (\S+)", g.do("gunman_native_time"))
            if m and float(m[1]) >= when:
                return
            time.sleep(0.05)
        raise RuntimeError(f"the map did not get to {when} s")

    try:
        g.do(f"map {shared(share)[0]}_native", 60)  # the server's commands need a map
        until(1.5)
        if poses and share[0] == "0":
            g.do("sv_cheats 1; notarget")
            for pitch, duck in POSES:
                g.do(f"{'+' if duck else '-'}duck; setang {pitch} 90 0")
                time.sleep(0.8)
                ours, theirs = outline(g.do("gunman_native_outline")), outline((work / f"gn_pose{pitch}_{duck}.log").read_text("latin-1"))
                off = sum(x != y for z in theirs for x, y in zip(theirs[z], ours.get(z, " " * 49)))
                good = len(theirs) == 41 and off <= CELLS
                failed += not good
                print(f"{'ok  ' if good else 'FAIL'} shots at the player, {'crouched' if duck else 'standing'}, looking {pitch} degrees down: {off} cells differ, "
                      f"{sum(c != '.' for r in ours.values() for c in r)} hit, original {sum(c != '.' for r in theirs.values() for c in r)}", flush=True)
            g.do("-duck; notarget")
        for name in shared(share):
            g.do(f"map {name}_native", 60)              # the first start makes the network of paths, and until then, for a second, nobody thinks
            g.do("host_timescale 8")
            until(2.5)
            log = copy / "gn_watch.txt"
            log.unlink(missing_ok=True)
            g.do(f"skill 1; sv_cheats 1; host_timescale 1; gunman_native_watch gn_watch.txt; map {name}_native", 60)
            until(1.2)
            g.do("host_timescale 8")
            until(seconds(name))
            g.do("host_timescale 1; gunman_native_watch")
            shutil.copy(log, work / f"{name}_native.log")
    finally:
        code = g.end()
    failed += code != "0x0"
    if code != "0x0":
        print(f"FAIL the game ended with {code}")
    return failed


if __name__ == "__main__":
    sys.exit(main())
