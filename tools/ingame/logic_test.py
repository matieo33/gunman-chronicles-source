"""Test of the native maps' logic against the original game code: paths, trains, spawners, explosions, triggers and light switches.

  python -I logic_test.py <mod> <test copy 1> <test copy 2> [--main <folder>]

Makes maps of its own: the walls of west4b with the entities of case() below, and those of west3b with a chopper, flight(). They start by themselves. The runner plays it with the
original game code and the native port with the converter's translation, unseen, and both write down every tick where the
watched things are. Then the native port plays each once more and saves and loads in the middle. Takes about a minute; exit code 0 if both
agree. <test copy>: mod folders as for native_test.py. --main: the checkout with original-retail/ and build/gunman_logic.dll.
"""
import argparse
import re
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.dont_write_bytecode = True
sys.path[:0] = [str(HERE), str(HERE.parent / "convert")]
TICKS = 5                                           # what may happen earlier or later: Source fires outputs at the end of a tick
SLOW = {"w_man": 40, "l_born": 40}                  # a death lasts longer or shorter, by the monster's movement
LOADED = 12                                         # and after loading: the clock has gone on a little
STOOD = {"l_every": 17}                             # a trigger he stands in waits up to 8 ticks longer, once: whenever one saves (11 to 14 ticks in all)
EXACT, ROUTE, LATE = 9.5, 130.0, 120                  # the chopper: until when it is compared like all else; then units off the original's way, and ticks. The
                                                    # original itself strays as far as that if it starts 2 units lower: a hair decides its next turn
FAR, TURN, HARM = 2.5, 2.0, 6.0                     # units (two ticks of a train that is stopped on its way), degrees, health (whole numbers
                                                    # in Source; and a blast that meets an arm, which hangs elsewhere, has less far to go)
FLOOR = -731.0                                      # for the player's middle
ZONE = (592, 656, -768)                             # brush 27, 256 x 24 x 384: every trigger
CUBE = (904, -2208, -608)                           # brush 21, 16 x 16 x 16
STAGE = (-416, -960, -288)                          # brush 22, 192 x 144 x 96
BOX = (192, -152, -728)                             # brush 24, 48 x 40 x 48


def flight():
    """The chopper of west3b on its way past the corners, and brought down over the valley. Without the spawner and the script that start it
    there: when they come between two of its thoughts decides where it is half a minute later."""
    corners = [(-506, 193, 887), (-528, -887, 863), (-512, -847, 23), (-461, -217, -5), (-343, 183, 14), (140, 323, 48), (-704, 420, 0), (-405, 80, 5), (-596, -564, 28)]
    turns = [271, 270, 89, 89, 89, 218, 304, 270, 151]
    ents = [{"classname": "path_corner", "targetname": f"h{i + 1}", "target": f"h{i + 2 if i < 8 else 3}", "origin": "%d %d %d" % at, "angles": f"0 {yaw} 0"}
            for i, (at, yaw) in enumerate(zip(corners, turns))]
    ents += [{"classname": "monster_human_chopper", "targetname": "w_chopper", "origin": "-502 962 670", "target": "h1"},
             {"classname": "light", "targetname": "l_how", "style": "32", "spawnflags": "0", "_light": "1 1 1 1", "origin": "0 0 0"},
             {"classname": "trigger_relay", "targetname": "r_how", "target": "l_how", "origin": "0 0 0"},
             {"classname": "trigger_kill", "targetname": "down", "target": "w_chopper", "origin": "0 0 0"},
             {"classname": "info_player_start", "origin": "567 1633 -72", "angles": "0 101 0"},
             {"classname": "trigger_auto", "target": "go", "triggerstate": "2", "spawnflags": "1", "origin": "0 0 0"},
             {"classname": "multi_manager", "targetname": "go", "r_how": "1", "down": "40", "origin": "0 0 0"}]
    return ents, {"l_how": 32}


