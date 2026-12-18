"""frieNDS 2: kaset, yuva, avatar parcalari ve ses. assets.py'deki yardimcilari kullanir."""
import math, os, sys
_v = open("assets.py").read()
exec(_v.split("# ------------------------------------------------------------------ zeminler")[0])
exec(_v[_v.index("def ses("):_v.index('ses("navigate"')])
os.makedirs(f"{G}/cartridge", exist_ok=True); os.makedirs(f"{G}/avatar", exist_ok=True)
def png(f, p): f.write_to_png(p); os.system(f"pngquant --force --speed 1 --quality 85-100 --output '{p}' 256 '{p}'")

# ---- kaset: 156x156 kutuda ozgun bir oyun karti. Etiket penceresi (20,26)-(136,120) saydam; kapak onun arkasina cizilir.
def govde(c):
    c.new_path(); r = 9
    c.arc(10 + r, 6 + r, r, math.pi, 1.5 * math.pi)
    c.line_to(126, 6); c.line_to(146, 24)
    c.arc(146 - r, 150 - r, r, 0, .5 * math.pi); c.arc(10 + r, 150 - r, r, .5 * math.pi, math.pi); c.close_path()
def kaset(renk0, renk1, kenar):
    f, c = surf(156, 156, 2.5); c.set_fill_rule(cairo.FILL_RULE_EVEN_ODD)
    govde(c); rr(c, 20, 26, 116, 94, 7); vgrad(c, 0, 156, rgb(renk0), rgb(renk1)); c.fill()
    c.set_fill_rule(cairo.FILL_RULE_WINDING)
    govde(c); c.set_source_rgba(*rgb(kenar)); c.set_line_width(2); c.stroke()
    c.save(); c.translate(1.6, 1.8); govde(c); c.restore(); c.save(); govde(c); c.clip(); c.set_source_rgba(1, 1, 1, .10); c.set_line_width(2.2); c.translate(1.6, 1.8); govde(c); c.stroke(); c.restore()
    for i in range(5):  # tutma oluklari
        rr(c, 40 + i * 13, 12.5, 8, 6, 2); c.set_source_rgba(0, 0, 0, .28); c.fill(); rr(c, 40 + i * 13, 17.4, 8, 1.4, .7); c.set_source_rgba(1, 1, 1, .16); c.fill()
    rr(c, 20, 26, 116, 94, 7); c.set_source_rgba(0, 0, 0, .45); c.set_line_width(2); c.stroke()
    rr(c, 22, 126, 112, 20, 3); c.set_source_rgba(0, 0, 0, .34); c.fill()
    for i in range(11):  # temas uclari
        rr(c, 25.5 + i * 9.7, 129, 6.6, 15, 1.4); vgrad(c, 129, 144, rgb("#F3D98B"), rgb("#B98A2E")); c.fill()
    c.save(); rr(c, 20, 26, 116, 94, 7); c.clip(); c.move_to(20, 26); c.line_to(86, 26); c.line_to(44, 120); c.line_to(20, 120); c.close_path(); c.set_source_rgba(1, 1, 1, .07); c.fill(); c.restore()
    return f
png(kaset("#5A616C", "#363B43", "#23272D"), f"{G}/cartridge/cart_light.png"); png(kaset("#4A505A", "#2B2F36", "#0F1114"), f"{G}/cartridge/cart_dark.png")
png(kaset("#6B5A48", "#45382B", "#2B221A"), f"{G}/cartridge/cart_warm.png"); png(kaset("#3A3F47", "#202328", "#08090A"), f"{G}/cartridge/cart_night.png")
f, c = surf(156, 156, 1)
for i in range(16, 0, -1): rr(c, 22 - i, 22 - i, 112 + 2 * i, 112 + 2 * i, 12 + i); c.set_source_rgba(0, 0, 0, .028); c.fill()
f.write_to_png(f"{G}/cartridge/shadow.png")

