#!/usr/bin/env python3
"""Compare what the GunmanModel shader draws in Valve's model viewer with the original's formulas, pixel by pixel.

    python check_shader.py <retail rewolf folder> <converted mod folder> <folder of build_shaders.ps1> <SDK Base folder> <empty work folder>

Opens hlmv.exe for each test, places its camera, photographs the window and closes it. The expected picture is drawn here
from the original model file, with a texture whose colour is its coordinate. Needs numpy, Pillow and a desktop. hlmv keeps
the camera in the registry under HKCU\\Software\\Valve\\hlmv; the keys of the work folder are removed afterwards.
"""
import ctypes
import math
import re
import shutil
import subprocess
import sys
import time
import winreg
from concurrent.futures import ProcessPoolExecutor
from ctypes import wintypes
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import goldsrc_studio as gs
import vtf

HLMV_KEY = r"Software\Valve\hlmv"
TESTS = [       # model, kind, rotation. Models whose first sequence does not move; with one and with many bones, up to 54
    ("goldenskull", "chrome", 0), ("goldenskull", "chrome", 130), ("w_snipercase", "chrome", 200), ("p_egon", "chrome", 30),
    ("p_9mmar", "chrome", 60), ("rustgunr", "chrome", 300), ("goldenskull", "shell", 0), ("w_snipercase", "shell", 40),
    ("endboss_", "shell", 10), ("p_crowbar", "shell", 90), ("goldenskull", "flat", 130)]
SHELL_AMOUNT, SHELL_COLOR = 255, (128, 255)      # render amount (the viewer always sets 255); red and green of the colour
AMBIENT, LIGHT = 0.1, 0.5                       # the viewer's light, linear
FLAT = 0.2 * AMBIENT ** (1 / 2.2) + 0.8 * (AMBIENT + LIGHT) ** (1 / 2.2)    # what $flat makes of it, as shown on the screen


def write_mod(retail, converted, shader, base, work):
    """A mod with the tested models, the shader, and every material replaced by the coordinate texture."""
    info = Path(base, "hl2", "gameinfo.txt").read_text(errors="replace")
    for number, (name, kind, _) in enumerate(TESTS):
        mod = work / str(number)
        for part in ("bin", "shaders/fxc", "materials/test", "models"):
            (mod / part).mkdir(parents=True, exist_ok=True)
        at = info.lower().index("searchpaths")
        at = info.index("{", at) + 1
        paths = "\n\t\t\tgame+mod\t\t|gameinfo_path|.\n\t\t\tgamebin\t\t|gameinfo_path|bin\n"
        (mod / "gameinfo.txt").write_text(info[:at] + paths + info[at:])
        shutil.copy(Path(shader, "bin", "game_shader_dx9.dll"), mod / "bin")
        for f in Path(shader, "shaders", "fxc").glob("*.vcs"):
            shutil.copy(f, mod / "shaders" / "fxc")
        vtf.write(mod / "materials/test/uv.vtf", 64, 64, [bytes(c for y in range(64) for x in range(64) for c in (4 * x + 2, 4 * y + 2, 0))], mips=False)
        for f in Path(converted, "models").glob(name + ".*"):
            shutil.copy(f, mod / "models")
        original = gs.Studio(Path(retail, "models", name + ".mdl"))
        sizes = {re.sub(r"[^a-z0-9_\-+.]", "_", re.sub(r"\.bmp$", "", t.name.lower())): (t.width, t.height) for t in original.textures}
        for f in Path(converted, "materials", "models", name).glob("*.vmt"):
            target = mod / "materials/models" / name / f.name
            target.parent.mkdir(parents=True, exist_ok=True)
            chrome = "$chrome" in f.read_text()
            width, height = sizes.get(f.stem.removesuffix("_add"), (64, 64))
            extra = f'"$glowshell" "1" "$shellwidth" "{width}" "$shellheight" "{height}" "$color2" "{{{SHELL_COLOR[0]} {SHELL_COLOR[1]} 0}}"' if kind == "shell" else '"$chrome" "1" "$flatshade" "1"' if kind == "flat" else '"$chrome" "1" "$additive" "1"' if chrome else '"$no_draw" "1"'
            target.write_text(f'"GunmanModel"\n{{\n"$basetexture" "test/uv"\n"$model" "1"\n{extra}\n}}\n')


