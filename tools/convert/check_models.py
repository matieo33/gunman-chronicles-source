"""Compare every converted model and sprite with the original files.

  python -I check_models.py <retail rewolf folder> <converted mod folder> [SDK Base bin folder] [-v] [--no-shader]

Everything is read back from disk with source_studio.py, which shares no code with the converters. With the bin folder
(for tier0.dll) bone poses are compared too, through Valve's own bone code; build_pose_check.ps1 builds that part first,
after build_game.ps1 has made its change.
-v lists every model in the pose table instead of the worst ones. --no-shader: the files were converted with that option.
What the GunmanModel shader draws is compared by check_shader.py.
"""
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from collections import Counter
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import goldsrc_studio as gs
import source_studio as ss
from model_to_source import ACTIVITIES, Converter, models_in
from sprite_to_source import sprites_in

SHADER = "--no-shader" not in sys.argv
KINDS = ("whole frames", "between frames", "between blends", "controllers", "all together")


class Check:
    """Collects failures, counts of what was compared, and the largest rounding differences."""

    def __init__(self):
        self.errors, self.count, self.worst = [], Counter(), {}

    def same(self, what, got, want):
        if got != want:
            self.errors.append(f"{what}: {str(got)[:80]} instead of {str(want)[:80]}")

    def near(self, what, got, want, limit):
        d = max((abs(a - b) for a, b in zip(got, want, strict=True)), default=0.0)
        self.worst[what] = max(self.worst.get(what, 0.0), d)
        if not d <= limit:
            self.errors.append(f"{what}: off by {d}")


def read_vmt(path):
    """(shader, {key: value}) in lower case, without comments."""
    words = re.findall(r'"([^"]*)"', re.sub(r"//.*", "", path.read_text()).lower())
    return words[0], dict(zip(words[1::2], words[2::2]))


def unpack(x, y):
    """The direction in two numbers from -1 to 1 (octahedral), as gunman_model_vs20.fxc reads it."""
    z = 1.0 - abs(x) - abs(y)
    if z < 0:
        x, y = (1.0 - abs(y)) * (1 if x >= 0 else -1), (1.0 - abs(x)) * (1 if y >= 0 else -1)
    size = math.sqrt(x * x + y * y + z * z)
    return x / size, y / size, z / size


# --- models -------------------------------------------------------------------------------------------------------------------
def check_model(job):
    path, rel, out = job
    c = Check()
    try:
        g, s = gs.Studio(path), ss.Model(Path(out) / rel.lower())
        for part in (check_header, check_bones, check_sequences, check_geometry, check_textures):
            part(c, g, s, rel.lower(), Path(out))
    except Exception as e:                      # reported and counted by main
        c.errors.append(f"{type(e).__name__}: {e}")
    return rel, c


def check_header(c, g, s, rel, out):
    h = s.h
    c.same("versions", (h.id, h.version, s.vvd.id, s.vvd.version, s.vtx.version), (b"IDST", 48, b"IDSV", 4, 7))
    c.same("file length", h.length, len(s.data))
    c.same("checksums", (s.vvd.checksum, s.vtx.checksum), (h.checksum, h.checksum))
    c.same("name", s.name, rel.removeprefix("models/"))
    c.same("eye position", (h.ex, h.ey, h.ez), g.eyeposition)
    hull = g.min + g.max
    if not any(hull):
        hull = g.sequences[0].bbmin + g.sequences[0].bbmax
        c.count["models without own hull"] += 1
    c.same("hull", (h.h0, h.h1, h.h2, h.h3, h.h4, h.h5), hull)
    c.same("view box", (h.v0, h.v1, h.v2, h.v3, h.v4, h.v5), g.bbmin + g.bbmax)