# ---- yuva: alt ekranin en altinda 640x92. arka = agzin ici, on = kaseti orten dudak
f, c = surf(640, 92, 2)
rr(c, 206, 14, 228, 110, 16); vgrad(c, 10, 70, rgb("#05070A"), rgb("#22262D")); c.fill()
rr(c, 206, 14, 228, 110, 16); c.set_source_rgba(1, 1, 1, .20); c.set_line_width(2); c.stroke(); png(f, f"{G}/cartridge/slot_back.png")
for ad, (a, b, k, ic) in {"light": ("#F4F6F8", "#C5CBD3", "#9BA3AE", "#FFFFFF"), "dark": ("#3B414A", "#1E2227", "#0C0E10", "#59616D"),
                          "warm": ("#F8EEDF", "#D9C6A8", "#B39C7A", "#FFFFFF"), "night": ("#1E2126", "#0C0D0F", "#000000", "#3A3F48")}.items():
    f, c = surf(640, 92, 2)
    c.move_to(0, 34); c.line_to(176, 34); c.curve_to(194, 34, 194, 46, 212, 46); c.line_to(428, 46); c.curve_to(446, 46, 446, 34, 464, 34); c.line_to(640, 34); c.line_to(640, 92); c.line_to(0, 92); c.close_path()
    vgrad(c, 34, 92, rgb(a), rgb(b)); c.fill_preserve(); c.set_source_rgba(*rgb(k)); c.set_line_width(2); c.stroke()
    c.move_to(0, 37); c.line_to(176, 37); c.curve_to(194, 37, 194, 49, 212, 49); c.line_to(428, 49); c.curve_to(446, 49, 446, 37, 464, 37); c.line_to(640, 37); c.set_source_rgba(*rgb(ic, .7)); c.set_line_width(1.6); c.stroke()
    for x in (292, 320, 348):
        c.move_to(x - 7, 64); c.line_to(x, 72); c.line_to(x + 7, 64); c.set_source_rgba(*rgb(k, .8)); c.set_line_width(2.6); c.stroke()
    png(f, f"{G}/cartridge/slot_front_{ad}.png")

# ---- avatar: 256x256 katmanlar. Maske katmanlari gri tonludur, uygulamada renkle carpilir.
def av(ad, fn, s=1.25):
    f, c = surf(256, 256, s); c.set_line_cap(cairo.LINE_CAP_ROUND); c.set_line_join(cairo.LINE_JOIN_ROUND); fn(c); png(f, f"{G}/avatar/{ad}.png")
g = lambda c, v, a=1: c.set_source_rgba(v, v, v, a)
def elips(c, x, y, rx, ry): c.save(); c.translate(x, y); c.scale(rx, ry); c.new_sub_path(); c.arc(0, 0, 1, 0, 7); c.restore()
YUZ = [(58, 66), (64, 62), (54, 70), (62, 68)]
def yuz(i):
    rx, ry = YUZ[i]
    def f(c):
        rr(c, 108, 168, 40, 50, 14); g(c, .84); c.fill()
        for x in (128 - rx, 128 + rx): elips(c, x, 134, 11, 15); g(c, .93); c.fill()
        if i == 3: rr(c, 128 - rx, 128 - ry, 2 * rx, 2 * ry, 46)
        elif i == 2:
            c.move_to(128 - rx, 120); c.curve_to(128 - rx, 40, 128 + rx, 40, 128 + rx, 120); c.curve_to(128 + rx, 168, 146, 198, 128, 198); c.curve_to(110, 198, 128 - rx, 168, 128 - rx, 120); c.close_path()
        else: elips(c, 128, 128, rx, ry)
        g(c, 1); c.fill()
        for x in (94, 162): elips(c, x, 152, 10, 6); c.set_source_rgba(1, .55, .55, .35); c.fill()
        c.move_to(128, 138); c.curve_to(134, 146, 132, 150, 125, 149); g(c, .74); c.set_line_width(4); c.stroke()
    return f
