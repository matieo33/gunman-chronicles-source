"""Read-only access to GoldSrc studio models (MDL v10) and sprites (SPR v2). Field names follow engine/studio.h."""
import math
import struct
from pathlib import Path
from types import SimpleNamespace as NS

FLATSHADE, CHROME, FULLBRIGHT, NOMIPS, ALPHA, ADDITIVE, MASKED = 1, 2, 4, 8, 16, 32, 64
X, Y, Z, XR, YR, ZR = 1, 2, 4, 8, 16, 32
AXES = (X, Y, Z, XR, YR, ZR)
TYPES, RLOOP = 0x7FFF, 0x8000
LOOPING = 1


def cstr(raw):
    return raw.split(b"\0")[0].decode("latin-1")


class Studio:
    """One model with its optional texture file (nameT.mdl) and sequence group files (name01.mdl ...)."""

    def __init__(self, path):
        self.path = Path(path)
        self.data = data = self.path.read_bytes()
        if data[:4] != b"IDST" or self.u("<i", 4)[0] != 10:
            raise ValueError(f"{path}: not a studio model v10")
        self.name, self.length = cstr(data[8:72]), self.u("<i", 72)[0]
        head = self.u("<15f", 76)
        self.eyeposition, self.min, self.max, self.bbmin, self.bbmax = (head[i:i + 3] for i in range(0, 15, 3))
        (self.flags, nbones, bones, nctl, ctl, nbox, box, nseq, seq, ngroups, groups, ntex, tex, _, nskinref, nfam,
         skin, nparts, parts, natt, att, self.soundtable, _, self.soundgroups, _, ntrans, trans) = self.u("<27i", 136)
        self.files = [self.path]

        self.bones = []
        for i in range(nbones):
            v = self.u("<32s8i12f", bones + 112 * i)
            self.bones.append(NS(name=cstr(v[0]), parent=v[1], flags=v[2], ctl=v[3:9], value=v[9:15], scale=v[15:21]))
        self.controllers = [NS(**dict(zip(("bone", "type", "start", "end", "rest", "index"), self.u("<iiffii", ctl + 24 * i))))
                            for i in range(nctl)]
        self.hitboxes = [NS(bone=v[0], group=v[1], min=v[2:5], max=v[5:8])
                         for v in (self.u("<ii6f", box + 32 * i) for i in range(nbox))]
        self.attachments = [NS(name=cstr(v[0]), type=v[1], bone=v[2], org=v[3:6], vectors=v[6:15])
                            for v in (self.u("<32sii12f", att + 88 * i) for i in range(natt))]
        self.numtransitions = ntrans
        self.transitions = data[trans:trans + ntrans * ntrans]
        self._sequences(nseq, seq, ngroups, groups)
        self._bodyparts(nparts, parts)
        self._textures(ntex, tex, nskinref, nfam, skin)

    def u(self, fmt, ofs):
        return struct.unpack_from(fmt, self.data, ofs)

    def _side_file(self, suffix):
        want = (self.path.stem + suffix + ".mdl").lower()
        for p in self.path.parent.iterdir():
            if p.name.lower() == want:
                self.files.append(p)
                return p.read_bytes()
        raise FileNotFoundError(f"{want}, needed by {self.path}")

    # --- animation ------------------------------------------------------------------------------------------
    def _sequences(self, nseq, seq, ngroups, groups):
        self.groups = [NS(label=cstr(v[0]), file=cstr(v[1]), data=v[3])
                       for v in (self.u("<32s64sii", groups + 104 * i) for i in range(ngroups))]
        for i, g in enumerate(self.groups):
            g.raw, g.base = (self.data, g.data) if i == 0 else (self._side_file(f"{i:02d}"), 0)
        self.sequences = []
        for i in range(nseq):
            v = self.u("<32sf10i3f2i6f4i4f6i", seq + 176 * i)
            s = NS(label=cstr(v[0]), fps=v[1], flags=v[2], activity=v[3], actweight=v[4], numframes=v[7], numpivots=v[8],
                   motiontype=v[10], motionbone=v[11], linear=v[12:15], bbmin=v[17:20], bbmax=v[20:23], numblends=v[23],
                   animindex=v[24], blendtype=v[25:27], blendstart=v[27:29], blendend=v[29:31], blendparent=v[31],
                   group=v[32], entrynode=v[33], exitnode=v[34], nodeflags=v[35], nextseq=v[36])
            s.events = [NS(frame=e[0], event=e[1], type=e[2], options=e[3])
                        for e in (self.u("<iii64s", v[6] + 76 * k) for k in range(v[5]))]
            self.sequences.append(s)

    def anim_channels(self, s, blend, numbones=None):
        """[bone][axis] -> run-length encoded values as bytes, or None where the bone keeps its default value."""
        g, numbones = self.groups[s.group], numbones or len(self.bones)
        out = []
        for b in range(numbones):
            ofs = g.base + s.animindex + 12 * (blend * numbones + b)
            row = []
            for o in struct.unpack_from("<6H", g.raw, ofs):
                if not o:
                    row.append(None)
                    continue
                pos, frames = ofs + o, 0
                while frames < s.numframes:
                    valid, total = g.raw[pos], g.raw[pos + 1]
                    if total == 0:              # the original reader would stop here for ever
                        raise ValueError(f"{self.path.name} {s.label}: broken animation run")
                    frames += total
                    pos += 2 + 2 * valid
                row.append(g.raw[ofs + o:pos])
            out.append(row)
        return out

    @staticmethod
    def channel_values(raw, numframes):
        """The stored value of every frame, read as the original engine reads them."""
        out, pos = [], 0
        while len(out) < numframes:
            valid, total = raw[pos], raw[pos + 1]
            vals = struct.unpack_from(f"<{valid}h", raw, pos + 2)
            out += [vals[min(k, valid - 1)] for k in range(total)]
            pos += 2 + 2 * valid
        return out[:numframes]

    # --- textures -------------------------------------------------------------------------------------------
    def _textures(self, ntex, tex, nskinref, nfam, skin):
        raw = self.data
        # Without textures the engine takes everything from nameT.mdl. A model with nothing to draw has no such file.
        if ntex == 0 and any(m.meshes for part in self.bodyparts for m in part.models):
            raw = self._side_file("t")
            ntex, tex, _, nskinref, nfam, skin = struct.unpack_from("<6i", raw, 180)
        self.textures = []
        for i in range(ntex):
            v = struct.unpack_from("<64s4i", raw, tex + 80 * i)
            w, h, pos = v[2:5]
            self.textures.append(NS(name=cstr(v[0]), flags=v[1], width=w, height=h, pixels=raw[pos:pos + w * h],
                                    palette=raw[pos + w * h:pos + w * h + 768]))
        self.numskinref, self.numfamilies = nskinref, nfam
        self.skins = struct.unpack_from(f"<{nskinref * nfam}h", raw, skin)

    # --- geometry -------------------------------------------------------------------------------------------
    def _bodyparts(self, nparts, parts):
        self.bodyparts = []
        for i in range(nparts):
            name, nmodels, base, models = self.u("<64s3i", parts + 76 * i)
            part = NS(name=cstr(name), base=base, models=[])
            for k in range(nmodels):
                part.models.append(self._model(models + 112 * k))
            self.bodyparts.append(part)

    def _model(self, ofs):
        v = self.u("<64sif10i", ofs)
        nmesh, mesh, nverts, vinfo, vert, nnorms, ninfo, norm = v[3:11]
        # firstnorm: vertex -> normal of its first use in the command lists, which the glow shell takes (hw.dll 1006EC0C)
        m = NS(name=cstr(v[0]), type=v[1], radius=v[2], firstnorm={}, vertbone=self.data[vinfo:vinfo + nverts],
               normbone=self.data[ninfo:ninfo + nnorms], meshes=[],
               verts=[self.u("<3f", vert + 12 * i) for i in range(nverts)],
               norms=[self.u("<3f", norm + 12 * i) for i in range(nnorms)])
        for k in range(nmesh):
            ntris, tris, skinref, _, _ = self.u("<5i", mesh + 20 * k)
            m.meshes.append(NS(numtris=ntris, skinref=skinref, triindex=tris, tris=self._triangles(tris, m.firstnorm)))
        return m

    def _triangles(self, pos, firstnorm):
        """Triangles of a strip/fan command list, each corner as (vertex, normal, s, t), in OpenGL's order."""
        out = []
        while True:
            n = self.u("<h", pos)[0]
            pos += 2
            if n == 0:
                return out
            c = [self.u("<4h", pos + 8 * i) for i in range(abs(n))]
            pos += 8 * abs(n)
            for vertex, normal, _, _ in c:
                firstnorm.setdefault(vertex, normal)
            for i in range(2, abs(n)):
                if n < 0:
                    out.append((c[0], c[i - 1], c[i]))
                else:
                    out.append((c[i - 1], c[i - 2], c[i]) if i & 1 else (c[i - 2], c[i - 1], c[i]))