def check_bones(c, g, s, rel, out):
    if not g.bones:                             # one bone was added: it must not do anything
        c.count["models given a bone"] += 1
        c.same("added bone", [(b.name, b.parent, b.pos + b.rot) for b in s.bones], [("root", -1, (0.0,) * 6)])
        c.same("added bone unused", (len(s.verts), len(g.hitboxes), len(g.attachments)), (0, 0, 0))
        return
    c.count["bones"] += len(g.bones)
    if len(g.bones) == 1:                       # Source keeps no weights without a second bone. Nothing may use it.
        extra = s.bones.pop()
        c.count["second bones added"] += 1
        c.same("second bone", (extra.name, extra.parent, extra.pos + extra.rot, extra.posscale + extra.rotscale),
               ("gm_unused", 0, (0.0,) * 6, (0.0,) * 6))
        c.same("second bone unused", [a for a in s.anims if 1 in ss.anim_channels(s, a)], [])
        s.bonetable = [i for i in s.bonetable if i != 1]
    c.same("bones", [(b.name, b.parent) for b in s.bones], [(b.name, b.parent) for b in g.bones])
    c.same("bone values", [b.pos + b.rot for b in s.bones], [b.value for b in g.bones])
    c.same("bone scales", [b.posscale + b.rotscale for b in s.bones], [b.scale for b in g.bones])
    c.same("bone name table", sorted(s.bonetable), list(range(len(g.bones))))
    names = [s.bones[i].name.lower() for i in s.bonetable]
    c.same("bone name order", names, sorted(names))
    for b, o in zip(s.bones, g.bones):
        c.near("bone quaternion", b.quat, gs.angle_quaternion(o.value[3:]), 1e-6)
        c.same("reference pose", tuple(b.posetobone), (1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0))
    c.count["attachments"] += len(g.attachments)
    c.same("attachments", [(a.name, a.bone, a.local) for a in s.attachments],
           [(a.name or str(i), a.bone, (1, 0, 0, a.org[0], 0, 1, 0, a.org[1], 0, 0, 1, a.org[2]))
            for i, a in enumerate(g.attachments)])
    c.count["hitboxes"] += len(g.hitboxes)
    c.same("hitbox sets", len(s.hitboxsets), 1)
    c.same("hitboxes", [(b.bone, b.group, b.min, b.max) for b in s.hitboxsets[0].boxes],
           [(b.bone, b.group, b.min, b.max) for b in g.hitboxes])


def check_sequences(c, g, s, rel, out):
    c.count["sequences"] += len(g.sequences)
    c.same("first sequences", [q.label for q in s.seqs[:len(g.sequences)]], [q.label for q in g.sequences])
    for q in s.seqs[len(g.sequences):]:         # added for the controllers: hidden, running by themselves, no events
        c.same(f"added sequence {q.label}", (q.flags & ~0x10, q.label[:3], q.numevents, q.activity), (0x40C, "gm_", 0, -1))
    # pose parameters: name -> range
    want = {f"blend{k}": (0.0, 1.0) for k in range(2) if any(q.numblends > 1 + 2 * k for q in g.sequences)}
    for t in g.controllers:
        want["mouth" if t.index == 4 else f"controller{t.index}"] = (t.start, t.start + 360 if t.type & gs.RLOOP else t.end)
    c.count["controllers"] += len(g.controllers)
    c.same("pose parameters", sorted(p.name for p in s.poseparams), sorted(want))
    for p in s.poseparams:
        c.near("pose parameter range", (p.start, p.end), want[p.name], 0.00101)
    c.same("transitions", (s.h.numlocalnodes, s.data[s.h.localnodeindex:s.h.localnodeindex + s.h.numlocalnodes ** 2]),
           (g.numtransitions, g.transitions))
    for q, o in zip(s.seqs, g.sequences):
        name = o.label
        c.same(f"{name} looping", q.flags, o.flags & gs.LOOPING)
        c.same(f"{name} activity", (q.actname, q.activity, q.actweight),
               (ACTIVITIES[o.activity], o.activity, o.actweight) if o.activity else ("", -1, 0))
        c.same(f"{name} box", (q.b0, q.b1, q.b2, q.b3, q.b4, q.b5), o.bbmin + o.bbmax)
        c.same(f"{name} nodes", (q.entrynode, q.exitnode, q.nodeflags, q.nextseq),
               (o.entrynode, o.exitnode, o.nodeflags, o.nextseq))
        c.same(f"{name} weights", set(q.weights) - {1.0}, set())
        c.count["events"] += len(o.events)
        c.same(f"{name} events", [(e.event, e.type, e.options) for e in q.events],
               [(e.event, e.type, e.options) for e in o.events])
        c.near("event frame", [e.cycle * (o.numframes - 1) for e in q.events], [e.frame for e in o.events], 1e-3)
        c.same(f"{name} blends", (len(q.anims), q.param0 >= 0, q.param1 >= 0), (o.numblends, o.numblends > 1, o.numblends > 2))
        for blend, a in enumerate(s.anims[i] for i in q.anims):
            check_animation(c, g, s, o, blend, a)