# 2D avatar layers (face, outfit, hair, accessories) are no longer used: the avatar is 3D
def govde_(i):
    def f(c):
        c.move_to(28, 256); c.curve_to(32, 214, 70, 206, 104, 200); c.curve_to(112, 214, 144, 214, 152, 200); c.curve_to(186, 206, 224, 214, 228, 256); c.close_path(); g(c, 1); c.fill()
        if i == 1:
            for k in range(4): c.rectangle(24, 214 + k * 12, 208, 6)
            c.set_operator(cairo.OPERATOR_ATOP); g(c, .72); c.fill(); c.set_operator(cairo.OPERATOR_OVER)
        if i == 2:
            c.set_operator(cairo.OPERATOR_ATOP); c.move_to(128, 212); c.line_to(128, 256); g(c, .70); c.set_line_width(5); c.stroke(); c.move_to(104, 202); c.line_to(116, 232); c.move_to(152, 202); c.line_to(140, 232); c.stroke(); c.set_operator(cairo.OPERATOR_OVER)
        if i == 3: elips(c, 128, 236, 16, 14); g(c, .70); c.fill()
    return f
# saclar: arka + on
def kavis(c, pts):
    c.move_to(*pts[0])
    for p in pts[1:]: (c.curve_to(*p) if len(p) == 6 else c.line_to(*p))
    c.close_path()
ARKA = {4: lambda c: (kavis(c, [(60, 110), (54, 30, 202, 30, 196, 110), (206, 160, 206, 200, 196, 222), (60, 222), (50, 200, 50, 160, 60, 110)]), g(c, .80), c.fill()),
        5: lambda c: (elips(c, 52, 96, 26, 28), elips(c, 204, 96, 26, 28), g(c, .84), c.fill()),
        6: lambda c: (kavis(c, [(62, 110), (56, 36, 200, 36, 194, 110), (200, 176), (56, 176)]), g(c, .80), c.fill()),
        7: lambda c: (elips(c, 128, 46, 26, 24), g(c, .84), c.fill())}
def sac(i):
    def f(c):
        if i == 0: return
        taban = [(68, 122), (54, 26, 202, 26, 188, 122)]
        if i == 1: kavis(c, taban + [(184, 96, 160, 92, 140, 92), (112, 92, 80, 92, 68, 122)])
        elif i == 2: kavis(c, taban + [(182, 100), (150, 84), (120, 108), (112, 90), (84, 112), (80, 100), (68, 122)])
        elif i == 3: kavis(c, [(66, 118), (60, 92), (74, 60), (84, 72), (94, 38), (112, 56), (130, 28), (144, 54), (168, 38), (172, 66), (190, 64), (190, 118), (180, 94), (150, 88), (110, 94), (78, 92)])
        elif i in (4, 5): kavis(c, taban + [(176, 104, 148, 84, 128, 78), (108, 84, 80, 104, 68, 122)])
        elif i == 6: kavis(c, taban + [(186, 104), (70, 104)])
        else: kavis(c, taban + [(178, 86, 150, 78, 128, 78), (106, 78, 78, 86, 68, 122)])
        g(c, 1); c.fill_preserve(); g(c, .78, .5); c.set_line_width(2); c.stroke()
    return f
