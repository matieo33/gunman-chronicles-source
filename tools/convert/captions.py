"""Makes the subtitles of the game folder: python -I tools/convert/captions.py <texts> <original rewolf folder> <game folder> [SDK Base]

<texts>: one line per sound file, "folder/file.wav|speaker|text {1.9}next phrase {4}another"; {seconds} is where a phrase begins.
Writes resource/gunman_captions.txt (when each phrase begins and ends, for src/game/server/gunman/gm_caption.cpp) and Source's own
resource/closecaption_english.txt, which captioncompiler.exe of the SDK Base makes into the .dat the game reads. The form is HL2's: a
color for each speaker and no names. A phrase between stars is no speech, "*laughter*": only closed captions show it. "@general " in front gives a phrase to somebody else. The sentences of sound/sentences.txt get the texts of the files they are made of."""
import os, re, shutil, struct, subprocess, sys

COLORS = {                      # a color for everybody, as in HL2
    "gunman": "156,200,255", "scientist": "150,240,175", "bandit": "255,176,110", "general": "255,130,130",
    "computer": "150,225,230", "announcer": "230,217,107" }
MACHINES = ( "computer", "announcer" )      # HL2 writes voices from loudspeakers in italics (Breen)

def seconds(path):
    data = open(path, "rb").read()
    at, rate = 12, None
    while at + 8 <= len(data):
        name, size = struct.unpack_from("<4sI", data, at)
        if name == b"fmt ":
            rate = struct.unpack_from("<I", data, at + 16)[0]
        elif name == b"data":
            return min(size, len(data) - at - 8) / rate
        at += 8 + size + (size & 1)
    return 0

def phrases(text, end):
    parts = re.split(r"\s*\{([\d.]+)\}\s*", text)
    starts = [0.0] + [float(x) for x in parts[1::2]]
    return [(a, b, t) for a, b, t in zip(starts, starts[1:] + [end], parts[0::2]) if t]

def main(texts, original, game, base):
    sounds, bad, long = {}, 0, []
    for number, line in enumerate(open(texts, encoding="utf-8"), 1):
        line = line.strip()
        if not line or line.startswith("//"):
            continue
        name, speaker, text = line.split("|")
        path = os.path.join(original, "sound", name)
        if not os.path.exists(path) or speaker not in COLORS or name in sounds:
            print(f"line {number}: no such sound or speaker, or twice: {line[:80]}"); bad += 1; continue
        length = seconds(path)
        list_ = phrases(text, length)
        if any(b <= a for a, b, _ in list_):
            print(f"line {number}: times out of order, {length:.1f} s long: {name}"); bad += 1; continue
        long += [t for _, _, t in list_ if len(t) > 120]
        sounds[name] = (speaker, length, list_)
    # The sentences: words with p (pitch), t (how much of the time is cut out)
    all_ = dict(sounds)
    for line in open(os.path.join(original, "sound", "sentences.txt"), encoding="latin1"):
        words = line.split("//")[0].split()
        if len(words) < 2 or not line[0].isalpha():
            continue
        name, folder, at, out, who = words[0], "vox/", 0.0, [], None
        pitch, cut = 100, 0
        def settings(s):
            p, t = re.search(r"p(\d+)", s), re.search(r"t(\d+)", s)
            return (int(p[1]) if p else None), (int(t[1]) if t else None)
        for i, w in enumerate(words[1:]):
            if i == 0 and "/" in w:
                folder, w = w.rsplit("/", 1); folder += "/"
            if not w or w.startswith("e"  ) and w.endswith(")"):
                continue
            if w.startswith("("):               # for all that follow
                p, t = settings(w); pitch = p or pitch; cut = t if t is not None else cut
                continue
            m = re.match(r"([^(]+)(\((.*)\))?$", w)
            if not m:
                continue
            p, t = settings(m[2] or "")
            p, t = p or pitch, cut if t is None else t
            file = (folder + m[1].rstrip(",.")).lower()
            file += "" if file.endswith(".wav") else ".wav"
            path = os.path.join(original, "sound", file)
            if not os.path.exists(path):
                continue
            scale = (100 / p) * (1 - t / 100)
            if file in sounds:
                who = sounds[file][0]
                out += [(at + a * scale, at + b * scale, x) for a, b, x in sounds[file][2]]
            at += seconds(path) * scale
        if out:
            all_.setdefault("!" + name.lower(), (who, at, out))
    if bad:
        sys.exit(f"{bad} bad lines, nothing written")
    folder = os.path.join(game, "resource")
    with open(os.path.join(folder, "gunman_captions.txt"), "w", encoding="ascii", newline="\n") as f:
        f.write("// Made by tools/convert/captions.py: when each phrase of a sound begins and ends\n")
        for name, (_, _, list_) in sorted(all_.items()):
            f.write(name + "".join(f" {a:.2f} {b:.2f}" for a, b, _ in list_) + "\n")
    source = os.path.join(folder, "closecaption_english.txt")
    with open(source, "w", encoding="utf-16", newline="\r\n") as f:
        f.write('"lang"\n{\n"Language" "english"\n"Tokens"\n{\n')
        for name, (who, _, list_) in sorted(all_.items()):
            for i, (_, _, text) in enumerate(list_, 1):
                text = text.replace('"', "'")
                other = re.match(r"@(\w+) ", text)                # somebody else begins
                if other:
                    text = text[other.end():]
                speaker = other[1] if other else who
                f.write(f'"gunman.{name}#{i}" "<clr:{COLORS[speaker]}>' + ("<sfx>" if text.startswith("*") else "") + (f"<I>{text}<I>" if speaker in MACHINES else text) + '"\n')
        f.write("}\n}\n")
    # The compiler wants the file in the folder it is given with -game
    run = subprocess.run([os.path.join(base, "bin", "captioncompiler.exe"), "-game", os.path.abspath(game), "closecaption_english.txt"], cwd=folder, capture_output=True, text=True)
    made = os.path.join(folder, "closecaption_english.dat")
    if not os.path.exists(made) or os.path.getmtime(made) + 2 < os.path.getmtime(source):
        sys.exit("captioncompiler.exe made nothing:\n" + run.stdout + run.stderr)
    print(f"{len(sounds)} sounds, {len(all_) - len(sounds)} sentences, {sum(len(x[2]) for x in sounds.values())} phrases, {len(long)} longer than 120 letters")

if __name__ == "__main__":
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    main(*sys.argv[1:4], sys.argv[4] if len(sys.argv) > 4 else r"C:\Program Files (x86)\Steam\steamapps\common\Source SDK Base 2013 Singleplayer")
