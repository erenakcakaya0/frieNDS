"""frieNDS temasi: tum gorselleri cizer (cairo). Hicbir hazir logo/ikon kullanilmaz."""
import math, os, struct, wave, sys
import cairocffi as cairo
from PIL import Image

OUT = sys.argv[1]
FONT_B = "Rounded Mplus 1c Bold"
FONT_M = "Rounded Mplus 1c Medium"
G = os.path.join(OUT, "assets")
for d in ("backgrounds", "icons", "parts", "sounds", "menu", "apps"):
    os.makedirs(f"{G}/{d}", exist_ok=True)


def rgb(h, a=1.0):
    h = h.lstrip("#")
    return tuple(int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)) + (a,)


def rr(c, x, y, w, h, r):
    r = min(r, w / 2, h / 2)
    c.new_sub_path()
    c.arc(x + w - r, y + r, r, -math.pi / 2, 0)
    c.arc(x + w - r, y + h - r, r, 0, math.pi / 2)
    c.arc(x + r, y + h - r, r, math.pi / 2, math.pi)
    c.arc(x + r, y + r, r, math.pi, 3 * math.pi / 2)
    c.close_path()


def surf(w, h, s=1):
    f = cairo.ImageSurface(cairo.FORMAT_ARGB32, int(round(w * s)), int(round(h * s)))
    c = cairo.Context(f)
    c.scale(s, s)
    return f, c


def vgrad(c, y0, y1, a, b):
    g = cairo.LinearGradient(0, y0, 0, y1)
    g.add_color_stop_rgba(0, *a)
    g.add_color_stop_rgba(1, *b)
    c.set_source(g)


def save(f, path, colors=None, opaque=False):
    f.write_to_png(path)
    im = Image.open(path)
    if opaque:
        im = im.convert("RGB")
    elif colors:
        im.save(path)
        os.system(f"pngquant --force --speed 1 --quality 80-99 --output '{path}' {colors} '{path}'")
        return
    im.save(path)


def shadow(c, x, y, w, h, r, n=6, a=0.05):
    for i in range(n, 0, -1):
        rr(c, x - i, y - i + 2, w + 2 * i, h + 2 * i, r + i)
        c.set_source_rgba(0, 0, 0, a * (1 - i / (n + 1)))
        c.fill()


# ------------------------------------------------------------------ zeminler
PAL = {
    "light": dict(u0="#FBFBFC", u1="#DDE1E6", a0="#FFFFFF", a1="#E9ECEF", cz="#000000", cza=.022, kart="#FFFFFF",
                 kenar="#C3C8D0", ray0="#D5DAE0", ray1="#EDF0F3", rayk="#BCC2CB", tepsi0="#F7F8FA", tepsi1="#D8DCE2", durum="#FFFFFF"),
    "dark": dict(u0="#33373D", u1="#1B1E22", a0="#2C3036", a1="#1D2024", cz="#FFFFFF", cza=.018, kart="#3A3F47",
                 kenar="#555C67", ray0="#16181B", ray1="#23272C", rayk="#0E1012", tepsi0="#343941", tepsi1="#22262B", durum="#25282D"),
    # warm: cream paper and soft browns
    "warm": dict(u0="#FBF4E8", u1="#EADBC4", a0="#FFF9EF", a1="#F1E5D2", cz="#5A3A10", cza=.03, kart="#FFFBF4", hl=.55,
                 kenar="#D9C6A8", ray0="#E5D5BC", ray1="#F5EBDB", rayk="#CDB894", tepsi0="#FAF2E5", tepsi1="#E6D6BD", durum="#FFF8EE"),
    # night: near black, easy on the eyes in the dark
    "night": dict(u0="#111216", u1="#050506", a0="#0E0F12", a1="#050506", cz="#FFFFFF", cza=.012, kart="#1A1C21",
                  kenar="#30343B", ray0="#000000", ray1="#0B0C0E", rayk="#000000", tepsi0="#15171B", tepsi1="#0A0B0D", durum="#0C0D10"),
}
PAL["light"]["hl"] = .55


def panel(p, ust):
    def base(c):
        vgrad(c, 0, 480, rgb(p["u0" if ust else "a0"]), rgb(p["u1" if ust else "a1"]))
        c.paint()
        c.set_source_rgba(*rgb(p["cz"], p["cza"]))
        for y in range(0, 480, 4):
            c.rectangle(0, y, 640, 2)
        c.fill()
    return base


