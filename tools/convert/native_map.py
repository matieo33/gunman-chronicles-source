"""Convert a GoldSrc map for the native port: Source's own entities, movement and AI instead of the original game code.

  python -I native_map.py <retail rewolf folder> <map name> <output mod folder> <SDK Base bin folder>
  python -I native_map.py --data <output mod folder>      only what all maps share: beams, weapon scripts, pieces of breakables

Writes maps/<name>_native.bsp. Geometry, textures, light and visibility are those of bsp_to_source.py. Different here:
  no GMHL lump     without it the DLLs run Source's own game code. Instead a lump GNCL with the original's collision trees and light: the
                   player's movement (gn_movement.cpp) meets the world in these, standing and ducked, as in the original, and
                   the client lights models by them (gm_model.cpp)
  entities         translated to Source's entities, inputs and outputs. What has no counterpart keeps its name and is a class
                   of ours in src/game/server/gunman/native
  clipping hull    the original's hull for standing players and monsters, as clip brushes, because some walls exist only
                   there. This is for the monsters
  ladders          brushes with Source's ladder contents
  model light      for what the client does not light itself: the original's formula, worked out beforehand at several places in every leaf
See docs/NATIVE_TRIAL.md. Stops with a list if the map has anything that would be lost. With --incomplete, for test maps, it only says so.
"""
import math
import re
import struct
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convex
import goldsrc
from bsp_to_source import LINEAR, Converter, rgbexp

C_PLAYERCLIP, C_MONSTERCLIP, C_LADDER = 0x10000, 0x20000, 0x20000000
# The campaign: every map but the five of multiplayer. A level change to any other map would be left out
NATIVE = set("""cinematic1 cinematic2 cinematic3 cinematic4 city1a city1b city2a city2b city3a city3b end1 end2 mayan0a mayan0b mayan1 mayan3a mayan4 mayan6 mayan8
    rebar0a rebar0b rebar2a rebar2b rebar2c rebar2d rebar2e rebar2f rebar2g rebar2h rebar2i rebar2j rebar2k rebar2l rebar3b rebar3d rebar3e
    rust1 rust2a rust2b rust3a rust4a rust4b rust4c rust5a rust6a rust6b rust6c rust6d rust7a rust7b rust7c rust7d rust7e rust8a rust9a
    west1 west2 west3a west3b west4a west4b west5b west6a west6b west6c west6d west6e""".split())
HULL = (16.0, 16.0, 36.0)                       # half the size of hull 1
NOT_NEEDED = (0, 4, 11)                         # entities, visibility, faces of the leaves: CGmCollision and CGmLight::Model read all others
SKY = -6                                        # contents of a leaf
RENDER_NONE = "10"
# What "being used" does to an entity (its Use function in the original), as an input of Source's. Three inputs: for a use that toggles,
# one that switches on and one that switches off. Most do not ask which it is.
TOGGLE, ON, OFF = range(3)
SWITCH = ("Toggle", "TurnOn", "TurnOff")
USE = {"ambient_generic": ("ToggleSound", "PlaySound", "StopSound"), "env_shooter": "Shoot", "env_sprite": ("ToggleSprite", "ShowSprite", "HideSprite"), "func_wall_toggle": SWITCH, "func_wall": "Toggle",
       "multi_manager": "Trigger", "trigger_relay": "Trigger", "env_render": "Trigger", "env_shake": "StartShake", "env_beam": SWITCH, "light": SWITCH, "light_spot": SWITCH,
       "func_door": "Toggle", "func_water": "Toggle", "func_door_rotating": "Toggle", "func_pendulum": "Toggle", "player_speaker": "Speak",
       "entity_spritegod": "Toggle", "trigger_hurt": "Toggle", "func_breakable": "Break",
       "scripted_sequence": "GunmanUse", "aiscripted_sequence": "GunmanUse", "scripted_sentence": "BeginSentence",
       "func_button": "Press", "func_rot_button": "Press", "infodecal": "Activate",
       "func_tank": ("Deactivate", "Activate", "Deactivate"),       # a toggle in the original; all tanks of the trial's maps start active
       "func_train": "Toggle", "func_tracktrain": SWITCH, "path_track": SWITCH, "monstermaker": SWITCH, "trigger_camera": SWITCH,
       "trigger_push": "Toggle", "trigger_counter": "Count", "trigger_kill": "Trigger", "trigger_gunmanteleport": "Trigger",
       "trigger_changetarget": "Trigger", "env_explosion": "Explode", "player_loadsaved": "Reload", "env_global": ("TurnOff", "TurnOn", "Remove", "Toggle"),
       "env_message": "ShowMessage", "env_fade": "Fade", "player_togglehud": "Toggle", "player_weaponstrip": "Strip",
       "monster_sentry": SWITCH, "monster_manta": "DropBomb", "monster_targetrocket": "Launch", "player_giveitems": "Use", "env_laser": SWITCH,
       "env_spark": "Toggle", "targ_speaker": "Speak", "random_trigger": "Toggle", "target_cdaudio": "Play", "sphere_explosion": "Explode",
       "trigger_changelevel": "ChangeLevel", "func_rotating": "Toggle", "func_conveyor": "ToggleDirection", "trigger_tankeject": "Trigger"}