def check_animation(c, g, s, o, blend, a):
    c.count["animations"] += 1
    c.same(f"{o.label} animation", (a.fps, a.numframes, a.flags), (o.fps, o.numframes, o.flags & gs.LOOPING))
    moved = tuple(a.movements[-1][8:11]) if a.movements else (0.0,) * 3
    c.same(f"{o.label} movement", (len(a.movements) < 2, moved), (True, o.linear))
    if a.movements:
        c.count["sequences with movement"] += blend == 0
        c.same(f"{o.label} movement frames", a.movements[0][0], max(o.numframes - 1, 1))
        c.near("movement speed", a.movements[0][2:4], [math.dist(o.linear, (0, 0, 0))] * 2, 1e-3)
    rows, new = g.anim_channels(o, blend), ss.anim_channels(s, a)
    for bone, row in enumerate(rows):
        flags, offsets = new.get(bone, (0, [None] * 6))
        for axis, raw in enumerate(row):
            at = offsets[axis]
            got = [0] * o.numframes
            if at is not None:
                got = gs.Studio.channel_values(s.data[at:], o.numframes)
                if o.numframes > 1 and s.data[at:at + 2] == b"\1\1":
                    c.errors.append(f"{o.label}: Source would hold bone {bone} axis {axis} still")
            if axis < 3 and bone == o.motionbone and o.motiontype & (1 << axis):
                b = g.bones[bone]               # the original forces this position to zero
                c.near("held position", [b.value[axis] + v * b.scale[axis] for v in got], [0.0] * o.numframes, 0.0012)
                c.count["held channels"] += 1
                continue
            want = gs.Studio.channel_values(raw, o.numframes) if raw else [0] * o.numframes
            c.same(f"{o.label} bone {bone} axis {axis}", got, want)
            if raw:
                c.count["channels, bytes copied" if s.data[at:at + len(raw)] == raw else "channels, encoded again"] += 1
                c.count["channel frames"] += o.numframes


