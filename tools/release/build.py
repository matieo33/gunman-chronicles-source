"""Builds everything from a fresh copy of this repository, up to the installer's download.

  python tools/release/build.py [--sdk <folder>]

Fetches what is missing (the reconstructed game code and Valve's SDK, both at the commit the port is built on), compiles, and
puts together build/release/GunmanChroniclesSource-Setup.zip. No copy of the game is needed to build. --sdk says where Valve's
SDK is, or is to go; without it, build/source-sdk. The first run needs about 1.5 GB of disk; a later one only compiles what changed.
"""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GAME_CODE, GAME_CODE_COMMIT = "https://github.com/FWGS/sdk-decomps.git", "44166ef"
VSWHERE = Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / "Microsoft Visual Studio/Installer/vswhere.exe"


def missing():
    """What is not installed, in words; all of it at once rather than one per run."""
    lacks = []
    if sys.version_info < (3, 12):
        lacks.append("Python 3.12 or newer (python.org)")
    try:
        import tkinter  # noqa: F401: the installer's window goes into the download
    except ImportError:
        lacks.append("Python's tcl/tk part (tick it when installing Python from python.org)")
    if not shutil.which("git"):
        lacks.append("Git (git-scm.com)")
    if not shutil.which("pwsh"):
        lacks.append("PowerShell 7 (winget install Microsoft.PowerShell)")
    tools = ""
    if VSWHERE.is_file():
        tools = subprocess.run([str(VSWHERE), "-products", "*", "-latest", "-requires",
                                "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"],
                               capture_output=True, text=True).stdout.strip()
    if not tools:
        lacks.append('Visual Studio 2026 Build Tools with "Desktop development with C++"')
    kits = Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / "Windows Kits/10/bin"
    if not list(kits.glob("*/x*/fxc.exe")):
        lacks.append("a Windows 10 or 11 SDK (part of the same Visual Studio choice)")
    return lacks


def step(title, *command):
    print(f"\n=== {title}", flush=True)
    if subprocess.run([str(c) for c in command], cwd=ROOT).returncode:
        sys.exit(f"\nStopped at: {title}. What went wrong is written above.")


def script(title, name, *args):
    if name.endswith(".ps1"):
        step(title, "pwsh", "-NoProfile", "-File", ROOT / "tools" / name, *args)
    else:
        step(title, sys.executable, "-I", ROOT / "tools" / name, *args)


def main():
    a = argparse.ArgumentParser(description="Builds the port and the installer's download.")
    a.add_argument("--sdk", type=Path, default=ROOT / "build/source-sdk")
    sdk = a.parse_args().sdk.resolve()
    if lacks := missing():
        sys.exit("Install these first:\n  - " + "\n  - ".join(lacks))

    code = ROOT / "sdk-decomps-gunman-chronicles"
    if not code.is_dir():
        step("Fetching the reconstructed game code", "git", "clone", "--quiet", "--branch", "gunman-chronicles", GAME_CODE, code)
        step("Choosing its commit", "git", "-C", code, "checkout", "--quiet", GAME_CODE_COMMIT)
    if not (sdk / "game/mod_hl2/bin/client.dll").is_file():
        script("Fetching and building Valve's SDK (the longest step)", "sdk_spike/build_sdk.ps1", "-Sdk", sdk)

    mod = ROOT / "build/mod"                                   # the programs are gathered here
    (mod / "bin").mkdir(parents=True, exist_ok=True)
    script("Building the game", "build/build_game.ps1", "-Sdk", sdk, "-Out", mod / "bin")
    script("Building the shaders", "build/build_shaders.ps1", "-Sdk", sdk, "-Out", mod)
    script("Building the map helper", "convert/physics/build.ps1")
    script("Putting the download together", "release/package.py", "--mod", mod, "--sdk", sdk)


main()