def case():
    """The entities, as in a map of the original."""
    ents, plan, lamps = [], [], {}

    def put(cls, name=None, at=None, brush=None, **keys):
        e = {"classname": cls}
        if name:
            e["targetname"] = name
        if brush:
            number, home = brush
            e["model"] = f"*{number}"
            if at:
                e["origin"] = "%g %g %g" % tuple(a - h for a, h in zip(at, home))
        else:
            e["origin"] = "%g %g %g" % tuple(at or (0, 1200, -500))
        ents.append(e | {k.rstrip("_"): str(v) for k, v in keys.items()})

    def lamp(name, on=False, **keys):               # a light style of its own shows who was fired, and how
        lamps[name] = 32 + len(lamps)
        put("light", name, style=lamps[name], spawnflags=int(not on), _light="1 1 1 1", **keys)

    def when(time, *names):
        plan.extend((time, n) for n in names)

    def zone(cls, x, y, name=None, **keys):
        put(cls, name, (x - 128, y - 12, -768), (27, ZONE), **keys)

    def stand(time, x, y, z=FLOOR):                 # puts the player there
        put("trigger_gunmanteleport", f"to{len(ents)}", (x, y, z))
        when(time, f"to{len(ents) - 1}")

    # how things are used: switched off, on, or over; relays that go away, with a delay, with a killtarget
    for key, start in (("", True), ("0", True), ("1", False), ("2", False), ("7", False)):
        lamp("l_how" + key, start)
        put("trigger_relay", "r_how" + key, target="l_how" + key, **({"triggerstate": key} if key else {}))
        when(1, "r_how" + key)
        when(2, "r_how" + key)
    lamp("l_once"), lamp("l_late"), lamp("l_killed", True, pattern="mamama")
    put("trigger_relay", "r_once", target="l_once", triggerstate=2, spawnflags=1)
    put("trigger_relay", "r_late", target="l_late", triggerstate=2, delay=1.5, killtarget="r_killed")
    put("trigger_relay", "r_killed", target="l_killed")
    when(1, "r_once"), when(1.5, "r_once"), when(1, "r_late", "l_killed"), when(2, "r_killed"), when(4, "r_killed")

    # multi_manager: deaf while it runs, but not one that makes copies
    lamp("l_run"), lamp("l_copy"), lamp("l_first"), lamp("l_same")
    put("multi_manager", "mm_run", l_run="0.5", **{"l_run#1": "1.5", "l_first": "0"})
    put("multi_manager", "mm_copy", spawnflags=1, l_copy="0.7", **{"l_copy#1": "1.2"})
    when(1, "mm_run", "mm_copy"), when(1.9, "mm_run"), when(1.4, "mm_copy"), when(4, "mm_run")
    put("multi_manager", "mm_same", s_off="1", s_on="1")
    put("trigger_relay", "s_off", target="l_same"), put("trigger_relay", "s_on", target="l_same", triggerstate=1)
    when(2, "mm_same")

    # trigger_counter, trigger_changetarget
    lamp("l_count"), lamp("l_one"), lamp("l_two")
    put("trigger_counter", "count", target="l_count", count=3, delay=0.5)
    put("trigger_relay", "r_count", target="count", triggerstate=2)      # the original falls over if nobody was the first to fire
    when(1, "r_count"), when(2, "r_count"), when(3, "r_count"), when(4, "r_count")
    put("trigger_relay", "r_change", target="l_one", triggerstate=2, delay=0.2)
    put("trigger_changetarget", "change", target="r_change", m_iszNewTarget="l_two")
    when(1, "r_change"), when(2, "change"), when(3, "r_change")

    # multisource: a switch for each; with a global state; as a master
    lamp("l_all"), lamp("l_global"), lamp("l_let")
    put("multisource", "all", target="l_all"), put("multisource", "world", target="l_global", globalstate="w_gate")
    put("trigger_relay", "a1", target="all"), put("trigger_relay", "a2", target="all"), put("multi_manager", "a3", all="0.1")
    when(1, "a1"), when(1.5, "a2"), when(2, "a3"), when(3, "a1"), when(4, "a1"), when(4.5, "a2"), when(5, "a2")
    put("env_global", "gate", globalstate="w_gate", triggermode=3, spawnflags=1, initialstate=0)
    put("trigger_relay", "g1", target="world")
    when(1, "g1"), when(2, "gate"), when(3, "g1"), when(3.5, "g1"), when(4, "gate"), when(5, "g1"), when(5.5, "g1")

    # func_train: speeds, waits, a jump, a corner that waits to be used, a message once; stopped halfway and sent on
    corners = {"c1": ((0, 1100, -600), dict(target="c2", speed=60)), "c2": ((60, 1100, -600), dict(target="c3", wait=0.5, message="l_pass")),
               "c3": ((60, 1160, -580), dict(target="c4", speed=150, message="l_passonce", spawnflags=4)),
               "c4": ((200, 1160, -580), dict(target="c5", spawnflags=2)), "c5": ((200, 1220, -580), dict(target="c6", spawnflags=1)),
               "c6": ((0, 1220, -560), dict(target="c1"))}
    lamp("l_pass"), lamp("l_passonce")
    for name, (at, keys) in corners.items():
        put("path_corner", name, at, **keys)
    put("func_train", "w_train", brush=(21, CUBE), target="c1", speed=100)
    when(1, "w_train"), when(2.6, "w_train"), when(3.2, "w_train"), when(7, "w_train"), when(12, "w_train")
    for i, (x, y, keys) in enumerate(((300, 1100, {}), (400, 1100, dict(wait=0.3)), (400, 1160, dict(wait=-1)))):       # without a name
        put("path_corner", f"d{i}", (x, y, -600), target=f"d{i + 1}", message="l_auto" if i == 1 else "", **keys)
    lamp("l_auto")
    # one goes another way after trigger_changetarget
    for name, at, to in (("e0", (300, 1200, -560), "e1"), ("e1", (400, 1200, -560), "e2"), ("e2", (400, 1260, -560), "e0"), ("e3", (400, 1200, -500), "e0")):
        put("path_corner", name, at, target=to)
    put("func_train", "w_other", brush=(21, CUBE), target="e0", speed=80)
    put("trigger_changetarget", "switch", target="e1", m_iszNewTarget="e3")
    when(1, "w_other"), when(1.6, "switch")

    # func_tracktrain on path_track
    tracks = [((500, 1100, -650), {}), ((600, 1100, -650), dict(speed=140, message="l_track")), ((640, 1150, -630), {}),
              ((640, 1250, -610), dict(speed=60)), ((560, 1290, -610), dict(netname="l_end"))]
    lamp("l_track"), lamp("l_end")
    for i, (at, keys) in enumerate(tracks):
        put("path_track", f"t{i}", at, **({"target": f"t{i + 1}"} if i + 1 < len(tracks) else {}), **keys)
    put("func_tracktrain", "w_track", brush=(14, (-50, -57, -26)), target="t0", speed=90, wheels=40, height=10, volume=8, sounds=1, spawnflags=2)
    when(1, "w_track"), when(3, "w_track"), when(4, "w_track")

    # a lift that carries the player
    for name, at, to in (("p0", (300, 1200, -700), "p1"), ("p1", (420, 1200, -640), "p2"), ("p2", (420, 1200, -640), "")):
        put("path_corner", name, at, target=to, spawnflags=1 if name == "p2" else 0)
    put("func_train", "w_lift", brush=(22, STAGE), target="p0", speed=50)
    stand(6, 300, 1200, -600)
    when(7, "w_lift")
    put("trigger_kill", "nolift", target="none"), put("trigger_relay", "nolift", killtarget="w_lift")
    when(11, "nolift")

    # and one that comes down on him
    put("path_corner", "q0", (300, 1200, -400), target="q1"), put("path_corner", "q1", (300, 1200, -720), target="q0")
    put("func_train", "w_press", brush=(22, STAGE), target="q0", speed=100, dmg=7)
    stand(24.5, 300, 1200), when(24.6, "w_press"), when(29, "w_press")

    # triggers that he stands in: every second, with a master, and once
    lamp("l_every"), lamp("l_single"), lamp("l_locked"), lamp("l_monsters")
    zone("trigger_multiple", 100, 1330, target="l_every", wait=1)
    zone("trigger_once", 100, 1330, target="l_single", delay=0.4)
    zone("trigger_multiple", 100, 1330, target="l_locked", master="all", wait=1)
    zone("trigger_multiple", 100, 1330, target="l_monsters", wait=1, spawnflags=3)
    stand(12, 100, 1330), stand(15.5, 0, 1200)
    when(13.5, "a1")
    # teleport, push, gravity
    put("info_teleport_destination", "goal", (300, 1290, -766), angles="0 90 0")
    zone("trigger_teleport", 100, 1130, target="goal")
    stand(16, 100, 1130)
    zone("trigger_push", 400, 1130, "wind", speed=80, angles="0 180 0", spawnflags=2)
    stand(17, 420, 1130), when(17.5, "wind"), when(18.4, "wind")
    zone("trigger_push", 640, 1200, speed=500, angles="-90 0 0")       # upwards: he falls more slowly
    stand(19, 640, 1200, -600)
    zone("trigger_push", 560, 1290, speed=250, angles="0 180 0", spawnflags=1)
    stand(20, 500, 1290)
    zone("trigger_gravity", 0, 1290, gravity=0.3)
    stand(21, 0, 1290, -600)

    # trigger_camera along a path, and one that is switched off early
    lamp("l_cam"), lamp("l_cam2")
    put("info_target", "look", (200, 1300, -650)), put("info_target", "look2", (0, 1100, -500))
    put("trigger_camera", "w_cam", (0, 1100, -600), target="look", moveto="f0", speed=80, wait=4, acceleration=200, deceleration=300, spawnflags=4)
    for i, (at, keys) in enumerate((((0, 1100, -600), {}), ((100, 1100, -600), dict(speed=120, message="l_cam")), ((160, 1180, -560), dict(wait=0.5)), ((300, 1180, -560), {}))):
        put("path_corner", f"f{i}", at, target=f"f{i + 1}", **keys)
    put("trigger_camera", "w_cam2", (300, 1100, -600), target="look2", wait=10, instantangle=1, killtarget="", acceleration=500, deceleration=500)
    put("trigger_relay", "camoff", target="w_cam2", triggerstate=0)
    when(1, "w_cam"), when(6, "w_cam2"), when(8, "camoff")

    # env_explosion beside boxes: damage by distance, none, and again and again
    for name, x in (("w_box1", -100), ("w_box2", 0), ("w_box3", 100)):
        put("func_breakable", name, (x, -200, -728), (24, BOX), health=300, material=1, rendermode=0)
    put("env_explosion", "bang", (60, -180, -716), iMagnitude=100, spawnflags=8), put("env_explosion", "quiet", (60, -180, -700), iMagnitude=200, spawnflags=1)
    put("env_explosion", "again", (130, -100, -700), iMagnitude=60, spawnflags=2 + 32)
    when(1, "quiet"), when(2, "bang"), when(3, "bang"), when(4, "again"), when(5, "again"), when(6, "again")

    # monstermaker: one at a time, a second one after the first is dead; one for each use; with lightning
    lamp("l_born"), lamp("l_born2")
    man = "monster_human_unarmed"
    put("monstermaker", "maker", (100, -300, -760), monstertype=man, monstercount=2, delay=0.2, m_imaxlivechildren=1, netname="w_man", fadestatus=1, target="l_born", angles="0 90 0")
    put("monstermaker", "each", (300, -60, -760), monstertype="ammo_buckshot", monstercount=-1, delay=1, m_imaxlivechildren=0, netname="w_ammo", spawnflags=4)
    put("monstermaker", "flash", (250, 60, -700), monstertype="ammo_gaussclip", monstercount=1, delay=0.5, m_imaxlivechildren=1, netname="w_flash", spawnflags=16, target="l_born2")
    put("trigger_kill", "killman", target="w_man", shouldgib=0), put("trigger_kill", "gibman", target="w_man", shouldgib=1)
    when(1, "maker", "flash"), when(3, "each"), when(6, "killman"), when(18, "gibman")
    put("env_explosion", "ouch", (200, 1120, -700), iMagnitude=90, spawnflags=4)
    stand(22.5, 200, 1200), when(23.3, "ouch")          # and one that hurts him
    lamp("l_boom")
    put("trigger_relay", "last", target="l_boom", triggerstate=1), when(29.5, "last")

    put("info_player_start", at=(-72, 1248, FLOOR + 5), angles="0 0 0")
    put("trigger_auto", target="go", triggerstate=2, spawnflags=1)
    plan.sort(key=lambda p: p[0])
    for i in range(0, len(plan), 16):
        keys, used = {}, {}
        for t, n in plan[i:i + 16]:
            used[n] = used.get(n, -1) + 1
            keys[n + (f"#{used[n]}" if used[n] else "")] = f"{t:g}"
        put("multi_manager", "go", **keys)
    return ents, lamps