def check_geometry(c, g, s, rel, out):
    c.same("body parts", [(p.name, p.base, [m.name for m in p.models]) for p in s.bodyparts],
           [(p.name, p.base, [m.name for m in p.models]) for p in g.bodyparts])
    bind = gs.bind_pose(g.bones)
    for part, new, strips in zip(g.bodyparts, s.bodyparts, s.vtx.parts, strict=True):
        for m, n, vtx in zip(part.models, new.models, strips, strict=True):
            c.count["body part models"] += 1
            c.same(f"{m.name} skin slots", [e.material for e in n.meshes], [e.skinref for e in m.meshes])
            c.same(f"{m.name} back pointers", {e.back for e in n.meshes} - {0}, set())
            c.same(f"{m.name} vertex count", sum(e.numverts for e in n.meshes), n.numverts)
            first_normal = {}                   # 1006EC0C: the shell uses the first normal each vertex is drawn with
            for mesh in m.meshes:
                for at in command_vertices(g, mesh):
                    first_normal.setdefault(at[0], at[1])
            for mesh, e, v in zip(m.meshes, n.meshes, vtx, strict=True):
                check_mesh(c, g, s, bind, m, mesh, n.vertexindex // 48 + e.vertexoffset, e.numverts, v, first_normal)


def command_vertices(g, mesh):
    """The (vertex, normal, s, t) of a mesh in the order of its drawing commands, not of its triangles."""
    at = mesh.triindex
    while size := abs(struct.unpack_from("<h", g.data, at)[0]):
        for k in range(size):
            yield struct.unpack_from("<4h", g.data, at + 2 + 8 * k)
        at += 2 + 8 * size


def unit(v):
    size = math.sqrt(sum(x * x for x in v))
    return tuple(x / size for x in v)


def check_mesh(c, g, s, bind, m, mesh, first, count, vtx, first_normal):
    corners = []
    for group in vtx.groups:
        for strip in group.strips:
            c.same("strip flags", (group.flags, strip.flags), (2, 1))
            hardware = dict(strip.states)       # hardware slot -> bone
            c.worst["bones in a strip"] = max(c.worst.get("bones in a strip", 0), len(hardware))
            c.same("bones in a strip within 53", len(hardware) <= 53, True)
            for i in group.indices[strip.indexoffset:strip.indexoffset + strip.numindices]:
                w = group.verts[i]
                inside = strip.vertoffset <= i < strip.vertoffset + strip.numverts and w.orig < count
                c.same("index inside its strip", inside, True)
                v = s.verts[first + w.orig]
                c.same("vertex bones", (v.numbones, w.numbones, set(v.bone), {hardware[b] for b in w.bone}),
                       (3, 3, {v.bone[0]}, {v.bone[0]}))
                c.same("sum of the weights", (sum(v.weight), min(v.weight) >= 0), (1.0, True))
                corners.append(v)
    c.count["triangles"] += len(mesh.tris)
    c.same("triangles", (len(corners), mesh.numtris), (3 * len(mesh.tris), mesh.numtris))
    tex = g.textures[g.skins[mesh.skinref]] if g.skins else None
    size = ss.read_vtf_size(s.texture_file(mesh.skinref)) if tex else (1, 1)
    chrome = tex and tex.flags & gs.CHROME
    c.count["chrome triangles" if chrome else "triangles with texture coordinates"] += len(mesh.tris)
    for tri, *new in zip(mesh.tris, corners[0::3], corners[1::3], corners[2::3]):
        for (v, n, ts, tt), w in zip(tri, new):
            bone = w.bone[0]
            c.same("bone of a corner", bone, m.vertbone[v])
            c.same("vertex position", w.pos, m.verts[v])
            c.same("normal", w.normal, m.norms[n])
            shell = m.norms[first_normal[v]]
            if any(shell):
                c.near("normal of the glow shell", unpack(*(x * 32768 / 8191 - 1 for x in w.weight[:2])), unit(shell), 5e-4)
            c.near("tangent times normal", [sum(x * y for x, y in zip(w.tangent[:3], w.normal))], [0.0], 1e-6)
            if chrome and SHADER:
                if any(m.norms[n]):
                    c.near("normal in the texture coordinates", unpack(*w.uv), unit(m.norms[n]), 1e-6)
            elif not chrome:
                c.near("texture coordinate in pixels", (w.uv[0] * size[0], w.uv[1] * size[1]), (ts, tt), 1e-3)
        a, b, d = (gs.transform(bind[w.bone[0]], w.pos) for w in new)
        e1, e2 = [b[i] - a[i] for i in range(3)], [d[i] - a[i] for i in range(3)]
        cross = (e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0])
        side = sum(x * sum(gs.rotate(bind[w.bone[0]], w.normal)[i] for w in new) for i, x in enumerate(cross))
        order = "clockwise" if side < 0 else "counter-clockwise" if side > 0 else "flat"
        c.count["corner order: " + order] += 1


