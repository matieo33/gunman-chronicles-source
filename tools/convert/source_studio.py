"""Read Source models (MDL v48, VVD v4, VTX v7) and uncompressed VTF textures, for checking the converters' output.

Written from Valve's public/studio.h and public/optimize.h, and independent of the writer in model_to_source.py.
"""
import struct
from pathlib import Path
from types import SimpleNamespace as NS

HEAD = ("id version checksum name length ex ey ez ix iy iz h0 h1 h2 h3 h4 h5 v0 v1 v2 v3 v4 v5 flags numbones boneindex "
        "numbonecontrollers bonecontrollerindex numhitboxsets hitboxsetindex numlocalanim localanimindex numlocalseq "
        "localseqindex activitylistversion eventsindexed numtextures textureindex numcdtextures cdtextureindex numskinref "
        "numskinfamilies skinindex numbodyparts bodypartindex numlocalattachments localattachmentindex numlocalnodes "
        "localnodeindex localnodenameindex numflexdesc flexdescindex numflexcontrollers flexcontrollerindex numflexrules "
        "flexruleindex numikchains ikchainindex nummouths mouthindex numlocalposeparameters localposeparamindex "
        "surfacepropindex keyvalueindex keyvaluesize numlocalikautoplaylocks localikautoplaylockindex mass contents "
        "numincludemodels includemodelindex virtualModel szanimblocknameindex numanimblocks animblockindex animblockModel "
        "bonetablebynameindex pVertexBase pIndexBase constdot rootLOD numAllowedRootLODs unused1 unused4 numflexcontrollerui "
        "flexcontrolleruiindex flVertAnimFixedPointScale unused3 studiohdr2index unused2").split()
HEAD_FMT = "<4sii64si18f" + "i" * 44 + "f" + "i" * 11 + "4b" + "3ifiii"
SEQ = ("baseptr szlabelindex szactivitynameindex flags activity actweight numevents eventindex b0 b1 b2 b3 b4 b5 numblends "
       "animindexindex movementindex group0 group1 param0 param1 start0 start1 end0 end1 paramparent fadein fadeout entrynode "
       "exitnode nodeflags entryphase exitphase lastframe nextseq pose numikrules numautolayers autolayerindex weightlistindex "
       "posekeyindex numiklocks iklockindex keyvalueindex keyvaluesize cycleposeindex").split()
SEQ_FMT = "<8i6f7i4fi2f3i3f3i" + "i" * 9 + "28x"
ANIM = ("baseptr sznameindex fps flags numframes nummovements movementindex u0 u1 u2 u3 u4 u5 animblock animindex numikrules "
        "ikruleindex animblockikruleindex numlocalhierarchy localhierarchyindex sectionindex sectionframes zspan zcount "
        "zeroframeindex stall").split()
ANIM_FMT = "<iif19ihhif"


def cstr(raw, ofs=0):
    return raw[ofs:raw.index(b"\0", ofs)].decode("latin-1")


