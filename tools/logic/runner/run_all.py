"""Run every original map through our build of the server code and through the retail DLL, and compare the logs.

  python -I run_all.py [mode ...]       modes of runner.cpp, default: 300 touch change save

Build first: tools/logic/build_logic.py, tools/logic/runner/build.ps1. Logs go to build/logs. The two DLLs come from
different compilers, so numbers may differ in the last digits, and random numbers may be drawn in another order (the
order in which a compiler evaluates arguments is free). For each map the first real difference is reported.
"""
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
GAME, LOGS = ROOT / "original-retail", ROOT / "build" / "logs"
DLLS = {"ours": ROOT / "build" / "gunman_logic.dll", "retail": GAME / "rewolf" / "dlls" / "gunman.dll"}
NUMBER = re.compile(r"-?\d+\.\d+")


def same(a, b):
    if a == b:
        return True
    if NUMBER.sub("#", a) != NUMBER.sub("#", b):
        return False
    return all(abs(float(x) - float(y)) <= 0.0201 for x, y in zip(NUMBER.findall(a), NUMBER.findall(b)))


def run(job):
    name, mode = job
    logs = {}
    for dll, path in DLLS.items():
        log = LOGS / f"{name}.{mode}.{dll}.log"
        try:
            subprocess.run([ROOT / "build" / "runner.exe", path, GAME, name, log, mode], capture_output=True, timeout=300)
        except subprocess.TimeoutExpired:
            return name, mode, "HANGS", dll, 0, 0
        logs[dll] = log.read_text(encoding="latin-1").splitlines()
    a, b = logs["ours"], logs["retail"]
    state = " ".join(f"{d} CRASH" for d, l in logs.items() if any(" CRASH " in x for x in l)) or \
            " ".join(f"{d} STOPPED" for d, l in logs.items() if not l or not l[-1].endswith("DONE")) or "ok"
    first = next((i for i, (x, y) in enumerate(zip(a, b)) if not same(x, y)), min(len(a), len(b)) if len(a) != len(b) else -1)
    where = "" if first < 0 else f"line {first + 1}: {a[first][:110] if first < len(a) else '-'} | {b[first][:110] if first < len(b) else '-'}"
    return name, mode, state, where, first, len(a)


def main(modes):
    sys.stdout.reconfigure(errors="replace")
    LOGS.mkdir(parents=True, exist_ok=True)
    maps = sorted(p.stem for p in (GAME / "rewolf" / "maps").glob("*.bsp"))
    with ThreadPoolExecutor(6) as pool:
        for mode in modes:
            results = list(pool.map(run, [(m, mode) for m in maps]))
            print(f"== {mode}: {len(results)} maps, {sum(r[2] == 'ok' for r in results)} ran to the end, "
                  f"{sum(r[4] < 0 for r in results)} with the same log")
            for name, _, state, where, _, lines in results:
                if state != "ok" or where:
                    print(f"  {name:12} {state} ({lines} lines) {where}")


if __name__ == "__main__":
    main(sys.argv[1:] or ["300", "touch", "change", "save"])
