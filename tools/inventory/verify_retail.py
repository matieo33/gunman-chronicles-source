#!/usr/bin/env python3
"""Compare folders with the files packed in Gunman's retail installer.

Usage:
    python -I verify_retail.py <install.exe> <manifest.csv> [--extract=<new dir>]
                               [<installer prefix>=<folder> ...]
    e.g. ... "rewolf=D:/.../gamedata/rewolf" "=D:/.../original-game"

The disc's REWOLF/INSTALL.EXE is a Wise package: raw deflate streams, each
followed by a CRC32, plus a script whose records name the destinations. (Format
facts: sp00nznet/gunman, tools/unwise.py.) Streams are inflated in memory and
hashed. Only --extract writes game files, into a directory that must not exist
yet; keep that directory out of Git. The manifest holds paths, sizes, hashes.
"""
import csv
import hashlib
import re
import struct
import sys
import zlib
from pathlib import Path

CHUNK = 1 << 18


def overlay_start(data):
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    nsec, opt = struct.unpack_from("<H", data, pe + 6)[0], struct.unpack_from("<H", data, pe + 20)[0]
    table = pe + 24 + opt
    return max(sum(struct.unpack_from("<II", data, table + 40 * i + 16)) for i in range(nsec))


def inflate(view, pos):
    """(data, next position) of the stream at pos, or None."""
    d, parts, start = zlib.decompressobj(-15), [], pos
    try:
        while not d.eof:
            chunk = view[pos:pos + CHUNK]
            if not chunk:
                return None
            parts.append(d.decompress(chunk))
            pos += len(chunk)
    except zlib.error:
        return None
    pos -= len(d.unused_data)
    out = b"".join(parts)
    crc = zlib.crc32(out)
    for k in range(8):  # the CRC can trail the stream by a byte or so
        if pos + k + 4 <= len(view) and struct.unpack_from("<I", view, pos + k)[0] == crc:
            return out, pos + k + 4
    return None


def manifest(installer, extract=None):
    view = memoryview(Path(installer).read_bytes())
    start = overlay_start(view)
    pos = next(p for p in range(start, start + 0x10000) if inflate(view, p))
    blobs, script, count = {}, None, 0
    while len(view) - pos >= 8:
        r = inflate(view, pos)
        if not r:
            break
        out, pos = r
        count += 1
        blobs[len(out), zlib.crc32(out)] = (hashlib.sha256(out).hexdigest(), out if extract else None)
        if script is None and b"%MAINDIR%\\" in out:
            script = out
    if script is None:
        sys.exit("no install script found")
    files = {}
    for m in re.finditer(rb"%MAINDIR%\\([^\x00]+)", script):
        if m.start() < 28:
            continue
        crc, size = (struct.unpack_from("<I", script, m.start() - o)[0] for o in (4, 28))
        if (size, crc) in blobs:
            name = m.group(1).decode("latin-1").replace("\\", "/")
            digest, content = blobs[size, crc]
            files[name] = (size, digest)
            if extract:
                dest = (extract / name).resolve()
                if extract not in dest.parents:
                    sys.exit(f"unsafe path in installer: {name}")
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(content)
    print(f"{count} streams, {len(files)} files, {len(view) - pos} trailing bytes")
    return files


def main():
    args, extract = sys.argv[3:], None
    for a in [a for a in args if a.startswith("--extract=")]:
        args.remove(a)
        extract = Path(a.split("=", 1)[1]).resolve()
        if extract.exists():
            sys.exit(f"{extract} already exists")
    files = manifest(sys.argv[1], extract)
    with open(sys.argv[2], "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f, lineterminator="\n")
        w.writerow(["path", "bytes", "sha256"])
        w.writerows((p, *v) for p, v in sorted(files.items(), key=lambda x: x[0].lower()))
    for arg in args:
        prefix, folder = arg.split("=", 1)
        prefix, folder = (prefix.lower() + "/" if prefix else ""), Path(folder)
        want = {p.lower()[len(prefix):]: v[1] for p, v in files.items() if p.lower().startswith(prefix)}
        have = {p.relative_to(folder).as_posix().lower(): p for p in folder.rglob("*") if p.is_file()}
        same, differ = 0, []
        for rel in sorted(want.keys() & have.keys()):
            if hashlib.sha256(have[rel].read_bytes()).hexdigest() == want[rel]:
                same += 1
            else:
                differ.append(rel)
        print(f"\n== {folder}\nidentical {same}, differ {len(differ)}, "
              f"missing {len(want.keys() - have.keys())}, extra {len(have.keys() - want.keys())}")
        for tag, names in (("DIFFERS", differ), ("MISSING", sorted(want.keys() - have.keys())),
                           ("EXTRA", sorted(have.keys() - want.keys()))):
            for n in names:
                print(tag, n)


if __name__ == "__main__":
    main()