K1 = rgb("#2B2430")
def goz(i):
    def f(c):
        for s in (-1, 1):
            x = 128 + s * 26
            c.set_source_rgba(*K1); c.set_line_width(4.5)
            if i == 0: elips(c, x, 126, 6, 9); c.fill(); elips(c, x + 2, 122.5, 2.2, 2.8); c.set_source_rgba(1, 1, 1, 1); c.fill()
            elif i == 1: elips(c, x, 126, 12, 13); c.set_source_rgba(1, 1, 1, 1); c.fill(); elips(c, x, 127, 7.5, 8.5); c.set_source_rgba(*rgb("#3C7FB8")); c.fill(); elips(c, x, 127, 4, 4.6); c.set_source_rgba(*K1); c.fill(); elips(c, x + 3, 123, 2.6, 2.6); c.set_source_rgba(1, 1, 1, 1); c.fill()
            elif i == 2: c.new_sub_path(); c.arc(x, 131, 10, math.pi * 1.12, math.pi * 1.88); c.stroke()
            elif i == 3: c.move_to(x - 10, 126); c.line_to(x + 10, 126); c.stroke()
            elif i == 4:
                if s < 0: c.new_sub_path(); c.arc(x, 124, 10, .1 * math.pi, .9 * math.pi); c.stroke()
                else: elips(c, x, 126, 6, 9); c.fill()
            else: elips(c, x, 127, 7, 8); c.fill(); c.move_to(x - s * 11, 112 + 6); c.line_to(x + s * 10, 111); c.stroke()
            c.set_source_rgba(*K1); c.set_line_width(4)
            if i != 5: c.move_to(x - 10, 108); c.curve_to(x - 4, 103, x + 4, 103, x + 10, 108); c.stroke()
    return f
def agiz(i):
    def f(c):
        c.set_source_rgba(*rgb("#8C3B3F")); c.set_line_width(4.5)
        if i == 0: c.arc(128, 156, 16, .18 * math.pi, .82 * math.pi); c.stroke()
        elif i == 1: c.move_to(108, 162); c.curve_to(112, 188, 144, 188, 148, 162); c.close_path(); c.fill(); rr(c, 114, 162, 28, 6, 2); c.set_source_rgba(1, 1, 1, 1); c.fill()
        elif i == 2: c.move_to(116, 170); c.line_to(140, 170); c.stroke()
        elif i == 3: elips(c, 128, 170, 8, 9); c.fill()
        elif i == 4: c.move_to(114, 168); c.curve_to(124, 176, 138, 174, 146, 162); c.stroke()
        else: c.arc(128, 156, 16, .2 * math.pi, .8 * math.pi); c.stroke(); rr(c, 124, 172, 14, 15, 7); c.set_source_rgba(*rgb("#E8737A")); c.fill()
    return f
def aks(i):
    def f(c):
        if i == 1:
            c.set_source_rgba(*K1); c.set_line_width(4.5)
            for s in (-1, 1): c.new_sub_path(); c.arc(128 + s * 26, 126, 18, 0, 7); c.stroke()
            c.move_to(120, 124); c.line_to(136, 124); c.move_to(84, 122); c.line_to(70, 116); c.move_to(172, 122); c.line_to(186, 116); c.stroke()
        elif i == 2:
            c.set_source_rgba(*rgb("#1B1E24")); rr(c, 84, 112, 40, 26, 9); c.fill(); rr(c, 132, 112, 40, 26, 9); c.fill(); c.set_line_width(5); c.move_to(120, 118); c.line_to(136, 118); c.move_to(86, 118); c.line_to(68, 112); c.move_to(170, 118); c.line_to(188, 112); c.stroke()
            c.set_source_rgba(1, 1, 1, .28); c.set_line_width(4); c.move_to(94, 130); c.line_to(104, 117); c.move_to(142, 130); c.line_to(152, 117); c.stroke()
        elif i == 3:
            kavis(c, [(62, 98), (60, 24, 196, 24, 194, 98)]); c.set_source_rgba(*rgb("#2F6FA8")); c.fill(); rr(c, 40, 90, 158, 16, 8); c.set_source_rgba(*rgb("#1F4E79")); c.fill(); c.move_to(100, 46); c.curve_to(94, 62, 92, 76, 92, 90); c.move_to(156, 46); c.curve_to(162, 62, 164, 76, 164, 90); c.set_line_width(3.5); c.stroke()
        elif i == 4:
            c.set_source_rgba(*rgb("#2E343C")); c.set_line_width(11); c.new_sub_path(); c.arc(128, 116, 70, math.pi * 1.04, math.pi * 1.96); c.stroke()
            for x in (48, 182): rr(c, x, 106, 26, 46, 12); c.set_source_rgba(*rgb("#1FB0C6")); c.fill()
        elif i == 5:
            c.set_source_rgba(*rgb("#E0518F")); kavis(c, [(176, 66), (150, 44), (150, 88)]); c.fill(); kavis(c, [(176, 66), (202, 44), (202, 88)]); c.fill(); elips(c, 176, 66, 9, 9); c.set_source_rgba(*rgb("#B43A70")); c.fill()
        elif i == 6:
            kavis(c, [(72, 140), (76, 206, 180, 206, 184, 140), (170, 158, 150, 154, 128, 154), (106, 154, 86, 158, 72, 140)]); c.set_source_rgba(*rgb("#4A382E")); c.fill(); rr(c, 112, 164, 32, 10, 5); c.set_source_rgba(*rgb("#8C3B3F")); c.fill()
        elif i == 7:
            for s, r in ((-1, -.35), (1, .35)):
                c.save(); c.translate(128 + s * 44, 58); c.rotate(r); kavis(c, [(-20, 14), (0, -38), (20, 14)]); c.set_source_rgba(*rgb("#3E4450")); c.fill(); kavis(c, [(-10, 10), (0, -20), (10, 10)]); c.set_source_rgba(*rgb("#E79AB4")); c.fill(); c.restore()
    return f

