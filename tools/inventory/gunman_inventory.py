#!/usr/bin/env python3
"""Read-only inventory of an original Gunman Chronicles `rewolf` folder.

Usage:
    python -I gunman_inventory.py <rewolf dir> <sdk dir> <output dir>

Parses BSP v30, studio model v10, SPR v2, WAD3 and RIFF WAVE headers and writes
metadata only (names, counts, hashes); no game content is copied.
Never writes inside the game folder.
"""
import collections
import csv
import hashlib
import json
import re
import struct
import sys
from pathlib import Path

LUMPS = ["entities", "planes", "textures", "vertexes", "visibility", "nodes",
         "texinfo", "faces", "lighting", "clipnodes", "leafs", "marksurfaces",
         "edges", "surfedges", "models"]
LUMP_SIZE = {"planes": 20, "vertexes": 12, "nodes": 24, "texinfo": 40,
             "faces": 20, "clipnodes": 8, "leafs": 28, "models": 64}


def cstr(raw):
    return raw.split(b"\0", 1)[0].decode("latin-1")


def parse_entities(text):
    """Entity lump -> list of key/value pair lists (duplicate keys are kept)."""
    ents, cur = [], None
    for m in re.finditer(r'"([^"]*)"|([{}])', text):
        if m.group(2) == "{":
            cur, key = [], None
        elif m.group(2) == "}":
            if cur is not None:
                ents.append(cur)
            cur = None
        elif cur is not None:
            if key is None:
                key = m.group(1)
            else:
                cur.append((key, m.group(1)))
                key = None
    return ents


