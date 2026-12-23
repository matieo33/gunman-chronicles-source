#!/usr/bin/env python3
"""Compile Source shaders (.fxc) into the .vcs files the engine loads, with Microsoft's fxc.exe.

    python -I compile_shaders.py <fxc.exe> <folder with common_vs_fxc.h> <output for .inc> <output for .vcs> <x.fxc> [...]

Takes the place of Valve's shadercompile.exe. The file layout is that of the SDK's shader_vcs_version.h, version 6:
header, table of static combinations, and for each a block of [number, size, code] for its dynamic combinations.
Combinations are read from the // STATIC: and // DYNAMIC: comments, as Valve's tools do. The .inc holds what one step
of each combination adds to the index.
"""
import lzma
import os
import re
import struct
import subprocess
import sys
import tempfile
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

END = 0xFFFFFFFF


def compile_one(fxc, common, source, target, defines, out):
    command = [fxc, "/nologo", "/T" + target, "/Emain", "/O3", "/I", common, "/Fo", out, *(f"/D{k}={v}" for k, v in defines.items()), source]
    run = subprocess.run(command, capture_output=True, text=True)
    if run.returncode:
        raise SystemExit(f"{' '.join(command)}\n{run.stdout}{run.stderr}")
    return Path(out).read_bytes()


def block(data):
    """One compressed block: Valve's LZMA header, then the stream without the standard one."""
    packed = lzma.compress(data, lzma.FORMAT_ALONE, filters=[{"id": lzma.FILTER_LZMA1, "dict_size": 1 << 18, "lc": 3, "lp": 0, "pb": 2}])
    body = b"LZMA" + struct.pack("<II", len(data), len(packed) - 13) + packed[:5] + packed[13:]
    return struct.pack("<I", 0x40000000 | len(body)) + body


def main():
    fxc, common, inc_dir, vcs_dir = sys.argv[1:5]
    with ThreadPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool, tempfile.TemporaryDirectory() as temp:
        for source in map(Path, sys.argv[5:]):
            name, text = source.stem, source.read_text()
            target, model = {"vs20": ("vs_2_0", "SHADER_MODEL_VS_2_0"), "ps20b": ("ps_2_b", "SHADER_MODEL_PS_2_B")}[name.rsplit("_", 1)[1]]
            combos = {kind: [(k, int(a), int(b)) for k, a, b in re.findall(rf'^//\s*{kind}:\s*"(\w+)"\s*"(\d+)\.\.(\d+)"', text, re.M)]
                      for kind in ("DYNAMIC", "STATIC")}
            step, steps, count = 1, {}, {}
            for kind in ("DYNAMIC", "STATIC"):
                for k, a, b in combos[kind]:
                    steps[k] = step
                    step *= b - a + 1
                count[kind] = step
            dynamic, statics = count["DYNAMIC"], count["STATIC"] // count["DYNAMIC"]

            def job(index):
                defines = {model: 1}
                for k, a, b in combos["DYNAMIC"] + combos["STATIC"]:
                    defines[k] = a + index // steps[k] % (b - a + 1)
                return compile_one(fxc, common, str(source), target, defines, str(Path(temp) / f"{name}{index}.vcs"))
            code = list(pool.map(job, range(dynamic * statics)))

            head = struct.pack("<7I", 6, dynamic * statics, dynamic, 0, 0, statics + 1, zlib.crc32(text.encode()))
            at, table, body = len(head) + 8 * (statics + 1) + 4, b"", b""
            for s in range(statics):
                table += struct.pack("<II", s, at + len(body))
                data = b"".join(struct.pack("<II", d, len(c)) + c for d, c in enumerate(code[s * dynamic:(s + 1) * dynamic]))
                if len(data) > 1 << 17:
                    raise SystemExit(f"{name}: more than one block needed for a static combination")
                body += block(data) + struct.pack("<I", END)
            table += struct.pack("<II", END, at + len(body)) + struct.pack("<I", 0)     # end mark, no duplicates
            Path(vcs_dir).mkdir(parents=True, exist_ok=True)
            Path(inc_dir).mkdir(parents=True, exist_ok=True)
            (Path(vcs_dir) / f"{name}.vcs").write_bytes(head + table + body)
            (Path(inc_dir) / f"{name}.inc").write_text(f"namespace {name} {{ enum {{ {', '.join(f'{k} = {v}' for k, v in steps.items())} }}; }}\n")
            print(f"{name}: {statics} x {dynamic} combinations, {len(head + table + body)} bytes")


if __name__ == "__main__":
    main()
