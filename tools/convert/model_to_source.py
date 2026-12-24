"""Convert GoldSrc studio models (MDL v10) to Source models (MDL v48, VVD v4, VTX v7) with their materials.

  python -I model_to_source.py <retail rewolf folder> <output mod folder> [name filter] [--no-shader]

Nothing is recompiled. Source stores animation in the same run-length encoding as GoldSrc, so the original animation
bytes, bone values and scales are copied. Bones, sequences, events, hitboxes, attachments, body groups and skins keep
their order and numbers. Chrome and flat-shaded textures use this project's shader GunmanModel; --no-shader writes Valve's
shaders instead, for a game without game_shader_dx9.dll. Reasons, additions and limits: MODEL_PORTING.md.
"""
import math
import re
import struct
import sys
import zlib
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import goldsrc_studio as gs
import vtf

LOOPING, DELTA, AUTOPLAY, POST, HIDDEN = 0x1, 0x4, 0x8, 0x10, 0x400
ANIM_POS, ANIM_ROT, ANIM_DELTA, ANIM_RAWROT2 = 0x04, 0x08, 0x10, 0x20
BONE_USED = 0x40000 | 0x400 | 0x200 | 0x100     # bone merge, vertices, attachments, hitboxes
MAX_STRIP_BONES = 53                            # studiomdl's limit for DirectX 9
EXTRA_BONE = "gm_unused"                        # second bone of models that have one
CONTROLLER_STEP = 15.0                          # degrees between the poses of a controller
BLENDS = ("blend0", "blend1")
MOUTH = "mouth"                                 # the name Source's client looks for
# Half-Life's activity numbers (activity.h), in order. Source's game code looks activities up by name.
ACTIVITIES = """ACT_RESET ACT_IDLE ACT_GUARD ACT_WALK ACT_RUN ACT_FLY ACT_SWIM ACT_HOP ACT_LEAP ACT_FALL ACT_LAND
ACT_STRAFE_LEFT ACT_STRAFE_RIGHT ACT_ROLL_LEFT ACT_ROLL_RIGHT ACT_TURN_LEFT ACT_TURN_RIGHT ACT_CROUCH ACT_CROUCHIDLE
ACT_STAND ACT_USE ACT_SIGNAL1 ACT_SIGNAL2 ACT_SIGNAL3 ACT_TWITCH ACT_COWER ACT_SMALL_FLINCH ACT_BIG_FLINCH
ACT_RANGE_ATTACK1 ACT_RANGE_ATTACK2 ACT_MELEE_ATTACK1 ACT_MELEE_ATTACK2 ACT_RELOAD ACT_ARM ACT_DISARM ACT_EAT
ACT_DIESIMPLE ACT_DIEBACKWARD ACT_DIEFORWARD ACT_DIEVIOLENT ACT_BARNACLE_HIT ACT_BARNACLE_PULL ACT_BARNACLE_CHOMP
ACT_BARNACLE_CHEW ACT_SLEEP ACT_INSPECT_FLOOR ACT_INSPECT_WALL ACT_IDLE_ANGRY ACT_WALK_HURT ACT_RUN_HURT ACT_HOVER
ACT_GLIDE ACT_FLY_LEFT ACT_FLY_RIGHT ACT_DETECT_SCENT ACT_SNIFF ACT_BITE ACT_THREAT_DISPLAY ACT_FEAR_DISPLAY ACT_EXCITED
ACT_SPECIAL_ATTACK1 ACT_SPECIAL_ATTACK2 ACT_COMBAT_IDLE ACT_WALK_SCARED ACT_RUN_SCARED ACT_VICTORY_DANCE ACT_DIE_HEADSHOT
ACT_DIE_CHESTSHOT ACT_DIE_GUTSHOT ACT_DIE_BACKSHOT ACT_FLINCH_HEAD ACT_FLINCH_CHEST ACT_FLINCH_STOMACH ACT_FLINCH_LEFTARM
ACT_FLINCH_RIGHTARM ACT_FLINCH_LEFTLEG ACT_FLINCH_RIGHTLEG""".split()