# Scenery of ours, which takes the original's keys. Being used reaches its own Use function.
SCENERY = {"decore_baboon", "decore_pipes", "decore_swampplants", "decore_mushroom", "decore_mushroom2", "decore_gutspile", "decore_bodygib", "decore_hatgib", "decore_ice",
           "decore_foot", "decore_sittingtubemortar", "decore_labstuff", "decore_asteroid", "decore_spacedebris", "monster_xenome_embryo", "monster_tube_embryo",
           "decore_cam", "decore_torch", "monster_dragonfly", "monster_butterfly", "decore_butterflyflock", "monster_trainingbot", "decore_explodable", "decore_pteradon",
           "meteor_god", "meteor_target", "lava_god", "entity_volcanospew", "entity_clustergod", "env_clusterExplosion",
           "entity_digitgod", "hologram_beak", "hologram_damage", "button_aiwallplug", "monster_darttrap", "monster_flashlight", "monster_tank"}
# The same for these, but Source has the name for something else
RENAMED = {"cycler": "gn_cycler", "env_bubbles": "gn_bubbles", "env_funnel": "gn_funnel", "momentary_door": "gn_leverdoor", "momentary_rot_button": "gn_lever"}
USE.update({c: "Use" for c in SCENERY | set(RENAMED)})
USE["func_tanklaserrust"] = USE["func_tank"]
AIMS = {"decore_spacedebris", "decore_cam", "monster_trainingbot", "decore_pteradon", "hologram_beak", "momentary_rot_button", "monster_tank"}   # look for their target themselves
FIRES = {"entity_digitgod": [("OnReached", "target")], "button_aiwallplug": [("OnPlugged", "target")], "hologram_beak": [("OnFail", "targetfail")],
         "hologram_damage": [("OnWin", "target"), ("OnFail", "targetfail")]}
# Being used does nothing to these: they have no Use function in the original.
UNUSED = {"trigger_autosave", "trigger_multiple", "trigger_once", "trigger_teleport", "trigger_gravity", "path_corner", "info_target", "info_teleport_destination"}
# Classes that keep their name and keys: Source has the same one, or it is one of ours.
SAME = {"func_wall", "func_wall_toggle", "trigger_autosave", "info_target", "info_teleport_destination", "info_node", "decore_cactus",
        "env_sound", "gunman_cycler", "func_pendulum", "env_render", "random_speaker", "player_speaker", "entity_spritegod",
        "func_tankcontrols", "info_landmark", "trigger_transition", "env_glow", "func_monsterclip", "decore_prickle", "demoman_mine",
        "item_armor", "player_giveitems", "ammo_buckshot", "ammo_chemical", "ammo_beamgunclip", "ammo_minigunClip",
        "ammo_dmlclip", "ammo_dmlsingle", "ammo_gaussclip", "player_togglehud",
        "info_node_air", "decore_nest", "targ_speaker", "item_gascan", "vehicle_tank_body", "vehicle_tank_turret", "vehicle_tank_barrel"}
# The weapons lie about, come out of boxes and are given; the original has older names for some
SAME |= {"weapon_dml", "weapon_beamgun", "weapon_polarisblade", "weapon_SPchemicalgun", "weapon_chemgun", "monster_tripmine", "weapon_dmlGrenade", "weapon_gausspistol", "weapon_fists", "weapon_shotgun", "weapon_minigun", "weapon_mechagun", "cust_2GaussPistolSniper", "customization_sniper",
         "cust_2MinigunCooled", "customization_coolers", "weapon_aicore"}
# Losses that were looked into and change nothing in this map.
CHECKED = {("west4a", "the target of a monster_human_bandit")}       # a gun, not a path: he cannot get there and stays (runner, 1500 ticks)
# Classes of ours that take the original's keys but not its name, because Source's own class of that name is another one.
OURS = {"func_train": "gn_train", "trigger_teleport": "gn_teleport", "trigger_push": "gn_push", "trigger_gravity": "gn_gravity",
        "env_explosion": "gn_explosion", "trigger_camera": "trigger_camera", "trigger_kill": "trigger_kill",
        "trigger_gunmanteleport": "trigger_gunmanteleport", "player_loadsaved": "gn_loadsaved", "player_weaponstrip": "gn_strip",
        "func_rotating": "gn_rotating", "env_spark": "gn_spark", "env_shooter": "gn_shooter", "target_cdaudio": "gn_cdaudio", "func_healthcharger": "gn_healthcharger",
        "monster_generic": "gn_generic", "monster_furniture": "gn_furniture", "decore_eagle": "decore_eagle", "trigger_tankeject": "trigger_tankeject",
        "monster_targetrocket": "monster_targetrocket"}
# Keys that the engine takes itself; a multi_manager's other keys are the names of its targets
ENTVARS = {"classname", "origin", "angles", "targetname", "target", "killtarget", "spawnflags", "wait", "style", "model", "netname", "message",
           "rendermode", "renderamt", "rendercolor", "renderfx", "speed", "health", "skin", "body", "globalname"}
