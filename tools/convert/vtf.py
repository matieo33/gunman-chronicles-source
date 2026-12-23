"""Write uncompressed VTF 7.2 textures (BGR888 or BGRA8888) with box-filtered mipmaps."""
import struct

RGBA_BGRA8888, BGR888 = 12, 3
NOMIP, NOLOD, CLAMP_S, CLAMP_T, ONEBITALPHA = 0x100, 0x200, 0x4, 0x8, 0x1000


def next_pow2(n):
    p = 1
    while p < n:
        p *= 2
    return p


def resize(w, h, px, ch, nw, nh):
    """Bilinear resize with wrap-around, for tiling textures."""
    if (w, h) == (nw, nh):
        return px
    out = bytearray(nw * nh * ch)
    for y in range(nh):
        fy = (y + 0.5) * h / nh - 0.5
        y0 = int(fy // 1)
        ty = fy - y0
        r0, r1 = (y0 % h) * w, ((y0 + 1) % h) * w
        for x in range(nw):
            fx = (x + 0.5) * w / nw - 0.5
            x0 = int(fx // 1)
            tx = fx - x0
            a, b = x0 % w, (x0 + 1) % w
            for c in range(ch):
                top = px[(r0 + a) * ch + c] * (1 - tx) + px[(r0 + b) * ch + c] * tx
                bot = px[(r1 + a) * ch + c] * (1 - tx) + px[(r1 + b) * ch + c] * tx
                out[(y * nw + x) * ch + c] = int(top * (1 - ty) + bot * ty + 0.5)
    return bytes(out)


def halve(w, h, px, ch):
    nw, nh = max(w // 2, 1), max(h // 2, 1)
    out = bytearray(nw * nh * ch)
    for y in range(nh):
        ya, yb = min(2 * y, h - 1) * w, min(2 * y + 1, h - 1) * w
        for x in range(nw):
            xa, xb = min(2 * x, w - 1), min(2 * x + 1, w - 1)
            for c in range(ch):
                out[(y * nw + x) * ch + c] = (px[(ya + xa) * ch + c] + px[(ya + xb) * ch + c]
                                              + px[(yb + xa) * ch + c] + px[(yb + xb) * ch + c] + 2) >> 2
    return nw, nh, bytes(out)


def write(path, w, h, frames, alpha=False, flags=0, mips=True):
    """frames: RGB or RGBA byte strings, top row first."""
    ch = 4 if alpha else 3
    chains = []
    for px in frames:
        chain = [(w, h, px)]
        while mips and chain[-1][:2] != (1, 1):
            chain.append(halve(*chain[-1], ch))
        chains.append(chain)
    n = len(frames[0]) // ch
    refl = [sum(frames[0][c::ch]) / n / 255 for c in range(3)]
    if not mips:
        flags |= NOMIP | NOLOD
    if alpha:
        flags |= ONEBITALPHA
    head = struct.pack("<4s3I2HI2H4x3f4xfiBiBBH", b"VTF\0", 7, 2, 80, w, h, flags, len(frames), 0, *refl, 1.0,
                       RGBA_BGRA8888 if alpha else BGR888, len(chains[0]), -1, 0, 0, 1)
    out = [head.ljust(80, b"\0")]
    for level in range(len(chains[0]) - 1, -1, -1):
        for chain in chains:
            px = chain[level][2]
            swapped = bytearray(px)
            swapped[0::ch], swapped[2::ch] = px[2::ch], px[0::ch]
            out.append(bytes(swapped))
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(b"".join(out))
    return refl