def check_textures(c, g, s, rel, out):
    n, folder = len(g.textures), rel.removesuffix(".mdl")
    sizes = list(dict.fromkeys((t.width, t.height) for t in g.textures))
    c.same("texture count", len(s.textures), 2 * n + len(sizes))
    c.same("texture folders", s.cdtextures, [folder + "/"])
    c.same("skins", (s.h.numskinref, s.h.numskinfamilies), (g.numskinref, 3 * g.numfamilies if g.skins else 0))
    c.same("skin table", s.skins, g.skins + tuple(v + n for v in g.skins)
           + tuple(2 * n + sizes.index((g.textures[v].width, g.textures[v].height)) for v in g.skins))
    c.count["skin families"] += g.numfamilies
    c.same("texture names are different", len(set(s.textures)), 2 * n + len(sizes))
    for (w, h), name in zip(sizes, s.textures[2 * n:]):
        c.count["shell materials"] += 1
        c.same("shell material", read_vmt(out / "materials" / folder / (name + ".vmt")),
               ("gunmanmodel", {"$basetexture": "models/gunman_glowshell", "$model": "1", "$glowshell": "1", "$shellwidth": str(w), "$shellheight": str(h)}))
    for i, t in enumerate(g.textures):
        c.count["textures"] += 1
        for suffix, k in (("", i), ("_add", n + i)):
            c.same("texture name", s.textures[k], s.textures[i] + suffix)
            shader, keys = read_vmt(out / "materials" / folder / (s.textures[k] + ".vmt"))
            want = {"$basetexture": f"{folder}/{s.textures[i]}", "$model": "1"}
            name = "unlitgeneric" if suffix else "vertexlitgeneric"
            if suffix:
                want["$additive"] = "1"
            chrome, flat = t.flags & gs.CHROME, t.flags & gs.FLATSHADE and not suffix
            if SHADER and (chrome or flat):
                name = "gunmanmodel"
                want |= {"$chrome": "1"} if chrome else {}
                want |= {"$flatshade": "1"} if flat else {}
                c.count["GunmanModel materials"] += 1
            c.same("material", (shader, keys), (name, want))
        w, h, _, frames, _ = ss.read_vtf(out / "materials" / folder / (s.textures[i] + ".vtf"))
        c.same("texture size", (len(frames), w & (w - 1), h & (h - 1), w >= t.width, h >= t.height), (1, 0, 0, True, True))
        c.count["textures with border"] += (w, h) != (t.width, t.height)
        wrong = 0
        for y in range(h):                      # beyond the original's edge, its last row and column repeat
            row = t.pixels[min(y, t.height - 1) * t.width:][:t.width]
            want = b"".join(t.palette[3 * v:3 * v + 3] for v in row + row[-1:] * (w - t.width))
            wrong += frames[0][3 * w * y:3 * w * (y + 1)] != want
        c.same(f"texture {t.name}: rows with wrong pixels", wrong, 0)
        c.count["texture pixels"] += t.width * t.height


