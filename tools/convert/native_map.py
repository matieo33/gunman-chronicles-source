"""Convert a GoldSrc map for the native port: Source's own entities, movement and AI instead of the original game code.

  python -I native_map.py <retail rewolf folder> <map name> <output mod folder> <SDK Base bin folder>

Writes maps/<name>_native.bsp. Geometry, textures, light and visibility are those of bsp_to_source.py. Different here:
  no GMHL lump     without it the DLLs run Source's own game code. Instead a lump GNCL with the original's collision trees: the
                   player's movement (gn_movement.cpp) meets the world in these, standing and ducked, as in the original
  entities         translated to Source's entities, inputs and outputs. What has no counterpart keeps its name and is a class
                   of ours in src/game/server/gunman/native
  clipping hull    the original's hull for standing players and monsters, as clip brushes, because some walls exist only
                   there. This is for the monsters
  ladders          brushes with Source's ladder contents
  model light      the original's formula, worked out beforehand at several places in every leaf
See docs/NATIVE_TRIAL.md. Stops with a list if the map has anything that would be lost.
"""
import math
import struct
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convex
import goldsrc
from bsp_to_source import LINEAR, Converter, rgbexp

C_PLAYERCLIP, C_MONSTERCLIP, C_LADDER = 0x10000, 0x20000, 0x20000000
NATIVE = {"west4a", "west4b"}                    # a level change to any other map is left out
HULL = (16.0, 16.0, 36.0)                       # half the size of hull 1
COLLISION = (1, 5, 9, 10, 14)                   # planes, nodes, clipnodes, leaves, models: what CGmCollision reads
SKY = -6                                        # contents of a leaf
RENDER_NONE = "10"
# What "being used" does to an entity (its Use function in the original), as an input of Source's.
USE = {"ambient_generic": "ToggleSound", "env_shooter": "Shoot", "env_sprite": "ToggleSprite", "func_wall_toggle": "Toggle",
       "multi_manager": "Trigger", "trigger_relay": "Trigger", "env_render": "Trigger", "env_shake": "StartShake", "env_beam": "Toggle",
       "func_door": "Toggle", "func_door_rotating": "Toggle", "func_pendulum": "Toggle", "player_speaker": "Speak",
       "entity_spritegod": "Toggle", "trigger_hurt": "Toggle", "func_breakable": "Break",
       "scripted_sequence": "GunmanUse", "aiscripted_sequence": "GunmanUse", "scripted_sentence": "BeginSentence",
       "func_button": "Press", "func_rot_button": "Press", "infodecal": "Activate",
       "func_tank": "Deactivate"}               # a toggle in the original; all tanks of the trial's maps start active
# Being used does nothing to these: they have no Use function in the original.
UNUSED = set()
# Classes that keep their name and keys: Source has the same one, or it is one of ours.
SAME = {"func_wall", "func_wall_toggle", "trigger_autosave", "info_target", "info_node", "decore_cactus",
        "env_sound", "gunman_cycler", "func_pendulum", "env_render", "random_speaker", "player_speaker", "entity_spritegod",
        "func_tankcontrols", "info_landmark", "trigger_transition", "env_glow", "func_monsterclip", "decore_prickle", "demoman_mine",
        "item_armor", "weapon_dml", "player_giveitems", "ammo_buckshot", "ammo_chemical", "ammo_beamgunclip", "ammo_minigunClip",
        "ammo_dmlclip", "ammo_dmlsingle", "ammo_gaussclip"}
# Losses that were looked into and change nothing in this map.
CHECKED = {("west4a", "the target of a monster_human_bandit")}       # a gun, not a path: he cannot get there and stays (runner, 1500 ticks)
BAKED = {"light", "light_spot", "light_environment"}
LEFT_OUT = {"trigger_changelevel": "to maps that are not native"}
MONSTERS = {"monster_human_bandit", "monster_human_demoman", "monster_scorpion", "monster_human_unarmed"}
# What a broken box leaves behind: CBreakable::pSpawnObjects of the original, as far as we have it
INSIDE = {2: "item_gunman_healthkit", 8: "weapon_dml", 10: "ammo_buckshot", 11: "ammo_chemical", 12: "ammo_beamgunclip",
          13: "ammo_minigunClip", 14: "ammo_dmlclip", 9: "weapon_gausspistol", 15: "ammo_gaussclip", 16: "weapon_gausspistol", 20: "item_armor"}