class Model:
    def __init__(self, path):
        self.path = path = Path(path)
        self.data = d = path.read_bytes()
        self.h = h = NS(**dict(zip(HEAD, struct.unpack_from(HEAD_FMT, d))))
        self.name = cstr(h.name + b"\0")
        self.bones = [self._bone(h.boneindex + 216 * i) for i in range(h.numbones)]
        self.bonetable = d[h.bonetablebynameindex:h.bonetablebynameindex + h.numbones]
        self.controllers = [NS(**dict(zip(("bone", "type", "start", "end", "rest", "inputfield"),
                                          struct.unpack_from("<iiffii", d, h.bonecontrollerindex + 56 * i))))
                            for i in range(h.numbonecontrollers)]
        self.hitboxsets = []
        for i in range(h.numhitboxsets):
            at = h.hitboxsetindex + 12 * i
            name, n, first = struct.unpack_from("<3i", d, at)
            boxes = [struct.unpack_from("<ii6fi", d, at + first + 68 * k) for k in range(n)]
            self.hitboxsets.append(NS(name=cstr(d, at + name),
                                      boxes=[NS(bone=b[0], group=b[1], min=b[2:5], max=b[5:8]) for b in boxes]))
        self.anims = []
        for i in range(h.numlocalanim):
            at = h.localanimindex + 100 * i
            a = NS(at=at, **dict(zip(ANIM, struct.unpack_from(ANIM_FMT, d, at))))
            a.name = cstr(d, at + a.sznameindex)
            a.movements = [struct.unpack_from("<ii3f3f3f", d, at + a.movementindex + 44 * k) for k in range(a.nummovements)]
            self.anims.append(a)
        self.seqs = []
        for i in range(h.numlocalseq):
            at = h.localseqindex + 212 * i
            s = NS(at=at, **dict(zip(SEQ, struct.unpack_from(SEQ_FMT, d, at))))
            s.label, s.actname = cstr(d, at + s.szlabelindex), cstr(d, at + s.szactivitynameindex)
            s.anims = struct.unpack_from(f"<{s.group0 * s.group1}h", d, at + s.animindexindex)
            s.weights = struct.unpack_from(f"<{h.numbones}f", d, at + s.weightlistindex)
            s.events = [NS(cycle=e[0], event=e[1], type=e[2], options=e[3], name=cstr(d, at + s.eventindex + 80 * k + e[4]))
                        for k, e in ((k, struct.unpack_from("<fii64si", d, at + s.eventindex + 80 * k))
                                     for k in range(s.numevents))]
            self.seqs.append(s)
        self.textures = [cstr(d, h.textureindex + 64 * i + struct.unpack_from("<i", d, h.textureindex + 64 * i)[0])
                         for i in range(h.numtextures)]
        self.cdtextures = [cstr(d, o) for o in struct.unpack_from(f"<{h.numcdtextures}i", d, h.cdtextureindex)]
        self.skins = struct.unpack_from(f"<{h.numskinref * h.numskinfamilies}h", d, h.skinindex)
        self.attachments = []
        for i in range(h.numlocalattachments):
            at = h.localattachmentindex + 92 * i
            v = struct.unpack_from("<iIi12f", d, at)
            self.attachments.append(NS(name=cstr(d, at + v[0]), flags=v[1], bone=v[2], local=v[3:15]))
        self.poseparams = []
        for i in range(h.numlocalposeparameters):
            at = h.localposeparamindex + 20 * i
            v = struct.unpack_from("<ii3f", d, at)
            self.poseparams.append(NS(name=cstr(d, at + v[0]), flags=v[1], start=v[2], end=v[3], loop=v[4]))
        self.surfaceprop = cstr(d, h.surfacepropindex)
        self.bodyparts = []
        for i in range(h.numbodyparts):
            at = h.bodypartindex + 16 * i
            name, n, base, first = struct.unpack_from("<4i", d, at)
            self.bodyparts.append(NS(name=cstr(d, at + name), base=base,
                                     models=[self._model(at + first + 148 * k) for k in range(n)]))
        self._vertices(path.with_suffix(".vvd"))
        self._strips(path.with_suffix(".dx90.vtx"))

    def texture_file(self, slot):
        """The VTF of a skin slot, in the first skin family."""
        root = self.path.parents[len(Path(self.name).parts)]
        return root / "materials" / (self.cdtextures[0] + self.textures[self.skins[slot]] + ".vtf")

    def _bone(self, at):
        v = struct.unpack_from("<i i6i 3f4f3f 3f3f 12f 4f 6i", self.data, at)
        return NS(name=cstr(self.data, at + v[0]), parent=v[1], ctl=v[2:8], pos=v[8:11], quat=v[11:15], rot=v[15:18],
                  posscale=v[18:21], rotscale=v[21:24], posetobone=v[24:36], align=v[36:40], flags=v[40], proctype=v[41],
                  procindex=v[42], physicsbone=v[43], surfaceprop=cstr(self.data, at + v[44]), contents=v[45])

    def _model(self, at):
        v = struct.unpack_from("<64sif9i", self.data, at)
        m = NS(name=cstr(v[0] + b"\0"), type=v[1], radius=v[2], numverts=v[5], vertexindex=v[6], tangentsindex=v[7], meshes=[])
        for k in range(v[3]):
            e = at + v[4] + 116 * k
            w = struct.unpack_from("<9i3fi8i", self.data, e)
            m.meshes.append(NS(material=w[0], back=w[1] + e - at, numverts=w[2], vertexoffset=w[3], meshid=w[8],
                               center=w[9:12], lodverts=w[13:21]))
        return m

    def _vertices(self, path):
        d = path.read_bytes()
        v = struct.unpack_from("<4s3i8i4i", d)
        self.vvd = NS(id=v[0], version=v[1], checksum=v[2], lods=v[3], lodverts=v[4:12], fixups=v[12], fixupstart=v[13],
                      start=v[14], tangents=v[15], size=len(d))
        self.tangents = list(struct.iter_unpack("<4f", d[v[15]:v[15] + 16 * v[4]]))
        self.verts = [NS(weight=x[0:3], bone=x[3:6], numbones=x[6], pos=x[7:10], normal=x[10:13], uv=x[13:15], tangent=t)
                      for x, t in zip(struct.iter_unpack("<3f3bB8f", d[v[14]:v[14] + 48 * v[4]]), self.tangents, strict=True)]

    def _strips(self, path):
        d = path.read_bytes()
        v = struct.unpack_from("<iiHHiiiiii", d)
        self.vtx = NS(version=v[0], cache=v[1], bones_strip=v[2], bones_tri=v[3], bones_vert=v[4], checksum=v[5], lods=v[6],
                      replacement=v[7], parts=[], size=len(d))
        for i in range(v[8]):
            p = v[9] + 8 * i
            n, first = struct.unpack_from("<ii", d, p)
            models = []
            for k in range(n):
                q = p + first + 8 * k
                nlod, lod = struct.unpack_from("<ii", d, q)
                assert nlod == 1
                r = q + lod
                nmesh, mesh, switch = struct.unpack_from("<iif", d, r)
                models.append([self._mesh(d, r + mesh + 9 * j) for j in range(nmesh)])
            self.vtx.parts.append(models)

    @staticmethod
    def _mesh(d, at):
        n, first, flags = struct.unpack_from("<iiB", d, at)
        groups = []
        for i in range(n):
            g = at + first + 25 * i
            nv, v, ni, ix, ns, st, gf = struct.unpack_from("<6iB", d, g)
            strips = []
            for k in range(ns):
                s = g + st + 27 * k
                a = struct.unpack_from("<4ihBii", d, s)
                strips.append(NS(numindices=a[0], indexoffset=a[1], numverts=a[2], vertoffset=a[3], numbones=a[4], flags=a[5],
                                 states=[struct.unpack_from("<ii", d, s + a[7] + 8 * j) for j in range(a[6])]))
            groups.append(NS(flags=gf, strips=strips, indices=struct.unpack_from(f"<{ni}H", d, g + ix),
                             verts=[NS(weightindex=w[0:3], numbones=w[3], orig=w[4], bone=w[5:8])
                                    for w in struct.iter_unpack("<4BH3b", d[g + v:g + v + 9 * nv])]))
        return NS(flags=flags, groups=groups)