# ---- kaset sesi: zaman cizelgesi animasyonla ayni (tam surum; hizli surum 0.5 kati sure). 0.0 kalkis, 0.95 inis basi, 2.20 oturma
def kaset_sesi(ad, k):
    P = [(0, 420, 860, .26 * k + .05, .35), (.22 * k, 1047, 1047, .16, .28), (.32 * k, 1319, 1319, .22, .28), (1.00 * k, 760, 340, .85 * k, .24)]
    t = 2.20 * k
    P += [(t - .02, 190, 90, .07, 1.5), (t, 2100, 1500, .025, .9), (t + .035, 150, 70, .10, 1.2), (t + .12, 1568, 1568, .13, .5), (t + .20, 2093, 2093, .34, .6)]
    ses(ad, P, t + .6, .42)
kaset_sesi("cartridge", 1.0); kaset_sesi("cartridge_quick", .5)

# ---- klavye simgeleri (beyaz maske)
def simge(ad, f):
    s, c = surf(64, 64, 1); c.set_source_rgba(1, 1, 1, 1); c.set_line_width(6); c.set_line_join(1); c.set_line_cap(1); f(c); s.write_to_png(f"{G}/parts/{ad}.png")
def _ok(c): c.move_to(32, 8); c.line_to(54, 32); c.line_to(42, 32); c.line_to(42, 54); c.line_to(22, 54); c.line_to(22, 32); c.line_to(10, 32); c.close_path(); c.stroke()
def _sil(c): c.move_to(22, 14); c.line_to(58, 14); c.line_to(58, 50); c.line_to(22, 50); c.line_to(6, 32); c.close_path(); c.stroke(); c.move_to(32, 25); c.line_to(46, 39); c.move_to(46, 25); c.line_to(32, 39); c.stroke()
simge("arrow_up", _ok); simge("delete", _sil)