# --- sprites ------------------------------------------------------------------------------------------------------------------
def check_sprite(job):
    path, rel, out = job
    c = Check()
    try:
        g, base = gs.Sprite(path), Path(out) / "materials" / rel.lower().removesuffix(".spr")
        w, h, flags, frames, _ = ss.read_vtf(base.with_name(base.name + ".vtf"))
        shader, keys = read_vmt(base.with_name(base.name + ".vmt"))
        c.same("shader", (shader, keys["$basetexture"]), ("sprite", rel.lower().removesuffix(".spr")))
        c.same("orientation", keys["$spriteorientation"],
               ("parallel_upright", "facing_upright", "vp_parallel", "oriented", "vp_parallel_oriented")[g.type])
        c.same("frames", len(frames), len(g.frames))
        c.same("bytes after the last frame", g.trailing, 0)
        o = [float(v) for v in keys["$spriteorigin"].strip("[ ]").split()]
        c.same("alpha flags", flags & 0x3000, {2: 0x2000, 3: 0x1000}.get(g.texformat, 0))
        for f, px in zip(g.frames, frames):
            c.count["frames"] += 1
            c.same("size", (w, h), (f.width, f.height))
            c.near("sprite origin in units", (-w * o[0], h * o[1]), f.origin, 1e-3)
            want = bytearray()
            for v in f.pixels:
                if g.texformat == 2:
                    want += g.palette[765:768] + bytes([v])
                elif g.texformat == 3:
                    want += b"\0\0\0\0" if v == 255 else g.palette[3 * v:3 * v + 3] + b"\xff"
                else:
                    want += g.palette[3 * v:3 * v + 3]
            c.same("pixels", px, bytes(want))
            c.count["sprite pixels"] += w * h
        c.count["sprites not a power of two"] += bool(w & (w - 1) or h & (h - 1))
    except Exception as e:                      # reported and counted by main
        c.errors.append(f"{type(e).__name__}: {e}")
    return rel, c


# --- poses and sequence groups ------------------------------------------------------------------------------------------
def check_poses(jobs, bindir, everything):
    """Run Valve's bone code over all models, as Valve wrote it and as build_game.ps1 changes it."""
    build = Path(__file__).resolve().parents[2] / "build"
    env = dict(os.environ, PATH=os.environ["PATH"] + os.pathsep + bindir)
    jobs = sorted(jobs, key=lambda j: -j[0].stat().st_size)
    parts = min(os.cpu_count() or 1, len(jobs))
    ok = True
    for exe, title in (("pose_check", "Source's own blending"), ("pose_check_game", "with the game's change (slerp, as in GoldSrc)")):
        def run(k):
            lst = Path(folder) / f"{k}.txt"
            lst.write_text("".join(f"{p}\t{Path(out) / rel.lower()}\n" for p, rel, out in jobs[k::parts]))
            command = [str(build / (exe + ".exe")), str(lst)]
            return subprocess.run(command, env=env, capture_output=True, text=True, check=True).stdout
        with tempfile.TemporaryDirectory() as folder, ThreadPoolExecutor(parts) as pool:
            rows = [line.split("\t") for text in pool.map(run, range(parts)) for line in text.splitlines()]
        print(f"\nPoses, {title}: {len(rows)} models, {sum(int(r[1]) for r in rows):,} poses")
        ok &= len(rows) == len(jobs)
        for k, kind in enumerate(KINDS):
            v = sorted(((float(r[2 + 2 * k]), Path(r[0]).name, r[3 + 2 * k]) for r in rows), reverse=True)
            over = [sum(x[0] > limit for x in v) for limit in (0.01, 0.1, 1)]
            print(f"  {kind:15} largest distance {v[0][0]:.4f} units ({v[0][1]}, {v[0][2]}); "
                  f"models over 0.01: {over[0]}, 0.1: {over[1]}, 1: {over[2]}")
            for x in v if everything else ():
                print(f"      {x[0]:.4f} {x[1]} {x[2]}")
            if exe == "pose_check_game" or k == 0:
                ok &= v[0][0] < 0.02
    return ok