def kart(c, p, x, y, w, h, r):
    shadow(c, x, y, w, h, r)
    rr(c, x, y, w, h, r)
    c.set_source_rgba(*rgb(p["kart"]))
    c.fill_preserve()
    c.set_source_rgba(*rgb(p["kenar"]))
    c.set_line_width(1.5)
    c.stroke()


def durum(c, p):
    c.rectangle(0, 0, 640, 40)
    c.set_source_rgba(*rgb(p["durum"], .92))
    c.fill()
    c.rectangle(0, 39, 640, 1.5)
    c.set_source_rgba(*rgb(p["kenar"]))
    c.fill()


def tepsi(c, p):
    c.rectangle(0, 410, 640, 70)
    vgrad(c, 410, 480, rgb(p["tepsi0"]), rgb(p["tepsi1"]))
    c.fill()
    c.rectangle(0, 409, 640, 1.5)
    c.set_source_rgba(*rgb(p["kenar"]))
    c.fill()


def top_system(c, p):
    panel(p, True)(c); durum(c, p)
    kart(c, p, 40, 54, 560, 312, 16)
    kart(c, p, 40, 380, 560, 84, 16)


def top_game(c, p):
    panel(p, True)(c); durum(c, p)
    kart(c, p, 20, 54, 376, 286, 14)
    kart(c, p, 20, 352, 600, 112, 14)


def bottom_row(c, p):
    panel(p, False)(c)
    # ray: slotlarin oturdugu oyuk serit
    c.rectangle(0, 158, 640, 178)
    vgrad(c, 158, 336, rgb(p["ray0"]), rgb(p["ray1"]))
    c.fill()
    c.set_source_rgba(*rgb(p["rayk"]))
    c.rectangle(0, 158, 640, 1.5); c.fill()
    c.set_source_rgba(1, 1, 1, p.get("hl", .06))
    c.rectangle(0, 336, 640, 1.5); c.fill()
    # konusma balonu
    x, y, w, h, r = 30, 16, 580, 108, 24
    def yol():
        c.new_path()
        c.arc(x + w - r, y + r, r, -math.pi / 2, 0)
        c.arc(x + w - r, y + h - r, r, 0, math.pi / 2)
        c.line_to(338, y + h); c.line_to(320, y + h + 20); c.line_to(302, y + h)
        c.arc(x + r, y + h - r, r, math.pi / 2, math.pi)
        c.arc(x + r, y + r, r, math.pi, 3 * math.pi / 2)
        c.close_path()
    for i in range(6, 0, -1):
        c.save(); c.translate(0, 3); yol(); c.set_source_rgba(0, 0, 0, .022); c.set_line_width(i * 2); c.stroke_preserve(); c.fill(); c.restore()
    yol(); c.set_source_rgba(*rgb(p["kart"])); c.fill_preserve()
    c.set_source_rgba(*rgb(p["kenar"])); c.set_line_width(2); c.stroke()
    tepsi(c, p)


def bottom_plain(c, p):
    panel(p, False)(c)
    c.rectangle(0, 0, 640, 46)
    c.set_source_rgba(*rgb(p["durum"], .92)); c.fill()
    c.rectangle(0, 45, 640, 1.5); c.set_source_rgba(*rgb(p["kenar"])); c.fill()
    tepsi(c, p)


for ad, p in PAL.items():
    for nm, fn in (("top_system", top_system), ("top_game", top_game), ("bottom_row", bottom_row), ("bottom_plain", bottom_plain)):
        for boy, s in (("640", 1), ("1024", 1.6)):
            f, c = surf(640, 480, s)
            fn(c, p)
            save(f, f"{G}/backgrounds/{nm}_{ad}_{boy}.png", opaque=True)

# ------------------------------------------------------------------ parcalar (beyaz maske -> temada renklenir)
def maske(nm, w, h, fn, s=2, colors=None):
    f, c = surf(w, h, s)
    c.set_source_rgba(1, 1, 1, 1)
    c.set_line_cap(cairo.LINE_CAP_ROUND); c.set_line_join(cairo.LINE_JOIN_ROUND)
    fn(c)
    save(f, f"{G}/parts/{nm}.png", colors)