def anim_channels(model, anim):
    """{bone: (flags, [offset of the run data in the file or None] * 6 in the order x y z xr yr zr)}"""
    d, pos, out = model.data, anim.at + anim.animindex, {}
    while True:
        bone, flags, nxt = struct.unpack_from("<BBh", d, pos)
        if bone == 255:
            return out
        p, row = pos + 4, [None] * 6
        if flags & 0x20:
            row = struct.unpack_from("<Q", d, p)[0]
        else:
            for bit, base in ((8, 3), (4, 0)):
                if flags & bit:
                    for k, o in enumerate(struct.unpack_from("<3h", d, p)):
                        row[base + k] = p + o if o > 0 else None
                    p += 6
        out[bone] = (flags, row)
        if not nxt:
            return out
        pos += nxt


def read_vtf_size(path):
    with open(path, "rb") as f:
        return struct.unpack_from("<2H", f.read(20), 16)


def read_vtf(path):
    """(width, height, flags, frames as RGB(A) bytes of the full-size level, level sizes) of an uncompressed VTF 7.2."""
    d = Path(path).read_bytes()
    magic, _, minor, head, w, h, flags, frames = struct.unpack_from("<4s3I2HIH", d)
    fmt, mips = struct.unpack_from("<iB", d, 52)
    assert magic == b"VTF\0" and minor == 2 and fmt in (3, 12)
    ch, sizes = (4 if fmt == 12 else 3), [(max(w >> i, 1), max(h >> i, 1)) for i in range(mips)]
    skip = head + sum(a * b * ch * frames for a, b in sizes[1:])
    assert len(d) == skip + w * h * ch * frames
    out = []
    for f in range(frames):
        px = bytearray(d[skip + f * w * h * ch:skip + (f + 1) * w * h * ch])
        px[0::ch], px[2::ch] = px[2::ch], px[0::ch]
        out.append(bytes(px))
    return w, h, flags, out, sizes
