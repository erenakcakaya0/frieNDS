"""Draws the avatar's face layers (eyes, mouths) and the floor shadow.
One texture covers 0.64 x 0.64 model units; 256,230 is the point between the eyes.

Usage: build_faces.py OUT_DIR
"""
import sys, math, numpy as np, cairocffi as cairo
from PIL import Image
from scipy.ndimage import gaussian_filter
OUT = sys.argv[1]; N = 512
INK = (.15, .125, .17)
def rgb(h): return tuple(int(h[i:i + 2], 16) / 255 for i in (1, 3, 5))
def save(name, draw):
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, N, N); c = cairo.Context(s); c.set_line_cap(1); c.set_line_join(1); draw(c); s.flush()
    a = np.frombuffer(bytes(s.get_data()), np.uint8).reshape(N, N, 4).astype(float); al = a[..., 3:]; pm = a[..., 2::-1]
    b = np.dstack([gaussian_filter(pm[..., i], 6) for i in range(3)]); w = gaussian_filter(al[..., 0], 6)[..., None]   # colour bleeds under the transparent edge: no dark halo
    out = np.where(al > 0, pm * 255 / np.maximum(al, 1), np.where(w > .01, b * 255 / np.maximum(w, .01), 255))
    Image.fromarray(np.dstack([np.clip(out, 0, 255), al]).astype(np.uint8), "RGBA").save(f"{OUT}/{name}.png")
def oval(c, x, y, rx, ry, col=None, a=1):
    c.save(); c.translate(x, y); c.scale(rx, ry); c.new_sub_path(); c.arc(0, 0, 1, 0, 2 * math.pi); c.restore()
    if col: c.set_source_rgba(*col, a); c.fill()
def line(c, w, *p, col=INK):
    c.set_source_rgba(*col, 1); c.set_line_width(w); c.move_to(*p[0])
    for q in p[1:]: c.curve_to(*q) if len(q) == 6 else c.line_to(*q)
    c.stroke()
def brow(c, x, s, kind=0):
    if kind == 0: line(c, 11, (x - 27, 150), (x - 14, 139, x + 14, 139, x + 27, 150))
    elif kind == 1: line(c, 13, (x - s * 30, 158), (x - s * 10, 152, x + s * 12, 142, x + s * 28, 140))     # determined: inner end low
    elif kind == 2: line(c, 11, (x - s * 26, 136), (x - s * 8, 134, x + s * 12, 142, x + s * 27, 154))      # worried/soft
    else: line(c, 9, (x - 26, 146), (x - 12, 134, x + 12, 133, x + 26, 142))
def eyes(i):
    def f(c):
        for s in (-1, 1):
            x, y = 256 + s * 97, 230
            brow(c, x, s, {5: 1, 3: 2, 6: 3, 7: 3}.get(i, 0))
            if i == 0: oval(c, x, y, 26, 36, INK); oval(c, x + 8, y - 14, 10, 12, (1, 1, 1)); oval(c, x - 7, y + 12, 4, 5, (1, 1, 1), .7)
            elif i in (1, 6):
                iris = rgb("#2F86C9" if i == 1 else "#3C9A63"); oval(c, x, y, 37, 39, (1, 1, 1)); oval(c, x, y + 2, 25, 29, tuple(v * .55 for v in iris)); oval(c, x, y + 5, 23, 25, iris); oval(c, x, y + 3, 12, 14, INK); oval(c, x + 9, y - 10, 8, 9, (1, 1, 1)); oval(c, x - 9, y + 14, 4, 5, (1, 1, 1), .75)
                line(c, 9, (x - 38, y - 8), (x - 32, y - 42, x + 32, y - 42, x + 38, y - 8))
                if i == 6: line(c, 8, (x + s * 36, y - 14), (x + s * 50, y - 27)); line(c, 7, (x + s * 40, y - 1), (x + s * 54, y - 8))
            elif i == 2: line(c, 12, (x - 27, y + 10), (x - 18, y - 20, x + 18, y - 20, x + 27, y + 10))
            elif i == 3: oval(c, x, y + 4, 24, 27, INK); c.save(); c.rectangle(x - 40, y - 40, 80, 38); c.set_operator(cairo.OPERATOR_CLEAR); c.fill(); c.restore(); line(c, 11, (x - 31, y - 2), (x + 31, y - 2)); oval(c, x + 8, y + 9, 5, 6, (1, 1, 1))
            elif i == 4:
                if s < 0: line(c, 12, (x - 27, y - 3), (x - 16, y + 18, x + 16, y + 18, x + 27, y - 3))
                else: oval(c, x, y, 26, 36, INK); oval(c, x + 8, y - 14, 10, 12, (1, 1, 1))
            elif i == 5: oval(c, x, y + 3, 24, 28, INK); oval(c, x + 8, y - 8, 7, 8, (1, 1, 1)); line(c, 10, (x - s * 30, y - 14), (x + s * 30, y - 27))
            else:
                oval(c, x, y, 34, 37, INK)
                c.set_source_rgba(1, 1, 1, 1)
                for k in range(10): r = (17, 7)[k % 2]; a = -math.pi / 2 + k * math.pi / 5; (c.line_to if k else c.move_to)(x + 6 + r * math.cos(a), y - 8 + r * math.sin(a))
                c.close_path(); c.fill(); oval(c, x - 12, y + 16, 5, 6, (1, 1, 1), .85)
    return f