def halka(c):
    rr(c, 5, 5, 162, 162, 34); c.set_line_width(7); c.stroke()
maske("ring", 172, 172, halka)

def hap(c):
    rr(c, 0, 0, 184, 46, 23); c.fill_preserve(); c.clip()
    g = cairo.LinearGradient(0, 0, 0, 46)
    g.add_color_stop_rgba(0, 1, 1, 1, 1); g.add_color_stop_rgba(.5, .94, .94, .94, 1); g.add_color_stop_rgba(.5, .86, .86, .86, 1); g.add_color_stop_rgba(1, .93, .93, .93, 1)
    c.set_source(g); c.paint()
maske("pill", 184, 46, hap)


def yildiz(dolu):
    def f(c):
        for i in range(10):
            a = -math.pi / 2 + i * math.pi / 5
            r = 14 if i % 2 == 0 else 6.2
            (c.line_to if i else c.move_to)(16 + r * math.cos(a), 17 + r * math.sin(a))
        c.close_path()
        c.set_line_width(2.4)
        if dolu: c.fill_preserve(); c.stroke()
        else: c.stroke()
    return f
maske("star", 32, 32, yildiz(True)); maske("star_empty", 32, 32, yildiz(False))

def pil(oran, sarj=False):
    def f(c):
        c.set_line_width(2.6); rr(c, 2, 4, 36, 18, 5); c.stroke()
        rr(c, 40, 9, 4, 8, 1.6); c.fill()
        if oran: rr(c, 5.5, 7.5, 29 * oran, 11, 2.4); c.fill()
        if sarj:
            c.set_operator(cairo.OPERATOR_CLEAR); c.set_line_width(5)
            def s(): c.move_to(22, 3); c.line_to(14, 14); c.line_to(20, 14); c.line_to(18, 23); c.line_to(27, 11); c.line_to(21, 11); c.close_path()
            s(); c.stroke(); c.set_operator(cairo.OPERATOR_OVER); s(); c.fill()
    return f
for n, o in (("100", 1), ("75", .75), ("50", .5), ("25", .25), ("0", 0)):
    maske(f"battery_{n}", 46, 26, pil(o))
maske("battery_charging", 46, 26, pil(1, True))

def wifi(c):
    c.arc(16, 23, 2.8, 0, 7); c.fill(); c.set_line_width(3.2)
    for r in (8.5, 15): c.new_sub_path(); c.arc(16, 23, r, -math.pi * .76, -math.pi * .24); c.stroke()
maske("wifi", 32, 28, wifi)
def ucak(c):
    c.move_to(16, 2); c.line_to(18.5, 10); c.line_to(30, 17); c.line_to(30, 20); c.line_to(18.5, 17); c.line_to(18, 22); c.line_to(22, 26); c.line_to(10, 26); c.line_to(14, 22); c.line_to(13.5, 17); c.line_to(2, 20); c.line_to(2, 17); c.line_to(13.5, 10); c.close_path(); c.fill()
maske("plane", 32, 28, ucak)
def beyaz(c): c.paint()
maske("white", 4, 4, beyaz, 1)

# oyun yuvasi: kapagin arkasindaki kart (acik/koyu) ve kapaksiz oyun icin kartus
for ad, (k0, k1, kn) in {"light": ("#FFFFFF", "#E6E9ED", "#B4BAC4"), "dark": ("#454B54", "#2F343B", "#6A727F"),
                         "warm": ("#FFFBF4", "#EFE2CC", "#CDB894"), "night": ("#22252B", "#15171B", "#3D424B")}.items():
    f, c = surf(156, 156, 2)
    rr(c, 2, 2, 152, 152, 28); vgrad(c, 0, 156, rgb(k0), rgb(k1)); c.fill_preserve()
    c.set_source_rgba(*rgb(kn)); c.set_line_width(2.4); c.stroke()
    save(f, f"{G}/parts/slot_{ad}.png", 256)

def kartus(c):
    c.set_line_width(5)
    c.move_to(26, 20); c.line_to(86, 20); c.line_to(86, 30); c.line_to(94, 38); c.line_to(94, 100); c.line_to(26, 100); c.close_path(); c.stroke()
    rr(c, 38, 34, 42, 40, 5); c.fill()
    for i in range(5): rr(c, 36 + i * 10.4, 84, 5.5, 16, 2); c.fill()
