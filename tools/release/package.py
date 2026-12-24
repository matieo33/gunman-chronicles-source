"""Puts together the public download: build/release/GunmanChroniclesSource-Setup(.zip). It only builds; publishing is by hand.

  python -I tools/release/package.py [--mod C:/Dev/gunman_test] [--sdk C:/Dev/source-sdk-2013-sp]

Build the game first (tools/build/build_game.ps1, build_shaders.ps1, convert/physics/build.ps1). The programs are taken from
the mod folder, the empty mod's files from Valve's SDK. The Python that runs this goes along for the installer.
No file of the original game goes in; the chapter picture and the subtitle texts do, as agreed on 2026-12-24.
"""
import argparse
import re
import shutil
import struct
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
NAME = "GunmanChroniclesSource-Setup"
DLLS = ("client.dll", "server.dll", "game_shader_dx9.dll", "gunman_client.dll", "gunman_clientengine.dll", "gunman_logic.dll")
GAME_TYPES = {".bsp", ".mdl", ".spr", ".wad", ".wav", ".mp3", ".bik", ".avi", ".bmp", ".vtf", ".vmt", ".ico"}


def put(source, target):
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, target)


def plain_picture(path):
    """A chapter picture of our own, for who builds without one: dark, with the menu's two colours."""
    w, h = 304, 172
    rows = bytearray()
    for y in range(h - 1, -1, -1):                                  # a TGA's rows go upwards
        for x in range(w):
            colour = (34, 147, 244) if 120 <= y < 124 and 40 <= x < 264 else (218, 227, 111) if 70 <= y < 112 and abs(x - 152) < (y - 68) // 2 else (22, 10 + y // 12, 11 + y // 14)
            rows += bytes(colour)                                   # blue, green, red
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(struct.pack("<3B5x4H2B", 0, 0, 2, 0, 0, w, h, 24, 0) + rows)


def main():
    a = argparse.ArgumentParser()
    a.add_argument("--mod", type=Path, default=Path("C:/Dev/gunman_test"))
    a.add_argument("--sdk", type=Path, default=Path("C:/Dev/source-sdk-2013-sp"))
    a = a.parse_args()
    out = ROOT / "build/release" / NAME
    if out.exists():
        shutil.rmtree(out)

    for p in (ROOT / "tools/convert").glob("*.py"):
        put(p, out / "tools/convert" / p.name)
    for name in ("inventory/verify_retail.py", "build/steam.ps1", "release/install.py", "release/window.py"):
        put(ROOT / "tools" / name, out / "tools" / name)
    put(ROOT / "captions/english.txt", out / "captions/english.txt")
    put(ROOT / "docs/data/retail_manifest.csv", out / "docs/data/retail_manifest.csv")
    put(ROOT / "build/physbuild.exe", out / "build/physbuild.exe")

    mod, template = out / "payload/mod", a.sdk / "game/mod_hl2"
    for name in ("gameinfo.txt", "resource/ClientScheme.res", "resource/HL2EP2.ttf", "resource/mod_hl2_english.txt",
                 "cfg/server_blacklist.txt"):
        put(template / name, mod / name)
    for p in (template / "scripts").rglob("*"):
        if p.is_file():
            put(p, mod / "scripts" / p.relative_to(template / "scripts"))
    for name in DLLS:
        put(a.mod / "bin" / name, mod / "bin" / name)
    for p in (a.mod / "shaders/fxc").glob("gunman_*.vcs"):
        put(p, mod / "shaders/fxc" / p.name)
    subprocess.run(["pwsh", "-NoProfile", "-File", str(ROOT / "tools/launcher/build.ps1"), "-NoIcon"], check=True, capture_output=True)
    put(ROOT / "build/launcher/Gunman.exe", mod / "Gunman.exe")
    picture = ROOT / "build/ship/chapter1.tga"                      # a screenshot, see tools/convert/chapter.py
    if not picture.is_file():
        picture = ROOT / "build/chapter1_plain.tga"
        plain_picture(picture)
        print("note: no build/ship/chapter1.tga, so the New Game page gets a plain picture")
    put(picture, out / "payload/chapter1.tga")

    python = Path(sys.base_prefix)
    for pattern in ("python.exe", "pythonw.exe", "python3*.dll", "vcruntime*.dll", "LICENSE.txt"):
        for p in python.glob(pattern):
            put(p, out / "python" / p.name)
    skip = shutil.ignore_patterns("site-packages", "test", "tests", "idlelib", "ensurepip", "__pycache__", "turtledemo",
                                  "venv", "pydoc_data", "*.pdb", "*_test*.pyd", "_test*")
    for name in ("Lib", "DLLs", "tcl"):
        shutil.copytree(python / name, out / "python" / name, ignore=skip)

    (out / "Setup.bat").write_text('@start "" "%~dp0python\\pythonw.exe" -I "%~dp0tools\\release\\install.py"\r\n', newline="")
    put(ROOT / "tools/release/README.txt", out / "README.txt")
    put(a.sdk / "LICENSE", out / "LICENSE-SourceSDK.txt")
    put(a.sdk / "thirdpartylegalnotices.txt", out / "thirdpartylegalnotices.txt")

    # Checks: nothing of the game, and nothing that names the person who built it
    bad = [p for p in out.rglob("*") if p.suffix.lower() in GAME_TYPES and "python" not in p.relative_to(out).parts]
    if bad:
        sys.exit(f"game files in the package: {bad[:5]}")
    user = Path.home().name.lower()
    private = re.compile("|".join(re.escape(x) for x in (f"users\\{user}", f"users/{user}", str(ROOT).lower(), ROOT.as_posix().lower())))
    for p in out.rglob("*"):
        if p.is_file() and "python" not in p.relative_to(out).parts:
            data = p.read_bytes()
            text = (data.decode("latin-1") + data.decode("utf-16-le", "replace")).lower()
            if found := private.search(text):
                print(f"note: {p.relative_to(out)} holds the path '{found[0]}'")

    zipped = out.with_suffix(".zip")
    with zipfile.ZipFile(zipped, "w", zipfile.ZIP_DEFLATED) as z:
        for p in sorted(out.rglob("*")):
            if p.is_file():
                z.write(p, Path(NAME) / p.relative_to(out))
    print(f"{zipped}: {zipped.stat().st_size / 1e6:.1f} MB")


main()
