"""Build Gunman's original server code as a DLL that our engine layer can load.

  python -I build_logic.py [output.dll]        default: build/gunman_logic.dll

The code comes from sdk-decomps-gunman-chronicles and stays there: a copy in build/logic is compiled. It was written for
Visual C++ 6, so the copy gets changes of spelling, never of meaning:
  - SetThink( Foo ) becomes SetThink( &Class::Foo ). The compiler names the class in its error message.
  - the short list EDITS below.
vc6.h restores what that compiler did silently.
"""
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SDK, WORK = Path(os.environ.get("GUNMAN_ORIGINAL") or ROOT / "sdk-decomps-gunman-chronicles"), ROOT / "build" / "logic"
FOLDERS = ("dlls", "engine", "common", "pm_shared", "utils/common")
FLAGS = ("/nologo /c /O2 /MT /W0 /MP12 /arch:IA32 /permissive /Zc:forScope- /Zc:wchar_t- /Zc:strictStrings- /Zc:threadSafeInit- "
         "/Zc:sizedDealloc- /D_CRT_SECURE_NO_WARNINGS /D_CRT_NONSTDC_NO_DEPRECATE /DNDEBUG /DWIN32 /D_WINDOWS /DQUIVER /DVOXEL "
         "/DQUAKE2 /DVALVE_DLL /I..\\dlls /I..\\engine /I..\\common /I..\\pm_shared").split()

EDITS = [
    # file, old, new, how often. A missing return type means int in Visual C++ 6.
    ("dlls/weapons.h", "\tHasWeapon( CBasePlayerItem", "\tint HasWeapon( CBasePlayerItem", 1),
    # Which random number is drawn first is up to the compiler; today's takes the other one in one of the three places.
    # gunman.dll draws the one to the right first (file offsets 88eb0, 8a6eb).
    ("dlls/dmlgrenade.cpp", "pCluster->pev->velocity = vecForward * RANDOM_LONG( 50, 250 ) + gpGlobals->v_right * RANDOM_LONG( -200, 200 );",
     "{ int right = RANDOM_LONG( -200, 200 ); pCluster->pev->velocity = vecForward * RANDOM_LONG( 50, 250 ) + gpGlobals->v_right * right; }", 3),
    # A bug of the original that ends the game, the one place where this copy does something else than gunman.dll: a dropped
    # weapon that is picked up less than 0.1 s after it landed still runs this think. In the player's hands it then becomes
    # touchable again, counts as a second one of itself, and is removed while the player still holds it (crash in gunman.dll at
    # 10042A57). Test: the runner's mode "grab".
    ("dlls/weapons.cpp", "if ( pev->flags & FL_ONGROUND )\n\t{\n\t\t// clatter if we have an owner",
     "if ( ( pev->flags & FL_ONGROUND ) && pev->movetype != MOVETYPE_FOLLOW )\n\t{\n\t\t// clatter if we have an owner", 1),
]


def compiler():
    where = subprocess.run([r"C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe", "-products", "*", "-latest", "-requires",
                            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"],
                           capture_output=True, text=True).stdout.split("\n")[0].strip()
    if not where:
        sys.exit("No Visual Studio C++ tools found")
    out = subprocess.run(f'"{where}\\VC\\Auxiliary\\Build\\vcvarsall.bat" x64_x86 >nul && set', shell=True, capture_output=True, text=True, errors="replace").stdout
    return dict(line.split("=", 1) for line in out.splitlines() if "=" in line)


def prepare():
    """Fresh copy with EDITS applied; files fixed in an earlier build of the same source are kept."""
    stamp = WORK / "stamp"
    newest = max([Path(__file__).stat().st_mtime] + [f.stat().st_mtime for d in FOLDERS for f in (SDK / d).rglob("*") if f.is_file()])
    if stamp.exists() and stamp.stat().st_mtime > newest:
        return
    if WORK.exists():
        shutil.rmtree(WORK)
    for d in FOLDERS:
        shutil.copytree(SDK / d, WORK / d)
    for name, old, new, count in EDITS:
        f = WORK / name
        text = f.read_text(encoding="latin-1")
        if text.count(old) != count:
            sys.exit(f"{name}: expected {count} times, found {text.count(old)}: {old}")
        f.write_text(text.replace(old, new), encoding="latin-1", newline="")
    stamp.touch()


def spell(log, folder, where):
    """Writes the class in front of the function names that the compiler complains about. Stops at any other error."""
    found = set(re.findall(r"^(.+?)\((\d+)\): error C3867: \W(\w+)::(\w+)\W", log, re.M))
    others = sorted({l for l in log.splitlines() if re.search(r": (fatal )?error ", l) and "C3867" not in l})
    if others and not found:
        print("\n".join(others[:60]))
        sys.exit(f"{len(others)} errors, see {where}")
    fixed = 0
    for name, line, cls, func in found:
        f = (folder / name).resolve()
        lines = f.read_text(encoding="latin-1").split("\n")
        new, n = re.subn(rf"(?<![\w:&])(?:\w+\s*::\s*)?{func}\b(?!\s*\()", f"&{cls}::{func}", lines[int(line) - 1])
        if n:
            fixed += 1
            lines[int(line) - 1] = new
            f.write_text("\n".join(lines), encoding="latin-1", newline="")
        elif f"&{cls}::{func}" not in new:
            sys.exit(f"{name}({line}): cannot place {cls}::{func} in {new.strip()}")
    return fixed


def main(out):
    sys.stdout.reconfigure(errors="replace")
    prepare()
    env, dlls, obj = compiler(), WORK / "dlls", WORK / "obj"
    obj.mkdir(exist_ok=True)
    files = sorted({m for m in re.findall(r"^SOURCE=(\S+\.c(?:pp)?)\s*$", (dlls / "hl.dsp").read_text(encoding="latin-1"), re.M)})
    fixed = 0
    todo = [f for f in files if not (obj / (Path(f).stem + ".obj")).exists()]
    for _ in range(12):                        # each round can uncover errors behind the ones it fixed
        if not todo:
            break
        (WORK / "cl.rsp").write_text(" ".join(FLAGS + [f'/FI"{Path(__file__).with_name("vc6.h")}"', f'/Fo"{obj}\\\\"'] + todo))
        log = subprocess.run(["cl", f"@{WORK / 'cl.rsp'}"], shell=True, cwd=dlls, env=env, capture_output=True, text=True, errors="replace").stdout
        (WORK / "cl.log").write_text(log, encoding="utf-8")
        fixed += spell(log, dlls, WORK / "cl.log")
        todo = [f for f in files if not (obj / (Path(f).stem + ".obj")).exists()]
    if todo:
        sys.exit(f"still not compiled: {todo}")
    print(f"{len(files)} files compiled, {fixed} function names spelled out")
    (WORK / "link.rsp").write_text(f'/nologo /DLL /MACHINE:X86 /SAFESEH:NO /OPT:NOICF /DEF:hl.def /MAP:"{out.with_suffix(".map")}" /OUT:"{out}" /IMPLIB:"{WORK / "logic.lib"}" "{obj}\\*.obj" user32.lib legacy_stdio_definitions.lib')
    log = subprocess.run(["link", f"@{WORK / 'link.rsp'}"], shell=True, cwd=dlls, env=env, capture_output=True, text=True, errors="replace")
    bad = [l for l in log.stdout.splitlines() if "LNK" in l]
    print("\n".join(bad[:40]))
    if log.returncode:
        sys.exit("link failed")
    print(f"wrote {out}")


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else ROOT / "build" / "gunman_logic.dll")