def photograph(base, mod, name, trans, rot):
    """The viewer's 3D window as an array."""
    path = str(mod / "models" / (name + ".mdl"))
    key = HLMV_KEY + "\\" + path.replace(":", ".").replace("\\", ".")
    with winreg.CreateKey(winreg.HKEY_CURRENT_USER, key) as k:
        for field, v in (("Rot", (0, rot, 0)), ("Trans", trans), ("bgColor", (0, 0, 0, 0)), ("gColor", (0, 0, 0, 0)),
                         ("lColor", (LIGHT, LIGHT, LIGHT, 0)), ("aColor", (AMBIENT, AMBIENT, AMBIENT, 0)), ("lightrot", (0, 180, 0))):
            winreg.SetValueEx(k, field, 0, winreg.REG_SZ, "(" + " ".join(f"{x:f}" for x in v) + ")")
    user, gdi = ctypes.windll.user32, ctypes.windll.gdi32
    viewer = subprocess.Popen([str(Path(base, "bin", "hlmv.exe")), "-game", str(mod), path], cwd=Path(base, "bin"))
    try:
        time.sleep(4)
        found = []

        @ctypes.WINFUNCTYPE(ctypes.c_bool, wintypes.HWND, wintypes.LPARAM)
        def each(h, _):
            pid = wintypes.DWORD()
            user.GetWindowThreadProcessId(h, ctypes.byref(pid))
            if pid.value == viewer.pid and user.IsWindowVisible(h):
                found.append(h)
            return True
        for _ in range(20):
            found.clear()
            user.EnumWindows(each, 0)
            if found:
                break
            time.sleep(1)
        else:
            raise SystemExit("the viewer shows no window")
        r = wintypes.RECT()
        user.GetWindowRect(found[0], ctypes.byref(r))
        w, h = r.right - r.left, r.bottom - r.top
        user.GetDC.restype = gdi.CreateCompatibleDC.restype = gdi.CreateCompatibleBitmap.restype = ctypes.c_void_p
        gdi.CreateCompatibleDC.argtypes = [ctypes.c_void_p]
        gdi.CreateCompatibleBitmap.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int]
        gdi.SelectObject.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
        user.PrintWindow.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_uint]
        gdi.GetDIBits.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_uint, ctypes.c_uint, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_uint]
        screen = user.GetDC(None)
        dc, bmp = gdi.CreateCompatibleDC(screen), gdi.CreateCompatibleBitmap(screen, w, h)
        gdi.SelectObject(dc, bmp)
        head = (ctypes.c_int * 10)(40, w, -h, 1 | 32 << 16, 0, 0, 0, 0, 0, 0)
        data = ctypes.create_string_buffer(4 * w * h)
        seen = False
        for _ in range(25):
            time.sleep(1)
            user.PrintWindow(found[0], dc, 2)
            gdi.GetDIBits(dc, bmp, 0, h, data, head, 0)
            picture = np.frombuffer(data.raw, np.uint8).reshape(h, w, 4)[:, :, 2::-1].astype(float)
            # First the window is grey, then black without a model. One more picture after the model appears.
            if picture[60, 20].max() < 8 and (picture[51:451, 8:632].max(-1) > 8).sum() > 200:
                if seen:
                    return picture
                seen = True
        raise SystemExit(f"{name}: the viewer does not draw")
    finally:
        viewer.kill()
        viewer.wait()
        winreg.DeleteKey(winreg.HKEY_CURRENT_USER, key)


def first_frame(s):
    out = []
    for b, row in zip(s.bones, s.anim_channels(s.sequences[0], 0)):
        v = [b.value[k] + (s.channel_values(r, 1)[0] * b.scale[k] if r else 0.0) for k, r in enumerate(row)]
        m = gs.quaternion_matrix(gs.angle_quaternion(v[3:]), v[:3])
        out.append(m if b.parent < 0 else gs.concat(out[b.parent], m))
    return [np.array(m) for m in out]


def spin(turn):
    return np.array(gs.quaternion_matrix(gs.angle_quaternion((0, 0, math.radians(turn))), (0, 0, 0)))[:, :3]


def unit(v):
    return v / np.linalg.norm(v)


