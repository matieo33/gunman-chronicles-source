"""Convert GoldSrc sprites (SPR v2) to Source sprite materials: materials/sprites/<name>.vmt and .vtf.

  python -I sprite_to_source.py <retail rewolf folder> <output mod folder> [name filter]

Source finds "sprites/foo.spr" as this material by itself. Pixels, size, frames, origin and orientation are kept.
Details and limits: MODEL_PORTING.md.
"""
import struct
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import goldsrc_studio as gs
import vtf

ORIENTATIONS = ("parallel_upright", "facing_upright", "vp_parallel", "oriented", "vp_parallel_oriented")
FORMATS = ("normal", "additive", "index alpha", "alpha test")
ONEBITALPHA, EIGHTBITALPHA = 0x1000, 0x2000


def frame_colors(spr):
    """The 256 colours as the original uploads them (hw.dll, checked in its code): with index alpha, every pixel has the
    last palette colour and its index as alpha; with alpha test, index 255 is empty."""
    pal = spr.palette.ljust(768, b"\0")
    colors = [pal[3 * i:3 * i + 3] for i in range(256)]
    if spr.texformat == 2:
        return [colors[255] + bytes([i]) for i in range(256)]
    if spr.texformat == 3:
        return [c + b"\xff" for c in colors[:255]] + [b"\0\0\0\0"]
    return colors


def convert_sprite(src, rel, out):
    spr, rel = gs.Sprite(src), rel.lower()
    f0 = spr.frames[0]
    if any((f.origin, f.width, f.height) != (f0.origin, f0.width, f0.height) for f in spr.frames):
        raise ValueError("frames differ in size or origin")
    if any(kind for kind, _, _ in spr.groups):
        raise ValueError("frame groups are not supported")
    colors, alpha = frame_colors(spr), spr.texformat in (2, 3)
    frames = [b"".join(colors[v] for v in f.pixels) for f in spr.frames]
    name = rel.removesuffix(".spr")
    path = Path(out) / "materials" / name
    path = path.with_name(path.name + ".vtf")
    vtf.write(path, f0.width, f0.height, frames, alpha=alpha, flags=vtf.CLAMP_S | vtf.CLAMP_T)
    if spr.texformat == 2:
        raw = bytearray(path.read_bytes())
        flags = struct.unpack_from("<I", raw, 20)[0]
        struct.pack_into("<I", raw, 20, flags & ~ONEBITALPHA | EIGHTBITALPHA)
        path.write_bytes(raw)
    origin = -f0.origin[0] / f0.width, f0.origin[1] / f0.height
    path.with_suffix(".vmt").write_text(
        f'// GoldSrc: texture format {FORMATS[spr.texformat]}\n"Sprite"\n{{\n\t"$basetexture" "{name}"\n'
        f'\t"$spriteorientation" "{ORIENTATIONS[spr.type]}"\n\t"$spriteorigin" "[ {origin[0]:.6f} {origin[1]:.6f} ]"\n\t"$ignorevertexcolors" "0"\n}}\n',
        newline="\n")


def sprites_in(game):
    for p in sorted(Path(game).glob("sprites/**/*.[sS][pP][rR]")):
        yield p, p.relative_to(game).as_posix()


def convert(job):
    try:
        convert_sprite(*job)
        return job[1], None
    except Exception as e:                      # reported and counted by main
        return job[1], f"{type(e).__name__}: {e}"


def main():
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    want = sys.argv[3].lower() if len(sys.argv) == 4 else ""
    jobs = [(p, rel, sys.argv[2]) for p, rel in sprites_in(sys.argv[1]) if want in rel.lower()]
    failed = 0
    with ProcessPoolExecutor() as pool:
        for rel, error in pool.map(convert, jobs, chunksize=4):
            if error:
                failed += 1
                print(f"FAILED {rel}: {error}")
    print(f"{len(jobs) - failed} of {len(jobs)} sprites converted")
    sys.exit(1 if failed or not jobs else 0)


if __name__ == "__main__":
    main()