# name, walls, entities, seconds, when to save and load the second time through
CASES = (("gn_logic", "west4b", case, 31, 14.0), ("gn_flight", "west3b", flight, 46, 20.0))


def make_map(main, folder, name, walls, entities):
    data = (main / "original-retail/rewolf/maps" / f"{walls}.bsp").read_bytes()
    import goldsrc
    world = goldsrc.Bsp(main / "original-retail/rewolf/maps" / f"{walls}.bsp").entities[0]
    ents, lamps = entities()
    text = "".join("{\n" + "".join(f'"{k}" "{v}"\n' for k, v in e.items()) + "}\n" for e in [dict(world), *ents]).encode("latin-1") + b"\0"
    head = data[:4] + struct.pack("<ii", len(data), len(text)) + data[12:]
    path = folder / f"{name}.bsp"
    path.write_bytes(head + text)
    return path, lamps


def read(path):
    """What was where at each tick: {name: {time: values}}; what was written later, after loading, counts."""
    seen = {}
    for line in path.read_text("latin-1").splitlines():
        m = re.search(r"\bWATCH (\S+) (\S+) (.*)", line)
        if m:
            t, name, rest = round(float(m[1]) / 0.015), m[2], m[3].split()
            if name == "w_chopper" and path.name == "gn_watch.txt":
                rest[3] = str(-float(rest[3]))      # its nose goes up with a positive angle in the original
            seen.setdefault(name, {})[t] = rest if name.startswith("style") else [float(v) for v in rest]
    return seen