class Sprite:
    """SPR v2: type 0 parallel upright, 1 facing upright, 2 parallel, 3 oriented, 4 parallel oriented;
    texformat 0 normal, 1 additive, 2 index alpha, 3 alpha test."""

    def __init__(self, path):
        self.path = Path(path)
        data = self.path.read_bytes()
        (magic, version, self.type, self.texformat, self.radius, self.width, self.height, n, self.beamlength,
         self.synctype) = struct.unpack_from("<4siiifiiifi", data)
        if magic != b"IDSP" or version != 2:
            raise ValueError(f"{path}: not a sprite v2")
        colors = struct.unpack_from("<H", data, 40)[0]
        self.palette = data[42:42 + 3 * colors]
        pos = 42 + 3 * colors
        self.frames, self.groups = [], []
        for _ in range(n):
            kind, count, intervals = struct.unpack_from("<i", data, pos)[0], 1, None
            pos += 4
            if kind:
                count = struct.unpack_from("<i", data, pos)[0]
                intervals = struct.unpack_from(f"<{count}f", data, pos + 4)
                pos += 4 + 4 * count
            self.groups.append((kind, count, intervals))
            for _ in range(count):
                x, y, w, h = struct.unpack_from("<4i", data, pos)
                self.frames.append(NS(origin=(x, y), width=w, height=h, pixels=data[pos + 16:pos + 16 + w * h]))
                pos += 16 + w * h
        self.trailing = len(data) - pos