DOOR_USE_ONLY, DOOR_TOUCH, DOOR_SILENT, DOOR_IGNORE_USE = 256, 1024, 4096, 32768
# Attenuation 2, 1.25 and 0.8 as the radius that gives the same sound level in Source (50 + 20 / attenuation)
RADIUS = {2: 360, 4: 718, 8: 2024}


class NativeConverter(Converter):
    def __init__(self, game, name, out, sdk_bin):
        super().__init__(game, name, out, sdk_bin)
        self.original = [dict(e) for e in self.src.entities]
        self.name = name + "_native"
        self.lost = set()                          # what the original does and the translation would not; the conversion stops then
        # A brush that is only ever hidden needs no second model; env_render of ours hides it as an entity.
        self.src.entities = [e for e in self.src.entities if not (dict(e).get("classname") == "env_render" and self.hides(dict(e)))]
        env = next((e for e in self.original if e["classname"] == "light_environment"), None)
        self.sun = None
        if env:                                    # CEnvLight::KeyValue and Spawn, lights.cpp
            light = [int(v) for v in env["_light"].split()]
            light = [int(c * (light[3] / 255)) for c in light[:3]] if len(light) == 4 else [light[0]] * 3
            _, yaw, _ = (math.radians(float(v)) for v in env.get("angles", "0 0 0").split())
            pitch = math.radians(float(env.get("pitch", 0)))
            self.sun = ([int((c / 114) ** 0.6 * 264) for c in light],
                        (math.cos(pitch) * math.cos(yaw), math.cos(pitch) * math.sin(yaw), math.sin(pitch)))

    @staticmethod
    def hides(e):
        return e.get("rendermode", "0") != "0" and float(e.get("renderamt", 0) or 0) == 0

    GAME_LUMP = b"LCNG"

    def game_lump(self):
        head, body = struct.pack("<i", 30), b""
        for i in range(15):
            at, size = struct.unpack_from("<ii", self.src.data, 4 + i * 8)
            head += struct.pack("<ii", 124 + len(body), size if i in COLLISION else 0)
            body += self.src.data[at:at + size] + bytes(-size % 4) if i in COLLISION else b""
        return bytes(20) + head + body

    # --- brushes ------------------------------------------------------------------------------------
    def clip_cells(self):
        """The solid regions of the world in hull 1, where a point stands for the middle of the player."""
        src, stack = self.src, [(self.src.models[0][10], self.world_box)]
        while stack:
            node, solid = stack.pop()
            if solid is None:
                continue
            if node < 0:
                if node == goldsrc.SOLID:
                    yield solid
                continue
            n = src.clipnodes[node]
            front, back = convex.split(solid, src.planes[n[0]])
            stack += [(n[1], front), (n[2], back)]

    def more_brushes(self, children, leaf_brushes):
        src = self.src

        def put(brush, contents, solid):
            stack = [(src.models[0][9], solid)]
            while stack:
                node, part = stack.pop()
                if part is None:
                    continue
                if node < 0:
                    leaf_brushes[-1 - node].append(brush)
                    if not self.leafs[-1 - node][0] & 1:
                        self.leafs[-1 - node][0] |= contents
                    continue
                front, back = convex.split(part, src.planes[src.nodes[node][0]])
                stack += [(children[node][0], front), (children[node][1], back)]

        # A box trace moves every plane of a brush outwards by the box's reach along it. So a brush whose planes lie further in by
        # exactly that is the original's region again, even one that is inside out. A seventh side keeps the engine from
        # turning six straight ones into a box, which could not be inside out.
        count = 0
        for solid in self.clip_cells():
            planes = [(pl[:3], pl[3] - sum(abs(pl[i]) * HULL[i] for i in range(3)), self.clip_texinfo, 0) for pl, _ in solid]
            if len(planes) <= 6:
                n, d, ti, _ = planes[0]
                k = unit = convex.unit((n[0] + 0.001 * (abs(n[0]) < 0.5), n[1] + 0.001 * (abs(n[1]) < 0.5), n[2] + 0.001 * (abs(n[2]) < 0.5)))
                far = max(convex.dot(unit, p) for p in convex.points(solid)) + 1
                planes.append((k, far - sum(abs(k[i]) * HULL[i] for i in range(3)), ti, 1))
            put(self.add_brush(planes, C_PLAYERCLIP | C_MONSTERCLIP), C_PLAYERCLIP | C_MONSTERCLIP, solid)
            count += 1
        self.stats["clip brushes"] = count
        ladders = [int(e["model"][1:]) for e in self.original if e["classname"] == "func_ladder"]
        for m in ladders:
            for solid in self.solids[m]:
                planes = [(pl[:3], pl[3], self.clip_texinfo, 0) for pl, _ in solid]
                planes += [(pl[:3], pl[3], self.clip_texinfo, 1) for pl in convex.bevels(solid)]
                put(self.add_brush(planes, C_LADDER), C_LADDER, solid)
        self.stats["ladders"] = len(ladders)

    # --- light on models ----------------------------------------------------------------------------
    def in_sun(self, p):
        """Is the first thing on the way to the sun the sky?"""
        d = self.sun[1]
        def walk(node, a, b):
            while node >= 0:
                n = self.src.nodes[node]
                pl = self.src.planes[n[0]]
                x, y = convex.dot(pl, a) - pl[3], convex.dot(pl, b) - pl[3]
                if x >= 0 and y >= 0:
                    node = n[1]
                elif x < 0 and y < 0:
                    node = n[2]
                else:
                    t = x / (x - y)
                    mid = tuple(a[i] + t * (b[i] - a[i]) for i in range(3))
                    first = walk(n[1] if x >= 0 else n[2], a, mid)
                    if first is not None:
                        return first
                    node, a = n[2] if x >= 0 else n[1], mid
            c = self.src.leaves[-1 - node][0]
            return c if c in (goldsrc.SOLID, SKY) else None
        return walk(self.src.models[0][9], p, tuple(p[i] - d[i] * 8192 for i in range(3))) == SKY

    def light_cube(self, p):
        """CGmLight::Model (gm_light.cpp), seen from the six sides."""
        if self.sun and self.in_sun((p[0], p[1], p[2] + 8)):
            rgb, way = self.sun[0], self.sun[1]
        else:
            start = (p[0], p[1], p[2] + 8)
            rgb = self.screen_light(start)
            around = [sum(self.screen_light((start[0] + x, start[1] + y, start[2]))) / 768 for x, y in ((-16, -16), (16, -16), (16, 16), (-16, 16))]
            way = convex.unit((around[0] - around[1] - around[2] + around[3], around[1] + around[0] - around[2] - around[3], -1.0))
        total = max(rgb) or 1
        shade = int(total * 0.9)
        ambient = min(int(total - shade), 128)
        shade = min(shade, 255 - ambient)
        color = [c / max(rgb) if max(rgb) else 1.0 for c in rgb]
        cube = b""
        for axis in range(3):
            for sign in (1, -1):
                value = ambient + shade
                away = (0.4953241 + sign * way[axis]) / 1.4953241
                value = min(max(value - shade * away if away > 0 else value, 0), 255)
                cube += rgbexp(*((value * c / 255) ** 2.2 for c in color))      # full light is 1 here, not 255
        return cube

    def screen_light(self, p):
        """The floor's light as the original counts it: 0 to 255 after the light style, 264 for a steady light."""
        return [min(255, round((v / 255) ** (1 / 2.2) * 1023 * 16384 / (264 * 338)) * 264 >> 8) for v in self.light_below(p)]

    def ambient(self):
        super().ambient()                          # collects the floors
        index, samples = [], []
        for i, leaf in enumerate(self.leafs):
            first = len(samples)
            if 0 < i <= self.clusters:
                b = leaf[4]
                steps = [min(4 if k < 2 else 2, max(1, round((b[k + 3] - b[k]) / 96))) for k in range(3)]
                for x in range(steps[0]):
                    for y in range(steps[1]):
                        for z in range(steps[2]):
                            t = [(v + 0.5) / n for v, n in zip((x, y, z), steps)]
                            p = tuple(b[k] + t[k] * (b[k + 3] - b[k]) for k in range(3))
                            if self.src.contents(0, p) == goldsrc.SOLID and steps != [1, 1, 1]:
                                continue
                            samples.append(self.light_cube(p) + bytes(int(v * 255) for v in t) + b"\0")
            index.append(struct.pack("<HH", len(samples) - first, first if len(samples) > first else 0))
        self.stats["light samples"] = len(samples)
        return b"".join(index), b"".join(samples)

    # --- entities -----------------------------------------------------------------------------------
    def fire(self, output, target, delay=0, kill=None, once=False):
        """The outputs that do what SUB_UseTargets does with a target and a killtarget."""
        out, times = [], 1 if once else -1
        for c in {e["classname"] for e in self.original if target and e.get("targetname") == target} - set(USE) - set(UNUSED):
            self.lost.add(f"using a {c}")
        if kill:
            out.append((output, f"{kill},Kill,,{delay:g},{times}"))
        for use in sorted({USE[e["classname"]] for e in self.original if target and e.get("targetname") == target and e["classname"] in USE}):
            # one output for each kind: Source ignores an input that an entity of that name does not have
            out.append((output, f"{target},{use},,{delay:g},{times}"))
        return out

    def translate(self, e):
        c, flags = e["classname"], int(e.get("spawnflags", 0) or 0)
        name = [("targetname", e["targetname"])] if e.get("targetname") else []
        out = [(k, v) for k, v in e.items() if k not in ("classname", "target", "killtarget", "rendermode", "renderamt")]
        mode, amount = e.get("rendermode", "0"), e.get("renderamt", "0")
        if e.get("model", "").startswith("*"):
            if self.hides(e):
                out += [("rendermode", RENDER_NONE)]
            elif mode not in ("0", "4"):
                out += [("rendermode", mode), ("renderamt", amount)]
            out = [kv for kv in out if kv[0] != "rendercolor"]
        elif mode != "0":
            out += [("rendermode", mode), ("renderamt", amount)]
        without = lambda *keys: [kv for kv in out if kv[0] not in keys]
        target, kill, delay = e.get("target"), e.get("killtarget"), float(e.get("delay", 0) or 0)

        if c == "env_render":
            return [("classname", c), *without("rendermode", "renderamt"), ("target", target),
                    ("rendermode", RENDER_NONE if self.hides(e) else mode), ("renderamt", amount if self.hides(e) else "255")]
        if c == "func_tankcontrols":                # Source's guns name the box that one uses them from
            return [("classname", c), *without("targetname"), ("target", target), ("targetname", f"{target}_controls")]
        if c == "info_player_start":                # the player's middle in the original, the feet in Source
            x, y, z = (float(v) for v in e["origin"].split())
            return [("classname", c), *without("origin"), ("origin", f"{x:g} {y:g} {z - HULL[2]:g}")]
        if c in SAME:
            return [("classname", c), *out]
        if c == "trigger_changelevel":
            return [("classname", c), *without("map"), ("map", e["map"] + "_native")] if e["map"] in NATIVE else None
        if c in MONSTERS and target:
            self.lost.add(f"the target of a {c}")
        if c in MONSTERS:                           # flags 4 and 16 mean other things in Source
            squad = [("squadname", e["netname"])] if e.get("netname") and c != "monster_scorpion" else []
            return [("classname", c), *without("netname", "rendercolor", "spawnflags", "TriggerTarget", "TriggerCondition"), *squad,
                    ("spawnflags", str(flags & ~20)), ("hitclip", str(flags >> 2 & 1)), ("prisoner", str(flags >> 4 & 1)),
                    ("gunman_trigger", e.get("TriggerCondition", "0")), *self.fire("OnGunmanTrigger", e.get("TriggerTarget"), once=True)]
        if c in ("scripted_sequence", "aiscripted_sequence"):
            # The original looks for the entity by its name in the whole map, and for a class within the radius. An aiscripted_sequence
            # only takes monsters that have nothing better to do (CCineAI::FCanOverrideState), a scripted_sequence takes any.
            named = any(o.get("targetname") == e.get("m_iszEntity") for o in self.original)
            flags |= (64 if c == "scripted_sequence" else 0) | (16 if e.get("m_iszIdle") and name else 0)
            return [("classname", "scripted_sequence"), *without("spawnflags", *(["m_flRadius"] if named else [])), ("spawnflags", str(flags)),
                    *([("m_flRadius", "0")] if named else []), *self.fire("OnEndSequence", target, delay, kill)]
        if c == "scripted_sentence":
            who = e.get("listener")
            return [("classname", c), *without("listener"), *([("listener", "!player" if who == "player" else who)] if who else []), *self.fire("OnBeginSentence", target, 0, kill)]
        if c in ("func_button", "func_rot_button"):
            move = [("movedir", e.get("angles", "0 0 0"))] if c == "func_button" else []
            flags = flags & ~64 | 4096 if c == "func_button" and flags & 64 else flags
            return [("classname", c), *without("angles", "spawnflags"), *move, ("spawnflags", str(flags | (0 if flags & 256 else 1024))),
                    *self.fire("OnIn", target, delay, kill)]
        if c == "func_illusionary":
            return [("classname", c), *without("skin")]
        if c == "infodecal":
            return [("classname", c), *without("texture"), ("texture", "decals/gunman/" + e["texture"].lstrip("{").lower())]
        if c == "item_healthkit":
            return [("classname", "item_gunman_healthkit"), *out]
        if c == "multi_manager":
            rest = [(k.split("#")[0], v) for k, v in e.items() if k not in ("classname", "origin", "targetname", "spawnflags", "wait")]
            return [("classname", "logic_relay"), *name, ("origin", e["origin"]), ("spawnflags", "2"),
                    *(o for k, v in rest for o in self.fire("OnTrigger", k, float(v)))]
        if c == "trigger_relay":
            return [("classname", "logic_relay"), *name, ("origin", e["origin"]), ("spawnflags", str(2 | flags & 1)),
                    *self.fire("OnTrigger", target, delay, kill)]
        if c == "trigger_auto":
            return [("classname", "logic_auto"), ("origin", e["origin"]), ("spawnflags", "1"), *self.fire("OnMapSpawn", target, delay, kill, True)]
        if c == "trigger_once":
            return [("classname", c), *without("spawnflags"), ("spawnflags", "1"), *self.fire("OnTrigger", target, delay, kill, True)]
        if c == "trigger_hurt":
            return [("classname", c), *without("spawnflags", "dmg", "damagetype"), ("damage", e["dmg"]), ("damagetype", e["damagetype"]),
                    ("spawnflags", "3"), ("StartDisabled", str(flags >> 1 & 1))]
        if c in ("func_breakable", "func_pushable"):
            number = int(e.get("spawnobject", 0) or 0)
            inside = INSIDE.get(number)
            if number and not inside:
                self.lost.add(f"object {number} inside a {c}")
            speed = [("maxspeed", f'{400 - min(float(e.get("friction", 0) or 0), 399):g}')] if c == "func_pushable" else []
            return [("classname", "gn_pushable" if speed else c), *without("spawnobject", "friction", "buoyancy", "gibmodel"), *speed, *([("gunman_spawnobject", inside)] if inside else []),
                    *self.fire("OnBreak", target, delay, kill, True)]
        if c in ("func_door", "func_door_rotating"):
            # Named doors ignore touches (CBaseDoor::DoorTouch), and only a "use only" door can be used. "Hit top" and "hit bottom" both fire.
            move = [("movedir", e.get("angles", "0 0 0"))] if c == "func_door" else []
            flags |= 0 if flags & DOOR_USE_ONLY else DOOR_IGNORE_USE | (0 if name else DOOR_TOUCH)
            moves, stops = int(e.get("movesnd", 0) or 0), int(e.get("stopsnd", 0) or 0)
            sounds = [(key, f"doors/{file}{n}.wav" if n else "common/null.wav") for key, file, n in (("noise1", "doormove", moves), ("noise2", "doorstop", stops))]
            if not moves and not stops:
                flags, sounds = flags | DOOR_SILENT, []
            return [("classname", c), *without("angles", "spawnflags", "movesnd", "stopsnd"), *move, *sounds, ("spawnflags", str(flags)),
                    *self.fire("OnFullyOpen", target, delay, kill), *self.fire("OnFullyClosed", target, delay, kill)]
        if c == "func_tank":
            box = any(o["classname"] == "func_tankcontrols" and o.get("target") == e.get("targetname") for o in self.original)
            return [("classname", c), *out, ("bullet_damage_vs_player", e["bullet_damage"]), *self.fire("OnFire", target),
                    *([("control_volume", e["targetname"] + "_controls")] if box else [])]
        if c == "ambient_generic":
            radius = next((r for bit, r in RADIUS.items() if flags & bit), RADIUS[4])
            return [("classname", c), *out, ("radius", str(radius))]
        if c == "env_shooter":
            return [("classname", c), *without("delay"), ("delay", str(delay or 0.1)), ("gibangles", "0 0 0"), ("Simulation", "0")]
        if c == "env_sprite":
            return [("classname", c), *out]
        if c == "env_shake":
            return [("classname", c), *out]
        if c == "env_beam":                        # widths are tenths of a unit in the original, to either side
            texture = "materials/native/" + e["texture"].split("/")[-1].rsplit(".", 1)[0] + ".vmt"
            return [("classname", c), *without("BoltWidth", "texture"), ("BoltWidth", f'{float(e["BoltWidth"]) / 5:g}'), ("texture", texture[10:])]
        return None

    def entities(self):
        world = self.original[0]
        keep = [[("classname", "worldspawn"), ("gunman_native", "1"), *((k, world[k]) for k in ("skyname", "message") if world.get(k))]]
        left, baked = {}, 0
        for e in self.original[1:]:
            c = e["classname"]
            if c in BAKED:
                baked += 1
                if e.get("targetname"):
                    self.lost.add(f"switching a {c}")
                continue
            if c == "func_ladder":                     # the movement needs the box, the brush is part of the world
                m = self.src.models[int(e["model"][1:])]
                keep.append([("classname", "gn_ladder"), ("boxmins", "%g %g %g" % tuple(m[0:3])), ("boxmaxs", "%g %g %g" % tuple(m[3:6]))])
                continue
            new = self.translate(e)
            if new is None:
                left[c] = left.get(c, 0) + 1
            else:
                keep.append(new)
        self.lost = {l for l in self.lost if l.removeprefix("using a ") not in left and (self.name[:-7], l) not in CHECKED}      # said once is enough
        self.lost |= set(left) - set(LEFT_OUT)
        self.lost |= {f"{e['monstertype']} from a monstermaker" for e in self.original if e["classname"] == "monstermaker"
                      and e.get("monstertype") and e["monstertype"] not in MONSTERS}
        if self.lost:
            raise ValueError(f"no translation for {', '.join(sorted(self.lost))}")
        self.stats["entities"] = f"{len(keep)} translated, {baked} lights in the light of the map, left out: " + ", ".join(
            f"{n} {c} ({LEFT_OUT[c]})" for c, n in sorted(left.items()))
        return "".join("{\n" + "".join(f'"{k}" "{v}"\n' for k, v in e) + "}\n" for e in keep).encode("latin-1") + b"\0"