maske("cartridge", 120, 120, kartus)
def kartus_gri(c): c.set_source_rgba(*rgb("#98A1AE")); kartus(c)
maske("cartridge_gray", 120, 120, kartus_gri)

# ------------------------------------------------------------------ menu parcalari
for ad, (bg, kn) in {"light": ("#FDFDFE", "#B9BFC9"), "dark": ("#2A2E34", "#5A616C"), "warm": ("#FFFAF2", "#D2BE9E"), "night": ("#131519", "#3A3F48")}.items():
    f, c = surf(96, 96)
    rr(c, 4, 4, 88, 88, 20); c.set_source_rgba(*rgb(bg)); c.fill_preserve(); c.set_source_rgba(*rgb(kn)); c.set_line_width(2.4); c.stroke()
    save(f, f"{G}/menu/frame_{ad}.png")
    for nm, dolu in (("button", 0), ("button_selected", 1)):
        f, c = surf(48, 48)
        rr(c, 2, 2, 44, 44, 15)
        c.set_source_rgba(1, 1, 1, 1 if dolu else .0); c.fill_preserve()
        c.set_source_rgba(1, 1, 1, 1); c.set_line_width(2.4); c.stroke()
        save(f, f"{G}/menu/{nm}.png")

# ------------------------------------------------------------------ sistem ikonlari
def p_yatay(c):  # yatay el konsolu
    rr(c, 14, 34, 92, 46, 20); c.stroke(); rr(c, 40, 42, 40, 30, 3); c.fill()
    c.set_line_width(5); c.move_to(27, 50); c.line_to(27, 64); c.move_to(20, 57); c.line_to(34, 57); c.stroke()
    c.arc(90, 52, 4, 0, 7); c.fill(); c.arc(96, 62, 4, 0, 7); c.fill()
def p_dikey(c):
    rr(c, 34, 10, 52, 92, 9); c.stroke(); rr(c, 42, 19, 36, 32, 3); c.fill()
    c.set_line_width(5); c.move_to(50, 66); c.line_to(50, 80); c.move_to(43, 73); c.line_to(57, 73); c.stroke()
    c.arc(69, 78, 4, 0, 7); c.fill(); c.arc(76, 69, 4, 0, 7); c.fill()
def p_kapakli(c):
    rr(c, 26, 10, 68, 44, 8); c.stroke(); rr(c, 26, 58, 68, 44, 8); c.stroke(); rr(c, 42, 18, 36, 28, 3); c.fill(); rr(c, 42, 66, 36, 28, 3); c.fill()
def p_konsol(c):
    rr(c, 12, 52, 96, 36, 8); c.stroke(); rr(c, 40, 18, 40, 34, 4); c.fill(); rr(c, 24, 67, 20, 6, 3); c.fill(); c.arc(90, 70, 5, 0, 7); c.fill()
def p_kol(c):
    c.move_to(32, 34); c.line_to(88, 34); c.curve_to(106, 34, 112, 62, 108, 80); c.curve_to(104, 94, 90, 88, 82, 72); c.line_to(38, 72); c.curve_to(30, 88, 16, 94, 12, 80); c.curve_to(8, 62, 14, 34, 32, 34); c.close_path(); c.stroke()
    c.set_line_width(5); c.move_to(36, 46); c.line_to(36, 60); c.move_to(29, 53); c.line_to(43, 53); c.stroke()
    c.arc(80, 58, 4, 0, 7); c.fill(); c.arc(90, 49, 4, 0, 7); c.fill()
def p_disk(c):
    c.arc(60, 56, 44, 0, 7); c.stroke(); c.arc(60, 56, 13, 0, 7); c.stroke(); c.set_line_width(5)
    c.new_sub_path(); c.arc(60, 56, 29, -2.6, -1.7); c.stroke(); c.new_sub_path(); c.arc(60, 56, 29, .55, 1.45); c.stroke()