def same(name, a, b):
    far = {"w_track": 4.5, "player": 4.0, "w_press": 3.5}.get(name, FAR)     # the fastest one; a harder blow throws him further; it rests on him
    if name.startswith("style"):
        return a == b
    turned = max((abs((x - y + 180) % 360 - 180) for x, y in zip(a[3:6], b[3:6])), default=0)
    return max(abs(x - y) for x, y in zip(a[:3], b[:3])) <= far and turned <= TURN and abs(a[6] - b[6]) <= HARM and a[7] == b[7]


def compare(real, got, lamps, since=0):
    """The names with what differs first and for how many ticks."""
    names = {f"style{n}": k for k, n in lamps.items()}
    start = lambda s: min(t for t, v in s[f"style{lamps['l_how']}"].items() if v == ["a"])       # both clocks begin with the first relay
    shift = start(got) - start(real) if not since else 0
    end = min(max(max(v) for v in s.values()) for s in (real, got)) - 10
    faults = []
    for name in sorted(set(real) | set(got)):
        a, b = real.get(name, {}), got.get(name, {})
        bad = []
        usual = SLOW.get(names.get(name, name), STOOD.get(names.get(name, name), LOADED) if since else TICKS)
        for t in range(max(100, round(since / 0.015)), end):
            here = b.get(t + shift)
            flies = name == "w_chopper" and t * 0.015 > EXACT
            ticks = LATE if flies else usual
            if flies and here and any(v and v[6] == here[6] and sum((x - y) ** 2 for x, y in zip(v[:3], here[:3])) < ROUTE ** 2
                                      for v in (a.get(t + d) for d in range(-ticks, ticks + 1))):
                continue
            around = [a.get(t + d) for d in range(-ticks, ticks + 1)]
            if not (any(x is None for x in around) if here is None else any(x is not None and same(name, x, here) for x in around)):
                bad.append(t)
        if bad:
            t = bad[0]
            faults.append(f"{names.get(name, name)}: {len(bad)} ticks, first at {t * 0.015:.2f} s: {b.get(t + shift)}, original {a.get(t)}")
    return faults


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("mod", type=Path)
    p.add_argument("copies", type=Path, nargs=2)
    p.add_argument("--main", type=Path, default=ROOT)
    p.add_argument("--only", help=argparse.SUPPRESS)
    a = p.parse_args()
    if a.only:
        case = next(c for c in CASES if c[0] == a.only)
        return play(a.mod / "logic_test", a.copies[0], a.only, case[2]()[1], *case[3:])
    start, work = time.time(), a.mod.resolve() / "logic_test"
    (work / "game/maps").mkdir(parents=True, exist_ok=True)
    maps = {name: make_map(a.main, work / "game/maps", name, walls, entities) for name, walls, entities, _, _ in CASES}
    from native_map import NativeConverter, materials
    from os import environ
    runners = [subprocess.Popen([ROOT / "build/runner.exe", a.main / "build/gunman_logic.dll", a.main / "original-retail", name, work / f"{name}.log", "watch", str(seconds)],
                                env={**environ, "GM_MAPS": str(work / "game/maps")}) for name, _, _, seconds, _ in CASES]
    for (name, *_), copy in zip(CASES, a.copies):
        for f in [*a.mod.glob("bin/*.dll"), *a.mod.glob("scripts/weapon_*.txt")]:
            shutil.copy2(f, copy / f.relative_to(a.mod))
        NativeConverter(a.main / "original-retail/rewolf", str(maps[name][0]), copy, "C:/Program Files (x86)/Steam/steamapps/common/Source SDK Base 2013 Singleplayer/bin").convert()
        materials(copy)
    if any(r.wait(120) for r in runners):
        sys.exit("the runner stopped")
    runs = [subprocess.Popen([sys.executable, "-I", __file__, a.mod, copy, copy, "--only", c[0]]) for c, copy in zip(CASES, a.copies)]
    failed = sum(r.wait() != 0 for r in runs)
    print(f"{'FAILED' if failed else 'passed'} in {time.time() - start:.0f} s")
    return failed