class Blob:
    """A growing file image. Strings go to the end; each use is patched with an offset from its own structure."""

    def __init__(self):
        self.data, self.uses = bytearray(), []

    def __len__(self):
        return len(self.data)

    def align(self, n=4):
        self.data += bytes(-len(self.data) % n)
        return len(self.data)

    def add(self, fmt, *values):
        at = len(self.data)
        self.data += struct.pack(fmt, *values)
        return at

    def put(self, at, fmt, *values):
        struct.pack_into(fmt, self.data, at, *values)

    def string(self, field, base, text):
        self.uses.append((field, base, text))

    def finish(self):
        where = {}
        for field, base, text in self.uses:
            if text not in where:
                where[text] = len(self.data)
                self.data += text.encode("latin-1") + b"\0"
            self.put(field, "<i", where[text] - base)
        self.align()


# --- animation ----------------------------------------------------------------------------------------------------------
def encode_channel(values):
    """Run-length encode values; a run holds at most 255 frames and its last value repeats."""
    out, i = bytearray(), 0
    while i < len(values):
        run = values[i:i + 255]
        while len(run) > 1 and run[-1] == run[-2]:
            run = run[:-1]
        total = len(run)
        while total < 255 and i + total < len(values) and values[i + total] == run[-1]:
            total += 1
        out += struct.pack(f"<BB{len(run)}h", len(run), total, *run)
        i += total
    return bytes(out)


def source_channel(raw, numframes):
    """Source treats a first run of one value for one frame as constant; GoldSrc does not. Encode those again."""
    if raw is not None and raw[0] == 1 and raw[1] == 1 and numframes > 1:
        raw = encode_channel(gs.Studio.channel_values(raw, numframes))
        if raw[:2] == b"\1\1":
            raise ValueError("a first run of one frame cannot be avoided")
    return raw


def anim_block(rows, numframes):
    """One animation: a linked list of bones, each with offsets to its rotation and position channels."""
    entries = []
    for bone, row in enumerate(rows):
        row = [source_channel(r, numframes) for r in row]
        parts = [(ANIM_ROT, row[3:]), (ANIM_POS, row[:3])]
        parts = [(flag, chans) for flag, chans in parts if any(c is not None for c in chans)]
        if not parts:
            continue
        body, data = bytearray(), bytearray()
        for n, (_, chans) in enumerate(parts):
            for c in chans:
                body += struct.pack("<h", 0 if c is None else 6 * (len(parts) - n) + len(data))
                data += c or b""
        entries.append((bone, sum(f for f, _ in parts), bytes(body + data)))
    return link_bones(entries)


def link_bones(entries):
    out = bytearray()
    for i, (bone, flags, body) in enumerate(entries):
        size = 4 + len(body)
        out += struct.pack("<BBh", bone, flags, size if i + 1 < len(entries) else 0) + body
    return bytes(out) or b"\xff\0\0\0"          # bone 255: nothing is animated


def quaternion64(q):
    x, y, z = (min(2097151, max(0, int(v * 1048576.5 + 1048576.5))) for v in q[:3])
    return struct.pack("<Q", x | y << 21 | z << 42 | (q[3] < 0) << 63)


def multiply(p, q):
    return (p[3] * q[0] + p[0] * q[3] + p[1] * q[2] - p[2] * q[1], p[3] * q[1] - p[0] * q[2] + p[1] * q[3] + p[2] * q[0],
            p[3] * q[2] + p[0] * q[1] - p[1] * q[0] + p[2] * q[3], p[3] * q[3] - p[0] * q[0] - p[1] * q[1] - p[2] * q[2])