def p_arkad(c):
    c.move_to(34, 10); c.line_to(86, 10); c.line_to(86, 54); c.line_to(94, 64); c.line_to(94, 102); c.line_to(26, 102); c.line_to(26, 64); c.line_to(34, 54); c.close_path(); c.stroke()
    rr(c, 43, 22, 34, 28, 3); c.fill(); c.arc(46, 70, 5, 0, 7); c.fill(); c.arc(66, 72, 4, 0, 7); c.fill(); c.arc(78, 72, 4, 0, 7); c.fill()
def p_bilg(c):
    rr(c, 24, 12, 72, 52, 7); c.stroke(); rr(c, 33, 21, 54, 34, 3); c.fill(); rr(c, 12, 76, 96, 24, 6); c.stroke()
    for i in range(6): rr(c, 22 + i * 13.4, 85, 8, 6, 2); c.fill()
def p_joy(c):
    c.arc(60, 24, 14, 0, 7); c.fill(); c.move_to(60, 36); c.line_to(60, 74); c.stroke(); rr(c, 22, 74, 76, 26, 8); c.stroke(); c.arc(84, 66, 5, 0, 7); c.fill()
def p_yildiz(c):
    c.save(); c.translate(6, 2); c.scale(3.35, 3.35); yildiz(True)(c); c.restore()
def p_saat(c):
    c.arc(60, 56, 43, 0, 7); c.stroke(); c.move_to(60, 30); c.line_to(60, 56); c.line_to(78, 68); c.stroke()
def p_izgara(c):
    for i in range(3):
        for j in range(3): rr(c, 19 + i * 29, 15 + j * 29, 23, 23, 6); c.fill()
def p_disli(c):
    for i in range(8):
        c.save(); c.translate(60, 56); c.rotate(i * math.pi / 4); rr(c, -8, -47, 16, 20, 4); c.fill(); c.restore()
    c.set_line_width(15); c.arc(60, 56, 25, 0, 7); c.stroke()
def p_nota(c):
    c.move_to(44, 84); c.line_to(44, 24); c.line_to(92, 14); c.line_to(92, 74); c.stroke(); c.arc(33, 85, 12, 0, 7); c.fill(); c.arc(81, 75, 12, 0, 7); c.fill()
def p_resim(c):
    rr(c, 14, 18, 92, 76, 9); c.stroke(); c.arc(40, 42, 8, 0, 7); c.fill(); c.move_to(22, 84); c.line_to(48, 60); c.line_to(62, 72); c.line_to(80, 48); c.line_to(99, 84); c.close_path(); c.fill()
def p_film(c):
    rr(c, 14, 20, 92, 72, 9); c.stroke(); c.move_to(48, 38); c.line_to(48, 74); c.line_to(80, 56); c.close_path(); c.fill()
def p_bulut(c):
    c.arc(42, 64, 20, math.pi / 2, math.pi * 1.5); c.arc(62, 44, 22, math.pi * 1.05, math.pi * 1.85); c.arc(84, 64, 18, -math.pi * .45, math.pi / 2); c.close_path(); c.stroke()
def p_kitap(c):
    c.move_to(60, 26); c.curve_to(46, 16, 28, 16, 14, 20); c.line_to(14, 90); c.curve_to(28, 86, 46, 86, 60, 96); c.curve_to(74, 86, 92, 86, 106, 90); c.line_to(106, 20); c.curve_to(92, 16, 74, 16, 60, 26); c.line_to(60, 94); c.stroke()
def p_kart(c): c.save(); c.translate(0, -4); kartus(c); c.restore()
def p_alet(c):  # toolbox: handle, lid line, latch
    rr(c, 14, 38, 92, 58, 9); c.stroke(); c.move_to(42, 38); c.line_to(42, 24); c.line_to(78, 24); c.line_to(78, 38); c.stroke()
    c.move_to(14, 60); c.line_to(106, 60); c.stroke(); rr(c, 52, 54, 16, 14, 3); c.fill()
def p_kure(c):  # globe
    c.arc(60, 56, 40, 0, 7); c.stroke(); c.move_to(20, 56); c.line_to(100, 56); c.stroke()
    c.save(); c.translate(60, 56); c.scale(.45, 1); c.arc(0, 0, 40, 0, 7); c.restore(); c.stroke()
    c.move_to(27, 34); c.curve_to(45, 40, 75, 40, 93, 34); c.stroke(); c.move_to(27, 78); c.curve_to(45, 72, 75, 72, 93, 78); c.stroke()

