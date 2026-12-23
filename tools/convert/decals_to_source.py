"""Convert the decals of the original (decals.wad) to materials: materials/decals/gunman/<name>.vmt and .vtf.

  python -I decals_to_source.py <retail rewolf folder> <output mod folder>

The original draws a decal in the last colour of its palette, with the number of each pixel's colour as its alpha
(hw.dll, 10022DA0). One pixel is one unit of the map. The "{" of the names is left out: a file name cannot be relied on to hold it.
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import vtf

ONEBITALPHA, EIGHTBITALPHA = 0x1000, 0x2000


def lumps(wad):
    count, offset = struct.unpack_from("<ii", wad, 4)
    for i in range(count):
        place, _, _, kind, _, _, name = struct.unpack_from("<iiibbh16s", wad, offset + i * 32)
        if kind == 0x43:
            yield name.split(b"\0")[0].decode("ascii").lower().removeprefix("{"), place


def convert(name, wad, place, out):
    w, h, first = struct.unpack_from("<III", wad, place + 16)
    pixels = wad[place + first:place + first + w * h]
    palette = place + first + w * h * 85 // 64 + 2
    color = wad[palette + 255 * 3:palette + 256 * 3]
    wide, tall = vtf.next_pow2(w), vtf.next_pow2(h)             # empty around it, so that a pixel stays a unit
    left, top = (wide - w) // 2, (tall - h) // 2
    image = bytearray((color + b"\0") * (wide * tall))
    for y in range(h):
        for x in range(w):
            image[((y + top) * wide + x + left) * 4 + 3] = pixels[y * w + x]
    path = Path(out) / "materials/decals/gunman" / f"{name}.vtf"
    vtf.write(path, wide, tall, [bytes(image)], alpha=True, flags=vtf.CLAMP_S | vtf.CLAMP_T)
    raw = bytearray(path.read_bytes())
    flags = struct.unpack_from("<I", raw, 20)[0]
    struct.pack_into("<I", raw, 20, flags & ~ONEBITALPHA | EIGHTBITALPHA)
    path.write_bytes(raw)
    path.with_suffix(".vmt").write_text(
        f'"LightmappedGeneric"\n{{\n\t"$basetexture" "decals/gunman/{name}"\n\t"$translucent" "1"\n\t"$decal" "1"\n\t"$decalscale" "1"\n}}\n', newline="\n")


def main():
    game, out = Path(sys.argv[1]), sys.argv[2]
    wad = (game / "decals.wad").read_bytes()
    if wad[:4] != b"WAD3":
        sys.exit("decals.wad is not a WAD3 file")
    done = 0
    for name, place in lumps(wad):
        convert(name, wad, place, out)
        done += 1
    print(f"{done} decals")


if __name__ == "__main__":
    main()