def materials(out):
    """Beams and trails need the plain shader; the pictures are those of the converted sprites."""
    folder = Path(out) / "materials" / "native"
    folder.mkdir(parents=True, exist_ok=True)
    for name in ("flambeam", "gaussbeam1", "gaussbeam2", "muzzleflash3", "white2", "dustyred"):
        (folder / f"{name}.vmt").write_text(
            f'"UnlitGeneric"\n{{\n\t"$basetexture" "sprites/{name}"\n\t"$additive" "1"\n\t"$vertexcolor" "1"\n\t"$vertexalpha" "1"\n\t"$nocull" "1"\n}}\n')


WEAPON = """WeaponData
{
	"printname"	"%s"
	"viewmodel"	"models/%s.mdl"
	"playermodel"	"models/%s.mdl"
	"anim_prefix"	"%s"
	"bucket"	"%d"
	"bucket_position"	"0"
	"clip_size"	"%d"
	"default_clip"	"%d"
	"primary_ammo"	"%s"
	"secondary_ammo"	"None"
	"weight"	"5"
	"item_flags"	"0"
	"BuiltRightHanded"	"1"
	"AllowFlipping"	"0"
	SoundData { }
	TextureData { }
}
"""
WEAPONS = {"gausspistol": ("Gauss Pistol", "v_guasspistol", "w_gauss", "gauss", 1, -1, 35, "uranium"),
           "dml": ("DML", "v_dml", "w_dml", "bow", 5, 2, 2, "missiles")}


if __name__ == "__main__":
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    start = time.time()
    conv = NativeConverter(*sys.argv[1:])
    result = conv.convert()
    materials(sys.argv[3])
    scripts = Path(sys.argv[3]) / "scripts"
    scripts.mkdir(exist_ok=True)
    for weapon, values in WEAPONS.items():
        (scripts / f"weapon_{weapon}.txt").write_text(WEAPON % values)
    for k, v in conv.stats.items():
        print(f"{k}: {v}")
    print(f"wrote {result} ({result.stat().st_size} bytes) in {time.time() - start:.1f} s")