def check_groups(job):
    """No retail model keeps sequences in a separate file (name01.mdl). Split one that way: the result must not change."""
    path, rel, _ = job
    with tempfile.TemporaryDirectory() as tmp:
        tmp, name = Path(tmp), Path(rel).name.lower()
        for p in path.parent.glob(path.stem + "*.mdl"):
            shutil.copyfile(p, tmp / p.name.lower())
        raw = bytearray(path.read_bytes())
        nseq, seq, ngroups, groups = struct.unpack_from("<4i", raw, 164)
        side = b"IDSQ" + raw[4:]
        base = struct.unpack_from("<i", raw, groups + 100)[0]
        assert ngroups == 1
        for i in range(nseq):
            at = struct.unpack_from("<i", raw, seq + 176 * i + 124)[0]
            struct.pack_into("<i", raw, seq + 176 * i + 124, at + base)
            struct.pack_into("<i", raw, seq + 176 * i + 156, 1)
        struct.pack_into("<i", raw, 172, 2)
        struct.pack_into("<i", raw, 176, len(raw))
        first = bytes(raw[groups:groups + 104])
        raw += first + struct.pack("<32s64sii", b"group1", f"models\\{Path(name).stem}01.mdl".encode(), 0, 0)
        (tmp / name).write_bytes(raw)
        (tmp / f"{Path(name).stem}01.mdl").write_bytes(side)
        read = gs.Studio(tmp / name)
        assert len(read.files) == 2 and all(s.group == 1 for s in read.sequences)
        for source, out in ((path, tmp / "a"), (tmp / name, tmp / "b")):
            Converter(source, rel, out, SHADER).run()
        for suffix, sums in ((".mdl", 8), (".vvd", 8), (".dx90.vtx", 16)):
            a, b = (bytearray((tmp / k / rel.lower()).with_suffix(suffix).read_bytes()) for k in "ab")
            a[sums:sums + 4] = b[sums:sums + 4]     # the checksum covers the original files
            if a != b:
                return False
    return True


def check_glow_shell(retail, out):
    """The shell's texture must be the sprite's picture, without the sprite's clamping at the edges."""
    base = Path(out) / "materials/models/gunman_glowshell"
    if not SHADER:
        return not base.with_suffix(".vtf").exists()
    f = (g := gs.Sprite(Path(retail) / "sprites/shellchrome.spr")).frames[0]
    w, h, flags, frames, _ = ss.read_vtf(base.with_suffix(".vtf"))
    pixels = b"".join(g.palette[3 * v:3 * v + 3] for v in f.pixels)
    return (w, h, flags & 0xC, frames) == (f.width, f.height, 0, [pixels])


def report(title, results, limit=20):
    count, worst, bad = Counter(), {}, 0
    for rel, c in results:
        count += c.count
        for k, v in c.worst.items():
            worst[k] = max(worst.get(k, 0), v)
        bad += bool(c.errors)
        for e in c.errors[:limit]:
            print(f"FAILED {rel}: {e}")
    print(f"\n{title}: {len(results) - bad} of {len(results)} without a difference")
    print("  compared: " + ", ".join(f"{v:,} {k}" for k, v in count.items()))
    for k, v in worst.items():
        print(f"  largest {k}: {v:.3g}" if k == "bones in a strip" else f"  largest difference, {k}: {v:.3g}")
    return not bad and bool(results)


def main():
    args = [a for a in sys.argv[1:] if a not in ("-v", "--no-shader")]
    if len(args) not in (2, 3):
        sys.exit(__doc__)
    models = [(p, rel, args[1]) for p, rel in models_in(args[0])]
    sprites = [(p, rel, args[1]) for p, rel in sprites_in(args[0])]
    with ProcessPoolExecutor() as pool:
        big_first = sorted(models, key=lambda j: -j[0].stat().st_size)
        m, s = pool.map(check_model, big_first), pool.map(check_sprite, sprites, chunksize=4)
        ok = report("Models", list(m)) & report("Sprites", list(s))
    split = next(j for j in models if Path(j[1]).name.lower() == "soldier.mdl")
    groups = check_groups(split)
    print(f"\nSequence group file (soldier.mdl split for this test): {'same result' if groups else 'FAILED'}")
    shell = check_glow_shell(args[0], args[1])
    print(f"Glow shell texture: {'correct' if shell else 'FAILED'}")
    ok &= groups & shell
    if len(args) == 3:
        ok &= check_poses(models, args[2], "-v" in sys.argv)
    else:
        print("\nPoses: not checked (no bin folder given)")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