# ad: (etiket, cizim, renk)
K, D, P2, N, O, R, A, B, J = p_kol, p_dikey, p_kapakli, p_konsol, p_disk, p_yatay, p_arkad, p_bilg, p_joy
S = {
 "3do": ("3DO", O, "#B8862B"), "3ds": ("3DS", P2, "#D0343A"), "nds": ("DS", P2, "#4A78B8"), "ndsiware": ("DSiWare", P2, "#1FA8BE"),
 "gb": ("GB", D, "#7B8B3A"), "gbh": ("GB Hack", D, "#66752E"), "gbc": ("GBC", D, "#7A4BB0"), "gbch": ("GBC Hack", D, "#63398F"), "gba": ("GBA", R, "#4B3F9E"), "gbah": ("GBA Hack", R, "#3A3180"), "gbav": ("GBA Video", R, "#6656C4"),
 "nes": ("NES", N, "#B63A3A"), "nesh": ("NES Hack", N, "#8F2D2D"), "famicom": ("FC", N, "#A82E3C"), "fds": ("FDS", p_kart, "#D08A22"),
 "snes": ("SNES", K, "#6A5AA8"), "snesh": ("SNES Hack", K, "#544690"), "snesmsu1": ("MSU-1", K, "#3E6EA8"), "sfc": ("SFC", K, "#4E8C63"), "satellaview": ("BS-X", p_bulut, "#3D7FB5"), "sufami": ("Sufami", p_kart, "#C26A2E"), "sgb": ("SGB", D, "#8A6A3E"),
 "n64": ("N64", K, "#2F8A55"), "n64dd": ("64DD", O, "#2A6F8A"), "gamecube": ("GC", O, "#5B50A6"), "wii": ("Wii", O, "#3CA4C8"), "wiiu": ("Wii U", O, "#1D8FB8"), "wiiware": ("WiiWare", O, "#56B2CF"), "triforce": ("Triforce", A, "#B79A2C"),
 "virtualboy": ("VB", P2, "#B42323"), "pokemini": ("P. Mini", D, "#D2A71E"), "gameandwatch": ("G&W", P2, "#8C7A4E"),
 "genesis": ("Genesis", K, "#33383F"), "genh": ("Gen Hack", K, "#4A2F35"), "megadrive": ("MD", K, "#2D3A55"), "megadrive-japan": ("MD JP", K, "#3B2D55"), "megadriveh": ("MD Hack", K, "#55352D"), "mastersystem": ("SMS", N, "#B02D36"), "gamegear": ("GG", R, "#2B6FA5"), "ggh": ("GG Hack", R, "#205680"),
 "segacd": ("Sega CD", O, "#38618F"), "megacd": ("Mega CD", O, "#3D4F8F"), "sega32x": ("32X", p_kart, "#9A3B2B"), "sg-1000": ("SG-1000", N, "#6E7B88"), "saturn": ("Saturn", O, "#46557A"), "dreamcast": ("DC", O, "#DB6B1F"), "naomi": ("NAOMI", A, "#C9552A"), "atomiswave": ("Atomis", A, "#A3432E"), "segamodel3": ("Model 3", A, "#2F68A5"), "st-v": ("ST-V", A, "#63708C"),
 "psx": ("PS1", O, "#7C8794"), "ps2": ("PS2", O, "#2A3F8C"), "ps3": ("PS3", O, "#30343B"), "psp": ("PSP", R, "#3A4450"), "pspminis": ("Minis", R, "#5B7183"), "psvita": ("Vita", R, "#1F5FA3"), "xbox": ("Xbox", O, "#3E8E33"),
 "pcengine": ("PCE", p_kart, "#C8662B"), "pcenginecd": ("PCE CD", O, "#B5572A"), "tg16": ("TG-16", p_kart, "#A94C23"), "tg16cd": ("TG CD", O, "#934321"), "supergrafx": ("SGFX", N, "#59626E"), "pcfx": ("PC-FX", O, "#746D9C"),
 "neogeo": ("NEOGEO", A, "#B38A1E"), "neocd": ("NEO CD", O, "#9C7A22"), "ngp": ("NGP", R, "#58697B"), "ngpc": ("NGPC", R, "#A8473A"), "wonderswan": ("WS", R, "#5F7E77"), "wonderswancolor": ("WSC", R, "#2F8F88"),
 "arcade": ("Arcade", A, "#C23B6C"), "mame": ("MAME", A, "#2C6DB0"), "fbn": ("FBN", A, "#C5462F"), "cps1": ("CPS-1", A, "#2E64A8"), "cps2": ("CPS-2", A, "#3B55A0"), "cps3": ("CPS-3", A, "#4A4596"), "daphne": ("Daphne", p_film, "#B04A7B"),
 "atari2600": ("2600", J, "#9C5B2E"), "atari5200": ("5200", J, "#4E6A8F"), "atari7800": ("7800", J, "#7F4034"), "atari800": ("800", B, "#8B7349"), "atarist": ("ST", B, "#5D7390"), "atarilynx": ("Lynx", R, "#C28C1C"), "atarijaguar": ("Jaguar", K, "#A52B2B"),
 "amiga": ("Amiga", B, "#CC4D3A"), "amigacd32": ("CD32", O, "#B9432F"), "c64": ("C64", B, "#7A6A4C"), "c128": ("C128", B, "#8A7957"), "c16": ("C16", B, "#4F535A"), "vic20": ("VIC-20", B, "#A9834A"), "pet": ("PET", B, "#4F7B5C"),
 "amstradcpc": ("CPC", B, "#3F7E55"), "zxspectrum": ("ZX", B, "#33373F"), "zx81": ("ZX81", B, "#4A4E56"), "bbcmicro": ("BBC", B, "#A5483E"), "msx": ("MSX", B, "#2F5FA8"), "msx2": ("MSX2", B, "#274C87"), "x1": ("X1", B, "#A83A50"), "x68000": ("X68000", B, "#42474F"), "pc": ("DOS", B, "#39607F"), "pc-8800": ("PC-88", B, "#6B7F95"), "pc-9800": ("PC-98", B, "#56718D"), "macintosh": ("Mac", B, "#7F8A96"), "bk": ("BK", B, "#8A5A3C"), "palm": ("Palm", D, "#577A6A"), "j2me": ("J2ME", D, "#C07A2A"), "ios": ("iOS", D, "#5B6B80"),
 "colecovision": ("Coleco", J, "#2E5B8A"), "intellivision": ("INTV", J, "#8A6A2A"), "channelf": ("Ch. F", J, "#A8743C"), "odyssey2": ("O2", J, "#7C5A88"), "videopac": ("Videopac", J, "#8B4A62"), "vectrex": ("Vectrex", A, "#31556B"), "cdi": ("CD-i", O, "#4A6F9C"), "scv": ("SCV", N, "#8A7F3A"), "megaduck": ("Duck", D, "#B59A28"), "gp32": ("GP32", R, "#6A7A8A"), "supervision": ("SV", D, "#6E7F45"), "arduboy": ("Arduboy", D, "#2F8E9C"), "uzebox": ("Uzebox", N, "#8B5FA5"), "chip-8": ("CHIP-8", B, "#4B8A5A"),
 "pico-8": ("PICO-8", R, "#D5406F"), "tic-80": ("TIC-80", B, "#B23B5E"), "wasm4": ("WASM-4", R, "#5A8F5E"), "vircon32": ("Vircon", K, "#A33D3D"), "easyrpg": ("EasyRPG", p_kitap, "#4B8C4E"), "scummvm": ("ScummVM", p_kitap, "#5D8F35"), "zmachine": ("Z", p_kitap, "#5B6470"), "openbor": ("OpenBOR", K, "#B84A28"), "doom": ("Doom", K, "#9C2F22"), "idtech": ("id Tech", K, "#86402A"), "solarus": ("Solarus", p_kitap, "#C29A2E"),
 "ports": ("Port", K, "#1E9AAE"), "windows": ("Windows", B, "#2B7CC0"), "steam": ("Steam", p_bulut, "#2A475E"), "heroic": ("Heroic", p_bulut, "#46508A"), "moonlight": ("Moonlight", p_bulut, "#4C5FB0"), "moto": ("Moto", D, "#6A8A3E"),
 "tools": ("Tools", p_disli, "#68727F"), "utilities": ("Utilities", p_alet, "#2F8F6E"), "music": ("Music", p_nota, "#C0508A"), "mplayer": ("Video", p_film, "#8A55B5"), "imageviewer": ("Images", p_resim, "#3F95B0"),
 "auto-allgames": ("All", p_izgara, "#17A5B8"), "auto-favorites": ("Favorites", p_yildiz, "#E0A21A"), "auto-lastplayed": ("Recent", p_saat, "#3D8F63"), "auto-neverplayed": ("New", p_saat, "#8A63B8"), "custom-collections": ("Collections", p_izgara, "#7267B5"), "auto-at2players": ("2 Players", K, "#C4563B"), "auto-at4players": ("4 Players", K, "#B2483F"), "auto-retroachievements": ("Achievements", p_yildiz, "#B5832A"), "recordings": ("Recordings", p_film, "#B23F4B"), "library": ("Library", p_kitap, "#5D7D9A"),
 "_default": ("Game", p_kart, "#6E7B8C"),
}