# ---- Hesap simgeleri
def _kupa(c): c.move_to(20, 10); c.line_to(44, 10); c.line_to(44, 24); c.curve_to(44, 42, 20, 42, 20, 24); c.close_path(); c.stroke(); c.move_to(20, 15); c.curve_to(6, 14, 8, 30, 21, 31); c.move_to(44, 15); c.curve_to(58, 14, 56, 30, 43, 31); c.move_to(32, 38); c.line_to(32, 50); c.move_to(20, 54); c.line_to(44, 54); c.stroke()
def _saat(c): c.arc(32, 32, 23, 0, 7); c.stroke(); c.move_to(32, 18); c.line_to(32, 33); c.line_to(42, 39); c.stroke()
def _kisi(c, x=32, k=1.): c.new_sub_path(); c.arc(x, 22, 10 * k, 0, 7); c.stroke(); c.move_to(x - 18 * k, 54); c.curve_to(x - 18 * k, 34, x + 18 * k, 34, x + 18 * k, 54); c.stroke()
def _arkadas(c): _kisi(c, 23, .85); c.new_sub_path(); c.arc(44, 20, 8, -1.9, 1.9); c.stroke(); c.move_to(48, 36); c.curve_to(56, 38, 59, 45, 59, 54); c.stroke()
def _bag(c): c.save(); c.translate(32, 32); c.rotate(-.78); rr(c, -28, -9, 30, 18, 9); c.stroke(); rr(c, -2, -9, 30, 18, 9); c.stroke(); c.restore()
def _ayar(c):
    for y, x in ((16, 42), (32, 22), (48, 38)): c.move_to(8, y); c.line_to(56, y); c.stroke(); c.arc(x, y, 6.5, 0, 7); c.fill()
def _gulen(c): c.arc(32, 32, 23, 0, 7); c.stroke(); c.arc(24, 27, 3.6, 0, 7); c.fill(); c.arc(40, 27, 3.6, 0, 7); c.fill(); c.arc(32, 32, 12, .3, 2.84); c.stroke()
def _arti(c): c.move_to(32, 12); c.line_to(32, 52); c.move_to(12, 32); c.line_to(52, 32); c.stroke()
def _geri(c): c.move_to(40, 12); c.line_to(20, 32); c.line_to(40, 52); c.stroke()
def _kilit(c): rr(c, 14, 28, 36, 26, 6); c.stroke(); c.move_to(21, 28); c.line_to(21, 20); c.curve_to(21, 6, 43, 6, 43, 20); c.line_to(43, 28); c.stroke()
def _tik(c): c.move_to(12, 34); c.line_to(26, 48); c.line_to(52, 16); c.stroke()
def _carpi(c): c.move_to(16, 16); c.line_to(48, 48); c.move_to(48, 16); c.line_to(16, 48); c.stroke()
for ad, f in dict(kupa=_kupa, saat=_saat, kisi=_kisi, arkadas=_arkadas, bag=_bag, ayar=_ayar, gulen=_gulen, arti=_arti, geri=_geri, kilit=_kilit, tik=_tik, carpi=_carpi).items(): simge("h_" + dict(kupa="trophy", saat="clock", kisi="person", arkadas="friend", bag="link", ayar="settings", gulen="smile", arti="plus", geri="back", kilit="lock", tik="check", carpi="cross")[ad], f)

# ---- Hesap simgesi (sistem simgeleriyle ayni kalip, yazisiz: her dilde ayni)
def hesap():
    k = open("assets.py").read(); D = {}; D.update(globals()); i = k.index("def karis("); exec(k[i:k.index("\ndef ikon(", i)], D)
    f, c = surf(156, 156, 4 / 3); c.set_line_cap(1); rr(c, 2, 2, 152, 152, 28); vgrad(c, 0, 156, D["karis"]("#E0518F", "#FFFFFF", .22), D["karis"]("#E0518F", "#000000", .10)); c.fill_preserve()
    c.save(); c.clip(); c.rectangle(0, 0, 156, 62); vgrad(c, 0, 62, (1, 1, 1, .26), (1, 1, 1, .05)); c.fill(); c.restore()
    rr(c, 4.5, 4.5, 147, 147, 25.5); c.set_source_rgba(1, 1, 1, .34); c.set_line_width(2.5); c.stroke(); c.set_source_rgba(1, 1, 1, .97)
    c.arc(78, 58, 25, 0, 7); c.fill(); c.move_to(32, 128); c.curve_to(32, 82, 124, 82, 124, 128); c.curve_to(124, 134, 32, 134, 32, 128); c.fill()
    png(f, f"{G}/icons/hesap.png")
hesap()