def parse_bsp(data):
    version = struct.unpack_from("<i", data)[0]
    if version != 30:
        raise ValueError(f"BSP version {version}")
    lumps = {n: struct.unpack_from("<ii", data, 4 + 8 * i) for i, n in enumerate(LUMPS)}
    info = {n: ln // LUMP_SIZE[n] for n, (_, ln) in lumps.items() if n in LUMP_SIZE}
    info["lighting_bytes"] = lumps["lighting"][1]
    info["visibility_bytes"] = lumps["visibility"][1]
    off, ln = lumps["entities"]
    info["ents"] = parse_entities(data[off:off + ln].decode("latin-1"))
    off, ln = lumps["textures"]
    textures = []
    if ln:
        for rel in struct.unpack_from(f"<{struct.unpack_from('<i', data, off)[0]}i", data, off + 4):
            if rel < 0:
                continue
            name, w, h, mip0 = struct.unpack_from("<16sIII", data, off + rel)
            textures.append((cstr(name), w, h, mip0 != 0))
    info["textures"] = textures
    return info


def parse_mdl(data):
    magic, version = struct.unpack_from("<4si", data)
    if magic == b"IDSQ":
        return {"kind": "sequence group", "version": version}
    if magic != b"IDST":
        raise ValueError(f"magic {magic!r}")
    ints = struct.unpack_from("<27i", data, 136)
    keys = ["flags", "bones", "boneindex", "bonecontrollers", "bcindex", "hitboxes", "hbindex",
            "sequences", "seqindex", "seqgroups", "sgindex", "textures", "texindex", "texdataindex",
            "skinrefs", "skinfamilies", "skinindex", "bodyparts", "bpindex", "attachments", "atindex",
            "soundtable", "soundindex", "soundgroups", "sgi", "transitions", "transindex"]
    h = dict(zip(keys, ints))
    out = {k: h[k] for k in ("flags", "bones", "bonecontrollers", "hitboxes", "sequences", "seqgroups",
                             "textures", "skinfamilies", "bodyparts", "attachments", "transitions")}
    out.update(kind="model", version=version, events=0, seqs=[])
    for i in range(h["sequences"]):
        o = h["seqindex"] + 176 * i
        label, fps, _flags, act, _w, nev, evi, nframes = struct.unpack_from("<32sf6i", data, o)
        events = [struct.unpack_from("<ii", data, evi + 76 * e) for e in range(nev)]
        out["events"] += nev
        out["seqs"].append({"name": cstr(label), "fps": round(fps, 3), "frames": nframes,
                            "activity": act, "events": events})
    return out


def parse_spr(data):
    magic, version, typ, texfmt, _r, w, h, frames = struct.unpack_from("<4s3if3i", data)
    if magic != b"IDSP":
        raise ValueError(f"magic {magic!r}")
    return {"version": version, "type": typ, "texformat": texfmt, "width": w, "height": h, "frames": frames}


def parse_wav(data):
    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise ValueError("not RIFF/WAVE")
    out, pos = {"cue": False, "smpl": False}, 12
    while pos + 8 <= len(data):
        cid, size = struct.unpack_from("<4sI", data, pos)
        if cid == b"fmt ":
            f, ch, rate, _bps, _align, bits = struct.unpack_from("<HHIIHH", data, pos + 8)
            out.update(format=f, channels=ch, rate=rate, bits=bits)
        elif cid == b"cue ":
            out["cue"] = True
        elif cid == b"smpl":
            out["smpl"] = True
        pos += 8 + size + (size & 1)
    if "format" not in out:
        raise ValueError("no fmt chunk")
    return out


def parse_wad(data):
    magic, n, off = struct.unpack_from("<4sii", data)
    if magic not in (b"WAD3", b"WAD2"):
        raise ValueError(f"magic {magic!r}")
    entries = []
    for i in range(n):
        pos, _d, _size, typ, _c, name = struct.unpack_from("<iiibb2x16s", data, off + 32 * i)
        dims = struct.unpack_from("<II", data, pos + 16) if typ == 0x43 else (0, 0)
        entries.append((cstr(name), typ, *dims))
    return {"magic": magic.decode(), "entries": entries}


PARSERS = {".bsp": parse_bsp, ".mdl": parse_mdl, ".spr": parse_spr, ".wav": parse_wav, ".wad": parse_wad}


def sdk_entities(sdk):
    """classname -> (C++ class, file:line), only for files the server project compiles."""
    dsp = (sdk / "dlls" / "hl.dsp").read_text("latin-1").lower()
    found, dead = {}, {}
    for cpp in sorted((sdk / "dlls").rglob("*.cpp")):
        target = found if re.search(r"[\\/=]" + re.escape(cpp.name.lower()), dsp) else dead
        for no, line in enumerate(cpp.read_text("latin-1").splitlines(), 1):
            m = re.match(r"\s*LINK_ENTITY_TO_CLASS\(\s*(\w+)\s*,\s*(\w+)", line)
            if m:
                target.setdefault(m.group(1), (m.group(2), f"{cpp.relative_to(sdk).as_posix()}:{no}"))
    return found, dead


def main():
    game, sdk, out = (Path(a).resolve() for a in sys.argv[1:4])
    if out == game or game in out.parents:
        sys.exit("refusing to write inside the game folder")
    out.mkdir(parents=True, exist_ok=True)

    files, errors = [], []
    parsed = collections.defaultdict(dict)
    for p in sorted(game.rglob("*")):
        if not p.is_file():
            continue
        data, rel = p.read_bytes(), p.relative_to(game).as_posix()
        files.append((rel, len(data), hashlib.sha256(data).hexdigest()))
        parser = PARSERS.get(p.suffix.lower())
        if parser:
            try:
                parsed[p.suffix.lower()][rel] = parser(data)
            except (ValueError, struct.error) as e:
                errors.append((rel, str(e)))

    def write_csv(name, header, rows):
        with open(out / name, "w", newline="", encoding="utf-8") as f:
            w = csv.writer(f, lineterminator="\n")
            w.writerow(header)
            w.writerows(rows)

    write_csv("files.csv", ["path", "bytes", "sha256"], files)

    maps = {k: v for k, v in parsed[".bsp"].items() if k.lower().startswith("maps/")}
    linked, dead = sdk_entities(sdk)
    uses, in_maps = collections.Counter(), collections.defaultdict(set)
    keys = collections.defaultdict(collections.Counter)
    transitions, maprows, texnames = [], [], {}
    for rel, b in maps.items():
        name = Path(rel).stem.lower()
        for ent in b["ents"]:
            d = dict(ent)
            cls = d.get("classname", "")
            uses[cls] += 1
            in_maps[cls].add(name)
            for k, _ in ent:
                keys[cls][k] += 1
            if cls == "trigger_changelevel":
                transitions.append((name, d.get("map", "").lower(), d.get("landmark", ""), d.get("targetname", "")))
        world = dict(b["ents"][0]) if b["ents"] else {}
        for t, w, h, _ in b["textures"]:
            texnames[t.lower()] = (w, h)
        maprows.append((name, len(b["ents"]), b["models"], b["faces"], b["clipnodes"], b["leafs"],
                        len(b["textures"]), sum(t[3] for t in b["textures"]), b["lighting_bytes"],
                        b["visibility_bytes"], world.get("skyname", ""), world.get("chaptertitle", ""),
                        world.get("message", "")))
    write_csv("maps.csv", ["map", "entities", "bmodels", "faces", "clipnodes", "leafs", "textures",
                           "embedded_textures", "light_bytes", "vis_bytes", "sky", "chapter", "message"], maprows)
    write_csv("transitions.csv", ["from", "to", "landmark", "targetname"], sorted(set(transitions)))
    write_csv("entities.csv", ["classname", "map_uses", "maps", "cpp_class", "source", "keys"],
              [(c, uses[c], len(in_maps[c]), *linked.get(c, ("", "")), " ".join(sorted(keys[c])))
               for c in sorted(set(uses) | set(linked))])

    models = parsed[".mdl"]
    write_csv("models.csv", ["path", "kind", "version", "bones", "bonecontrollers", "hitboxes", "sequences",
                             "seqgroups", "events", "textures", "skinfamilies", "bodyparts", "attachments",
                             "transitions", "flags"],
              [(k, *(m.get(c, "") for c in ("kind", "version", "bones", "bonecontrollers", "hitboxes",
                "sequences", "seqgroups", "events", "textures", "skinfamilies", "bodyparts", "attachments",
                "transitions", "flags"))) for k, m in models.items()])
    write_csv("sequences.csv", ["model", "index", "name", "activity", "fps", "frames", "events"],
              [(k, i, s["name"], s["activity"], s["fps"], s["frames"],
                " ".join(f"{f}:{e}" for f, e in s["events"]))
               for k, m in models.items() for i, s in enumerate(m.get("seqs", []))])
    write_csv("sprites.csv", ["path", "type", "texformat", "width", "height", "frames"],
              [(k, s["type"], s["texformat"], s["width"], s["height"], s["frames"])
               for k, s in parsed[".spr"].items()])

    count = lambda it: {str(k): n for k, n in collections.Counter(it).most_common()}
    wadtex = {n.lower() for w in parsed[".wad"].values() for n, t, *_ in w["entries"] if t == 0x43}
    embedded = {t.lower() for b in maps.values() for t, _w, _h, e in b["textures"] if e}
    summary = {
        "files": len(files), "bytes": sum(f[1] for f in files),
        "extensions": count(Path(f[0]).suffix.lower() for f in files),
        "parse_errors": errors,
        "maps": len(maps), "map_entities": sum(uses.values()),
        "map_classnames": len([c for c in uses if c]),
        "sdk_linked_classnames": len(linked), "sdk_uncompiled_classnames": len(set(dead) - set(linked)),
        "map_classnames_without_code": {c: uses[c] for c in sorted(uses) if c not in linked},
        "map_texture_names": len(texnames),
        "map_textures_missing": sorted(set(texnames) - wadtex - embedded),
        "map_textures_not_power_of_two": sum((w & (w - 1) or h & (h - 1)) != 0 for w, h in texnames.values()),
        "transition_targets_missing": sorted({t[1] for t in transitions} - {r[0] for r in maprows}),
        "models": count(m["kind"] for m in models.values()),
        "model_versions": count(m["version"] for m in models.values()),
        "model_sequences": sum(m.get("sequences", 0) for m in models.values()),
        "model_events": sum(m.get("events", 0) for m in models.values()),
        "sprite_types": count(s["type"] for s in parsed[".spr"].values()),
        "sprite_texformats": count(s["texformat"] for s in parsed[".spr"].values()),
        "wav_formats": count(f"fmt{w['format']} {w['rate']}Hz {w['bits']}bit {w['channels']}ch"
                             for w in parsed[".wav"].values()),
        "wav_with_cue": sum(w["cue"] for w in parsed[".wav"].values()),
        "wads": {k: {"magic": w["magic"], "entries": len(w["entries"])} for k, w in parsed[".wad"].items()},
        "monsters_in_maps": {c: n for c, n in uses.most_common() if c.startswith("monster_")},
        "other_entities_in_maps": {c: n for c, n in uses.most_common() if not c.startswith("monster_")},
    }
    (out / "summary.json").write_text(json.dumps(summary, indent=1), encoding="utf-8")
    print(json.dumps(summary, indent=1))


if __name__ == "__main__":
    main()