# --- the converter --------------------------------------------------------------------------------------------------------
class Converter:
    def __init__(self, src, rel, out, shader=True):
        self.src, self.out, self.shader = gs.Studio(src), Path(out), shader
        self.rel = rel.replace("\\", "/").lower()               # "models/foo.mdl"
        self.notes = []
        if not self.src.bones:                  # null.mdl, the original's invisible model. Valve's compiler never writes this.
            self.src.bones = [gs.NS(name="root", parent=-1, ctl=(-1,) * 6, value=(0.0,) * 6, scale=(0.0,) * 6)]
            self.src.anim_channels = lambda sequence, blend: [[None] * 6]
            self.notes.append("has no bones, one was added")
        elif len(self.src.bones) == 1:          # Source stores no weights for these, and the glow shell's normal is in them
            bones, channels = self.src.bones, self.src.anim_channels
            self.src.bones = bones + [gs.NS(name=EXTRA_BONE, parent=0, ctl=(-1,) * 6, value=(0.0,) * 6, scale=(0.0,) * 6)]
            self.src.anim_channels = lambda sequence, blend: channels(sequence, blend, 1) + [[None] * 6]

    def run(self):
        src = self.src
        self.checksum = struct.unpack("<i", struct.pack("<I", zlib.crc32(b"".join(p.read_bytes() for p in src.files))))[0]
        self.canvases()
        self.textures()
        self.meshes()
        base = self.out / self.rel
        base.parent.mkdir(parents=True, exist_ok=True)
        base.write_bytes(self.mdl())
        base.with_suffix(".vvd").write_bytes(self.vvd())
        base.with_suffix(".dx90.vtx").write_bytes(self.vtx())
        return self.notes

    # --- textures and materials --------------------------------------------------------------------------------
    def canvases(self):
        """Power-of-two sizes. Textures that share a skin slot share one, as they share texture coordinates."""
        src = self.src
        self.canvas = [(vtf.next_pow2(t.width), vtf.next_pow2(t.height)) for t in src.textures]
        changed = True
        while changed:
            changed = False
            for slot in range(src.numskinref):
                group = {src.skins[f * src.numskinref + slot] for f in range(src.numfamilies)}
                size = tuple(max(self.canvas[i][k] for i in group) for k in (0, 1))
                for i in group:
                    if self.canvas[i] != size:
                        self.canvas[i], changed = size, True

    def textures(self):
        folder = re.sub(r"\.mdl$", "", self.rel)
        self.cd, self.texnames = folder + "/", []
        for t, (cw, ch) in zip(self.src.textures, self.canvas):
            stem = re.sub(r"\.bmp$", "", t.name.lower())
            name = base = re.sub(r"[^a-z0-9_\-+.]", "_", stem)
            while name in self.texnames:
                name = f"{base}_{len(self.texnames)}"
            self.texnames.append(name)
            colors = [t.palette[3 * k:3 * k + 3] for k in range(256)]
            rows = []
            for y in range(t.height):
                row = b"".join(colors[v] for v in t.pixels[y * t.width:(y + 1) * t.width])
                rows.append(row + row[-3:] * (cw - t.width))
            rows += [rows[-1]] * (ch - t.height)
            path = self.out / "materials" / folder / name
            vtf.write(path.with_name(name + ".vtf"), cw, ch, [b"".join(rows)])
            note = "".join(f"// GoldSrc: {what}\n" for bit, what in ((gs.CHROME, "chrome"), (gs.FLATSHADE, "flat shaded"),
                                                                     (gs.FULLBRIGHT, "full bright")) if t.flags & bit)
            # The original draws models in render mode 5 without lighting: texture times renderamt, added.
            for suffix, shader, extra in (("", "VertexLitGeneric", ""), ("_add", "UnlitGeneric", '\t"$additive" "1"\n')):
                chrome, flat = t.flags & gs.CHROME, t.flags & gs.FLATSHADE and not suffix
                if self.shader and (chrome or flat):
                    shader = "GunmanModel"
                    extra += '\t"$chrome" "1"\n' * bool(chrome) + '\t"$flatshade" "1"\n' * bool(flat)
                path.with_name(name + suffix + ".vmt").write_text(
                    f'{note}"{shader}"\n{{\n\t"$basetexture" "{folder}/{name}"\n\t"$model" "1"\n{extra}}}\n', newline="\n")

        self.shells = {}                        # size: name. hw.dll 100737BB
        for size in dict.fromkeys((t.width, t.height) for t in self.src.textures):
            self.shells[size] = name = "gunman_shell_%dx%d" % size
            (self.out / "materials" / folder / (name + ".vmt")).write_text(
                f'// GoldSrc: glow shell, render effect 19\n"GunmanModel"\n{{\n\t"$basetexture" "models/gunman_glowshell"\n\t"$model" "1"\n'
                f'\t"$glowshell" "1"\n\t"$shellwidth" "{size[0]}"\n\t"$shellheight" "{size[1]}"\n}}\n', newline="\n")

    # --- geometry ------------------------------------------------------------------------------------------------
    def meshes(self):
        """Build the vertex list, and for each mesh its vertices and triangles.

        Positions and normals stay relative to their bone, as in the original: the reference pose of the written model
        has every bone at zero. The GunmanModel shader needs that, as it finds a bone's origin in the bone's matrix."""
        src = self.src
        self.vertices, self.models = [], []
        chrome_pose = None
        for part in src.bodyparts:
            for m in part.models:
                first, meshes = len(self.vertices), []
                for mesh in m.meshes:
                    tex = src.skins[mesh.skinref] if src.skins else 0
                    chrome = src.textures[tex].flags & gs.CHROME
                    if chrome and chrome_pose is None:
                        chrome_pose = self.first_pose()
                    cw, ch = self.canvas[tex]
                    seen, start, tris = {}, len(self.vertices), []
                    for tri in mesh.tris:
                        for corner in tri:
                            v, n, s, t = corner
                            if corner in seen:
                                continue
                            seen[corner] = len(seen)
                            bone = m.vertbone[v]
                            if m.normbone[n] != bone:
                                raise ValueError("vertex and normal use different bones")
                            if chrome and self.shader:
                                uv = octahedral(m.norms[n])     # the exact normal; Source rounds the ordinary one
                            else:
                                s, t = self.chrome_uv(chrome_pose[bone], m.norms[n]) if chrome else (s, t)
                                uv = s / cw, t / ch
                            self.vertices.append((bone, m.verts[v], m.norms[n], uv, m.norms[m.firstnorm[v]]))
                        # The original draws clockwise triangles as front faces, and so does Source: same order.
                        tris.append(tuple(seen[c] for c in tri))
                    meshes.append((mesh, start, len(seen), tris))
                self.models.append((m, first, len(self.vertices) - first, meshes))

    def first_pose(self):
        """Bone matrices of the first frame of sequence 0."""
        src = self.src
        rows = src.anim_channels(src.sequences[0], 0)
        out = []
        for b, row in zip(src.bones, rows):
            v = [b.value[k] + (src.channel_values(r, 1)[0] * b.scale[k] if r else 0.0) for k, r in enumerate(row)]
            m = gs.quaternion_matrix(gs.angle_quaternion(v[3:]), v[:3])
            out.append(m if b.parent < 0 else gs.concat(out[b.parent], m))
        return out

    def chrome_uv(self, bone, normal):
        """The original's chrome coordinates, frozen for one eye position: the player's own eye for v_ models, and
        otherwise a viewer in front. For --no-shader; the GunmanModel shader computes them from the view."""
        n = gs.rotate(bone, normal)
        if Path(self.rel).name.startswith("v_"):
            look, right = [bone[i][3] for i in range(3)], (0.0, -1.0, 0.0)
            size = math.sqrt(sum(v * v for v in look))
            look = [v / size for v in look] if size > 0.01 else (1.0, 0.0, 0.0)
        else:
            look, right = (-1.0, 0.0, 0.0), (0.0, 1.0, 0.0)
        up = normalize(cross(look, right))
        side = normalize(cross(look, up))
        return tuple((sum(a * b for a, b in zip(n, axis)) + 1.0) * 32.0 for axis in (side, up))

    def vvd(self):
        n = len(self.vertices)
        out = [struct.pack("<4s3i8i4i", b"IDSV", 4, self.checksum, 1, *[n] * 8, 0, 64, 64, 64 + 48 * n)]
        for b, p, nrm, uv, first in self.vertices:
            # Three weights for the same bone: any three that add up to 1 are right. They carry the glow shell's normal.
            w = [round((v + 1.0) * 8191.0) for v in octahedral(first)]
            out.append(struct.pack("<3f4B8f", w[0] / 32768, w[1] / 32768, (32768 - w[0] - w[1]) / 32768, b, b, b, 3, *p, *nrm, *uv))
        for _, _, nrm, _, _ in self.vertices:   # tangents: any right angle to the normal, no material uses them
            axis = (0.0, 0.0, 1.0) if abs(nrm[2]) < 0.9 else (1.0, 0.0, 0.0)
            out.append(struct.pack("<4f", *normalize(cross(axis, nrm)), 1.0))
        return b"".join(out)

    def strips(self, start, tris):
        """Split triangles so that no strip needs more bones than the hardware takes: [(bones, vertices, indices)]."""
        out, bones, verts, idx = [], {}, {}, []
        for tri in tris:
            need = {self.vertices[start + v][0] for v in tri}
            if len(need - set(bones)) + len(bones) > MAX_STRIP_BONES:
                out.append((bones, verts, idx))
                bones, verts, idx = {}, {}, []
            for v in tri:
                b = self.vertices[start + v][0]
                bones.setdefault(b, len(bones))
                idx.append(verts.setdefault(v, len(verts)))
        return out + [(bones, verts, idx)] if tris else out

    def vtx(self):
        b, at = Blob(), {}
        b.add("<iiHHiiiiii", 7, 24, MAX_STRIP_BONES, 9, 3, self.checksum, 1, 0, len(self.src.bodyparts), 36)
        parts = [b.add("<ii", len(p.models), 0) for p in self.src.bodyparts]
        models, k = [], 0
        for p, part in zip(parts, self.src.bodyparts):
            b.put(p + 4, "<i", len(b) - p)
            models += [b.add("<ii", 1, 0) for _ in part.models]
        groups = []
        for model, (_, _, _, meshes) in zip(models, self.models):
            lod = b.add("<iif", len(meshes), 12, 0.0)
            b.put(model + 4, "<i", lod - model)
            groups += [(b.add("<iiB", 0, 0, 0), start, tris) for _, start, _, tris in meshes]
        for mesh, start, tris in groups:
            strips = self.strips(start, tris)
            if not strips:
                continue
            group = len(b)
            b.put(mesh, "<ii", 1, group - mesh)
            nverts, nidx = sum(len(s[1]) for s in strips), sum(len(s[2]) for s in strips)
            if max(nverts, nidx) > 65535:
                raise ValueError("mesh too large")
            b.add("<6iB", nverts, 0, nidx, 0, len(strips), 25, 2)
            heads, v0, i0 = [], 0, 0
            for bones, verts, idx in strips:
                heads.append(b.add("<4ihBii", len(idx), i0, len(verts), v0, 3, 1, len(bones), 0))
                v0, i0 = v0 + len(verts), i0 + len(idx)
            for head, (bones, _, _) in zip(heads, strips):
                b.put(head + 23, "<i", len(b) - head)
                for bone, slot in bones.items():
                    b.add("<ii", slot, bone)
            b.put(group + 4, "<i", len(b) - group)
            for bones, verts, _ in strips:
                for v in verts:
                    b.add("<4BH3b", 0, 1, 2, 3, v, *[bones[self.vertices[start + v][0]]] * 3)
            b.put(group + 12, "<i", len(b) - group)
            v0 = 0
            for _, verts, idx in strips:
                b.data += struct.pack(f"<{len(idx)}H", *(v0 + i for i in idx))
                v0 += len(verts)
        b.put(24 + 0, "<i", len(b))             # empty material replacement list
        b.add("<ii", 0, 8)
        return bytes(b.data)

    # --- controllers ----------------------------------------------------------------------------------------------
    def controller_poses(self):
        """Bone controllers as pose parameters: [(name, start, end, loop, [(post, [(bone, quaternion per pose)])])].

        GoldSrc adds the value to one Euler angle. Turning about z then multiplies from the left and about x from the
        right, which a delta sequence does exactly. About y it is exact while x does not change."""
        src, out = self.src, []
        for index in sorted({c.index for c in src.controllers}):
            own = [c for c in src.controllers if c.index == index]
            ends = {(c.start, c.start + 360.0 if c.type & gs.RLOOP else c.end) for c in own}
            if len(ends) > 1 or len({c.type & gs.RLOOP for c in own}) > 1:
                raise ValueError(f"controller {index}: bones with different ranges")
            (start, end), loop = ends.pop(), 360.0 if own[0].type & gs.RLOOP else 0.0
            count = max(2, math.ceil(abs(end - start) / CONTROLLER_STEP) + 1)
            groups = {}
            for c in own:
                axis = c.type & gs.TYPES
                if axis not in (gs.XR, gs.YR, gs.ZR):
                    raise ValueError(f"controller {index}: only rotations are supported")
                turn = (gs.XR, gs.YR, gs.ZR).index(axis)
                fix = (0.0, 0.0, 0.0, 1.0)
                if axis == gs.YR:
                    fix = gs.angle_quaternion((self.constant_x(c.bone), 0.0, 0.0))
                quats = []
                for i in range(count):
                    a = [0.0, 0.0, 0.0]
                    a[turn] = math.radians(start + (end - start) * i / (count - 1))
                    q = gs.angle_quaternion(a)
                    quats.append(multiply(multiply((-fix[0], -fix[1], -fix[2], fix[3]), q), fix))
                groups.setdefault(axis != gs.ZR, []).append((c.bone, quats))
            out.append((MOUTH if index == 4 else f"controller{index}", start, end, loop, sorted(groups.items())))
        return out

    def constant_x(self, bone):
        src, seen = self.src, set()
        for s in src.sequences:
            for blend in range(s.numblends):
                raw = src.anim_channels(s, blend)[bone][3]
                seen |= set(src.channel_values(raw, s.numframes)) if raw else {0}
        if len(seen) > 1:
            self.notes.append(f"y controller on {src.bones[bone].name}: x turns by {len(seen)} different values, inexact")
        return src.bones[bone].value[3] + (min(seen, default=0)) * src.bones[bone].scale[3]

    # --- the model file ----------------------------------------------------------------------------------------------
    def mdl(self):
        src, b = self.src, Blob()
        h = {}
        b.data += bytes(408 + 256)
        # bones
        h["bones"] = len(src.bones), len(b)
        for i, bone in enumerate(src.bones):
            at = len(b)
            b.add("<i i6i 3f4f3f 3f3f 12f 4f 6i 32x", 0, bone.parent, *[-1] * 6, *bone.value[:3],
                  *gs.angle_quaternion(bone.value[3:]), *bone.value[3:], *bone.scale, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, *[0.0] * 4,
                  BONE_USED, 0, 0, 0, 0, 1)
            b.string(at, at, bone.name)
            b.string(at + 176 + 0, at, "default")
        h["attachments"] = len(src.attachments), len(b)
        for i, a in enumerate(src.attachments):
            at = b.add("<iIi12f32x", 0, 0, a.bone, 1, 0, 0, a.org[0], 0, 1, 0, a.org[1], 0, 0, 1, a.org[2])
            b.string(at, at, a.name or str(i))
        h["hitboxsets"] = 1, len(b)
        at = b.add("<3i", 0, len(src.hitboxes), 12)
        b.string(at, at, "default")
        empty = []
        for box in src.hitboxes:
            empty.append(b.add("<ii6fi32x", box.bone, box.group, *box.min, *box.max, 0))
        h["bonetable"] = len(b)
        b.data += bytes(sorted(range(len(src.bones)), key=lambda i: src.bones[i].name.lower()))
        b.align()
        self.sequences(b, h)
        self.bodyparts(b, h)
        h["poseparams"] = len(self.params), len(b)
        for name, start, end, loop in self.params:
            at = b.add("<ii3f", 0, 0, start, end, loop)
            b.string(at, at, name)
        # Every texture appears twice: lit, and additive for render mode 5. The additive skins follow the original ones. After
        # them the same number of skins for the glow shell, which depends on the size of the texture it covers.
        n = len(src.textures)
        h["textures"] = 2 * n + len(self.shells), len(b)
        for suffix in ("", "_add"):
            for name in self.texnames:
                at = b.add("<i60x", 0)
                b.string(at, at, name + suffix)
        for name in self.shells.values():
            at = b.add("<i60x", 0)
            b.string(at, at, name)
        shell = [2 * n + list(self.shells).index((t.width, t.height)) for t in src.textures]
        h["cd"] = 1, b.add("<i", 0)
        b.string(h["cd"][1], 0, self.cd)
        h["skins"] = src.numskinref, 3 * src.numfamilies if src.skins else 0, len(b)
        b.data += struct.pack(f"<{3 * len(src.skins)}h", *src.skins, *(v + n for v in src.skins), *(shell[v] for v in src.skins))
        b.align()
        self.header(b, h)
        b.finish()
        b.put(76, "<i", len(b))
        return bytes(b.data)

    def header(self, b, h):
        src, end = self.src, len(b)
        hull = src.min + src.max
        if not any(hull):
            hull = src.sequences[0].bbmin + src.sequences[0].bbmax
        centre = [(hull[i] + hull[3 + i]) / 2 for i in range(3)]
        name = self.rel.removeprefix("models/").encode("latin-1")
        b.put(0, "<4sii64si", b"IDST", 48, self.checksum, name, 0)
        b.put(80, "<18f", *src.eyeposition, *centre, *hull, *src.bbmin, *src.bbmax)
        ints = [0, *h["bones"], 0, end, *h["hitboxsets"], *h["anims"], *h["seqs"], 0, 0, *h["textures"], *h["cd"],
                *h["skins"], *h["bodyparts"], *h["attachments"], src.numtransitions, h["nodes"], h["nodenames"],
                0, end, 0, end, 0, end, 0, end, 0, end, *h["poseparams"], 0, end, 0, 0, end]
        b.put(152, "<44i", *ints)
        b.string(152 + 4 * 39, 0, "default")
        b.put(328, "<f11i", 0.0, 1, 0, end, 0, 0, 0, end, 0, h["bonetable"], 0, 0)
        b.string(328 + 4 * 5, 0, "")
        b.put(376, "<4b3ifiii", 0, 0, 0, 0, 0, 0, end, 0.0, 0, 408, 0)
        b.string(408 + 20, 408, self.rel.removeprefix("models/"))

    def sequences(self, b, h):
        src = self.src
        self.params = []
        for k in range(2):
            if any(s.numblends > 1 + 2 * k for s in src.sequences):
                self.params.append((BLENDS[k], 0.0, 1.0, 0.0))
        extra = self.controller_poses()
        first = len(self.params)
        for name, start, end, loop, _ in extra:
            # Source puts an unset parameter in the middle unless zero lies inside its range.
            self.params.append((name, -0.001 if start == 0 and end > 0 and not loop else start, end, loop))

        anims, seqs = [], []                    # (name, fps, flags, frames, movement, data), (fields)
        for s in src.sequences:
            blends = 4 if s.numblends >= 4 else 2 if s.numblends >= 2 else 1
            own = []
            for blend in range(blends):
                rows = src.anim_channels(s, blend)
                for axis in range(3):
                    if s.motiontype & gs.AXES[axis]:            # the original forces this position to zero
                        bone = src.bones[s.motionbone]
                        steps = round(-bone.value[axis] / bone.scale[axis])
                        rows[s.motionbone][axis] = encode_channel([steps] * s.numframes)
                own.append(len(anims))
                anims.append((f"@{s.label}" + (f"_{blend}" if blend else ""), s.fps, s.flags & gs.LOOPING, s.numframes,
                              s.linear, anim_block(rows, s.numframes)))
            params = 0 if blends > 1 else -1, 1 if blends > 2 else -1
            seqs.append((s.label, s, s.flags & gs.LOOPING, own, params, 0.0, 1.0, None))
        for k, (name, start, end, _, groups) in enumerate(extra):
            for post, bones in groups:
                own = []
                for i in range(len(bones[0][1])):
                    data = link_bones([(bone, ANIM_RAWROT2 | ANIM_DELTA, quaternion64(q[i])) for bone, q in sorted(bones)])
                    own.append(len(anims))
                    anims.append((f"@gm_{name}_{i}", 30.0, DELTA, 1, (0.0, 0.0, 0.0), data))
                seqs.append((f"gm_{name}" + ("_post" if post and len(groups) > 1 else ""), None,
                             DELTA | AUTOPLAY | HIDDEN | (POST if post else 0), own, (first + k, -1), start, end,
                             {bone for bone, _ in bones}))

        h["anims"] = len(anims), b.align()
        b.data += bytes(100 * len(anims))
        for i, (name, fps, flags, frames, linear, data) in enumerate(anims):
            at, move = h["anims"][1] + 100 * i, 0
            if any(linear):
                size = math.sqrt(sum(v * v for v in linear))
                move = b.align()
                b.add("<ii3f3f3f", max(frames - 1, 1), 0, size, size, 0.0,
                      *(v / size for v in linear), *linear)
            start = b.align()
            b.data += data
            b.put(at, "<iifiiii24xii40x", -at, 0, fps, flags, frames, 1 if move else 0, move - at if move else 0, 0, start - at)
            b.string(at + 4, at, name)

        h["seqs"] = len(seqs), b.align()
        b.data += bytes(212 * len(seqs))
        ones = b.add(f"<{len(src.bones)}f", *[1.0] * len(src.bones))
        for i, (label, s, flags, own, params, pstart, pend, bones) in enumerate(seqs):
            at = h["seqs"][1] + 212 * i
            weights = ones
            if bones is not None:
                weights = b.add(f"<{len(src.bones)}f", *(float(k in bones) for k in range(len(src.bones))))
            index = b.add(f"<{len(own)}h", *own)
            b.align()
            events = len(b)
            for e in s.events if s else ():
                ev = b.add("<fii64si", e.frame / (s.numframes - 1) if s.numframes > 1 else 0.0, e.event, e.type, e.options, 0)
                b.string(ev + 76, ev, "")
            box = s.bbmin + s.bbmax if s else (0.0,) * 6
            size = (len(own), 1) if len(own) != 4 or not s else (2, 2)
            act = ACTIVITIES[s.activity] if s and 0 < s.activity < len(ACTIVITIES) else ""
            if s and s.activity and not act:
                self.notes.append(f"{label}: activity {s.activity} has no name")
            used = [p >= 0 for p in params]
            b.put(at, "<8i6f7i4fi2f3i3f3i9i", -at, 0, 0, flags, s.activity if act else -1, s.actweight if act else 0,
                  len(s.events) if s else 0, events - at, *box, len(own), index - at, 0, *size, *params,
                  *(pstart if u else 0.0 for u in used), *(pend if u else 0.0 for u in used), 0, 0.2, 0.2,
                  s.entrynode if s else 0, s.exitnode if s else 0, s.nodeflags if s else 0, 0.0, 0.0, 0.0,
                  s.nextseq if s else 0, 0, 0, 0, events - at, weights - at, 0, 0, events - at, events - at, 0, 0)
            b.string(at + 4, at, label)
            b.string(at + 8, at, act)
        h["nodenames"] = b.align()
        for k in range(src.numtransitions):
            f = b.add("<i", 0)
            b.string(f, 0, str(k + 1))
        h["nodes"] = len(b)
        b.data += src.transitions
        b.align()

    def bodyparts(self, b, h):
        bind = gs.bind_pose(self.src.bones)
        src = self.src
        h["bodyparts"] = len(src.bodyparts), len(b)
        parts = [b.add("<4i", 0, len(p.models), p.base, 0) for p in src.bodyparts]
        k, meshid, ends = 0, 0, []
        for at, part in zip(parts, src.bodyparts):
            b.string(at, at, part.name)
            b.put(at + 12, "<i", len(b) - at)
            ends += [(b.add("<148x"), m) for m in part.models]
        for (at, m), (_, first, count, meshes) in zip(ends, self.models):
            mesh_at = len(b)
            b.put(at, "<64sif9i", m.name.encode("latin-1"), m.type, m.radius, len(meshes), mesh_at - at, count, 48 * first,
                  16 * first, 0, 0, 0, 0)
            for mesh, start, n, _ in meshes:
                e = len(b)
                pts = [gs.transform(bind[v[0]], v[1]) for v in self.vertices[start:start + n]] or [(0.0, 0.0, 0.0)]
                b.add("<9i3fi8i32x", mesh.skinref, at - e, n, start - first, 0, 0, 0, 0, meshid,
                      *(sum(p[i] for p in pts) / len(pts) for i in range(3)), 0, *[n] * 8)
                meshid += 1