def karis(h, k, t):
    a, b = rgb(h), rgb(k)
    return tuple(a[i] * (1 - t) + b[i] * t for i in range(3)) + (1,)


def ikon(etiket, ciz, renk):
    f, c = surf(156, 156, 4 / 3)  # 208 px: RG DS Plus'ta bire bir, RG DS'de kuculur
    c.set_line_cap(cairo.LINE_CAP_ROUND); c.set_line_join(cairo.LINE_JOIN_ROUND)
    rr(c, 2, 2, 152, 152, 28)
    vgrad(c, 0, 156, karis(renk, "#FFFFFF", .22), karis(renk, "#000000", .10)); c.fill_preserve()
    c.save(); c.clip(); c.rectangle(0, 0, 156, 62); vgrad(c, 0, 62, (1, 1, 1, .26), (1, 1, 1, .05)); c.fill(); c.restore()
    rr(c, 4.5, 4.5, 147, 147, 25.5); c.set_source_rgba(1, 1, 1, .34); c.set_line_width(2.5); c.stroke()
    c.save(); c.translate(78 - 60 * .86, 12); c.scale(.86, .86); c.set_source_rgba(1, 1, 1, .96); c.set_line_width(6); c.new_path(); ciz(c); c.restore()
    c.select_font_face(FONT_B); b = 27
    while True:
        c.set_font_size(b); x = c.text_extents(etiket)
        if x[2] <= 132 or b < 12: break
        b -= 1
    c.move_to(78 - x[2] / 2 - x[0], 139); c.set_source_rgba(1, 1, 1, 1); c.show_text(etiket)
    return f