def play(work, copy, name, lamps, seconds, saved):
    from hidden import Game
    g = Game(str(copy.resolve()).replace("\\", "/"))
    failed, what = 0, name[3:]
    real = read(work / f"{name}.log")

    def until(when, limit=30):
        end = time.time() + limit
        while time.time() < end:
            m = re.search(r"GNTEST time (\S+)", g.do("gunman_native_time"))
            if m and float(m[1]) >= when:
                return
            time.sleep(0.02)
        raise RuntimeError(f"the map did not get to {when} s")

    try:
        g.do(f"map {name}_native", 60)              # the server's commands need a map
        until(1.2)
        for loads in (False, True):
            log = copy / "gn_watch.txt"
            log.unlink(missing_ok=True)
            g.do(f"skill 1; sv_cheats 1; host_timescale 1; gunman_native_watch gn_watch.txt; map {name}_native", 60)
            until(1.2)
            if loads:
                until(saved)
                g.do(f"save {name}")
                time.sleep(1.5)
                g.do(f"load {name}", 60)
            g.do("host_timescale 4")
            until(seconds)
            g.do("host_timescale 1; gunman_native_watch")
            shutil.copy(log, work / f"{name}_native{'_loaded' if loads else ''}.log")
            got = read(log)
            faults = compare(real, got, lamps, (saved + 1) * loads)
            failed += bool(faults)
            print(f"{'FAIL' if faults else 'ok  '} {what}{' after loading' if loads else ''}: {len(set(real) | set(got))} things over {seconds} s"
                  + "".join("\n  " + f for f in faults), flush=True)
    finally:
        code = g.end()
    failed += code != "0x0"
    print(f"{'ok  ' if code == '0x0' else 'FAIL'} {what} ends cleanly: {code}", flush=True)
    return failed


if __name__ == "__main__":
    sys.exit(main())
