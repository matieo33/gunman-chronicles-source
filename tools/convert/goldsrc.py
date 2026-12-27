"""Read-only access to GoldSrc files: BSP v30 maps, WAD3 textures, TGA skies."""
import re
import struct
from pathlib import Path

EMPTY, SOLID, WATER, SLIME, LAVA, SKY = -1, -2, -3, -4, -5, -6
# Half sizes of the four collision hulls (point, player, large, crouched player).
HULL_EXTENTS = [(0, 0, 0), (16, 16, 36), (32, 32, 32), (16, 16, 18)]
FACE = "<HhihH4Bi"


def find(folder, name):
    """Case-insensitive lookup of one file."""
    for p in Path(folder).iterdir():
        if p.name.lower() == name.lower():
            return p
    raise FileNotFoundError(f"{name} in {folder}")


class Bsp:
    def __init__(self, path):
        self.data = data = Path(path).read_bytes()
        if struct.unpack_from("<i", data)[0] != 30:
            raise ValueError(f"{path}: not a GoldSrc BSP v30")
        lump = [struct.unpack_from("<ii", data, 4 + 8 * i) for i in range(15)]

        def table(i, fmt):
            ofs, size = lump[i]
            return list(struct.iter_unpack(fmt, data[ofs:ofs + size]))

        def raw(i):
            ofs, size = lump[i]
            return data[ofs:ofs + size]

        self.lump = raw
        self.entities = parse_entities(raw(0).rstrip(b"\0").decode("latin-1"))
        self.planes = [p[:4] for p in table(1, "<4fi")]
        self.vertices = table(3, "<3f")
        self.vis = raw(4)
        self.nodes = table(5, "<ihh6hHH")        # plane, children, bounds, first face, faces
        self.texinfo = table(6, "<8fii")         # s and t vectors, texture, flags
        self.faces = table(7, FACE)              # plane, side, first edge, edges, texinfo, styles, light
        self.lighting = raw(8)
        self.clipnodes = table(9, "<ihh")
        self.leaves = table(10, "<ii6hHH4B")     # contents, vis offset, bounds, first mark, marks
        self.marksurfaces = [m[0] for m in table(11, "<H")]
        self.edges = table(12, "<HH")
        self.surfedges = [s[0] for s in table(13, "<i")]
        self.models = table(14, "<9f7i")         # bounds, origin, 4 head nodes, vis leaves, first face, faces
        self.textures = self._textures(raw(2))

    @staticmethod
    def _textures(raw):
        out = []
        for i in range(struct.unpack_from("<i", raw)[0]):
            ofs = struct.unpack_from("<i", raw, 4 + 4 * i)[0]
            if ofs < 0:
                out.append(None)
                continue
            name, w, h, mip = struct.unpack_from("<16sIII", raw, ofs)
            out.append((cstr(name), w, h, read_miptex(raw, ofs) if mip else None))
        return out

    def face_points(self, face):
        out = []
        for s in self.surfedges[face[2]:face[2] + face[3]]:
            e = self.edges[abs(s)]
            out.append(self.vertices[e[0] if s >= 0 else e[1]])
        return out

    def face_luxels(self, face):
        """(min s, min t, width, height) of the lightmap, in 16-texel luxels."""
        ti, pts = self.texinfo[face[4]], self.face_points(face)
        box = []
        for k in (0, 4):
            vals = [sum(p[i] * ti[k + i] for i in range(3)) + ti[k + 3] for p in pts]
            # GoldSrc keeps single precision here; the rounding decides the lightmap size.
            vals = [f32(v) / 16 for v in vals]
            lo, hi = int(min(vals) // 1), -int(-max(vals) // 1)
            box.append((lo, hi - lo))
        return box[0][0], box[1][0], box[0][1] + 1, box[1][1] + 1

    def contents(self, hull, p, model=0):
        """Contents at a point, exactly as the original engine walks its tree."""
        node = self.models[model][9 + hull]
        tree = self.nodes if hull == 0 else self.clipnodes
        while node >= 0:
            n = tree[node]
            a, b, c, d = self.planes[n[0]]
            node = n[1] if p[0] * a + p[1] * b + p[2] * c - d >= 0 else n[2]
        return self.leaves[-1 - node][0] if hull == 0 else node


def without_pixels(bsp, leave_out=()):
    """The map file as the original game code and the light on models need it: only names and sizes of the textures.
    leave_out: the numbers of lumps that stay empty."""
    raw = bsp.lump(2)
    count = struct.unpack_from("<i", raw)[0]
    offsets, names = [], b""
    for ofs in struct.unpack_from(f"<{count}i", raw, 4):
        offsets.append(ofs if ofs < 0 else 4 + 4 * count + len(names))
        names += b"" if ofs < 0 else raw[ofs:ofs + 24] + bytes(16)
    head, body = struct.pack("<i", 30), b""
    for i in range(15):
        data = b"" if i in leave_out else {2: struct.pack(f"<{count + 1}i", count, *offsets) + names}.get(i, bsp.lump(i))
        head += struct.pack("<ii", 124 + len(body), len(data))
        body += data + bytes(-len(data) % 4)
    return head + body


def f32(v):
    return struct.unpack("<f", struct.pack("<f", v))[0]


def cstr(raw):
    return raw.split(b"\0")[0].decode("latin-1")


def parse_entities(text):
    return [re.findall(r'"([^"]*)"\s*"([^"]*)"', block) for block in re.findall(r'\{((?:\s*"[^"]*"\s*"[^"]*")*)\s*\}', text)]   # a decal's name begins with a brace


def read_miptex(raw, ofs):
    """(width, height, index bytes, palette) of a miptex with embedded pixels."""
    _, w, h, m0, _, _, m3 = struct.unpack_from("<16s6I", raw, ofs)
    pal = ofs + m3 + (w // 8) * (h // 8)
    n = struct.unpack_from("<H", raw, pal)[0]
    return w, h, raw[ofs + m0:ofs + m0 + w * h], raw[pal + 2:pal + 2 + 3 * n]


class Wads:
    def __init__(self, paths):
        self.entries = {}
        for path in paths:
            raw = Path(path).read_bytes()
            magic, count, ofs = struct.unpack_from("<4sii", raw)
            if magic != b"WAD3":
                raise ValueError(f"{path}: not a WAD3 file")
            for i in range(count):
                pos, _, _, kind, packed, _, name = struct.unpack_from("<iiibbh16s", raw, ofs + 32 * i)
                if kind == 0x43 and not packed:
                    self.entries.setdefault(cstr(name).lower(), (raw, pos))

    def get(self, name):
        raw, pos = self.entries[name.lower()]
        return read_miptex(raw, pos)


def read_tga(path):
    """(width, height, RGB bytes, top row first) of a 24 or 32-bit TGA, plain or run-length packed."""
    raw = Path(path).read_bytes()
    idlen, cmap, kind = raw[0], raw[1], raw[2]
    w, h, bpp, desc = struct.unpack_from("<HHBB", raw, 12)
    if kind not in (2, 10) or cmap or bpp not in (24, 32):
        raise ValueError(f"{path}: unsupported TGA type {kind}, {bpp} bits")
    step, start = bpp // 8, 18 + idlen
    if kind == 10:
        out, pos = bytearray(), start
        while len(out) < w * h * step:
            n = (raw[pos] & 127) + 1
            if raw[pos] & 128:
                out += raw[pos + 1:pos + 1 + step] * n
                pos += 1 + step
            else:
                out += raw[pos + 1:pos + 1 + n * step]
                pos += 1 + n * step
        raw, start = bytes(out), 0
    rows = [raw[start + y * w * step:start + (y + 1) * w * step] for y in range(h)]
    if not desc & 0x20:
        rows.reverse()
    out = bytearray(w * h * 3)
    px = b"".join(rows)
    for c in range(3):
        out[c::3] = px[2 - c::step]
    return w, h, bytes(out)