for ad, (e, z, r) in S.items():
    save(ikon(e, z, r), f"{G}/icons/{ad}.png", 256)
# pictures of the frieNDS apps in Utilities (their cartridges show these)
for ad, (e, z, r) in {"music": ("Music", p_nota, "#E0567A"), "browser": ("Chromium", p_kure, "#2F7FD0")}.items():
    save(ikon(e, z, r), f"{G}/apps/{ad}.png", 256)

# ------------------------------------------------------------------ sesler (sentez, 22 kHz mono 16 bit: aninda acilir)
def ses(ad, parcalar, sure, kazanc=.30, hiz=22050):
    n = int(sure * hiz); buf = [0.0] * n
    for bas, f0, f1, uz, g in parcalar:
        faz = 0; i0 = int(bas * hiz)
        for i in range(int(uz * hiz)):
            if i0 + i >= n: break
            t = i / (uz * hiz); faz += 2 * math.pi * (f0 + (f1 - f0) * t) / hiz
            zarf = min(1, i / 60) * math.exp(-5.2 * t)
            buf[i0 + i] += g * zarf * (math.sin(faz) + .28 * math.sin(2 * faz) + .10 * math.sin(3 * faz))
    with wave.open(f"{G}/sounds/{ad}.wav", "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(hiz)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1, min(1, v * kazanc)) * 32000)) for v in buf))

ses("navigate", [(0, 1480, 1320, .045, .8)], .06)
ses("back", [(0, 880, 620, .10, .8), (.045, 620, 520, .10, .6)], .16)
ses("menu", [(0, 780, 1040, .09, .8)], .12)
ses("start", [(0, 784, 784, .13, .8), (.075, 1047, 1047, .13, .8), (.15, 1568, 1568, .34, .9)], .52)
print(len(S), "ikon")