BAKED = {"light", "light_spot", "light_environment"}
LEFT_OUT = {"trigger_changelevel": "to maps that are not native"}
MONSTERS = {"monster_human_bandit", "monster_human_demoman", "monster_scorpion", "monster_human_unarmed", "monster_raptor", "monster_human_chopper",
            "monster_largescorpion", "monster_cricket", "monster_microraptor", "monster_sentry", "monster_manta",
            "monster_scientist", "monster_human_scientist", "monster_human_gunman", "monster_aigirl", "monster_beak", "monster_beakbirther", "monster_xenome", "monster_ourano",
            "monster_maggot", "monster_critter", "monster_gator", "monster_renesaur", "monster_tube", "monster_tubequeen", "monster_hatchetfish",
            "monster_rustbit", "monster_rustbit_friendly", "monster_rustbot", "monster_rustbot_friendly", "monster_rustgunr", "monster_gunner_friendly", "monster_rustflier",
            "monster_sentry_mini", "monster_endboss"}
SQUADS = {"monster_human_bandit", "monster_human_demoman", "monster_human_unarmed", "monster_beak", "monster_xenome", "monster_tube", "monster_rustbit", "monster_rustbit_friendly",
          "monster_rustbot", "monster_rustbot_friendly", "monster_rustgunr", "monster_gunner_friendly"}      # with bits_CAP_SQUAD in the original
SENTRIES = {"monster_sentry", "monster_sentry_mini"}
CHOPPERS = {"monster_human_chopper", "monster_manta", "monster_rustflier"}             # these fly to their target
# What these fire when something of their own happens: the output, the key (or None) and the name that is the same in every map, and how
DEEDS = {"monster_scientist": [("OnCalm", "TriggerTarget", None, OFF)], "monster_beakbirther": [("OnBurst", "target", None, TOGGLE)],
         "monster_tubequeen": [("OnClimbAway", None, "tubeblocker", TOGGLE)], "monster_gunner_friendly": [("OnGunnerDeath", "target", None, TOGGLE)],
         "monster_rustflier": [("OnCrash", "triggerondeath", None, TOGGLE)],
         "monster_endboss": [("OnKatagunLost", "target", None, TOGGLE), ("OnKataHitPlayer", None, "katahitplayer", TOGGLE), ("OnKataHitGunner", None, "katahitgunner", TOGGLE),
                             ("OnKataHitTank", None, "katahitwithvehicle", TOGGLE), ("OnKataHitEmptyTank", None, "katahitwithoutvehicle", TOGGLE)]}
USE["monster_sentry_mini"] = SWITCH
for c in MONSTERS | {"monster_generic", "monster_furniture"}:      # CBaseMonster::MonsterUse, or its own
    USE.setdefault(c, "Use")
# What else a monstermaker can make
MADE = SCENERY | {"decore_cactus", "decore_prickle", "demoman_mine", "item_gunman_healthkit", "item_armor"} | {c for c in SAME if c.startswith(("ammo_", "weapon_", "cust"))}
# What a broken box leaves behind: CBreakable::pSpawnObjects of the original, as far as we have it
INSIDE = {2: "item_gunman_healthkit", 3: "weapon_fists", 4: "weapon_shotgun", 5: "weapon_SPchemicalgun", 6: "weapon_beamgun", 7: "weapon_minigun", 8: "weapon_dml", 10: "ammo_buckshot", 11: "ammo_chemical", 12: "ammo_beamgunclip",
          13: "ammo_minigunClip", 14: "ammo_dmlclip", 9: "weapon_gausspistol", 15: "ammo_gaussclip", 16: "weapon_gausspistol", 17: "entity_clustergod", 18: "cust_2MinigunCooled",
          19: "cust_2GaussPistolSniper", 20: "item_armor"}
DOOR_USE_ONLY, DOOR_TOUCH, DOOR_SILENT, DOOR_IGNORE_USE = 256, 1024, 4096, 32768
# Attenuation 2, 1.25 and 0.8 as the radius that gives the same sound level in Source (50 + 20 / attenuation)
RADIUS = {2: 360, 4: 720, 8: 2025}


def atof(text):
    """As the original reads a number: nothing where there is none."""
    m = re.match(r"\s*[-+]?(\d+\.?\d*|\.\d+)", text)
    return float(m[0]) if m else 0.0


