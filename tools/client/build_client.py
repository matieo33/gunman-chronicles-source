"""Build Gunman's original client code as a DLL, and the engine that runs it inside Source.

  python -I build_client.py [output folder]       default: build

gunman_client.dll        the original client: HUD, weapon selection, menus, view
gunman_clientengine.dll  src/game/client/gunman/goldsrc: what hw.dll did for it

Works like tools/logic/build_logic.py: a copy of sdk-decomps-gunman-chronicles in build/client is compiled, the source
itself is not touched. The changes to the copy are the list EDITS below: spelling, and one line for
the Half-Life 2 sandbox that does nothing without it.
"""
import importlib.util
import re
import shutil
import subprocess
import sys
from pathlib import Path

spec = importlib.util.spec_from_file_location("build_logic", Path(__file__).resolve().parents[1] / "logic" / "build_logic.py")
logic = importlib.util.module_from_spec(spec)
spec.loader.exec_module(logic)

ROOT = logic.ROOT
SDK, WORK = logic.SDK, ROOT / "build" / "client"
FOLDERS = ("cl_dll", "dlls", "engine", "common", "pm_shared", "utils")
FLAGS = ("/nologo /c /O2 /MT /W0 /wd4716 /MP12 /arch:IA32 /permissive /Zc:forScope- /Zc:wchar_t- /Zc:strictStrings- /Zc:threadSafeInit- "
         "/Zc:sizedDealloc- /D_CRT_SECURE_NO_WARNINGS /D_CRT_NONSTDC_NO_DEPRECATE /DNDEBUG /DWIN32 /D_WINDOWS "
         "/I..\\cl_dll /I..\\engine /I..\\common /I..\\pm_shared /I..\\utils\\vgui\\include /I..\\dlls").split()
LIBS = ("kernel32.lib gdi32.lib advapi32.lib winmm.lib wsock32.lib user32.lib legacy_stdio_definitions.lib "
        "..\\utils\\vgui\\lib\\win32_vc6\\vgui.lib")

EDITS = [
    # file, old, new, how often. A missing return type means int in Visual C++ 6.
    ("dlls/weapons.h", "\tHasWeapon( CBasePlayerItem", "\tint HasWeapon( CBasePlayerItem", 1),
    ("cl_dll/hud_redraw.cpp", "\tstatic m_flShotTime = 0;", "\tstatic int m_flShotTime = 0;", 1),
    # EXPERIMENT hl2-sandbox: bit 6 is only set there (SandboxHands): no gauge and no ammunition symbol while HL2 has the hands
    ("cl_dll/health.cpp", "\tDrawHeatGauge( flTime );\n\tDrawPain",
     "\tstatic bool s_away = false;\n\tif ( ( gHUD.m_iHideHUDDisplay & 64 ) != 0 || s_away )\n\t{\n\t\ts_away = ( gHUD.m_iHideHUDDisplay & 64 ) != 0;\n"
     "\t\tgViewPort->m_pAmmoPanel->setVisible( !s_away );\n\t\tif ( s_away && gViewPort->m_pTemperature )\n\t\t{\n"
     "\t\t\tgViewPort->m_pTemperature->ShowTexts( false, false, false );\n\t\t\tgViewPort->m_pTemperature->setVisible( false );\n\t\t}\n\t}\n"
     "\tif ( !s_away )\n\t\tDrawHeatGauge( flTime );\n\tDrawPain", 1),
]


def prepare():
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


def sources(dsp):
    """The files of the project, with the defines that only some of them get."""
    parts = re.split(r"^SOURCE=", dsp, flags=re.M)[1:]
    for part in parts:
        name = part.split("\n", 1)[0].strip()
        if re.search(r"\.c(pp)?$", name, re.I):
            yield name, "CLIENT_DLL" in part.split("# End Source File")[0]


def link(out, objects, env, folder):
    rsp = WORK / "link.rsp"
    rsp.write_text(f'/nologo /DLL /MACHINE:X86 /SAFESEH:NO /OPT:NOICF /MAP:"{out.with_suffix(".map")}" /OUT:"{out}" '
                   f'/IMPLIB:"{WORK / out.stem}.lib" {objects} {LIBS}')
    log = subprocess.run(["link", f"@{rsp}"], shell=True, cwd=folder, env=env, capture_output=True, text=True, errors="replace")
    print("\n".join([l for l in log.stdout.splitlines() if "LNK" in l][:40]))
    if log.returncode:
        sys.exit(f"{out.name}: link failed")
    print(f"wrote {out}")


def engine(out, env, folder, header):
    """Our own code. The C++ library has to come before the old headers, which make macros of min and abs."""
    obj = WORK / "engine"
    obj.mkdir(exist_ok=True)
    files = " ".join(f'"{f}"' for f in sorted((ROOT / "src/game/client/gunman/goldsrc").glob("gm_client*.cpp")))
    (WORK / "engine.rsp").write_text(" ".join(FLAGS + ["/EHsc", "/FImap", "/FIstring", "/FIvector", "/FIcmath", f'/I"{ROOT / "src/game/shared"}"', f'/FI"{header}"', f'/Fo"{obj}\\\\"', files]))
    log = subprocess.run(["cl", f"@{WORK / 'engine.rsp'}"], shell=True, cwd=folder, env=env, capture_output=True, text=True, errors="replace")
    if log.returncode:
        sys.exit("\n".join([l for l in log.stdout.splitlines() if "error" in l][:15]))
    link(out, f'"{obj}\\*.obj"', env, folder)


def main(out):
    sys.stdout.reconfigure(errors="replace")
    prepare()
    env, folder, obj = logic.compiler(), WORK / "cl_dll", WORK / "obj"
    obj.mkdir(exist_ok=True)
    files = list(sources((folder / "cl_dll.dsp").read_text(encoding="latin-1")))
    header = Path(__file__).resolve().with_name("vc6.h")
    def missing():
        return [(f, c) for f, c in files if not (obj / (Path(f.replace("\\", "/")).stem + ".obj")).exists()]
    for _ in range(12):                        # each round can uncover errors behind the ones it fixed
        logs = ""
        for client in (False, True):
            todo = [f for f, c in missing() if c == client]
            if todo:
                (WORK / "cl.rsp").write_text(" ".join(FLAGS + (["/DCLIENT_DLL"] if client else []) + [f'/FI"{header}"', f'/Fo"{obj}\\\\"'] + todo))
                logs += subprocess.run(["cl", f"@{WORK / 'cl.rsp'}"], shell=True, cwd=folder, env=env, capture_output=True, text=True, errors="replace").stdout
        (WORK / "cl.log").write_text(logs, encoding="utf-8")
        logic.spell(logs, folder, WORK / "cl.log")
        if not missing():
            break
    if missing():
        sys.exit(f"not compiled: {missing()}")
    print(f"{len(files)} files compiled")
    link(out / "gunman_client.dll", f'"{obj}\\*.obj"', env, folder)
    engine(out / "gunman_clientengine.dll", env, folder, header)


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else ROOT / "build")