def triangles(s, kind, turn, eye, right, when):
    """[(3 world positions, 3 texture coordinates in texels)] as hw.dll computes them."""
    turned = spin(turn)
    bones = [np.hstack([turned @ m[:, :3], (turned @ m[:, 3])[:, None]]) for m in first_frame(s)]
    origin = eye
    if kind == "shell":                         # 1006ECC4
        origin = np.array([math.cos(2.2 * when), math.sin(2.2 * when), math.cos(2.2 * when * 0.33)]) * 4000.0
    axes = []
    for m in bones:                             # 10070AB0
        look = unit(m[:, 3] - origin)
        up = unit(np.cross(look, right))
        axes.append((unit(np.cross(look, up)), up))
    out = []
    for part in s.bodyparts:
        m = part.models[0]
        for mesh in m.meshes:
            if kind != "shell" and not s.textures[s.skins[mesh.skinref]].flags & gs.CHROME:
                continue
            for tri in mesh.tris:
                at, uv = [], []
                for v, n, _, _ in tri:
                    if kind == "shell":         # 1006EC0C
                        n = m.firstnorm[v]
                    b = m.vertbone[v]
                    normal = bones[b][:, :3] @ np.array(m.norms[n])
                    p = bones[b][:, :3] @ np.array(m.verts[v]) + bones[b][:, 3]
                    at.append(p + normal * (SHELL_AMOUNT * 0.05 if kind == "shell" else 0.0))
                    tex = s.textures[s.skins[mesh.skinref]]             # 100737BB: the size of the texture below the shell
                    size = (64 / tex.width, 64 / tex.height) if kind == "shell" else (1.0, 1.0)     # the test texture has 64 texels
                    uv.append([(normal @ axis + 1.0) * 32.0 * k for axis, k in zip(axes[b], size)])
                out.append((np.array(at), np.array(uv)))
    return out


def draw(tris, eye, right, forward, focal, w, h):
    """Colour picture and how many surfaces cover each pixel. Everything is additive, so nothing hides anything."""
    color, count = np.zeros((h, w, 2)), np.zeros((h, w), int)
    up = np.cross(right, forward)
    for at, uv in tris:
        d = at - eye
        z = d @ forward
        if z.min() < 1:
            continue
        x, y = w / 2 + focal * (d @ right) / z, h / 2 - focal * (d @ up) / z
        area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])
        if area <= 1e-9:                        # clockwise on the screen is the front
            continue
        x0, x1, y0, y1 = (int(max(v, 0)) for v in (x.min(), min(x.max() + 1, w), y.min(), min(y.max() + 1, h)))
        px, py = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5)
        k = [((x[j] - px) * (y[i] - py) - (x[i] - px) * (y[j] - py)) / -area for i, j in ((1, 2), (2, 0), (0, 1))]
        inside = (k[0] >= 0) & (k[1] >= 0) & (k[2] >= 0)
        iz = sum(a / b for a, b in zip(k, z))
        tex = np.stack([sum(a * uv[i, c] / z[i] for i, a in enumerate(k)) / np.where(inside, iz, 1) for c in (0, 1)], -1)
        low = np.floor(tex - 0.5)               # mixed from the two nearest texels; the texture repeats, as in the original
        part = tex - 0.5 - low
        value = (low % 64 * 4 + 2) * (1 - part) + ((low + 1) % 64 * 4 + 2) * part
        color[y0:y1, x0:x1][inside] += value[inside]
        count[y0:y1, x0:x1][inside] += 1
    return color, count


def calm(picture, count, limit=6):
    """Pixels away from outlines and steep places, where a fraction of a pixel makes no difference."""
    ok = count > 0
    for axis in (0, 1):
        for step in (1, -1):
            ok &= (np.roll(count, step, axis) == count) & (np.abs(np.roll(picture, step, axis) - picture).max(-1) < limit)
    return ok


def to_linear(v):
    return np.where(v <= 0.04045 * 255, v / 255 / 12.92, ((v / 255 + 0.055) / 1.055) ** 2.4)


def to_screen(v):
    return 255 * np.where(v <= 0.0031308, v * 12.92, 1.055 * np.maximum(v, 1e-9) ** (1 / 2.4) - 0.055)


