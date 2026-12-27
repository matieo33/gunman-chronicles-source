"""Test of the native port's weapons against the original game code: damage, ammunition, heat, animations, sounds and projectiles.

  python -I weapon_test.py <mod> <test copy>... [--main <folder>] [--only <part of a name>] [--show]

Makes a map of its own from the walls of west4b, with a wall that can be hit, a man and a raptor that stand still. The runner plays the original
game code and the native port the converted map, unseen, and both get the same buttons at the same ticks. Exit code 0 if they agree.
<test copy>: mod folders as for native_test.py; the phases are shared among them. --main: the checkout with original-retail/ and
build/gunman_logic.dll. --only: just these phases. --show: also print what was compared.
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
from logic_test import ZONE, make_map
MAP = "gn_arsenal"
BIN = "C:/Program Files (x86)/Steam/steamapps/common/Source SDK Base 2013 Singleplayer/bin"
FIRE, SECOND = 1, 2048                              # IN_ATTACK, IN_ATTACK2
FLOOR = -731.0
TICKS = 2                                           # what may happen earlier or later: a new thing first moves in the tick after
BOUNCES = "chemicals 1355"                          # it goes off at the bounce that uses up its stability: one more or less
CHANCE = ("shotgun", "grenade", "beam 413")         # pellets, clusters and the ball lightning go where they like
# The idle ones. The sniper's shot (10) too: gausspistol.cpp:1168 draws an idle one in the same tick when its time has come, which is chance
IDLE = {"pickup": range(99), "shotgun": (0, 1, 2, 3), "minigun": (0, 1, 2), "fists": (0, 1, 2), "knife": (0, 1, 2), "sniper": (0, 1, 2, 7, 8, 9, 10), "grenade": (0, 1, 2), "beam": (1, 2, 3),
        "chemicals": (2, 3)}


def entities():
    ents = [{"classname": "func_breakable", "targetname": "w_wall", "model": "*27", "origin": f"{-128 - ZONE[0]} {188 - ZONE[1]} 0", "health": 100000, "material": 1},
            {"classname": "monster_human_unarmed", "targetname": "w_man", "origin": "600 1150 -766", "angles": "0 180 0"},
            {"classname": "monster_raptor", "targetname": "w_beast", "origin": "-400 1150 -766", "angles": "0 0 0"},
            {"classname": "info_player_start", "origin": f"0 0 {FLOOR + 5}", "angles": "0 90 0"}]
    return [{k: str(v) for k, v in e.items()} for e in ents], {}


def place(target, distance, pitch=0):
    """In front of one of them, that far from its middle (from the face of the wall)."""
    return {"wall": f"place 0 {188 - distance} {FLOOR} {pitch} 90", "man": f"place {600 - distance} 1150 {FLOOR} {pitch} 0",
            "beast": f"place {-400 + distance} 1150 {FLOOR} {pitch} 180"}[target]


# Where nothing is tested, so that what he has no room for stays there
REFILL = [place("man", 300), *(f"cmd give ammo_{a}" for a in ("buckshot", "minigunClip", "minigunClip", "beamgunclip", "beamgunclip", "chemical", "gaussclip", "dmlclip")), "keys 5 0"]
WARM = ["phase start", place("man", 300), "keys 60 0", "impulse 101", "keys 5 0", *REFILL * 5]


def phase(weapon, name, target, distance, keys, *settings, pitch=0, settle=100):
    lines = [f"phase {name}", *REFILL, place(target, distance, pitch), "keys 5 0", f"cmd {weapon}", "keys 100 0"]
    for s in settings:
        lines += [f"cmd cust_{s}", "keys 5 0"]
    lines += [f"keys {settle} 0", place(target, distance, pitch), "keys 40 0"]
    return lines + [f"keys {ticks} {buttons}" for ticks, buttons in keys]


def phases():
    out = [["phase pickup", place("wall", 200), "keys 60 0", "cmd give weapon_shotgun", "keys 60 0", "cmd give weapon_beamgun", "keys 60 0"]]
    out += [phase("weapon_shotgun", f"shotgun spread {a} shells {b}", "wall", 200, [(250, FIRE), (60, 0)], f"1{a}", f"2{b}") for a, b in
            ((1, 1), (2, 2), (3, 3), (1, 4))]
    out.append(phase("weapon_shotgun", "shotgun at the man", "man", 100, [(100, FIRE), (60, 0)], "11", "22"))
    out.append(phase("weapon_minigun", "minigun", "wall", 200, [(500, FIRE), (300, 0)]))
    out.append(phase("weapon_minigun", "minigun spinning", "wall", 200, [(200, SECOND), (100, FIRE), (300, 0)]))
    out.append(phase("weapon_minigun", "minigun cooled", "wall", 200, [(500, FIRE), (300, 0)], "21"))
    out.append(phase("weapon_fists", "fists", "man", 45, [(200, FIRE), (60, 0)]))
    out.append(phase("weapon_fists", "knife", "man", 45, [(200, FIRE), (60, 0)], "12"))
    out.append(phase("weapon_gausspistol", "sniper", "wall", 400, [(300, FIRE), (200, 0), (100, SECOND), (100, FIRE), (300, 0)], "14"))
    out += [phase("weapon_dmlGrenade", f"grenade detonate {a} payload {b}", "wall", 60 if a == 3 else 300, [(40, FIRE), (520 if b == 2 else 400, 0)], f"1{a}", f"2{b}", settle=250)      # a cluster lives up to 4 s
            for a in (1, 2, 3) for b in (1, 2)]
    out += [phase("weapon_beamgun", f"beam {a}{b}{c}", "wall", 80, [(250, FIRE), (250, 0)], f"1{a}", f"2{b}", f"3{c}") for a, b, c in
            ((1, 2, 1), (2, 1, 2), (3, 1, 1), (3, 2, 2), (3, 4, 1), (4, 3, 2), (4, 1, 3))]
    out.append(phase("weapon_beamgun", "beam too hot", "wall", 80, [(600, FIRE), (500, 0)], "13", "24", "31"))
    out.append(phase("weapon_beamgun", "beam at the man", "man", 80, [(150, FIRE), (100, 0)], "13", "22", "31"))
    out += [phase("weapon_SPchemicalgun", f"chemicals {p}{a}{b}{n}", "wall", 250, [(40, FIRE), (800, 0)], f"1{p}", f"2{a}", f"3{b}", f"4{n}", pitch=-5) for p, a, b, n in
            ((3, 5, 4, 3), (1, 1, 1, 1), (1, 5, 1, 1), (1, 1, 4, 1), (2, 1, 1, 4), (1, 3, 3, 1), (1, 5, 2, 1), (1, 3, 5, 5), (1, 5, 1, 3), (1, 1, 2, 4), (1, 4, 4, 2))]
    out += [phase("weapon_SPchemicalgun", f"chemicals {a}{b}{n} at the {who}", who, 100, [(40, FIRE), (500, 0)], "11", f"2{a}", f"3{b}", f"4{n}", pitch=0)
            for who in ("man", "beast") for a, b, n in ((5, 1, 1), (1, 5, 1), (1, 1, 5))]
    return out


def read(path):
    """{phase: {what: [(tick, value)...] whenever it changes}}"""
    found, now, last, tick = {}, None, {}, 0
    for line in path.read_text("latin-1").splitlines():
        m = re.search(r"ARM phase (.*)", line)
        if m:
            last = {k: v for k, v in last.items() if k.startswith("ammo")}      # told only when it changes
            now = found.setdefault(m[1], {k: [(0, v)] for k, v in last.items()})
            continue
        if now is None:
            continue
        m = re.search(r"ARM (\d+) (\w+) (.*)", line)
        if m:
            tick, what, rest = int(m[1]), m[2], m[3].split()
        else:                                       # what the original tells the client: it comes before the tick is written down
            m = re.search(r"message \d+ \d+ (AmmoX|TempX) to \d+: (\w\w)(\w\w)", line)
            s = re.search(r"sound (\d+) (\S+) ch\S+ v\S+ a\S+ f(\d+)", line)
            s = None if s and int(s[3]) & 32 else s     # SND_STOP
            if (m or s) and line.split()[0].isdigit():
                tick = int(line.split()[0]) + 1
            if m:
                tick, what, rest = tick, "ammo" if m[1] == "AmmoX" else "heat", [str(int(m[2], 16)), str(int(m[3], 16))]
                rest = rest if what == "ammo" else rest[1:]
            elif s:
                what, rest = "sound", [str(int(s[1] == "1")), s[2]]
            else:
                continue
        if what == "sound":
            name = re.sub(r"\d+(?=\.wav)", "", rest[1].lower()).lstrip("*")
            if rest[0] == "1" and "null" not in name:
                now.setdefault("sound", []).append((tick, name))
            continue
        if what in ("health", "ammo"):
            what, rest = f"{what} {rest[0]}", rest[1:]
        if what == "flies" and len(rest) < 5:       # it has no name: the sniper's beam
            continue
        if what == "flies":
            what, rest = f"flies {rest[0]} {rest[1]}", rest[2:]
            now.setdefault(what, []).append((tick, [float(v) for v in rest]))
            continue
        value = [float(v) for v in rest]
        if last.get(what) != value:
            last[what] = value
            now.setdefault(what, []).append((tick, value))
    return found


def hits(series):
    """Blows: (tick, damage)"""
    out = []
    for (_, a), (t, b) in zip(series, series[1:]):
        if a[0] - b[0] > 0.4 and a[0] - b[0] < 50000:
            out.append((t, a[0] - b[0]))
    return out


def summary(p):
    s = {}
    for what, series in p.items():
        if what.startswith("health"):
            s[what] = [(t, round(d, 1)) for t, d in hits(series)]
        elif what.startswith("ammo"):
            start = [int(v[0]) for t, v in series if t <= 200 or t == series[0][0]][-1]       # how much there was before: each phase leaves some
            s[what] = [(t, int(v[0]) - start) for t, v in series if t > 200]
        elif what == "heat":
            s[what] = [(t, int(v[0])) for t, v in series if t > 390]
        elif what == "anim":
            s[what] = [(t, int(v[0])) for t, v in series]
        elif what == "speed":
            fastest = max(series, key=lambda x: x[1][0] ** 2 + x[1][1] ** 2)
            s[what] = [(fastest[0], tuple(round(v) for v in fastest[1][:2]))]
        elif what == "sound":
            s[what] = series
        elif what.startswith("flies") and len(what.split()) > 2 and series[0][0] > 5:      # not what is left of the phase before
            s.setdefault("flies " + what.split()[1].lower(), []).append((series[0][0], tuple(series[0][1]), series[-1][0], tuple(series[-1][1])))
    return s


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("mod", type=Path)
    p.add_argument("copies", type=Path, nargs="+")
    p.add_argument("--main", type=Path, default=ROOT)
    p.add_argument("--only", default="")
    p.add_argument("--show", action="store_true")
    p.add_argument("--judge", action="store_true", help="look at the last run again")
    p.add_argument("--share", type=int, help=argparse.SUPPRESS)
    a = p.parse_args()
    work = a.mod.resolve() / "logic_test"
    if a.share is not None:
        return play(work, a.copies[0], a.share)
    start = time.time()
    if a.judge:
        return judge(work, len(a.copies), a.show)
    (work / "game/maps").mkdir(parents=True, exist_ok=True)
    source, _ = make_map(a.main, work / "game/maps", MAP, "west4b", entities)
    todo = [x for x in phases() if a.only in x[0]]
    loads = [[] for _ in a.copies]
    for x in sorted(todo, key=length, reverse=True):
        min(loads, key=lambda l: sum(map(length, l))).append(x)
    loads = [l for l in loads if l]
    runners = []
    for i, load in enumerate(loads):
        file = work / f"{MAP}_{i}.txt"
        file.write_text("\n".join(line for x in [WARM, *load] for line in x) + "\n")
        runners.append(subprocess.Popen([ROOT / "build/runner.exe", a.main / "build/gunman_logic.dll", a.main / "original-retail", MAP, work / f"{MAP}_{i}.log", "arsenal", file],
                                        env={**environ, "GM_MAPS": str(work / "game/maps")}))
    from native_map import NativeConverter, materials
    NativeConverter(a.main / "original-retail/rewolf", str(source), a.copies[0], BIN).convert()
    for i, copy in enumerate(a.copies[:len(loads)]):
        for f in [*a.mod.glob("bin/*.dll"), *a.mod.glob("scripts/weapon_*.txt"), *a.mod.glob("scripts/cust_*.txt")]:
            shutil.copy2(f, copy / f.relative_to(a.mod))
        if i:
            for f in a.copies[0].rglob(f"{MAP}_native.*"):
                (copy / f.relative_to(a.copies[0])).parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(f, copy / f.relative_to(a.copies[0]))
        materials(copy)
        shutil.copy(work / f"{MAP}_{i}.txt", copy / "gn_arsenal.txt")
    if any(r.wait(100) for r in runners):
        sys.exit("the runner stopped")
    runs = [subprocess.Popen([sys.executable, "-I", __file__, a.mod, copy, "--share", str(i)]) for i, copy in enumerate(a.copies[:len(loads)])]
    failed = sum(r.wait() != 0 for r in runs)
    failed += judge(work, len(loads), a.show)
    print(f"{'FAILED' if failed else 'passed'} in {time.time() - start:.0f} s")
    return failed


def judge(work, shares, show):
    failed = 0
    for i in range(shares):
        real, got = read(work / f"{MAP}_{i}.log"), read(work / f"{MAP}_{i}_native.log")
        for name in [n for n in real if n != "start"]:
            failed += report(name, summary(real[name]), summary(got.get(name, {})), show)
    return failed


def length(lines):
    return sum(int(l.split()[1]) for l in lines if l.startswith("keys"))


def near(a, b, ticks, far=0.0):
    """Two lists of (tick, number): the same length, times and numbers."""
    return len(a) == len(b) and all(abs(s - t) <= ticks and abs(x - y) <= far for (s, x), (t, y) in zip(a, b))


def report(name, real, got, show):
    """What differs by more than Source's whole points of health and the start of a tick can explain."""
    faults = []
    chance = any(w in name for w in CHANCE)
    ticks, far, push = (12, 20, 60) if name == BOUNCES else (TICKS, 40 if name[10:11] in tuple("2345") else 16, 25)      # with more pressure it spreads
    for what in sorted(set(real) | set(got)):
        a, b = real.get(what, []), got.get(what, [])
        if name.startswith("beam") and (what == "ammo 3" or what.startswith("health w_")) and abs(len(a) - len(b)) == 1:
            a, b = a[:min(len(a), len(b))], b[:min(len(a), len(b))]     # as for the player's health
        if what.startswith("health") and chance:        # where a blow falls is left to chance: what all of them take together. The ball's gun may overheat (40)
            good = all(d == 40 for _, d in a + b) if "413" in name and what == "health player" else bool(a) == bool(b) if "413" in name else abs(sum(d for _, d in a) - sum(d for _, d in b)) <= max(60, 0.6 * sum(d for _, d in a))
        elif what == "health player":                   # a blast's push and distance: half a tick on its way
            good = near(a, b, 8 if name.startswith("beam") else ticks, 6)      # it overheats a step of its own earlier or later
        elif what.startswith("health"):
            if len(a) > 40:                             # fumes: Source counts 0.2 s as 13 ticks each time, the original now and then as 14
                good = near(a[:5], b[:5], TICKS, 1) and abs(len(a) - len(b)) <= 0.04 * len(a)
            else:
                good = near(a, b, TICKS, 1.0 if len(a) > 3 else 2.0)
        elif what.startswith("ammo"):
            good = "413" in name or [v for _, v in a] == [v for _, v in b] and near(a, b, TICKS)
        elif what == "heat":                            # the original tells it now and then, the native port is asked at every tick
            at = lambda t: next((v for s, v in reversed(b) if s <= t), b[0][1] if b else -99)
            far = 6 if name.startswith("beam") else 1    # it gains up to 4 at a time and loses 1 at others
            good = chance or all(min(abs(at(t + d) - v) for d in range(-TICKS, TICKS + 1)) <= far for t, v in a)
        elif what == "anim":                            # the idle ones are drawn by lot
            idle = IDLE[next(k for k in IDLE if k in name)]
            a, b = ([(t, v) for t, v in s if v not in idle and t > 12] for s in (a, b))
            good = chance or near(a, b, 4)
        elif what == "speed":
            good = chance or max(abs(x - y) for x, y in zip((a or [(0, (0, 0))])[0][1], (b or [(0, (0, 0))])[0][1])) <= push
        elif what.startswith("flies "):
            if chance or what.split()[1] in ("ball_lightning", "lightning_bug", "dml_cluster"):
                good = bool(a) == bool(b)
            else:
                good = len(a) == len(b) and all(abs(x[0] - y[0]) <= TICKS and abs(x[2] - y[2]) <= max(ticks, 4) and max(abs(m - n) for m, n in zip(x[3], y[3])) <= far for x, y in zip(a, b))
        else:                                           # those that the original's server plays; the rest come from its client
            ours = {s for _, s in b}
            missing = {s for _, s in a if s.startswith("weapons/")} - ours
            good, a, b = chance or not missing, sorted(missing), []
        if not good:
            faults.append(f"{what}\n      original {str(a)[:400]}\n      native   {str(b)[:400]}")
        elif show:
            print(f"     {name}, {what}: {str(a)[:200]}")
    print(f"{'FAIL' if faults else 'ok  '} {name}" + "".join("\n    " + f for f in faults))
    return bool(faults)


def play(work, copy, share):
    from hidden import Game
    g = Game(str(copy.resolve()).replace("\\", "/"))
    log = copy / "gn_arsenal.log"
    log.unlink(missing_ok=True)
    try:
        g.do(f"skill 1; map {MAP}_native", 60)
        time.sleep(2.5)
        g.do("sv_cheats 1; host_timescale 8; gunman_native_play gn_arsenal.txt gn_arsenal.log")
        end, text = time.time() + 90, ""
        while time.time() < end and g.alive() and "arsenal done" not in text:
            time.sleep(0.5)
            text = g.new()
        shutil.copy(log, work / f"{MAP}_{share}_native.log")
    finally:
        code = g.end()
    good = code == "0x0" and "arsenal done" in text
    if not good:
        print(f"FAIL copy {share} ends with {code}; the schedule is {'finished' if 'arsenal done' in text else 'not finished'}", flush=True)
    return not good


if __name__ == "__main__":
    sys.exit(main())
