"""Writes down what is said in the original's voice files, on the processor (faster-whisper, model large-v3; about 3 GB of memory).
    python -I tools/speech/transcribe.py <rewolf/sound> <out.json> <model folder> [--single] [folder or file ...]
Nothing leaves the computer. Not on the graphics card: whisper.cpp with Vulkan is four times faster, but heated the hottest spot of the
development machine's card to 109 degrees within seconds. Short files are joined to 28 s with pauses, as the model always works on 30 s; --single gives each file its
own 30 s (slower, for lines that came out badly). Files already in <out.json> are kept, those named are done again.
<out.json>: file -> {"dur": seconds, "words": [[word, start, end, probability]]}. Results are guesses: read them against the file names."""
import glob, json, os, re, struct, sys, time
import numpy as np
from faster_whisper import WhisperModel

RATE = 16000
PROMPT = ("Gunman Chronicles, a science fiction western. Major Archer and his gunmen fight xenomes, renegades and the General. Banzer Prime, "
          "dropship, aerial drone, lookout post, trapper, mainframe, gauss pistol, Hypercast, the Rust planet, Mayan.")
VOICES = "bandit general gscientist gunman mainframe range trainride".split()
NOISE = re.compile(r"(_comma|_period|clik|step|flinch|^body_|typing|thump|footdrag|idle_loop|undock|takeoff|/imp|boss_foot\d|alarm|wind|_sound|loop)")

def load(path):
    d = open(path, "rb").read(); i = 12; f = a = None
    while i + 8 <= len(d):
        t, n = struct.unpack_from("<4sI", d, i)
        if t == b"fmt ": f = struct.unpack_from("<HHIIHH", d, i + 8)
        if t == b"data": a = d[i + 8:i + 8 + n]; break
        i += 8 + n + (n & 1)
    if f[0] != 1: raise ValueError("not PCM")
    x = (np.frombuffer(a, np.uint8).astype(np.float32) - 128) / 128 if f[5] == 8 else np.frombuffer(a[:len(a) // 2 * 2], "<i2").astype(np.float32) / 32768
    if f[1] == 2: x = x[:len(x) // 2 * 2].reshape(-1, 2).mean(1)
    n = int(len(x) * RATE / f[2])
    return np.interp(np.arange(n) * f[2] / RATE, np.arange(len(x)), x).astype(np.float32)

def main(sound, out, model, *names):
    single = "--single" in names; names = [n.lower() for n in names if n != "--single"]
    done = json.load(open(out)) if os.path.exists(out) else {}
    todo = {}
    for f in sorted(glob.glob(sound + "/**/*.wav", recursive=True)):
        r = os.path.relpath(f, sound).replace("\\", "/").lower()
        if names and not (r in names or r.split("/")[0] in names): continue
        if r not in names and (r in done or r.split("/")[0] not in VOICES + names or NOISE.search(r)): continue
        try: a = load(f)
        except ValueError as e: print("cannot read", r, e); continue
        if len(a) > 1600: todo[r] = a
    gap = 2 * RATE; packs = []; size = 0
    for r, a in todo.items():
        if not packs or single or size + len(a) > 28 * RATE or packs[-1][0].split("/")[0] != r.split("/")[0]: packs.append([]); size = 0
        packs[-1].append(r); size += len(a) + gap
    print(len(todo), "files in", len(packs), "parts", flush=True)
    whisper = WhisperModel(model, device="cpu", compute_type="int8", cpu_threads=os.cpu_count()); start = time.time()
    for k, p in enumerate(packs, 1):
        x = np.concatenate([np.concatenate([todo[r], np.zeros(gap, np.float32)]) for r in p])
        off = [0.0]
        for r in p: off.append(off[-1] + (len(todo[r]) + gap) / RATE)
        for r in p: done[r] = {"dur": len(todo[r]) / RATE, "words": []}
        parts, _ = whisper.transcribe(x, language="en", beam_size=5, word_timestamps=True, condition_on_previous_text=False, initial_prompt=PROMPT)
        for s in parts:
            for w in s.words:                                   # by its end: the start of a word after a pause is often too early
                i = max(i for i in range(len(p)) if off[i] + .1 <= w.end or i == 0)
                done[p[i]]["words"].append([w.word, round(max(w.start - off[i], 0), 2), round(w.end - off[i], 2), round(w.probability, 2)])
        json.dump(done, open(out, "w")); print(k, "of", len(packs), f"{time.time() - start:.0f} s", flush=True)

if __name__ == "__main__":
    if len(sys.argv) < 4: sys.exit(__doc__)
    main(*sys.argv[1:])
