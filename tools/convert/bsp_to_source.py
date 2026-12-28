"""Convert a GoldSrc map to a Source BSP v20, keeping geometry, lightmaps, visibility and collision.

  python -I bsp_to_source.py <retail rewolf folder> <map name> <output mod folder> <SDK Base bin folder>

Nothing is recompiled: faces, texture alignment, lightmaps and visibility are carried over as they are.
Collision is kept in two forms:
  SOLID brushes   one per solid region of the visible tree, with bevels, for Source's own traces (shots, sight, physics)
  GMHL game lump  the original map file without its texture pixels. The original game code runs on this: it
                  reads the entities from it and traces through its collision trees. See src/game/server/gunman.
"""
import math
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convex
import goldsrc
import vtf

C_SOLID, C_WATER, C_SLIME = 0x1, 0x20, 0x10
LEAF_CONTENTS = {goldsrc.SOLID: C_SOLID, -3: C_WATER, -4: C_SLIME}
SURF_SKY2D, SURF_SKY, SURF_NODRAW, SURF_NOLIGHT = 0x2, 0x4, 0x80, 0x400
LEAF_SKY2D = 0x4
LIMITS = {"brushes": 8192, "sides": 65536, "planes": 65536, "leafbrushes": 65536, "leaves": 65536, "texinfo": 12288}
# From hw.dll at default settings (brightness 0, lightgamma 2.5, gl_overbright 0): light is scaled by the style
# (264 for "m") and by 2^(1/lightgamma) * 256 = 338, then clipped. Textures are drawn as they are.
# Source multiplies in linear light, so the result is converted with display gamma 2.2.
DISPLAY_GAMMA = 2.2
GOLDSRC_LIGHT = [min(1023, i * 264 * 338 >> 14) / 1023 for i in range(256)]
# How the original engine draws a brush entity depends on its render mode (hw.dll, 10031B30 and 10030900). Only modes 0
# and 4 use the lightmap; the others show the plain texture, blended. Source takes this from the material, so a texture
# gets one material per way it is used.
LIT, BLEND, ADD, COLOR = "", "@blend", "@add", "@color"
HIDDEN = "@hidden"                                 # liquids, which move: the client draws them (CGmLight::Water)
# An env_render can change the mode in play (a crate's door that is invisible until it closes). Such a brush gets a second model
# with the other materials, behind the original ones. The key "gunman_ways" of the worldspawn lists them for gm_proxy.cpp and gn_entities.cpp.
WAY_LETTERS = {LIT: "l", BLEND: "b", ADD: "a", COLOR: "c"}
MODES = {"0": LIT, "1": COLOR, "2": BLEND, "3": BLEND, "4": LIT, "5": ADD}


def rgbexp(r, g, b):
    """Linear light (255 = full) as ColorRGBExp32, keeping precision in dark areas."""
    top = max(r, g, b)
    if top <= 0:
        return b"\0\0\0\0"
    e = max(-128, min(127, math.floor(math.log2(top / 255.0)) + 1))
    s = 2.0 ** -e
    if top * s > 255.0:
        e, s = e + 1, s / 2
    return struct.pack("<3Bb", *(min(255, int(v * s + 0.5)) for v in (r, g, b)), e)


# Without any light in this list the engine calls the map unlit and ignores the lightmaps. This one has no
# strength: models get the light of the floor below them, as in GoldSrc, through the ambient samples.
DUMMY_LIGHT = struct.pack("<9f3i7f3i", *([0.0] * 6), 0.0, 0.0, -1.0, 0, 1, 0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0, 0, 0)

LINEAR = [255.0 * v ** DISPLAY_GAMMA for v in GOLDSRC_LIGHT]


