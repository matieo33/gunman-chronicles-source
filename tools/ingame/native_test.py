"""Regression test of the native maps, against the original code. Nothing appears on the screen.

  python -I native_test.py <mod> <test copy 1> <test copy 2> <test copy 3> [--main <folder>] [--original <folder>]

<mod> has the build and the maps to test; its DLLs, weapon scripts and native maps are copied into the three test copies, which are run
at once. --main: the checkout with original-retail/ and build/ (runner.exe, reference.exe, gunman_logic.dll), if not this one.
--original: an installed copy of the original with vgui.dll. Takes about a minute; exit code 0 if everything passed.

  movement      the same input as through the retail client.dll (tools/movement), every tick compared
  tables        who is at odds with whom (all 441 pairs), monsters, weapons, ammunition: as in the retail gunman.dll, its messages and
                the reconstructed code; and what the monsters of the map really think of each other
  pickups       what each kind of ammunition gives, and that nobody can carry more than in the original
  suit          worn, and without HL2's sprinting, zoom and HUD, but with the original's light
  bursting      the pieces and the blood of a monster of each class
  shots         the pistol's single shot at every part of a monster of each class: the damage of skill.cfg, which the original game code gives too
  save          position, health, ammunition and setting after saving and loading
  level change  through the real triggers, there and back: place against the landmark, health and ammunition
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
sys.dont_write_bytecode = True
sys.path[:0] = [str(HERE), str(HERE.parent / "convert")]
MAPS = {"west4a": "west4b", "west4b": "west4a", "west3b": "west4a"}      # and the neighbour for the level change
# CBaseMonster::TraceAttack and CBaseBandit::TraceAttack
PARTS = {"1": "head", "2": "chest", "3": "stomach", "4": "arm", "5": "arm", "6": "leg", "7": "leg", "11": "head"}
PLACES, TOLERANCE = 60, 0.01
SKILL = 1                                           # the runner's
# Runs that differ from the original only by rounding (docs/TESTING.md). Any other one is a fault. Take out what no longer differs.
ROUNDING = {"west4a": {8, 32, 33, 37, 47}, "west4b": set(), "west3b": {8, 23, 28, 29, 48}, "rust6c": {48}}
WATER = {"west4b": "mayan6", "west3b": "rust6c"}          # test maps with water and lava, for the movement only: converted with --incomplete, tested after these


def reference(main, original, name, out):
    """What the original does: the movement log of the retail DLL and the damage of the shots."""
    bsp, move = main / "original-retail/rewolf/maps" / f"{name}.bsp", HERE.parent / "movement"
    subprocess.run([sys.executable, "-I", move / "make_test.py", bsp, out / f"{name}.mt", str(PLACES)], check=True, capture_output=True)
    subprocess.run([main / "build/reference.exe", original, bsp, out / f"{name}.mt", out / f"{name}.ref"], check=True, capture_output=True)
    if name not in MAPS:
        return
    subprocess.run([main / "build/runner.exe", main / "build/gunman_logic.dll", main / "original-retail", name, out / f"{name}.shoot", "shoot"],
                   check=True, capture_output=True, timeout=300)


def trigger(main, name, to):
    import goldsrc
    bsp = goldsrc.Bsp(main / "original-retail/rewolf/maps" / f"{name}.bsp")
    ents = [dict(e) for e in bsp.entities]
    e = next(e for e in ents if e["classname"] == "trigger_changelevel" and e["map"] == to)
    box = bsp.models[int(e["model"][1:])]
    mark = next(m for m in ents if m["classname"] == "info_landmark" and m["targetname"] == e["landmark"])
    return [(box[0] + box[3]) / 2, (box[1] + box[4]) / 2, box[2] + 4], [float(v) for v in mark["origin"].split()]


class Original:
    """The tables, from the reconstructed code and checked against the bytes of the retail DLL."""
    def __init__(self, main, shoot):
        dll = (main / "original-retail/rewolf/dlls/gunman.dll").read_bytes()
        code = {f.name: f.read_text("latin-1") for f in (main / "sdk-decomps-gunman-chronicles/dlls").glob("*.cpp")}
        part = lambda name, start: (t := code[name][code[name].index(start):])[:t.index("};")]
        value = {"R_AL": -2, "R_FR": -1, "R_NO": 0, "R_DL": 1, "R_HT": 2, "R_NM": 3}
        flat = [value[v] for v in re.findall(r"\bR_\w\w\b", part("monsters.cpp", "iEnemy[21][21] ="))]
        self.relations = [flat[i:i + 21] for i in range(0, 441, 21)]
        rows = [[v.strip() for v in row.split(",")] for row in re.findall(r"\{([^{}]+)\},", part("gunman_pending.cpp", "gMonsterTypes[]"))]
        self.species = [[*map(int, row[:8]), -0.7 if row[8] == "VIEW_FIELD_WIDE" else float(row[8].strip("f"))] for row in rows]
        self.gibs = [["-" if "nullsprite" in row else re.search(r'"(.+)"', row)[1], *map(int, re.findall(r"\b\d+\b", row.split(",", 1)[1]))]
                     for row in re.findall(r"\{([^{}]+)\},", part("gunman_pending.cpp", "gGibModels[]"))]
        self.retail = struct.pack("<441i", *flat) in dll and b"".join(struct.pack("<8if", *row) for row in self.species) in dll
        self.items = []                             # WeaponList, as the original code sends it to the HUD
        for line in re.findall(r"WeaponList to \d+: ([0-9a-f ]+)", shoot):
            name, rest = bytes.fromhex(line).split(b"\0", 1)
            of, last = rest[8:].split(b"\0", 1)
            byte = lambda v: -1 if v == 255 else v
            self.items.append([name.decode(), byte(rest[0]), byte(rest[1]), rest[4], rest[5], rest[6], of.decode(), last[1], last[2]])
        self.pickups = {}
        limits = dict(re.findall(r"gSkillData\.(\w+Ammo) = (\d+);", code["gamerules.cpp"]))
        number = lambda v: int(limits[v.strip().split(".")[1]] if "." in v else v)
        for text in code.values():
            for name, cls in re.findall(r"LINK_ENTITY_TO_CLASS\(\s*(ammo_\w+),\s*(\w+)\s*\)", text):
                m = re.search(rf"class {cls}\b.*?GiveAmmo\(([^,]+),[^,]+,([^)]+)\)", text, re.S)
                if re.match(r" *(gSk|\d)", m[1]):            # the others are leftovers of Half-Life that no map has
                    self.pickups[name] = [number(m[1]), number(m[2])]


class Test:
    def __init__(self, mod, main, name, work):
        from hidden import Game
        self.mod, self.main, self.name, self.work, self.failed = mod, main, name, work, 0
        self.game = Game(str(mod).replace("\\", "/"))

    def check(self, what, good, more=""):
        self.failed += not good
        print(f"{'ok  ' if good else 'FAIL'} {self.name} {what}{': ' + more if more else ''}", flush=True)

    def where(self):
        for _ in range(60):
            m = re.search(r"GN \S+ at (\S+) (\S+) (\S+) .* health (\S+) ammo (\S+)", self.game.do("gunman_native_where"))
            if m:
                return [float(v) for v in m.groups()]
            time.sleep(0.5)
        raise RuntimeError("no player")

    def on(self, name):
        for _ in range(60):
            if f"{name}_native" in self.game.do("status"):
                return True
            time.sleep(0.5)
        return False

    def load(self):
        self.game.do(f"skill {SKILL}; map {self.name}_native", 60)
        self.where()
        time.sleep(1)

    def run(self):
        self.load()
        self.state()
        self.load()
        self.tables()
        self.shots()
        self.load()
        self.movement()
        self.load()
        self.bursts()
        if self.name in WATER:
            self.name = WATER[self.name]
            self.load()
            self.movement()
        self.check("ends cleanly", (code := self.game.end()) == "0x0", code)
        return self.failed

    def movement(self):
        shutil.copy(self.work / f"{self.name}.mt", self.mod / "gn_move.txt")
        out = self.mod / "gn_move_out.txt"
        out.unlink(missing_ok=True)
        said = self.game.do("sv_cheats 1; gunman_native_move gn_move.txt gn_move_out.txt", 60)
        if "written" not in said:
            return self.check("movement", False, said[-300:])
        r = subprocess.run([sys.executable, "-I", HERE.parent / "movement/compare.py", self.work / f"{self.name}.mt", self.work / f"{self.name}.ref",
                            out, str(TOLERANCE)], capture_output=True, text=True)
        off = {int(n) for n in re.findall(r"^run (\d+) ", r.stdout, re.M)}
        new = off - ROUNDING.get(self.name, set())
        told = [l for n in sorted(new)[:3] for l in re.findall(rf"^run {n} .*(?:\n  .*)*", r.stdout, re.M)]
        self.check("movement", "runs equal" in r.stdout and "expected" not in r.stdout and not new,
                   "\n".join([(r.stdout.strip() or r.stderr[-300:]).splitlines()[-1], *([f"new differences in runs {sorted(new)}"] if new else []), *told]))

    def suit(self, when=""):
        said = "".join(re.findall("GNTEST suit.*", self.game.do("sv_cheats 1; gunman_native_suit")))
        self.check("suit" + when, "suit 1 sprint 0 zoom 0 light 1 hud 265 maxspeed 320 maxvelocity 2000 voice 1" in said, said)

    def bursts(self):
        """CBaseMonster::GibMonster: a head and five pieces of a human, else what gGibModels says of the kind of monster."""
        real = Original(self.main, "")
        got = re.findall(r"GNTEST burst (\S+) kind (\d+) species (\d+) pieces (\d+) blood (\S+)", self.game.do("sv_cheats 1; gunman_native_bursts", 20))
        bad = []
        for name, kind, species, pieces, blood in got:
            row = real.species[int(species)]
            human = row[0] == 1 if int(species) else int(kind) in (3, 4, 5)
            want = 6 * human + (sum(sum(real.gibs[row[i]][1:4]) for i in (0, 3)) if int(species) else 0)
            red = row[1] == 247 if int(species) else human
            if int(pieces) != want or int(blood) != (0 if red else 1):          # BLOOD_COLOR_RED, BLOOD_COLOR_YELLOW
                bad.append(f"\n  {name}: {pieces} pieces, blood {blood}, original {want} and {row[1]}")
        self.check("bursting", got and not bad, f"{len(got)} classes" + "".join(bad))

    def tables(self):
        real = Original(self.main, (self.work / f"{self.name}.shoot").read_text())
        said = self.game.do("gunman_native_tables", 20)
        rows = lambda what: [[v if re.search("[a-zA-Z]|^-$", v) else float(v) for v in l.split()] for l in re.findall(rf"GNTEST {what} (.+)", said)]
        same = lambda got, want: len(got) == len(want) and all(len(g) == len(w) and all(a == b if isinstance(b, str) else abs(a - b) < 1e-4 for a, b in zip(g, w)) for g, w in zip(got, want))
        for what, want in (("relation", real.relations), ("species", real.species), ("gibs", real.gibs), ("item", real.items)):
            got = rows(what)
            self.check(f"table: {what}", want and same(got, want), f"{len(got)} rows" + "".join(f"\n  {g}, original {w}" for g, w in zip(got, want) if not same([g], [w])))
        self.check("tables of the retail DLL", real.retail)
        said = self.game.do("sv_cheats 1; gunman_native_relations", 20)
        met = [(a, int(b), c, *map(int, rest)) for a, b, c, *rest in re.findall(r"GNTEST thinks (\S+) (\d+) (\S+) (\d+) relation (\S+) priority (\S+) enemy (\S+)", said)]
        bad = []
        for who, kind, target, other, relation, priority, enemy in met:
            want = real.relations[kind][other]          # in Source: 1 hate, 2 fear, 3 like, 4 neutral
            if (relation, enemy) != (1 if want > 0 else {0: 4, -1: 2, -2: 3}[want], want > 0) or priority != {3: 11, 2: 1, 1: -1}.get(want, 0):
                bad.append(f"\n  {who} of {target}: {relation} {priority} {enemy}, original {want}")
        self.check("relations of the monsters", met and not bad, f"{len(met)} pairs" + "".join(bad))
        said = self.game.do("gunman_native_pickups", 20)
        got = {m[0]: [int(v) for v in m[1:]] for m in re.findall(r"GNTEST pickup (\S+) (\d+) (\d+) (\d+) left (\d)", said)}
        bad = [f"\n  {n}: {g}, original {real.pickups[n]}" for n, g in got.items() if g != [real.pickups[n][0], real.pickups[n][1], real.pickups[n][1], 1]]
        self.check("pickups", len(got) == len(real.pickups) - 1 and not bad, f"{len(got)} kinds" + "".join(bad))      # ammo_mechgunClip is in no map
        self.check("player_giveitems", "GNTEST given health 100 armor 100 pistol 1 dml 1" in said, "".join(re.findall("GNTEST given.*", said)))
        self.suit()

    def shots(self):
        # The runner aims at a part, but the monster moves and another one may be hit. So it only tells which damages there are.
        real = {float(d) for name in MAPS for d in re.findall(r"SHOT \S+ \d+ at group \d+: (\S+)", (self.work / f"{name}.shoot").read_text())}
        cfg = dict(re.findall(r'^\s*(sk_\w+)\s+"([^"]+)"', (self.main / "original-retail/rewolf/skill.cfg").read_text("latin-1"), re.M))
        skill = lambda key: float(cfg[f"{key}{SKILL}"])
        self.game.do("notarget 1; cmd weapon_gausspistol")              # the HUD has chosen one of those just given
        time.sleep(1.5)
        said = self.game.do("gunman_native_shots", 30)
        got = re.findall(r"GNTEST shot (\S+) group (\d+) health (\S+) multiplier \S+ ammo (\S+)", said)
        bad = []
        for c, g, damage, ammo in got:
            want = skill("sk_gaussshot_d") * (skill(f"sk_monster_{PARTS[g]}") if g != "0" else 1)
            if ammo != "1" or abs(float(damage) - want) >= 1 or not any(abs(want - r) < 0.01 for r in real):
                bad.append(f"{c} group {g}: {damage}, original {want:g} (it does {sorted(real)}), {ammo} rounds")
        self.check("shots", got and not bad, f"{len(got)} parts of {len({c for c, *_ in got})} classes" + "".join("\n  " + b for b in bad) + ("" if got else said[-300:]))

    def state(self):
        self.game.do("notarget 1; sv_cheats 1")
        before = self.where()
        self.game.do("save gn_regression")
        time.sleep(1.5)
        self.game.do("hurtme 20; ent_fire !player sethealth 50")
        self.game.do("load gn_regression", 60)
        time.sleep(1)
        after = self.where()
        self.check("save", max(abs(a - b) for a, b in zip(before, after)) < 1, f"{before} -> {after}")
        self.suit(" after loading")
        here = self.name
        for to in (MAPS[self.name], self.name):
            (at, mark), (_, mark2) = trigger(self.main, here, to), trigger(self.main, to, here)
            before = self.where()
            self.game.do("notarget 1; setpos %g %g %g" % tuple(at), 60)
            arrived = self.on(to)
            time.sleep(1)
            after = self.where()
            off = [after[i] - mark2[i] - (at[i] - mark[i]) for i in range(3)]
            self.check(f"level change {here} to {to}", arrived and max(map(abs, off[:2])) < 1 and abs(off[2]) < 80 and before[3:] == after[3:],
                       f"off by {[round(v, 2) for v in off]}, health and ammo {before[3:]} -> {after[3:]}")
            here = to
        self.suit(" after two level changes")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("mod", type=Path)
    p.add_argument("copies", type=Path, nargs=3)
    p.add_argument("--main", type=Path, default=HERE.parent.parent)
    p.add_argument("--original", type=Path, default=Path("C:/Dev/gunman_original"))
    p.add_argument("--only", help=argparse.SUPPRESS)
    a = p.parse_args()
    work = a.mod / "native_test"
    if a.only:
        test = Test(a.copies[0], a.main, a.only, work)
        try:
            return test.run()
        except Exception:           # a fault of the test must not leave its game running
            test.game.end()
            raise
    start = time.time()
    work.mkdir(exist_ok=True)
    from concurrent.futures import ThreadPoolExecutor
    with ThreadPoolExecutor() as pool:
        for _ in pool.map(lambda n: reference(a.main, a.original, n, work), [*MAPS, *WATER.values()]):
            pass
    for copy in a.copies:
        if copy.resolve() == a.mod.resolve():
            sys.exit("a test copy must not be the mod itself")
        for f in [*a.mod.glob("bin/*.dll"), *a.mod.glob("maps/*_native.bsp"), *a.mod.glob("scripts/weapon_*.txt")]:
            shutil.copy2(f, copy / f.relative_to(a.mod))
    runs = [subprocess.Popen([sys.executable, "-I", __file__, a.mod, *(copy,) * 3, "--main", a.main, "--only", name]) for name, copy in zip(MAPS, a.copies)]
    failed = sum(r.wait() != 0 for r in runs)
    print(f"{'FAILED' if failed else 'passed'} in {time.time() - start:.0f} s")
    return failed


if __name__ == "__main__":
    sys.exit(main())