def mouth(i):
    def f(c):
        for s in (-1, 1):
            g = cairo.RadialGradient(0, 0, 0, 0, 0, 1); g.add_color_stop_rgba(0, .98, .42, .42, .42); g.add_color_stop_rgba(.55, .98, .42, .42, .26); g.add_color_stop_rgba(1, .98, .42, .42, 0)
            c.save(); c.translate(256 + s * 152, 312); c.scale(46, 32); c.set_source(g); c.arc(0, 0, 1, 0, 7); c.fill(); c.restore()
        lip, red, tongue = rgb("#7A2F35"), rgb("#A8383F"), rgb("#F08A8F"); x, y = 256, 344
        if i == 0: line(c, 11, (x - 42, y - 8), (x - 24, y + 22, x + 24, y + 22, x + 42, y - 8), col=lip)
        elif i in (1, 4):
            c.move_to(x - 52, y - 16); c.curve_to(x - 46, y + 50, x + 46, y + 50, x + 52, y - 16); c.curve_to(x + 26, y - 8, x - 26, y - 8, x - 52, y - 16); c.close_path(); c.set_source_rgba(*red, 1); c.fill_preserve(); c.save(); c.clip()
            if i == 1: oval(c, x, y + 36, 32, 24, tongue); c.rectangle(x - 60, y - 26, 120, 22); c.set_source_rgba(1, 1, 1, 1); c.fill()
            else:
                c.rectangle(x - 60, y - 30, 120, 90); c.set_source_rgba(1, 1, 1, 1); c.fill(); c.set_source_rgba(.78, .80, .84, 1); c.set_line_width(4)
                for k in (-24, 0, 24): c.move_to(x + k, y - 30); c.line_to(x + k, y + 50)
                c.stroke()
            c.restore(); c.move_to(x - 52, y - 16); c.curve_to(x - 46, y + 50, x + 46, y + 50, x + 52, y - 16); c.curve_to(x + 26, y - 8, x - 26, y - 8, x - 52, y - 16); c.close_path(); c.set_source_rgba(*lip, 1); c.set_line_width(7); c.stroke()
        elif i == 2: line(c, 11, (x - 34, y + 6), (x - 8, y + 10, x + 20, y + 4, x + 38, y - 12), col=lip)
        elif i == 3: oval(c, x, y + 4, 18, 22, lip); oval(c, x, y + 12, 11, 10, tongue)
        else:
            line(c, 11, (x - 44, y - 10), (x - 24, y + 18, x + 24, y + 18, x + 44, y - 10), col=lip); c.move_to(x + 2, y + 10); c.curve_to(x + 2, y + 48, x + 36, y + 46, x + 34, y + 3); c.close_path(); c.set_source_rgba(*tongue, 1); c.fill_preserve(); c.set_source_rgba(*lip, 1); c.set_line_width(5); c.stroke(); line(c, 4, (x + 19, y + 12), (x + 20, y + 28), col=lip)
    return f
for i in range(8): save(f"eyes_{i}", eyes(i))
for i in range(6): save(f"mouth_{i}", mouth(i))
y, x = np.mgrid[0:64, 0:256]; d = np.hypot((x - 127.5) / 128, (y - 31.5) / 32); a = np.clip(1 - d, 0, 1) ** 1.3 * 120
Image.fromarray(np.dstack([np.full((64, 256), 20), np.full((64, 256), 26), np.full((64, 256), 36), a]).astype(np.uint8), "RGBA").save(f"{OUT}/shadow.png")