class NativeConverter(Converter):
    def __init__(self, game, name, out, sdk_bin, incomplete=False):
        super().__init__(game, name, out, sdk_bin)
        self.incomplete = incomplete               # for test maps: say what is lost, but go on
        self.original = [dict(e) for e in self.src.entities]
        self.name += "_native"
        self.lost = set()                          # what the original does and the translation would not; the conversion stops then
        # A brush that is only ever hidden needs no second model; env_render of ours hides it as an entity.
        self.src.entities = [e for e in self.src.entities if not (dict(e).get("classname") == "env_render" and self.hides(dict(e)))]
        # CMultiSource::Register: a switch for each entity that fires it, in the map's order, and then for each multi_manager
        self.switches = {}
        for name in {e["targetname"] for e in self.original if e["classname"] == "multisource" and e.get("targetname")}:
            by = [i for i, e in enumerate(self.original) if e.get("target") == name]
            by += [i for i, e in enumerate(self.original) if e["classname"] == "multi_manager" and any(k.split("#")[0] == name for k in e)]
            self.switches[name] = by[:32]
        # trigger_changetarget: the entities whose target can change (the first of that name) fire a gn_choice instead
        self.choices = {}
        for e in self.original:
            if e["classname"] == "trigger_changetarget" and e.get("target"):
                i = next((i for i, o in enumerate(self.original) if o.get("targetname") == e["target"]), None)
                if i is not None and self.original[i]["classname"] not in ("path_corner", "path_track", "monster_tank") and (e.get("m_iszNewTarget") or self.original[i].get("target")):
                    self.choices.setdefault(i, []).append(e.get("m_iszNewTarget", ""))
        self.current, self.how = 0, TOGGLE         # the entity that is being translated and how it uses its targets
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
        return bytes(20) + goldsrc.without_pixels(self.src, NOT_NEEDED)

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
        out, times, uses, kinds = [], 1 if once else -1, {}, []       # uses: which of the kinds each input is meant for
        if kill:
            out.append((output, f"{kill},Kill,,{delay:g},{times}"))
        if target and target.endswith("@target"):
            uses["Fire,"] = []
        for i, e in enumerate(self.original):
            c, name = e["classname"], e.get("targetname")
            kind = f"@{i}"                         # the class that it becomes: entities() knows it in the end
            if c == "monstermaker" and target and name != target and e.get("netname") == target:     # what it makes gets that name
                kind = c = e["monstertype"]
                name = target
            if not target or name != target:
                continue
            kinds.append(kind)
            if c in UNUSED:
                continue
            if c == "multisource":                 # who is not registered, as what SUB_UseTargets leaves behind for a delay, has the last switch
                switches = self.switches[target]
                known = self.current in switches and (not delay or self.original[self.current]["classname"] == "multi_manager")
                use = f"Switch,{switches.index(self.current) if known else len(switches) - 1}"
            elif c not in USE:
                self.lost.add(f"using a {c}")
                continue
            else:
                use = USE[c]
                how = self.how if c != "env_global" else min(int(e.get("triggermode", 0) or 0), 3)
                use = (use if isinstance(use, str) else use[how]) + ","
            uses.setdefault(use, []).append(kind)
        # One output for each input. An entity of another kind may know that input too, so it says who must not listen (CBaseEntity::InputGunman)
        for use, own in uses.items():
            others = [k for k in dict.fromkeys(kinds) if k not in own] if use.endswith(",") and own else []
            if others:
                use = f"GunmanInput,{use[:-1]} <{' '.join(others)}><{' '.join(dict.fromkeys(own))}>"
            out.append((output, f"{target},{use},{delay:g},{times}"))
        return out

    def listeners(self, value):
        """Puts the names of the classes into what fire() wrote, now that they are known."""
        m = re.search(r"GunmanInput,(\S+) <(.*?)><(.*?)>", value)
        if not m:
            return value
        others, own = ({self.became.get(k, k) for k in m[g].split()} for g in (2, 3))
        others = sorted(others - own - {None})
        new = f"GunmanInput,{m[1]} {' '.join(others)}" if others else f"{m[1]},"
        self.stats["inputs for one kind only"] = self.stats.get("inputs for one kind only", 0) + bool(others)
        if len(new) > 250:
            raise ValueError(f"too many kinds share a name: {value}")
        return value[:m.start()] + new + value[m.end():]

    def choice(self, i):
        """What an entity fires whose target can change."""
        names = list(dict.fromkeys(n for n in [self.original[i].get("target", ""), *self.choices[i]] if n))
        if len(names) > 8:
            raise ValueError(f"{self.original[i]['targetname']} has more than 8 targets")
        e = [("classname", "gn_choice"), ("targetname", self.original[i]["targetname"] + "@target"), ("target", self.original[i].get("target", ""))]
        delay = float(self.original[i].get("delay", 0) or 0)
        for k, n in enumerate(names):
            # the delay has passed already, but it still decides which switch of a multisource it is
            fired = [(o, ",".join((v.split(",")[0], v.split(",")[1], v.split(",")[2], "0", "-1"))) for o, v in self.fire(f"OnFire{k}", n, delay)]
            e += [(f"choice{k}", n), *fired]
        return e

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
            # Monsters see through whatever is not drawn as solid, except FL_WORLDBRUSH. An opaque fence (mode 4) is only known by this key.
            if mode != "0" and c not in ("func_wall", "func_wall_toggle", "func_conveyor") and (c, e.get("material")) != ("func_breakable", "7"):
                out += [("gn_seethrough", "1")]
        elif mode != "0":
            out += [("rendermode", mode), ("renderamt", amount)]
        # the original draws models without a colour, except a glowing shell, and black sprites white
        if c not in ("env_render", "env_beam", "env_laser", "env_fade", "player_loadsaved") and (
                e.get("rendercolor", "").split() == ["0"] * 3 or not c.startswith(("env_", "cycler_sprite"))) and e.get("renderfx") != "19":
            out = [kv for kv in out if kv[0] != "rendercolor"]
        without = lambda *keys: [kv for kv in out if kv[0] not in keys]
        target, kill, delay = e.get("target"), e.get("killtarget"), float(e.get("delay", 0) or 0)
        if self.current in self.choices:
            target = e["targetname"] + "@target"

        if c == "env_render":
            return [("classname", c), *without("rendermode", "renderamt"), ("target", target),
                    ("rendermode", RENDER_NONE if self.hides(e) else mode), ("renderamt", amount)]       # CGnRender knows when the amount doesn't count
        if c == "func_tankcontrols":                # Source's guns name the box that one uses them from
            return [("classname", c), *without("targetname"), ("target", target), ("targetname", f"{target}_controls")]
        if c == "info_player_start":                # the player's middle in the original, the feet in Source
            x, y, z = (float(v) for v in e["origin"].split())
            return [("classname", c), *without("origin"), ("origin", f"{x:g} {y:g} {z - HULL[2]:g}")]
        if c in SAME:
            return [("classname", c), *out]
        if c in SCENERY or c in RENAMED:
            self.how = ON
            fired = self.fire("OnBotDeath", "bradybunch") if c == "monster_trainingbot" else [o for output, key in FIRES.get(c, []) for o in self.fire(output, e.get(key))]
            return [("classname", RENAMED.get(c, c)), *without("targetfail"), *([("target", target)] if c in AIMS and target else []), *fired]
        if c == "trigger_changelevel":
            return [("classname", c), *without("map", "spawnflags"), ("map", e["map"].lower() + "_native"), ("spawnflags", str(flags & 2))] if e["map"].lower() in NATIVE else None
        walks = any(o.get("targetname") == target and o["classname"] in ("path_corner", "scripted_sequence") for o in self.original)     # MonsterInit
        if c in MONSTERS - CHOPPERS - SENTRIES and target and not walks and not any(key == "target" for _, key, _, _ in DEEDS.get(c, [])):
            self.lost.add(f"the target of a {c}")
        if c in SENTRIES and target:                # used on, off and on again
            for output, how in (("OnDeploy", ON), ("OnRetire", OFF), ("OnSentryDeath", ON)):
                self.how = how
                out += self.fire(output, target)
        if c in MONSTERS:                           # flags 4 and 16 mean other things in Source
            squad = [("squadname", e["netname"])] if e.get("netname") and c in SQUADS else []
            squad += [("target", target)] if c not in SENTRIES and target and (walks or c in CHOPPERS) else []
            deeds = []
            for output, key, fixed, how in DEEDS.get(c, []):
                self.how = how
                deeds += self.fire(output, target if key == "target" else e.get(key) if key else fixed)
            self.how = TOGGLE
            if c == "monster_rustflier":            # the first corner's message, when it sets out
                deeds += self.fire("OnFirstCorner", next((o.get("message") for o in self.original if target and o.get("targetname") == target), None))
            return [("classname", c), *without("netname", "rendercolor", "spawnflags", "TriggerTarget", "TriggerCondition", "triggerondeath"), *squad, *deeds,
                    ("spawnflags", str(flags & ~20)), ("hitclip", str(flags >> 2 & 1)), ("prisoner", str(flags >> 4 & 1)),
                    ("gunman_trigger", e.get("TriggerCondition", "0")), *self.fire("OnGunmanTrigger", e.get("TriggerTarget"), once=True)]
        if c in ("scripted_sequence", "aiscripted_sequence"):
            # The original looks for the entity by its name in the whole map, and for a class within the radius. An aiscripted_sequence
            # only takes monsters that have nothing better to do (CCineAI::FCanOverrideState), a scripted_sequence takes any.
            who = [o for o in self.original if e.get("m_iszEntity") in ([o.get("targetname"), o.get("netname")] if o["classname"] == "monstermaker" else [o.get("targetname")])]
            named = bool(who)
            flies = any(o.get("monstertype", o["classname"]) in CHOPPERS for o in who)     # then it leads to the first corner of the way
            flags |= (64 if c == "scripted_sequence" else 0) | (16 if e.get("m_iszIdle") and name else 0)
            # m_bAbsoluteControl is on where the map says nothing (the constructor of CCineMonster, scripted.cpp:158): such a script takes a monster
            # away from another one. An aiscripted_sequence never does (CCineAI::FCanOverrideState)
            control = e.get("m_bAbsoluteControl", "1") if c == "scripted_sequence" else "0"
            return [("classname", "scripted_sequence"), *without("spawnflags", "m_bAbsoluteControl", *(["m_flRadius"] if named else [])), ("spawnflags", str(flags)),
                    ("m_bAbsoluteControl", control),
                    *([("m_flRadius", "0")] if named else []), *([("target", target)] if flies and target else []), *self.fire("OnEndSequence", target, delay, kill)]
        if c == "scripted_sentence":
            who = e.get("listener")
            return [("classname", c), *without("listener", "delay"), ("delay", e.get("duration", "0")),      # Source's "delay" is how long it lasts; the original's lies before the target
                    *([("listener", "!player" if who == "player" else who)] if who else []), *self.fire("OnBeginSentence", target, delay, kill)]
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
            rest = sorted(((k.split("#")[0], atof(v)) for k, v in [kv for kv in e.items() if kv[0] not in ENTVARS][:16]), key=lambda kv: kv[1])
            return [("classname", c), *name, ("origin", e["origin"]), ("spawnflags", str(flags & 1)), ("count", str(len(rest))),
                    *(o for i, (k, v) in enumerate(rest) for o in ((f"delay{i}", f"{v:g}"), *self.fire(f"OnTime{i}", k)))]
        if c == "multisource":                     # fires what depends on it only on, if there is a global state
            self.how = ON if e.get("globalstate") else TOGGLE
            return [("classname", "gn_multisource"), *name, ("origin", e["origin"]), ("total", str(len(self.switches[e["targetname"]]))),
                    *([("globalstate", e["globalstate"])] if e.get("globalstate") else []), *self.fire("OnTrigger", target, delay, kill)]
        if c == "trigger_changetarget":            # its own delay and killtarget do nothing in the original
            i = next((i for i, o in enumerate(self.original) if o.get("targetname") == target), None)
            to = [] if i is None else [("OnTrigger", f"{target}{'@target' if i in self.choices else ''},GunmanTarget,{e.get('m_iszNewTarget', '')},0,-1")]
            return [("classname", "logic_relay"), *name, ("origin", e["origin"]), ("spawnflags", "2"), *to]
        if c == "env_global":
            return [("classname", c), *out]
        if c in ("light", "light_spot"):           # the switch of a light style; the light itself is in the map's light
            return [("classname", "light"), *name, ("origin", e["origin"]), ("style", e["style"]), ("spawnflags", str(flags & 1)),
                    *([("pattern", e["pattern"])] if e.get("pattern") else [])]
        if c == "trigger_counter":
            return [("classname", c), *without("delay", "spawnflags"), *self.fire("OnTrigger", target, delay, kill)]
        if c == "path_corner":
            return [("classname", "gn_corner"), *without("message"), ("target", e.get("target", "")), *self.fire("OnPass", e.get("message"))]
        if c == "path_track":
            return [("classname", "gn_track"), *without("message", "netname"), ("target", e.get("target", "")),
                    *self.fire("OnPass", e.get("message")), *self.fire("OnDeadEnd", e.get("netname"))]
        if c == "func_tracktrain":
            return [("classname", "gn_tracktrain"), *without("volume"), ("trainvolume", f'{int(float(e.get("volume", 0) or 0)) / 10:g}'), ("target", e.get("target", ""))]
        if c in ("trigger_multiple", "trigger_once"):
            return [("classname", "gn_trigger"), *without("wait"), ("wait", "-1" if c == "trigger_once" else e.get("wait", "0")),
                    *self.fire("OnTrigger", target, delay, kill)]
        if c == "monstermaker":
            kind = {"item_healthkit": "item_gunman_healthkit"}.get(e["monstertype"], e["monstertype"])
            if kind not in MONSTERS | MADE:
                self.lost.add(f"{kind} from a monstermaker")
                return None
            count, fade = int(e.get("monstercount", 0) or 0), int(e.get("fadestatus", -1) or 0)
            return [("classname", c), *without("monstertype", "fadestatus"), ("monstertype", kind),
                    ("fades", str(int(fade == 1 or fade == -1 and count != 1))), *self.fire("OnMake", target)]
        if c in OURS:
            fired = self.fire("OnEnd", target) if c == "trigger_camera" else [("renderamt", amount)] if c == "player_loadsaved" else []
            if c == "func_rotating":                # sic: the original knows only the key "Volume", so all are as loud as can be
                out = [o for o in out if o[0] != "volume"]
            return [("classname", OURS[c]), *out, *([("target", e["target"])] if target else []), *fired]
        if c in ("vehicle_tank", "random_trigger", "trigger_tank", "trigger_tankshell", "trigger_tankoutofgas"):
            return [("classname", c), *out, *self.fire("OnFirstUse" if c == "vehicle_tank" else "OnTrigger", target, *((delay, kill) if c.startswith("trigger") else ()))]
        if c == "func_conveyor":
            return [("classname", c), *without("angles"), ("movedir", e.get("angles", "0 0 0"))]
        if c == "sphere_explosion":
            return [("classname", c), *out]
        if c == "env_message":
            return [("classname", "gn_message"), *out, *self.fire("OnShowMessage", target)]
        if c == "env_fade":                        # fades to and from "renderamt", whatever the render mode
            return [("classname", "gn_fade"), *without("renderamt", "rendermode"), ("renderamt", amount), *self.fire("OnBeginFade", target)]
        if c == "trigger_relay":
            self.how = self.type(e)
            return [("classname", "logic_relay"), *name, ("origin", e["origin"]), ("spawnflags", str(2 | flags & 1)),
                    *self.fire("OnTrigger", target, delay, kill)]
        if c == "trigger_auto":
            self.how = self.type(e)
            return [("classname", c), *without("triggerstate", "delay"), *self.fire("OnTrigger", target, delay, kill)]
        if c == "trigger_hurt":
            who = 2 if flags & 8 else 1 if flags & 32 else 3                    # 1: players, 2: monsters
            hurt = ("OnHurtPlayer",) if flags & 16 else ("OnHurtPlayer", "OnHurt")
            return [("classname", c), *without("spawnflags", "dmg", "damagetype"), ("damage", e.get("dmg", "0")), ("damagetype", e.get("damagetype", "0")),
                    ("spawnflags", str(who)), ("StartDisabled", str(flags >> 1 & 1)),
                    *(kv for o in hurt for kv in self.fire(o, target, delay, kill, bool(flags & 1)))]
        if c in ("func_breakable", "func_pushable"):
            number = int(e.get("spawnobject", 0) or 0)
            inside = INSIDE.get(number)
            if number and not inside:
                self.lost.add(f"object {number} inside a {c}")
            speed = [("maxspeed", f'{400 - min(float(e.get("friction", 0) or 0), 399):g}')] if c == "func_pushable" else []
            return [("classname", "gn_pushable" if speed else c), *without("spawnobject", "friction", "explosion", *(() if speed else ("buoyancy",))), *speed, *([("PressureDelay", f"{delay or 0.1:g}")] if flags & 4 else []), *([("gunman_spawnobject", inside)] if inside else []),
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
        if c == "func_water":                      # a door as well, but silent, and nothing can touch it
            blends = [("rendermode", "2"), ("renderamt", amount)] if mode not in ("0", "4") and not self.hides(e) else [("rendermode", RENDER_NONE)] if self.hides(e) else []
            return [("classname", "gn_water"), *without("angles", "spawnflags", "WaveHeight", "skin", "rendermode", "renderamt"), *blends, ("adds", str(int(mode == "5"))),
                    ("wave", f'{atof(e.get("WaveHeight", "0")) / 8:g}'), ("liquid", e.get("skin", "0")), ("number", e["model"][1:]), ("movedir", e.get("angles", "0 0 0")),
                    ("spawnflags", str(flags | DOOR_SILENT)), *self.fire("OnFullyOpen", target, delay, kill), *self.fire("OnFullyClosed", target, delay, kill)]
        if c in ("func_tank", "func_tanklaserrust"):
            box = any(o["classname"] == "func_tankcontrols" and o.get("target") == e.get("targetname") for o in self.original)
            kind = [("classname", "gn_rustlaser"), *without("laserentity", "firerate"), ("firerate", "100")] if c == "func_tanklaserrust" else [("classname", c), *out]
            return [*kind, ("bullet_damage_vs_player", e["bullet_damage"]), *self.fire("OnFire", target),
                    *([("control_volume", e["targetname"] + "_controls")] if box else [])]
        if c == "ambient_generic":
            radius = next((r for bit, r in RADIUS.items() if flags & bit), RADIUS[4])
            return [("classname", c), *out, ("radius", str(radius))]
        if c == "env_shooter":
            return [("classname", "gn_shooter"), *out]
        if c == "env_sprite":
            return [("classname", c), *out]
        if c == "env_shake":
            return [("classname", c), *out]
        if c == "env_laser":
            texture = self.beam(e)
            return [("classname", c), *without("width", "texture"), ("width", f'{float(e["width"]) / 5:g}'), ("texture", texture)]
        if c == "env_beam":                        # widths are tenths of a unit in the original, to either side
            return [("classname", c), *without("BoltWidth", "texture"), ("BoltWidth", f'{float(e["BoltWidth"]) / 5:g}'), ("texture", self.beam(e))]
        return None

    def beam(self, e):
        texture = e["texture"].split("/")[-1].rsplit(".", 1)[0].lower()
        if texture not in BEAMS:
            self.lost.add(f"a beam with the picture {texture}")
        return f"native/{texture}.vmt"

    @staticmethod
    def type(e):
        """How a trigger_relay or trigger_auto uses its target: without the key it switches off (CTriggerRelay::KeyValue, triggers.cpp)."""
        return {"0": OFF, "2": TOGGLE}.get(e["triggerstate"], ON) if "triggerstate" in e else OFF

    def entities(self):
        world = self.original[0]
        sun = [("gunman_sun", " ".join(f"{v:g}" for v in (*self.sun[0], *self.sun[1])))] if self.sun else []
        ways = [("gunman_ways", self.ways())] if self.others else []
        keep = [[("classname", "worldspawn"), ("gunman_native", "1"), *sun, *ways, *((k, world[k]) for k in ("skyname", "message") if world.get(k))]]
        opening = [(k, world[k]) for k in ("gametitle", "startdark", "chaptertitle") if world.get(k, "0") not in ("", "0")]
        if opening:                                # CWorld::KeyValue
            keep.append([("classname", "gn_opening"), *opening])
        left, baked, self.became = {}, 0, {}
        for i, e in enumerate(self.original[1:], 1):
            c = e["classname"]
            if c in BAKED:
                baked += 1
                if not e.get("targetname") or int(e.get("style", 0) or 0) < 32:       # CLight::Use only knows the styles that the compiler gave
                    continue
            if c == "func_ladder":                     # the movement needs these, the brush is part of the world
                m = self.src.models[int(e["model"][1:])]
                keep.append([("classname", "gn_ladder"), ("boxmins", "%g %g %g" % tuple(m[0:3])), ("boxmaxs", "%g %g %g" % tuple(m[3:6])),
                             ("number", e["model"][1:])])
                continue
            self.current, self.how = i, TOGGLE
            new = self.translate(e)
            self.became[f"@{i}"] = new and new[0][1]
            if new is None:
                left[c] = left.get(c, 0) + 1
                continue
            # Source fires the outputs of a name from the last to the first
            outputs = [kv for kv in new if kv[0].startswith("On") and kv[1].count(",") == 4]
            keep.append([kv for kv in new if kv not in outputs] + outputs[::-1])
            if i in self.choices:
                keep.append(self.choice(i))
        self.lost = {l for l in self.lost if l.removeprefix("using a ") not in left and (self.name[:-7], l) not in CHECKED}      # said once is enough
        self.lost |= set(left) - set(LEFT_OUT)
        if self.lost and self.incomplete:
            self.stats["LOST"] = ", ".join(sorted(self.lost))
        elif self.lost:
            raise ValueError(f"no translation for {', '.join(sorted(self.lost))}")
        self.stats["entities"] = f"{len(keep)} translated, {baked} lights in the light of the map, left out: " + ", ".join(
            f"{n} {c} ({LEFT_OUT.get(c, 'no translation')})" for c, n in sorted(left.items()))
        return "".join("{\n" + "".join(f'"{k}" "{self.listeners(v)}"\n' for k, v in e) + "}\n" for e in keep).encode("latin-1") + b"\0"


# Every picture that an env_beam of the 72 maps has, and those of the weapons and effects. A beam without one ends the game.
BEAMS = {"laserbeam", "lgtning", "beamlight1", "beamlight2", "drips1", "drips2", "flambeam", "smoke", "flare1", "firebeam", "gaussbeam1", "gaussbeam2",
         "muzzleflash3", "dmlsmoke", "white2", "dustyred", "xbeam1", "zbeam5"}


def materials(out):
    """Beams and trails need the plain shader; the pictures are those of the converted sprites."""
    folder = Path(out) / "materials" / "native"
    folder.mkdir(parents=True, exist_ok=True)
    for name in sorted(BEAMS):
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
WEAPONS = {"gausspistol": ("Gauss Pistol", "v_guasspistol", "w_gauss", "python", 1, -1, 35, "uranium"),
           "dml": ("DML", "v_dml", "w_dml", "bow", 5, 2, 2, "missiles"),
           "dmlGrenade": ("DML Grenade", "v_grenade", "w_grenade", "crowbar", 6, -1, 0, "missiles"),
           "shotgun": ("Shotgun", "v_shotgun", "w_shotgun", "shotgun", 2, -1, 16, "gunman_buckshot"),
           "minigun": ("Minigun", "v_mechagun", "w_mechagun", "mp5", 3, -1, 30, "9mm"),
           "beamgun": ("Beam Gun", "v_beam", "w_beam", "egon", 4, -1, 20, "battery"),
           "SPchemicalgun": ("Chemical Gun", "v_chemgun", "w_chemgun", "hive", 7, -1, 10, "ChemicalAcid"),
           "aicore": ("AI Core", "v_aicore", "w_aicore", "aicore", 8, -1, -1, "None"),
           "fists": ("Fists", "v_hands", "w_knife", "crowbar", 0, -1, -1, "None"),
           "cust_2GaussPistolSniper": ("Sniper Case", "w_snipercase", "w_snipercase", "python", 0, -1, -1, "None"),
           "cust_2MinigunCooled": ("Coolers", "w_coolers", "w_coolers", "mp5", 0, -1, -1, "None")}


def weapons(out):
    scripts = Path(out) / "scripts"
    scripts.mkdir(exist_ok=True)
    for weapon, values in WEAPONS.items():
        (scripts / f"{'' if weapon.startswith('cust') else 'weapon_'}{weapon}.txt").write_text(WEAPON % values)


def pieces(out):
    """Broken wood, stone and metal fall into the original's pieces, not HL2's: changes the propdata.txt of Valve's empty mod."""
    file = Path(out) / "scripts" / "propdata.txt"
    text = file.read_bytes().decode("latin-1")
    for group, model in (("WoodChunks", "woodgibs"), ("ConcreteChunks", "rockgibs"), ("MetalChunks", "metalgibs")):
        text, count = re.subn(r'("%s"\s*\{)[^}]*\}' % group, lambda m: f'{m[1]}\r\n\t\t\t"models/{model}.mdl"\t"1"\r\n\t\t}}', text)
        if count != 1:
            sys.exit(f"{file} has no {group}")
    file.write_bytes(text.encode("latin-1"))


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--data":
        materials(sys.argv[2])
        weapons(sys.argv[2])
        pieces(sys.argv[2])
        sys.exit()
    incomplete = "--incomplete" in sys.argv
    args = [a for a in sys.argv[1:] if a != "--incomplete"]
    if len(args) != 4:
        sys.exit(__doc__)
    start = time.time()
    conv = NativeConverter(*args, incomplete)
    result = conv.convert()
    materials(args[2])
    weapons(args[2])
    for k, v in conv.stats.items():
        print(f"{k}: {v}")
    print(f"wrote {result} ({result.stat().st_size} bytes) in {time.time() - start:.1f} s")