# --- the original's animation arithmetic (studio_render.cpp / r_studio.c) ---------------------------------------
def angle_quaternion(a):
    sr, cr = math.sin(a[0] * 0.5), math.cos(a[0] * 0.5)
    sp, cp = math.sin(a[1] * 0.5), math.cos(a[1] * 0.5)
    sy, cy = math.sin(a[2] * 0.5), math.cos(a[2] * 0.5)
    return (sr * cp * cy - cr * sp * sy, cr * sp * cy + sr * cp * sy, cr * cp * sy - sr * sp * cy,
            cr * cp * cy + sr * sp * sy)


def quaternion_matrix(q, p):
    x, y, z, w = q
    return ((1 - 2 * y * y - 2 * z * z, 2 * x * y - 2 * w * z, 2 * x * z + 2 * w * y, p[0]),
            (2 * x * y + 2 * w * z, 1 - 2 * x * x - 2 * z * z, 2 * y * z - 2 * w * x, p[1]),
            (2 * x * z - 2 * w * y, 2 * y * z + 2 * w * x, 1 - 2 * x * x - 2 * y * y, p[2]))


def concat(a, b):
    return tuple(tuple(a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] + (a[i][3] if j == 3 else 0.0)
                       for j in range(4)) for i in range(3))


def transform(m, v):
    return tuple(m[i][0] * v[0] + m[i][1] * v[1] + m[i][2] * v[2] + m[i][3] for i in range(3))


def rotate(m, v):
    return tuple(m[i][0] * v[0] + m[i][1] * v[1] + m[i][2] * v[2] for i in range(3))


def bind_pose(bones):
    """Bone to model matrices of the default values."""
    out = []
    for b in bones:
        m = quaternion_matrix(angle_quaternion(b.value[3:]), b.value[:3])
        out.append(m if b.parent < 0 else concat(out[b.parent], m))
    return out