def cross(a, b):
    return a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]


def normalize(v):
    size = math.sqrt(sum(x * x for x in v)) or 1.0
    return tuple(x / size for x in v)


def octahedral(n):
    """A direction as two numbers from -1 to 1. Undone in gunman_model_vs20.fxc."""
    size = sum(abs(v) for v in n)
    x, y, z = (v / size for v in n) if size > 1e-6 else (0.0, 0.0, 1.0)
    return (x, y) if z >= 0 else (math.copysign(1.0 - abs(y), x), math.copysign(1.0 - abs(x), y))


def models_in(game):
    """The models of a game folder. Files with only textures (nameT.mdl) belong to another model."""
    for p in sorted(Path(game).glob("models/**/*.[mM][dD][lL]")):
        if struct.unpack_from("<i", p.read_bytes(), 164)[0]:
            yield p, p.relative_to(game).as_posix()


def glow_shell(retail, out):
    """The texture of render effect 19. Not the sprite's own: the original repeats this texture, sprites are clamped."""
    s = gs.Sprite(Path(retail) / "sprites" / "shellchrome.spr")
    f = s.frames[0]
    path = Path(out) / "materials" / "models" / "gunman_glowshell.vtf"
    path.parent.mkdir(parents=True, exist_ok=True)
    vtf.write(path, f.width, f.height, [b"".join(s.palette[3 * v:3 * v + 3] for v in f.pixels)])


def convert(job):
    path, rel, out, shader = job
    try:
        return rel, Converter(path, rel, out, shader).run(), None
    except Exception as e:                      # reported and counted by main
        return rel, [], f"{type(e).__name__}: {e}"


def main():
    args = [a for a in sys.argv[1:] if a != "--no-shader"]
    if len(args) not in (2, 3):
        sys.exit(__doc__)
    want = args[2].lower() if len(args) == 3 else ""
    jobs = [(p, rel, args[1], "--no-shader" not in sys.argv) for p, rel in models_in(args[0]) if want in rel.lower()]
    failed = 0
    if "--no-shader" not in sys.argv:
        glow_shell(args[0], args[1])
    with ProcessPoolExecutor() as pool:
        for rel, notes, error in pool.map(convert, jobs):
            for n in notes:
                print(f"{rel}: {n}")
            if error:
                failed += 1
                print(f"FAILED {rel}: {error}")
    print(f"{len(jobs) - failed} of {len(jobs)} models converted")
    sys.exit(1 if failed or not jobs else 0)


if __name__ == "__main__":
    main()