def stray(seen, covered):
    """Share of pixels drawn where nothing should be or missing, more than a pixel away from the expected outline."""
    wide, narrow = covered.copy(), covered.copy()
    for y in (-1, 0, 1):
        for x in (-1, 0, 1):
            moved = np.roll(covered, (y, x), (0, 1))
            wide |= moved
            narrow &= moved
    return float(((seen & ~wide) | (~seen & narrow)).sum() / max(covered.sum(), 1))


def run(job):
    retail, base, mod, name, kind, turn = job
    ctypes.windll.user32.SetProcessDPIAware()
    s = gs.Studio(Path(retail, "models", name + ".mdl"))
    # Look at the middle of what is drawn, off centre, from a distance that shows all of it.
    points = np.concatenate([t[0] for t in triangles(s, kind, turn, np.array([1e4, 0, 0]), np.array([0.0, 1.0, 0.0]), 0.0)])
    middle, size = (points.min(0) + points.max(0)) / 2, np.linalg.norm(points.max(0) - points.min(0)) / 2
    trans = tuple(float(round(v, 3)) for v in (middle[0] + 2.4 * size, middle[1] + 0.1 * size, middle[2] - 0.1 * size))
    window = photograph(base, mod, name, trans, turn)
    view = window[51:451, 8:632, :2]            # hlmv's 3D window, 624 x 400
    h, w = view.shape[:2]
    eye, right, forward = np.array(trans, float), np.array([0.0, 1.0, 0.0]), np.array([-1.0, 0.0, 0.0])
    focal = w / 2 / math.tan(math.radians(65) / 2)

    def error(when, full=False, part=1):
        shown = view[part // 2::part, part // 2::part]
        picture, count = draw(triangles(s, kind, turn, eye, right, when), eye, right, forward, focal / part, w // part, h // part)
        if kind == "flat":
            picture = to_screen(to_linear(picture) * FLAT ** 2.2)
        if kind == "shell":
            picture = picture * np.array(SHELL_COLOR) / 255
        picture = np.clip(picture, 0, 255)
        ok = calm(picture, count, 6 * part)
        if kind != "shell":
            ok &= count == 1                    # Source adds these in linear light, the original as shown on the screen
        d = np.abs(picture - shown).max(-1) / np.maximum(count, 1)      # each layer of a shell adds its rounding
        return (d, ok, count, picture) if full else d[ok].mean() if ok.any() else 255.0
    when = 0.0
    if kind == "shell":                         # the moment of the photograph is unknown: find it, then every pixel must agree
        when = min(np.arange(0, 12, 0.1), key=lambda t: error(t, part=2))
        for step in (0.02, 0.004, 0.001):
            when = min([when + step * i for i in range(-6, 7)], key=error)
    d, ok, count, picture = error(when, True)
    seen = view.max(-1) > 8
    right_ones = d[ok] if ok.any() else np.array([255.0])
    return dict(name=name, kind=kind, turn=turn, pixels=int(ok.sum()), mean=right_ones.mean(), high=np.percentile(right_ones, 95),
                outline=stray(seen, count > 0), when=when, view=view, picture=picture)


def main():
    if len(sys.argv) != 6:
        sys.exit(__doc__)
    retail, converted, shader, base, work = sys.argv[1:]
    work = Path(work).resolve()
    write_mod(retail, converted, shader, base, work)
    bad = 0
    pool = ProcessPoolExecutor(3)               # more viewers at once start too slowly
    for r in pool.map(run, [(retail, base, work / str(i), *test) for i, test in enumerate(TESTS)]):
        name, kind, turn = r["name"], r["kind"], r["turn"]
        good = r["mean"] < (2 if kind == "shell" else 3) and r["high"] < 8 and r["pixels"] > 500 and r["outline"] < 0.01
        bad += not good
        print(f"{'ok    ' if good else 'FAILED'} {name} {kind} turned {turn}: {r['pixels']} pixels, mean difference {r['mean']:.2f} of 255, "
              f"95% below {r['high']:.1f}, {100 * r['outline']:.2f}% outside the outline" + (f", time {r['when']:.3f}" if kind == "shell" else ""), flush=True)
        both = np.concatenate([r["view"], r["picture"]], 1).astype(np.uint8)
        Image.fromarray(np.dstack([both, np.zeros(both.shape[:2], np.uint8)])).save(work / f"{name}_{kind}_{turn}.png")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