class Converter:
    def __init__(self, game, name, out, sdk_bin):
        # name: of one of the game's maps, or the path of any other .bsp
        self.game, self.name, self.out, self.sdk_bin = Path(game), Path(name).stem, Path(out), sdk_bin
        self.solids = {}
        self.src = goldsrc.Bsp(name if name.endswith(".bsp") else goldsrc.find(self.game / "maps", name + ".bsp"))
        self.planes, self.plane_ids = [], {}
        self.brushes, self.sides, self.stats = [], [], {}
        world = self.src.models[0]                 # can be larger than what is drawn
        lo = [min(world[i], min(v[i] for v in self.src.vertices)) - 256 for i in range(3)]
        hi = [max(world[3 + i], max(v[i] for v in self.src.vertices)) + 256 for i in range(3)]
        self.world_box = convex.box(lo, hi)

    # --- planes -------------------------------------------------------------------------------------
    def plane(self, n, d):
        """Index of an oriented plane; opposites sit side by side, as in vbsp's output."""
        key = (goldsrc.f32(n[0]) + 0.0, goldsrc.f32(n[1]) + 0.0, goldsrc.f32(n[2]) + 0.0, goldsrc.f32(d) + 0.0)
        if key not in self.plane_ids:
            neg = tuple(0.0 - v for v in key)
            pair = (key, neg) if sum(key[:3]) >= 0 else (neg, key)
            for p in pair:
                self.plane_ids[p] = len(self.planes)
                big = max(range(3), key=lambda i: abs(p[i]))
                self.planes.append(struct.pack("<4fi", *p, big if abs(p[big]) == 1.0 else 3 + big))
        return self.plane_ids[key]

    # --- materials ----------------------------------------------------------------------------------
    def materials(self):
        """One material for every pair of (texture, way of drawing) that a face uses."""
        src = self.src
        wads = goldsrc.Wads(goldsrc.find(self.game, w) for w in self.wad_names())
        self.texdata, self.texnames, self.tex_kind, self.tex_ids, self.fog = [], [], [], {}, {}
        mode = {}
        for ent in src.entities:
            keys = dict(ent)
            if keys.get("model", "").startswith("*"):
                mode[int(keys["model"][1:])] = MODES[keys.get("rendermode", "0")]
        for i, t in enumerate(src.textures):
            name = t[0].lower() if t else None
            self.tex_kind.append((None if name is None else "sky" if name == "sky" else
                                  "tool" if name in ("origin", "clip", "trigger", "aaatrigger", "null") else "world",
                                  *(t[1:3] if t else (64, 64))))
        changes = {}
        for ent in map(dict, src.entities):
            if ent.get("classname") == "env_render" and not int(ent.get("spawnflags", "0") or 0) & 4:      # SF_RENDER_MASKMODE
                changes.setdefault(ent.get("target"), set()).add(MODES[ent.get("rendermode", "0")])
        self.others = []                           # (original model, way, first face, faces)
        self.face_way = [LIT] * len(src.faces)
        for m, model in enumerate(src.models):
            for f in range(model[14], model[14] + model[15]):
                texture = src.texinfo[src.faces[f][4]][8]
                if self.tex_kind[texture][0] == "world":
                    way = mode.get(m, LIT)
                    self.face_way[f] = HIDDEN if src.textures[texture][0][0] == "!" else way
        self.src_faces = list(src.faces)
        for ent in map(dict, src.entities):
            if not ent.get("model", "").startswith("*") or not ent.get("targetname"):
                continue
            m = int(ent["model"][1:])
            first, count = src.models[m][14:16]
            for way in sorted(changes.get(ent["targetname"], set()) - {mode.get(m, LIT)}):
                self.others.append((m, way, len(self.src_faces), count))
                self.src_faces += src.faces[first:first + count]
                self.face_way += [way if w != HIDDEN and self.tex_kind[src.texinfo[f[4]][8]][0] == "world" else w
                                  for f, w in zip(src.faces[first:first + count], self.face_way[first:first + count])]
        used = {(ti[8], LIT) for ti in src.texinfo} | {(src.texinfo[f[4]][8], w) for f, w in zip(self.src_faces, self.face_way)}
        images = {}
        for i, way in sorted(used):
            if self.tex_kind[i][0] is not None:
                if i not in images:
                    images[i] = self.image(i, wads)
                self.material(i, way, *images[i])
        self.stats["materials"] = len(self.texdata)

    def image(self, i, wads):
        """Write the texture with all its frames; returns (file, reflectivity, normal frames, alternate frames)."""
        name, w, h, embedded = self.src.textures[i]
        name = name.lower()
        load = lambda n: embedded if n == name and embedded else wads.get(n)
        chain, other = [name], []
        if name[0] == "+":                         # +0..+9 and +a..+j: an entity shows the other row while its frame is not 0
            rows = [[n for n in (f"+{c}{name[2:]}" for c in row) if n in wads.entries] for row in ("0123456789", "abcdefghij")]
            chain, other = rows if name[1].isdigit() else rows[::-1]
        masked = name[0] == "{"
        if name[0] == "!":                         # colour and density of the fog under it: colour 3 and a part of 4 (hw.dll 1003754C)
            self.fog[i] = load(name)[3].ljust(768, b"\0")[9:13]
        file = "gunman/" + name.replace("{", "mask_").replace("!", "liquid_").replace("+", "anim_").replace("~", "glow_")
        frames = []
        for n in chain + other:
            fw, fh, idx, pal = load(n)
            if (fw, fh) != (w, h):
                raise ValueError(f"{n}: animation frames differ in size")
            pal = pal.ljust(768, b"\0")
            colors = [pal[3 * k:3 * k + 3] for k in range(256)]
            if masked:
                colors = [c + b"\xff" for c in colors]
                colors[255] = b"\0\0\0\0"
            frames.append(b"".join(colors[v] for v in idx))
        nw, nh = vtf.next_pow2(w), vtf.next_pow2(h)
        frames = [vtf.resize(w, h, f, 4 if masked else 3, nw, nh) for f in frames]
        refl = vtf.write(self.out / "materials" / (file + ".vtf"), nw, nh, frames, alpha=masked)
        return file, refl, len(chain), len(other)

    def material(self, i, way, file, refl, frames, other):
        kind, w, h = self.tex_kind[i]
        base, file = file, file + way
        lines = [f'"$basetexture" "{"vgui/white" if way == COLOR else base}"']
        if base.startswith("gunman/mask_") and way != COLOR:
            lines += ['"$alphatest" "1"', '"$alphatestreference" "0.5"']
        if way == ADD:
            lines.append('"$additive" "1"')
        if way in (BLEND, ADD):                    # mix the colours as they are on the screen, not in linear light
            lines += ['"$gammacolorread" "1"', '"$linearwrite" "1"']
        if way == HIDDEN:                          # the engine ignores SURF_NODRAW on see-through entities
            lines.append('"$no_draw" "1"')
        if i in self.fog:                          # read by WallMaterial in client/gunman/gm_effects.cpp
            lines.append('"$gunmanfog" "%d %d %d %d"' % tuple(self.fog[i]))
        proxies = []
        if frames + other > 1 and way != COLOR:
            proxies.append(f'"GunmanFrames" {{ "frames" "{frames}" "other" "{other}" }}')
        if base.startswith("gunman/scroll"):
            proxies.append(f'"GunmanScroll" {{ "width" "{w}" }}')
        if proxies:
            lines += ['"Proxies"', "{", *("\t" + p for p in proxies), "}"]
        shader = "UnlitGeneric" if way else "LightmappedGeneric"
        (self.out / "materials" / (file + ".vmt")).write_text(f'"{shader}"\n{{\n' + "".join(f"\t{l}\n" for l in lines) + "}\n")
        self.tex_ids[i, way] = len(self.texdata)
        self.texnames.append("tools/toolsskybox" if kind == "sky" else file)
        nw, nh = vtf.next_pow2(w), vtf.next_pow2(h)
        self.texdata.append(struct.pack("<3f5i", *refl, len(self.texdata), nw, nh, nw, nh))

    def wad_names(self):
        wad = dict(self.src.entities[0]).get("wad", "")
        return [w.replace("\\", "/").split("/")[-1] for w in wad.split(";") if w]

    def sky(self):
        name = dict(self.src.entities[0]).get("skyname", "").lower()
        if not name:
            return
        for side in ("rt", "lf", "bk", "ft", "up", "dn"):
            w, h, px = goldsrc.read_tga(goldsrc.find(self.game / "gfx/env", f"{name}{side}.tga"))
            file = f"skybox/{name}{side}"
            nw, nh = vtf.next_pow2(w), vtf.next_pow2(h)
            px = vtf.resize(w, h, px, 3, nw, nh)
            vtf.write(self.out / "materials" / (file + ".vtf"), nw, nh, [px], flags=vtf.CLAMP_S | vtf.CLAMP_T, mips=False)
            (self.out / "materials" / (file + ".vmt")).write_text(
                f'"UnlitGeneric"\n{{\n\t"$basetexture" "{file}"\n\t"$nofog" "1"\n\t"$ignorez" "1"\n}}\n')

    # --- faces and light ----------------------------------------------------------------------------
    def surfaces(self):
        src = self.src
        self.texinfo, ids = [], {}
        for t, way in sorted({(f[4], w) for f, w in zip(self.src_faces, self.face_way)}):
            ti = src.texinfo[t]
            kind, w, h = self.tex_kind[ti[8]]
            if kind is None:
                raise ValueError("texinfo without a texture")
            flags = {"sky": SURF_SKY | SURF_SKY2D | SURF_NOLIGHT, "tool": SURF_NODRAW | SURF_NOLIGHT}.get(
                kind, SURF_NODRAW | SURF_NOLIGHT if way == HIDDEN else SURF_NOLIGHT if way else 0)
            light = [v / 16 for v in ti[:8]]
            # The engine divides by the size of the resized image, so the coordinates grow with it.
            sx, sy = vtf.next_pow2(w) / w, vtf.next_pow2(h) / h
            tex = [v * sx for v in ti[:4]] + [v * sy for v in ti[4:8]]
            ids[t, way] = len(self.texinfo)
            self.texinfo.append(struct.pack("<16f2i", *tex, *light, flags, self.tex_ids[ti[8], way]))
        self.clip_texinfo = len(self.texinfo)
        self.texdata.append(struct.pack("<3f5i", 0, 0, 0, len(self.texnames), 64, 64, 64, 64))
        self.texnames.append("tools/toolsplayerclip")
        self.texinfo.append(struct.pack("<16f2i", 1, 0, 0, 0, 0, 1, 0, 0, *([0] * 8), SURF_NODRAW | SURF_NOLIGHT, len(self.texdata) - 1))

        self.lighting, self.faces, self.face_geo = bytearray(), [], []
        used_light = 0
        for f, way in zip(self.src_faces, self.face_way):
            pts = src.face_points(f)
            n = src.planes[f[0]]
            n, d = (n[:3], n[3]) if not f[1] else (tuple(-v for v in n[:3]), -n[3])
            kind = self.tex_kind[src.texinfo[f[4]][8]][0]
            styles, ofs = list(f[5:9]), f[9]
            s0, t0, w, h = src.face_luxels(f)
            if kind != "world":
                styles, out_ofs, lux = [255] * 4, -1, (0, 0, 0, 0)
            elif way:
                styles, out_ofs, lux = [255] * 4, -1, (s0, t0, w - 1, h - 1)
            else:
                lux = (s0, t0, w - 1, h - 1)
                if max(w, h) > 32:
                    raise ValueError(f"lightmap {w}x{h} is larger than Source allows")
                count = sum(s != 255 for s in styles) if ofs >= 0 else 0
                if not count:                      # GoldSrc draws unlit faces black
                    styles, maps = [0, 255, 255, 255], [bytes(3 * w * h)]
                else:
                    size = 3 * w * h
                    maps = [src.lighting[ofs + k * size:ofs + (k + 1) * size] for k in range(count)]
                    if len(maps[-1]) != size:
                        raise ValueError("lightmap runs past the end of the lighting data")
                    used_light += count * size
                for m in reversed(maps):           # average colours sit before the samples, last style first
                    k = len(m) // 3
                    self.lighting += rgbexp(*(sum(LINEAR[v] for v in m[c::3]) / k for c in range(3)))
                out_ofs = len(self.lighting)
                for m in maps:
                    for k in range(0, len(m), 3):
                        self.lighting += rgbexp(LINEAR[m[k]], LINEAR[m[k + 1]], LINEAR[m[k + 2]])
            area = [0.0, 0.0, 0.0]
            for i in range(1, len(pts) - 1):
                a = tuple(pts[i][k] - pts[0][k] for k in range(3))
                b = tuple(pts[i + 1][k] - pts[0][k] for k in range(3))
                area = [x + y for x, y in zip(area, convex.cross(a, b))]
            pid = self.plane(n, d)
            self.faces.append(struct.pack("<HBBihhhh4Bif2i2iiHHI", pid, pid & 1, 1, f[2], f[3], ids[f[4], way], -1, -1,
                                          *styles, out_ofs, convex.dot(area, area) ** 0.5 / 2,
                                          lux[0], lux[1], lux[2], lux[3], -1, 0, 0, 0))
            self.face_geo.append((n, d, pts, ids[f[4], way]))
        self.stats["light bytes used"] = f"{used_light} of {len(src.lighting)}"
        self.faces_on = {}
        for i, (n, d, _, _) in enumerate(self.face_geo[:len(src.faces)]):
            self.faces_on.setdefault(self.plane(n, d), []).append(i)

    def side_texinfo(self, plane_id, poly):
        """Texture under the middle of a brush side, so traces report the visible surface."""
        c = tuple(sum(p[i] for p in poly) / len(poly) for i in range(3))
        for i in self.faces_on.get(plane_id, ()):
            n, _, pts, ti = self.face_geo[i]
            inside = True
            for k, p in enumerate(pts):            # faces wind clockwise around their normal
                q = pts[(k + 1) % len(pts)]
                e = tuple(q[j] - p[j] for j in range(3))
                if convex.dot(convex.cross(n, e), tuple(c[j] - p[j] for j in range(3))) > 0.01:
                    inside = False
                    break
            if inside:
                return ti
        return self.clip_texinfo

    # --- trees and collision ------------------------------------------------------------------------
    def cells(self, model):
        """All (leaf reference, contents, convex region) of one model's visible tree."""
        src = self.src
        if model == 0:
            box = self.world_box
        else:
            m = src.models[model]
            box = convex.box([m[i] - 8 for i in range(3)], [m[3 + i] + 8 for i in range(3)])
        stack = [((None, 0), src.models[model][9], box)]
        while stack:
            ref, node, solid = stack.pop()
            if solid is None:
                continue
            if node < 0:
                yield ref, src.leaves[-1 - node][0], solid
                continue
            n = src.nodes[node]
            front, back = convex.split(solid, src.planes[n[0]])
            stack.append(((node, 1), n[2], back))
            stack.append(((node, 0), n[1], front))

    def add_brush(self, planes, contents):
        """planes: (normal, distance, texinfo, bevel)"""
        first = len(self.sides)
        for n, d, ti, bevel in planes:
            self.sides.append(struct.pack("<Hhhh", self.plane(n, d), ti, 0, bevel))
        self.brushes.append(struct.pack("<3i", first, len(planes), contents))
        return len(self.brushes) - 1

    def trees(self):
        src = self.src
        self.nodes, self.leafs, self.models, leaf_brushes = [], [], [], []
        vis_leaves = src.models[0][13]
        self.clusters = vis_leaves
        sky_faces = {i for i, f in enumerate(src.faces) if self.tex_kind[src.texinfo[f[4]][8]][0] == "sky"}
        children = [[n[1], n[2]] for n in src.nodes]
        for i, l in enumerate(src.leaves):
            self.leafs.append([LEAF_CONTENTS.get(l[0], 0), i - 1 if 0 < i <= vis_leaves else -1,
                               0 if i == 0 else 1, 0, l[2:8], l[8], l[9]])
            leaf_brushes.append([])
        solid_count = 0
        for m in range(len(src.models)):
            for (parent, side), contents, solid in self.cells(m):
                if contents != goldsrc.SOLID:
                    continue
                # GoldSrc shares one solid leaf; Source needs one per region to hold its brush.
                lo, hi = convex.bounds(solid)
                clamp = lambda v: max(-32768, min(32767, v))
                self.leafs.append([C_SOLID, -1, 0, 0, [clamp(math.floor(v)) for v in lo] + [clamp(math.ceil(v)) for v in hi], 0, 0])
                planes = [(pl[:3], pl[3], self.side_texinfo(self.plane(pl[:3], pl[3]), poly), 0) for pl, poly in solid]
                planes += [(pl[:3], pl[3], self.clip_texinfo, 1) for pl in convex.bevels(solid)]
                leaf_brushes.append([self.add_brush(planes, C_SOLID)])
                if parent is None:
                    raise ValueError(f"model {m} has no tree")
                children[parent][side] = -len(self.leafs)
                solid_count += 1
                self.solids.setdefault(m, []).append(solid)
        self.more_brushes(children, leaf_brushes)
        for i, n in enumerate(src.nodes):
            plane, kids = self.plane(src.planes[n[0]][:3], src.planes[n[0]][3]), children[i]
            if plane & 1:                          # the engine skips a node's faces unless it uses the pair's first plane
                plane, kids = plane - 1, kids[::-1]
            self.nodes.append(struct.pack("<i2i3h3hHHhh", plane, *kids,
                                          *n[3:9], n[9], n[10], 0, 0))
        # Which leaves can see sky decides whether the engine draws it.
        for i, l in enumerate(self.leafs[:len(src.leaves)]):
            marks = src.marksurfaces[l[5]:l[5] + l[6]]
            l[3] = any(k in sky_faces for k in marks)
        seen = [l[3] for l in self.leafs]
        self.pvs = [self.pvs_row(i) for i in range(1, vis_leaves + 1)]
        for i in range(1, vis_leaves + 1):
            row = self.pvs[i - 1]
            self.leafs[i][3] = any(seen[c + 1] and row[c >> 3] >> (c & 7) & 1 for c in range(vis_leaves)) or seen[i]
        self.leafbrushes, self.leaf_data = [], []
        for l, brushes in zip(self.leafs, leaf_brushes):
            contents, cluster, area, sky, box, mark, count = l
            self.leaf_data.append(struct.pack("<ihH6hHHHHhh", contents, cluster, area | (LEAF_SKY2D if sky else 0) << 9, *box,
                                              mark, count, len(self.leafbrushes), len(brushes), -1, 0))
            self.leafbrushes += brushes
        for i, m in enumerate(src.models):
            self.models.append(struct.pack("<9f3i", *m[:9], m[9], m[14], m[15]))
        for m, _, first, count in self.others:
            self.models.append(struct.pack("<9f3i", *src.models[m][:9], src.models[m][9], first, count))
        self.stats.update({"solid brushes": solid_count, "leaf brush entries": len(self.leafbrushes)})

    def more_brushes(self, children, leaf_brushes):
        """For native_map.py, which adds what the original engine finds in its clipping hulls."""

    # --- visibility and ambient light ---------------------------------------------------------------
    def pvs_row(self, leaf):
        size, ofs = (self.clusters + 7) >> 3, self.src.leaves[leaf][1]
        if ofs < 0:
            return b"\xff" * size
        out, vis = bytearray(), self.src.vis
        while len(out) < size:
            if vis[ofs]:
                out.append(vis[ofs])
                ofs += 1
            else:
                out += bytes(vis[ofs + 1])
                ofs += 2
        return bytes(out[:size])

    def visibility(self):
        """PVS as it was; what can be heard is everything visible from any visible leaf."""
        def rle(row):
            out, i = bytearray(), 0
            while i < len(row):
                if row[i]:
                    out.append(row[i])
                    i += 1
                    continue
                n = i
                while n < len(row) and not row[n] and n - i < 255:
                    n += 1
                out += bytes((0, n - i))
                i = n
            return bytes(out)

        n = self.clusters
        rows = [int.from_bytes(r, "little") for r in self.pvs]
        head, body, offsets = 4 + 8 * n, bytearray(), []
        for row in self.pvs:
            pas, bits = 0, int.from_bytes(row, "little")
            for c in range(n):
                if bits >> c & 1:
                    pas |= rows[c]
            offsets.append((head + len(body), None))
            body += rle(row)
            offsets[-1] = (offsets[-1][0], head + len(body))
            body += rle(pas.to_bytes(len(row), "little"))
        return struct.pack("<i", n) + b"".join(struct.pack("<2i", *o) for o in offsets) + bytes(body)

    def light_below(self, p):
        """Light on the floor under a point, which is what GoldSrc lights models with."""
        best = None
        x, y = p[0], p[1]
        for i, x0, x1, y0, y1, edges in self.floors:
            if not (x0 <= x <= x1 and y0 <= y <= y1):          # most floors are nowhere near: the quick way out
                continue
            n, d = self.face_geo[i][:2]
            t = (convex.dot(n, p) - d) / n[2]
            if t < 0 or (best and t >= best[0]):
                continue
            q = (p[0], p[1], p[2] - t)
            for m, a in edges:
                if convex.dot(m, (q[0] - a[0], q[1] - a[1], q[2] - a[2])) > 0.01:
                    break
            else:
                best = (t, i, q)
        if not best:
            return (0, 0, 0)
        f = self.src.faces[best[1]]
        ti = self.src.texinfo[f[4]]
        s0, t0, w, h = self.src.face_luxels(f)
        if f[9] < 0 or f[5] == 255:
            return (0, 0, 0)
        s = min(max(int((convex.dot(best[2], ti[:3]) + ti[3]) / 16 - s0), 0), w - 1)
        t = min(max(int((convex.dot(best[2], ti[4:7]) + ti[7]) / 16 - t0), 0), h - 1)
        o = f[9] + 3 * (t * w + s)
        return tuple(LINEAR[v] for v in self.src.lighting[o:o + 3])

    def ambient(self):
        world = self.src.models[0]
        self.floors = []                                        # face, its bounds seen from above, its edges
        for i in range(world[14], world[14] + world[15]):
            n, _, pts, _ = self.face_geo[i]
            if n[2] <= 0.1:
                continue
            edges = [(convex.cross(n, tuple(pts[(k + 1) % len(pts)][j] - a[j] for j in range(3))), a)
                     for k, a in enumerate(pts)]
            xs, ys = [a[0] for a in pts], [a[1] for a in pts]
            self.floors.append((i, min(xs) - 1, max(xs) + 1, min(ys) - 1, max(ys) + 1, edges))
        index, samples = [], []
        for i in range(len(self.leafs)):
            if 0 < i <= self.clusters:
                b = self.leafs[i][4]
                c = rgbexp(*self.light_below([(b[k] + b[k + 3]) / 2 for k in range(3)]))
                index.append(struct.pack("<HH", 1, len(samples)))
                samples.append(c * 6 + bytes((128, 128, 128, 0)))
            else:
                index.append(struct.pack("<HH", 0, 0))
        return b"".join(index), b"".join(samples)

    # --- physics ------------------------------------------------------------------------------------
    def physics(self):
        """The block Source needs to start a map. GoldSrc gameplay never uses it."""
        exe = Path(__file__).resolve().parents[2] / "build" / "physbuild.exe"
        if not exe.exists():
            raise FileNotFoundError(f"{exe}: run tools/convert/physics/build.ps1 first")
        blob = bytearray()
        for solids in self.solids.values():
            blob += struct.pack("<i", len(solids))
            for solid in solids:
                pts = convex.unique(convex.points(solid))
                blob += struct.pack("<i", len(pts)) + b"".join(struct.pack("<3f", *p) for p in pts)
        with tempfile.TemporaryDirectory() as tmp:
            a, b = Path(tmp) / "in", Path(tmp) / "out"
            a.write_bytes(blob)
            subprocess.run([str(exe), self.sdk_bin, str(a), str(b)], check=True)
            raw = b.read_bytes()
        out, pos, rejected = [], 0, 0
        for m in self.solids:
            size, bad = struct.unpack_from("<ii", raw, pos)
            data = raw[pos + 4 + 4:pos + 8 + size]
            pos, rejected = pos + 8 + size, rejected + bad
            if not size:
                continue
            text = ('staticsolid {\n"index" "0"\n"contents" "1"\n}\n' if m == 0 else
                    'solid {\n"index" "0"\n"mass" "1000"\n"surfaceprop" "default"\n}\n').encode() + b"\0"
            for number in [m] + [len(self.src.models) + i for i, o in enumerate(self.others) if o[0] == m]:
                out.append(struct.pack("<4i", number, size + 4, len(text), 1) + struct.pack("<i", size) + data + text)
        self.stats["physics solids too thin to use"] = rejected
        return b"".join(out) + struct.pack("<4i", -1, -1, 0, 0)

    # --- entities -----------------------------------------------------------------------------------
    def ways(self):
        return " ".join(f"{m}{WAY_LETTERS[way]}{len(self.src.models) + i}" for i, (m, way, _, _) in enumerate(self.others))

    def entities(self):
        """What Source itself needs. All entities of the game stay in the original text inside the GMHL lump."""
        world = dict(self.src.entities[0])
        start = next(e for e in map(dict, self.src.entities) if e.get("classname") == "info_player_start")
        keep = [{"classname": "worldspawn", **{k: world[k] for k in ("skyname", "message") if world.get(k)}},
                {"classname": "info_player_start", "origin": start["origin"]}]
        if self.others:
            keep[0]["gunman_ways"] = self.ways()
        self.stats["brushes in a second way"] = len(self.others)
        self.stats["entities of the game"] = len(self.src.entities)
        return "".join("{\n" + "".join(f'"{k}" "{v}"\n' for k, v in e.items()) + "}\n" for e in keep).encode("latin-1") + b"\0"

    GAME_LUMP = b"LHMG"                            # the number 'GMHL'

    def game_lump(self):
        return bytes(20) + goldsrc.without_pixels(self.src)

    # --- output -------------------------------------------------------------------------------------
    def convert(self):
        src = self.src
        self.materials()
        self.sky()
        self.surfaces()
        self.trees()
        for what, n in (("brushes", len(self.brushes)), ("sides", len(self.sides)), ("planes", len(self.planes)),
                        ("leafbrushes", len(self.leafbrushes)), ("leaves", len(self.leafs)), ("texinfo", len(self.texinfo))):
            self.stats[what] = n
            if n > LIMITS[what]:
                raise ValueError(f"{n} {what}, Source allows {LIMITS[what]}")
        join = b"".join
        names, table = b"", []
        for n in self.texnames:
            table.append(struct.pack("<i", len(names)))
            names += n.encode() + b"\0"
        normals, indices = [], []
        for f, geo in zip(self.src_faces, self.face_geo):
            indices.append(struct.pack("<H", len(normals)) * f[3])
            normals.append(struct.pack("<3f", *geo[0]))
        amb_index, amb = self.ambient()
        lumps = {
            0: (self.entities(), 0), 1: (join(self.planes), 0), 2: (join(self.texdata), 0),
            3: (join(struct.pack("<3f", *v) for v in src.vertices), 0), 4: (self.visibility(), 0), 5: (join(self.nodes), 0),
            6: (join(self.texinfo), 0), 7: (join(self.faces), 1), 8: (bytes(self.lighting), 1), 9: (bytes(12), 2),
            10: (join(self.leaf_data), 1), 12: (join(struct.pack("<HH", *e) for e in src.edges), 0),
            13: (join(struct.pack("<i", s) for s in src.surfedges), 0), 14: (join(self.models), 0),
            15: (DUMMY_LIGHT, 0),
            16: (join(struct.pack("<H", m) for m in src.marksurfaces), 0),
            17: (join(struct.pack("<H", b) for b in self.leafbrushes), 0), 18: (join(self.brushes), 0), 19: (join(self.sides), 0),
            20: (struct.pack("<4i", 0, 0, 0, 1), 0), 21: (bytes(12), 0), 35: (self.game_lump(), 0), 29: (self.physics(), 0), 30: (join(normals), 0), 31: (join(indices), 0),
            43: (names, 0), 44: (join(table), 0), 46: (b"\xff\xff" * len(self.leafs), 0),
            52: (amb_index, 0), 56: (amb, 1), 59: (bytes(4), 0),
        }
        head, body, base = bytearray(b"VBSP" + struct.pack("<i", 20)), bytearray(), 8 + 64 * 16 + 4
        for i in range(64):
            data, version = lumps.get(i, (b"", 0))
            body += bytes(-len(body) % 4)
            head += struct.pack("<iii4x", base + len(body) if data else 0, len(data), version)
            if i == 35 and data:                   # one entry: id, flags, version, place in the file, size
                data = struct.pack("<i4sHHii", 1, self.GAME_LUMP, 0, 1, base + len(body) + 20, len(data) - 20) + data[20:]
            body += data
        head += struct.pack("<i", 1)
        path = self.out / "maps" / (self.name.lower() + ".bsp")
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(bytes(head + body))
        return path


if __name__ == "__main__":
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    start = time.time()
    conv = Converter(*sys.argv[1:])
    result = conv.convert()
    for k, v in conv.stats.items():
        print(f"{k}: {v}")
    print(f"wrote {result} ({result.stat().st_size} bytes) in {time.time() - start:.1f} s")
