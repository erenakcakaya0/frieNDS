"""frieNDS: uc yerlesimi (dikey / yatay / tek) ayni piksel koordinatlarindan uretir."""
import os, sys, shutil
OUT = sys.argv[1]
# file names are English; the names inside the XML (ES setting values such as "turkuaz") stay as they are
COLOR_FILE = dict(turkuaz="turquoise", mavi="blue", mor="purple", pembe="pink", kirmizi="red", turuncu="orange", yesil="green", gri="gray")
LAYOUT_FILE = dict(dikey="tall", yatay="wide", tek="single")
# ad: (tuval g, tuval y, ust panel kosesi, alt panel kosesi)  -- birim: 640x480 panel pikseli
TUVAL = {
    "dikey": (640, int(os.environ.get("DIKEY_H", 960)), (0, 0), (0, 480)),
    "yatay": (int(os.environ.get("YATAY_W", 1920)), 480, (0, 0), (640, 0)),
    "tek":   (640, 480, None, (0, 0)),
}
n = lambda v: ("%.5f" % v).rstrip("0").rstrip(".") or "0"


class Y:
    def __init__(s, ad):
        s.ad = ad; s.W, s.H, s.ust, s.alt = TUVAL[ad]; s.o = []
    def k(s, p): return s.ust if p == "ust" else s.alt
    def poz(s, p, x, y): a = s.k(p); return f"{n((a[0]+x)/s.W)} {n((a[1]+y)/s.H)}"
    def boy(s, w, h): return f"{n(w/s.W)} {n(h/s.H)}"
    def e(s, p, tip, ad, x=None, y=None, w=None, h=None, extra="true", ic="", attr="", **kw):
        if s.k(p) is None: return
        r = []
        if x is not None: r.append(f"<pos>{s.poz(p, x, y)}</pos>")
        mx = kw.pop("sigdir", None)
        if w is not None: r.append(f"<{mx or 'size'}>{s.boy(w, h)}</{mx or 'size'}>")
        f = kw.pop("f", None)
        if f: r.append(f"<fontSize>${{f{f}}}</fontSize>"); FS.add(f)
        kalin = kw.pop("kalin", None)
        if f: r.append("<fontPath>./fonts/%s.ttf</fontPath>" % ("Bold" if kalin else "Medium"))
        for a, v in kw.items(): r.append(f"<{a}>{v}</{a}>")
        ex = f' extra="{extra}"' if extra else ""
        s.o.append(f'    <{tip} name="{ad}"{ex}{(" " + attr) if attr else ""}>{"".join(r)}{ic}</{tip}>')
    def gorunum(s, ad, attr=""): s.o.append(f'  <view name="{ad}"{(" " + attr) if attr else ""}>')
    def son(s): s.o.append("  </view>")


FS = set()
BELIR = lambda ms=140: f'<storyboard><animation property="opacity" from="0" to="1" duration="{ms}" mode="easeOut"/></storyboard>'
POP = '<storyboard><animation property="scale" from="0.94" to="1" duration="130" mode="easeOutCubic"/></storyboard>'
Z = "./assets/backgrounds/%s_${tema}_${boy}.png"


SOZ = {  # en varsayilan; digerleri tema dosyasinda lang="xx" olarak
    "START": "tr BAŞLAT|de STARTEN|fr JOUER|es JUGAR|it GIOCA|pt JOGAR|ru ИГРАТЬ|pl GRAJ|nl SPEEL",
    "OPEN": "tr AÇ|de ÖFFNEN|fr OUVRIR|es ABRIR|it APRI|pt ABRIR|ru ОТКРЫТЬ|pl OTWÓRZ|nl OPEN",
    "games": "tr oyun|de Spiele|fr jeux|es juegos|it giochi|pt jogos|ru игр|pl gier|nl spellen",
    "Account": "tr Hesap|de Konto|fr Compte|es Cuenta|it Account|pt Conta|ru Аккаунт|pl Konto|nl Account",
    "Achievements, play time, friends, avatar": "tr Başarımlar, süreler, arkadaşlar, avatar|de Erfolge, Spielzeiten, Freunde, Avatar|fr Succès, temps de jeu, amis, avatar|es Logros, tiempo de juego, amigos, avatar|it Obiettivi, tempo di gioco, amici, avatar|pt Conquistas, tempo de jogo, amigos, avatar|ru Достижения, время игры, друзья, аватар|pl Osiągnięcia, czas gry, znajomi, awatar|nl Prestaties, speeltijd, vrienden, avatar",
    "Played": "tr Oynandı|de Gespielt|fr Joué|es Jugado|it Giocato|pt Jogado|ru Сыграно|pl Grano|nl Gespeeld",
    "Not played yet": "tr Henüz oynanmadı|de Noch nicht gespielt|fr Pas encore joué|es Sin jugar|it Mai giocato|pt Ainda não jogado|ru Ещё не играли|pl Jeszcze nie grano|nl Nog niet gespeeld",
}
def ceviri(t, sar="%s"): return "".join(f'<text lang="{x[:2]}">{sar % x[3:]}</text>' for x in SOZ[t].split("|"))


def metin(s, p, ad, x, y, w, h, t, f, renk="yazi", al="left", kalin=False, va="center", cev=None, ic="", **kw):
    if cev: ic = ceviri(cev, t) + ic; t = t % cev
    s.e(p, "text", ad, x, y, w, h, text=t, f=f, kalin=kalin, color="${%s}" % renk, alignment=al, verticalAlignment=va, ic=ic, **kw)


def tepsi(s):
    """Alt serit: dokunulabilir yardim cubugu (Menu, Ara, Geri, Secenekler). Dili ES'den gelir."""
    yb = 11 if s.ad == "yatay" else 16  # genis tuvalde ES etiketleri kisaltmaz
    s.o.append(f'    <helpsystem name="help"><pos>{s.poz("alt", 320, 445)}</pos><origin>0.5 0.5</origin><textColor>${{yazi2}}</textColor><iconColor>${{ana}}</iconColor><fontPath>./fonts/Bold.ttf</fontPath><fontSize>${{f{yb}}}</fontSize></helpsystem>'); FS.add(yb)


def baslat(s, eylem):
    s.e("alt", "image", "baslat", 228, 350, 184, 46, path="./assets/parts/pill.png", color="${ana}", zIndex=60, **({"onclick": eylem} if eylem == "launch" else {}))
    metin(s, "alt", "baslat_yazi", 228, 350, 184, 46, "%s", 21, "ana_yazi", "center", True, cev="START" if eylem == "launch" else "OPEN", zIndex=61)


def halka(s, ic=""):
    s.e("alt", "image", "halka", 234, 161, 172, 172, path="./assets/parts/ring.png", color="${ana}", zIndex=55, ic=ic)


HESAP, DEGIL = ("if=\"${system.theme} %s 'hesap'\"" % o for o in ("==", "!="))
def isaret(s, kod, attr=""):
    """libfrieNDS bu 3x3 pikselin renginden hangi gorunumde oldugunu anlar (bkz. kanca.c: isaret)"""
    s.e("alt", "image", f"isaret{kod}", 0, 477, 3, 3, path="./assets/parts/white.png", color="${isaret%d}" % kod, zIndex=99, attr=attr)


SIRA = dict(x=0, y=0, w=640, h=409)  # dokunma alani tum alt ekran; ikon satiri 191. pikselde


def sistem(s):
    s.gorunum("system")
    s.e("alt", "image", "staticBackground_alt", 0, 0, 640, 480, extra=None, path=Z % "bottom_row")
    s.e("ust", "image", "staticBackground_ust", 0, 0, 640, 480, extra=None, path=Z % "top_system")
    # ust ekran: cerceveli fotograf
    s.e("ust", "image", "foto_zemin", 50, 64, 540, 292, path="./assets/parts/white.png", color="${ana}", colorEnd="${ana2}", gradientType="vertical", zIndex=10)
    s.e("ust", "image", "foto_ikon", 320, 210, 170, 170, sigdir="maxSize", origin="0.5 0.5", path="./assets/icons/${system.theme}.png", default="./assets/icons/_default.png", zIndex=11, attr=DEGIL)
    s.e("ust", "image", "foto", 50, 64, 540, 292, sigdir="minSize", path="{random:image}", attr='ifSubset="ust_ekran:oyunlar"', zIndex=12, ic=BELIR(180))
    s.e("ust", "image", "foto_ozel", 50, 64, 540, 292, sigdir="minSize", path="/storage/roms/frieNDS/foto.jpg", attr='ifSubset="ust_ekran:foto"', zIndex=12)
    s.e("ust", "image", "kucuk_ikon", 54, 388, 68, 68, sigdir="maxSize", path="./assets/icons/${system.theme}.png", default="./assets/icons/_default.png", zIndex=13)
    metin(s, "ust", "ad", 138, 388, 330, 38, "${system.fullName}", 25, kalin=True, zIndex=13, ic=BELIR(120), attr=DEGIL)
    metin(s, "ust", "kunye", 138, 426, 330, 26, "${system.manufacturer}  ${system.releaseYearOrNull}", 16, "yazi2", zIndex=13, attr=DEGIL)
    metin(s, "ust", "sayi", 470, 386, 112, 44, "{system:total}", 32, "ana", "right", True, zIndex=13, attr=DEGIL)
    metin(s, "ust", "sayi_yazi", 470, 426, 112, 26, "%s", 16, "yazi2", "right", cev="games", zIndex=13, attr=DEGIL)
    s.e("ust", "image", "hesap_avatar", 320, 211, 400, 290, sigdir="maxSize", origin="0.5 0.5", path="/storage/.config/frieNDS/avatar_full.png", zIndex=14, attr=HESAP)
    metin(s, "ust", "hesap_ad", 138, 388, 450, 38, "%s", 25, kalin=True, cev="Account", zIndex=13, attr=HESAP)
    metin(s, "ust", "hesap_kunye", 138, 426, 450, 26, "%s", 16, "yazi2", cev="Achievements, play time, friends, avatar", zIndex=13, attr=HESAP)
    # alt ekran
    metin(s, "alt", "balon", 52, 24, 536, 60, "${system.fullName}", 30, al="center", kalin=True, zIndex=30, ic=BELIR(120), attr=DEGIL)
    metin(s, "alt", "balon2", 52, 82, 536, 32, 'tostring({system:total}) + " %s"', 18, "yazi2", "center", cev="games", zIndex=30, attr=DEGIL)
    metin(s, "alt", "hesap_balon", 52, 24, 536, 60, "%s", 30, al="center", kalin=True, cev="Account", zIndex=30, attr=HESAP)
    metin(s, "alt", "hesap_balon2", 52, 82, 536, 32, "%s", 17, "yazi2", "center", cev="Achievements, play time, friends, avatar", zIndex=30, attr=HESAP)
    isaret(s, 1, DEGIL); isaret(s, 2, HESAP)
    r = SIRA
    s.e("alt", "carousel", "systemcarousel", r["x"], r["y"], r["w"], r["h"], extra=None, type="horizontal", color="00000000", logoSize=s.boy(112, 112), logoPos=f"-1 {n(191/s.H)}", logoScale="1.36",
        maxLogoCount=5, minLogoOpacity=1, scaledLogoSpacing="0.65", transitionSpeed=220, defaultTransition="instant", systemInfoDelay=0, scrollSound="./assets/sounds/navigate.wav", zIndex=1)
    s.o.append('    <image name="logo"><path>./assets/icons/_default.png</path><path>./assets/icons/${system.theme}.png</path></image>')
    s.o.append('    <text name="systemInfo"><visible>false</visible><zIndex>2</zIndex></text>')
    halka(s); baslat(s, "open"); tepsi(s)
    s.son()


def top_game(s):
    """Oyun gorunumlerinin ortak ust ekrani"""
    s.e("ust", "image", "zemin_ust", 0, 0, 640, 480, path=Z % "top_game", zIndex=0)
    s.e("ust", "image", "ekran_bos", 208, 197, 130, 130, sigdir="maxSize", origin="0.5 0.5", path="./assets/parts/cartridge.png", color="${cizgi}", zIndex=10, visible="!exists({game:image}) &amp;&amp; !exists({game:thumbnail})")
    s.e("ust", "image", "ekran_goruntusu", 208, 197, 360, 270, sigdir="maxSize", origin="0.5 0.5", path="exists({game:image}) ? {game:image} : {game:thumbnail}", zIndex=11, linearSmooth="true")
    s.e("ust", "video", "md_video", 208, 197, 360, 270, extra=None, sigdir="maxSize", origin="0.5 0.5", delay="1.2", showSnapshotNoVideo="false", showSnapshotDelay="false", effect="none", zIndex=12, attr='ifSubset="video:acik"')
    s.e("ust", "image", "kapak", 508, 197, 196, 284, sigdir="maxSize", origin="0.5 0.5", path="firstfile({game:boxart}, {game:thumbnail}, {game:marquee})", zIndex=11, linearSmooth="true", ic=POP)
    FS.add(14)
    s.e("ust", "container", "aciklama_kutu", 36, 360, 568, 70, clipChildren="true", zIndex=11, ic='<text name="aciklama"><pos>0 0</pos><size>1 1</size><text>{game:desc}</text><fontPath>./fonts/Medium.ttf</fontPath><fontSize>${f14}</fontSize><color>${yazi2}</color><alignment>left</alignment><verticalAlignment>top</verticalAlignment><multiLine>true</multiLine><autoScroll>none</autoScroll><lineSpacing>1.2</lineSpacing></text>')
    b = 36
    for ad, ifade, w in (("yil", "{game:releaseyear}", 60), ("tur", "{game:genre}", 250), ("sure", '{game:gametime} == 0 ? "" : expandseconds({game:gametime})', 130)):
        metin(s, "ust", ad, b, 434, w, 24, ifade, 16, "ana" if ad == "yil" else "yazi", kalin=True, zIndex=11); b += w + 8
    s.e("ust", "rating", "puan", 504, 436, 0, 19, value="{game:rating}", filledPath="./assets/parts/star.png", unfilledPath="./assets/parts/star_empty.png", color="F5A623", unfilledColor="${cizgi}", zIndex=11)


def sesler(s):
    for a, f in (("back", "back"), ("menuOpen", "menu")):
        s.o.append(f'    <sound name="{a}"><path>./assets/sounds/{f}.wav</path></sound>')


def gizle(s, *adlar):
    s.o.append(f'    <text name="{", ".join(adlar)}"><visible>false</visible></text>')


def ortak(s, zemin):
    s.e("alt", "image", "background", 0, 0, 640, 480, extra=None, path=Z % zemin)
    top_game(s); sesler(s); gizle(s, "logoText"); tepsi(s)
    s.o.append('    <image name="md_image, md_marquee"><visible>false</visible></image>')
    gizle(s, *[f"md_lbl_{x}" for x in "rating releasedate developer publisher genre players lastplayed playcount gametime favorite".split()], "md_developer", "md_publisher", "md_genre", "md_players", "md_playcount", "md_gametime", "md_description", "md_name", "md_favorite")
    s.o.append('    <rating name="md_rating"><visible>false</visible></rating><datetime name="md_releasedate, md_lastplayed"><visible>false</visible></datetime>')


def oyun_sira(s):
    s.gorunum("gamecarousel", 'displayName="${s_sira}"')
    ortak(s, "bottom_row")
    metin(s, "alt", "balon", 52, 22, 536, 70, "{game:name}", 27, al="center", kalin=True, multiLine="true", lineSpacing="1.05", zIndex=30)
    metin(s, "alt", "balon2", 52, 92, 536, 26, "${system.fullName}", 16, "yazi2", "center", zIndex=30)
    yok = "!exists({game:thumbnail}) &amp;&amp; !exists({game:image})"
    # oyun karti: etiket penceresi 156 birimlik kutuda (20,26)-(136,120); kapak karta arkadan takilir
    sablon = ('<itemTemplate>'
              '<image name="golge"><pos>0.03 0.05</pos><size>1 1</size><path>./assets/cartridge/shadow.png</path><opacity>0.5</opacity></image>'
              '<image name="etiket"><pos>0.12 0.155</pos><size>0.76 0.625</size><path>./assets/parts/white.png</path><color>${ana}</color></image>'
              f'<text name="kisa"><pos>0.15 0.17</pos><size>0.70 0.59</size><text>{{game:name}}</text><fontPath>./fonts/Bold.ttf</fontPath><fontSize>${{f13}}</fontSize><color>FFFFFF</color><alignment>center</alignment><verticalAlignment>center</verticalAlignment><multiLine>true</multiLine><visible>{yok}</visible></text>'
              '<image name="kapak"><pos>0.5 0.468</pos><origin>0.5 0.5</origin><minSize>0.744 0.603</minSize><path>exists({game:thumbnail}) ? {game:thumbnail} : {game:image}</path><linearSmooth>true</linearSmooth></image>'
              '<image name="kaset"><pos>0 0</pos><size>1 1</size><path>./assets/cartridge/cart_${tema}.png</path><linearSmooth>true</linearSmooth></image>'
              '</itemTemplate>'); FS.add(13)
    r = SIRA
    s.e("alt", "gamecarousel", "gamecarousel", r["x"], r["y"], r["w"], r["h"], extra=None, type="horizontal", color="00000000", logoSize=f"{n(112/r['w'])} {n(112/r['h'])}", logoPos=f"-1 {n(191/r['h'])}", logoScale="1.36",
        maxLogoCount=5, minLogoOpacity=1, scaledLogoSpacing="0.65", transitionSpeed=200, defaultTransition="slide", scrollSound="./assets/sounds/navigate.wav", imageSource="thumbnail", zIndex=40, ic=sablon)
    halka(s); baslat(s, "launch"); isaret(s, 3)
    s.son()


def baslik(s):
    metin(s, "alt", "baslik", 20, 4, 600, 38, "${system.fullName}", 20, "ana", "center", True, zIndex=30)


def oyun_liste(s):
    s.gorunum("basic, detailed, video")
    ortak(s, "bottom_plain"); baslik(s)
    s.e("alt", "textlist", "gamelist", 16, 54, 608, 350, extra=None, f=20, selectorColor="${ana}", selectedColor="${ana_yazi}", primaryColor="${yazi}", secondaryColor="${ana}", alignment="left",
        horizontalMargin=n(14 / s.W), lines=7, scrollSound="./assets/sounds/navigate.wav", scrollbarColor="${cizgi}", scrollbarSize=n(5 / 640), scrollbarAlignment="right", zIndex=40)
    s.son()


def oyun_izgara(s):
    s.gorunum("grid", 'displayName="${s_izgara}"')
    ortak(s, "bottom_plain")
    metin(s, "alt", "baslik", 20, 4, 600, 38, "{game:name}", 20, "yazi", "center", True, zIndex=30)
    s.e("alt", "imagegrid", "gamegrid", 10, 50, 620, 356, extra=None, autoLayout="4 3", autoLayoutSelectedZoom="1.0", margin=s.boy(10, 8), padding="0.01 0.012 0.01 0.012", imageSource="thumbnail", scrollDirection="vertical",
        scrollSound="./assets/sounds/navigate.wav", animateSelection="true", gameImage="./assets/parts/cartridge_gray.png", folderImage="./assets/icons/_default.png", zIndex=40)
    k = "<selectionMode>full</selectionMode><imageSizeMode>maxSize</imageSizeMode><backgroundImage>./assets/menu/button_selected.png</backgroundImage><backgroundCornerSize>15 15</backgroundCornerSize><padding>8 8</padding>"
    s.o.append(f'    <gridtile name="default">{k}<backgroundColor>${{yuva}}</backgroundColor><imageColor>FFFFFFFF</imageColor></gridtile>')
    s.o.append(f'    <gridtile name="selected">{k}<backgroundColor>${{ana}}</backgroundColor><imageColor>FFFFFFFF</imageColor></gridtile>')
    s.o.append('    <text name="gridtile"><size>1 0</size><visible>false</visible></text>')
    s.son()


def durum(s):
    s.gorunum("screen")
    p, dy = ("ust", 0) if s.ust else ("alt", 0)
    if s.ust:
        s.e("ust", "clock", "saat", 16, 4, 160, 32, f=21, kalin=True, color="${yazi}", alignment="left", verticalAlignment="center", zIndex=10)
        s.e("ust", "image", "profil", 104, 6, 28, 28, path="/storage/.config/frieNDS/avatar.png", linearSmooth="true", zIndex=10)
        s.e("ust", "image", "profil_ad", 140, 4, 180, 32, path="/storage/.config/frieNDS/name.png", color="${yazi}", linearSmooth="true", zIndex=10)
        s.e("ust", "networkIcon", "ag", 490, 9, 24, 21, networkIcon="./assets/parts/wifi.png", planemodeIcon="./assets/parts/plane.png", color="${yazi2}", zIndex=10)
        s.e("ust", "batteryText", "pil_yazi", 520, 4, 62, 32, f=17, kalin=True, color="${yazi}", alignment="right", verticalAlignment="center", zIndex=10)
        yol = "".join(f"<{a}>./assets/parts/battery_{b}.png</{a}>" for a, b in (("incharge", "charging"), ("full", 100), ("at75", 75), ("at50", 50), ("at25", 25), ("empty", 0)))
        s.e("ust", "batteryIcon", "pil", 588, 10, 36, 20, color="${yazi}", zIndex=10, ic=yol)
    s.o.append('    <text name="clock"><visible>false</visible></text>')
    s.o.append('    <batteryIndicator name="batteryIndicator"><visible>false</visible></batteryIndicator>')
    s.o.append('    <controllerActivity name="controllerActivity"><visible>false</visible></controllerActivity>')
    s.son()


def menu(s):
    s.gorunum("menu")
    F = lambda f, k: f"<fontPath>./fonts/{k}.ttf</fontPath><fontSize>${{f{f}}}</fontSize>"
    mt = 24 if s.ad == "dikey" else 21
    for f in (26, mt, 16, 14): FS.add(f)
    s.o += [
        '    <menuBackground name="menubg"><path>./assets/menu/frame_${tema}.png</path><color>FFFFFFFF</color><cornerSize>32 32</cornerSize><scrollbarColor>${cizgi}</scrollbarColor></menuBackground>',
        f'    <menuText name="menutitle">{F(26, "Bold")}<color>${{ana}}</color></menuText>',
        f'    <menuText name="menutext">{F(mt, "Medium")}<color>${{yazi}}</color><separatorColor>${{ayrac}}</separatorColor><selectorColor>${{ana}}</selectorColor><selectedColor>${{ana_yazi}}</selectedColor></menuText>',
        f'    <menuText name="menufooter">{F(14, "Medium")}<color>${{yazi2}}</color></menuText>',
        f'    <menuTextSmall name="menutextsmall">{F(16, "Medium")}<color>${{yazi2}}</color></menuTextSmall>',
        f'    <menuGroup name="menugroup">{F(16, "Bold")}<color>${{ana}}</color><backgroundColor>${{yuva}}</backgroundColor><separatorColor>${{ayrac}}</separatorColor><lineSpacing>1.8</lineSpacing><visible>true</visible></menuGroup>',
        '    <menuButton name="menubutton"><path>./assets/menu/button.png</path><filledPath>./assets/menu/button_selected.png</filledPath><cornerSize>16 16</cornerSize></menuButton>',
    ]
    s.son()


BAS = '<?xml version="1.0" encoding="UTF-8"?>\n'
os.makedirs(f"{OUT}/layouts", exist_ok=True); os.makedirs(f"{OUT}/colors", exist_ok=True); os.makedirs(f"{OUT}/fonts", exist_ok=True)
for ad in TUVAL:
    s = Y(ad); FS.clear()
    sistem(s); oyun_sira(s); oyun_liste(s); oyun_izgara(s); durum(s); menu(s)
    taban = min(s.W, s.H); kisa = "width" if s.W <= s.H else "height"
    yz = []
    # ES 720 pikselden kucuk ekranlarda yaziyi 1.31 ile buyutur; geri aliniyor ki iki modelde ayni gorunsun
    for kos, bol in (("&lt; 720", 1.31), (">= 720", 1.0)):
        yz.append(f'  <variables if="${{screen.{kisa}}} {kos}">' + "".join(f"<f{f}>{n(f*1.31/taban/bol*(1/1.31) + 1e-5)}</f{f}>" for f in sorted(FS)) + "</variables>")
    yol = "./" 
    gov = "\n".join(s.o).replace("<path>./", "<path>./../").replace(">./yazi", ">./../yazi")
    import re
    gov = re.sub(r">\./(assets|fonts)/", r">./../\1/", gov).replace("./.././", "./../")
    open(f"{OUT}/layouts/{LAYOUT_FILE[ad]}.xml", "w").write(BAS + "<theme>\n  <formatVersion>7</formatVersion>\n" + "\n".join(yz) + "\n" + gov + "\n</theme>\n")

def degisken(yol, **kw):
    open(f"{OUT}/{yol}", "w").write(BAS + "<theme><formatVersion>7</formatVersion><variables>" + "".join(f"<{k}>{v}</{k}>" for k, v in kw.items()) + "</variables></theme>\n")

RENK = [("turkuaz", "Turkuaz", "0FA3B8", "0B6E86"), ("mavi", "Mavi", "2C7BE0", "1C4FA0"), ("mor", "Mor", "7D57D1", "51369A"), ("pembe", "Pembe", "E0518F", "A8316A"),
        ("kirmizi", "Kırmızı", "D93A3A", "9A2430"), ("turuncu", "Turuncu", "E57A1F", "B04E14"), ("yesil", "Yeşil", "3A9E4F", "236B3A"), ("gri", "Gri", "66707D", "3F4752")]
for k, _, a, b in RENK: degisken(f"colors/{COLOR_FILE[k]}.xml", ana=a, ana2=b, ana_yazi="FFFFFF")
degisken("colors/light.xml", tema="light", yazi="2E343C", yazi2="6B7480", cizgi="B4BAC4", ayrac="E1E4E9", yuva="EDEFF2", isaret1="E0D8D8", isaret2="E8D8D8", isaret3="F0D8D8")
degisken("colors/dark.xml", tema="dark", yazi="F1F3F5", yazi2="A8B0BB", cizgi="6A727F", ayrac="3B4048", yuva="3A3F47", isaret1="302828", isaret2="382828", isaret3="402828")
degisken("colors/warm.xml", tema="warm", yazi="4A3626", yazi2="8A735C", cizgi="CDB894", ayrac="EADCC6", yuva="F3E8D6", isaret1="E4DCDC", isaret2="ECDCDC", isaret3="F4DCDC")
degisken("colors/night.xml", tema="night", yazi="E6E8EB", yazi2="8C939D", cizgi="4A505A", ayrac="24272D", yuva="1C1F24", isaret1="181010", isaret2="201010", isaret3="281010")
degisken("colors/empty.xml", _bos="1")

# tema degisimi / liste yenileme sirasindaki yukleme ekrani
def splash():
    g = [BAS + "<theme>", "  <formatVersion>7</formatVersion>"]
    for kos, x, y, w, h, cy, f in (("${screen.height} &gt; ${screen.width} * 1.2", 0, .72, 1, .06, .84, .034), ("${screen.width} &gt; ${screen.height} * 2.2", 1/3, .42, 1/3, .12, .66, .045), ("${screen.height} &lt;= ${screen.width} * 1.2 &amp;&amp; ${screen.width} &lt;= ${screen.height} * 2.2", 0, .42, 1, .12, .66, .045)):
        g.append(f'  <view name="splash" if="{kos}"><splash name="splash"><backgroundColor>EDEFF2</backgroundColor></splash>'
                 f'<image name="background"><visible>false</visible><path>./assets/parts/white.png</path></image>'
                 f'<text name="label"><pos>{n(x)} {n(y)}</pos><size>{n(w)} {n(h)}</size><alignment>center</alignment><fontPath>./fonts/Bold.ttf</fontPath><fontSize>{f}</fontSize><color>2E343C</color><glowSize>0</glowSize></text>'
                 f'<image name="progressbar"><pos>{n(x+w*.25)} {n(cy)}</pos><size>{n(w*.5)} {n(h*.2)}</size><color>C9CED6</color><colorEnd>C9CED6</colorEnd></image>'
                 f'<image name="progressbar:active"><pos>{n(x+w*.25)} {n(cy)}</pos><size>{n(w*.5)} {n(h*.2)}</size><color>0FA3B8</color><colorEnd>0FA3B8</colorEnd></image></view>')
    open(f"{OUT}/splash.xml", "w").write("\n".join(g) + "\n</theme>\n")
splash()

W, H = "${screen.width}", "${screen.height}"
kip = {"dikey": f"{H} &gt; {W} * 1.2", "yatay": f"{W} &gt; {H} * 2.2", "tek": f"{H} &lt;= {W} * 1.2 &amp;&amp; {W} &lt;= {H} * 2.2"}
RENK_AD = dict(turkuaz="Turquoise|Turkuaz|Türkis|Turquoise|Turquesa|Turchese|Turquesa|Бирюзовый|Turkusowy|Turkoois", mavi="Blue|Mavi|Blau|Bleu|Azul|Blu|Azul|Синий|Niebieski|Blauw", mor="Purple|Mor|Violett|Violet|Morado|Viola|Roxo|Фиолетовый|Fioletowy|Paars", pembe="Pink|Pembe|Pink|Rose|Rosa|Rosa|Rosa|Розовый|Różowy|Roze", kirmizi="Red|Kırmızı|Rot|Rouge|Rojo|Rosso|Vermelho|Красный|Czerwony|Rood", turuncu="Orange|Turuncu|Orange|Orange|Naranja|Arancione|Laranja|Оранжевый|Pomarańczowy|Oranje", yesil="Green|Yeşil|Grün|Vert|Verde|Verde|Verde|Зелёный|Zielony|Groen", gri="Gray|Gri|Grau|Gris|Gris|Grigio|Cinza|Серый|Szary|Grijs")
SECENEK = {  # degisken: en tr de fr es it pt ru pl nl
    "s_renk": "Accent color|Favori renk|Akzentfarbe|Couleur|Color|Colore|Cor|Цвет|Kolor|Accentkleur", "s_gorunum": "Appearance|Görünüm|Darstellung|Apparence|Apariencia|Aspetto|Aparência|Оформление|Wygląd|Weergave",
    "s_acik": "Light|Açık|Hell|Clair|Claro|Chiaro|Claro|Светлое|Jasny|Licht", "s_koyu": "Dark|Koyu|Dunkel|Sombre|Oscuro|Scuro|Escuro|Тёмное|Ciemny|Donker",
    "s_sicak": "Warm|Sıcak|Warm|Chaud|Cálido|Caldo|Quente|Тёплое|Ciepły|Warm", "s_gece": "Night|Gece|Nacht|Nuit|Noche|Notte|Noite|Ночь|Noc|Nacht",
    "s_ust": "Top screen (main menu)|Üst ekran (ana menü)|Oberer Bildschirm|Écran du haut|Pantalla superior|Schermo superiore|Tela de cima|Верхний экран|Górny ekran|Bovenste scherm",
    "s_oyunlar": "Game artwork|Oyun görselleri|Spielbilder|Images des jeux|Imágenes de juegos|Immagini dei giochi|Imagens dos jogos|Картинки игр|Grafiki z gier|Spelbeelden", "s_foto": "My photo|Kendi fotoğrafım|Eigenes Foto|Ma photo|Mi foto|La mia foto|Minha foto|Моё фото|Moje zdjęcie|Mijn foto",
    "s_sade": "Plain (fastest)|Sade (en hızlı)|Schlicht (schnellste)|Simple (rapide)|Simple (rápida)|Semplice (veloce)|Simples (rápida)|Простой (быстрее)|Prosty (najszybszy)|Eenvoudig (snelst)",
    "s_video": "Game video|Oyun videosu|Spielvideo|Vidéo du jeu|Vídeo del juego|Video del gioco|Vídeo do jogo|Видео игры|Film z gry|Spelvideo", "s_kapali": "Off (recommended)|Kapalı (önerilen)|Aus (empfohlen)|Non (conseillé)|No (recomendado)|No (consigliato)|Não (recomendado)|Выкл. (советуем)|Wył. (zalecane)|Uit (aanbevolen)", "s_ac": "On|Açık|An|Oui|Sí|Sì|Sim|Вкл.|Wł.|Aan",
    "s_sira": "Cartridge row|Kaset sırası|Modulreihe|Rangée de cartouches|Fila de cartuchos|Fila di cartucce|Fila de cartuchos|Ряд картриджей|Rząd kartridży|Cartridgerij", "s_izgara": "Grid|Izgara|Raster|Grille|Cuadrícula|Griglia|Grade|Сетка|Siatka|Raster"}
SECENEK.update({"r_" + k: v for k, v in RENK_AD.items()})
DILLER = "en tr de fr es it pt ru pl nl".split()
t = [BAS + '<theme defaultView="gamecarousel" defaultTransition="instant">', "  <formatVersion>7</formatVersion>",
     '  <variables><boy>640</boy></variables>',
     f'  <variables if="{W} &gt;= 720 &amp;&amp; {H} &gt;= 720"><boy>1024</boy></variables>',
     *[f'  <variables{"" if i == 0 else f""" lang="{d}" """.rstrip()}>' + "".join(f"<{k}>{v.split('|')[i]}</{k}>" for k, v in SECENEK.items()) + "</variables>" for i, d in enumerate(DILLER)],
     '  <subset name="colorset" displayName="${s_renk}">']
t += [f'    <include name="{k}" displayName="${{r_{k}}}">./colors/{COLOR_FILE[k]}.xml</include>' for k, g, *_ in RENK]
t += ["  </subset>", '  <subset name="gorunum" displayName="${s_gorunum}">', '    <include name="acik" displayName="${s_acik}">./colors/light.xml</include>', '    <include name="koyu" displayName="${s_koyu}">./colors/dark.xml</include>', '    <include name="sicak" displayName="${s_sicak}">./colors/warm.xml</include>', '    <include name="gece" displayName="${s_gece}">./colors/night.xml</include>', "  </subset>",
      '  <subset name="ust_ekran" displayName="${s_ust}">', '    <include name="oyunlar" displayName="${s_oyunlar}">./colors/empty.xml</include>', '    <include name="foto" displayName="${s_foto}">./colors/empty.xml</include>', '    <include name="sade" displayName="${s_sade}">./colors/empty.xml</include>', "  </subset>",
      '  <subset name="video" displayName="${s_video}">', '    <include name="kapali" displayName="${s_kapali}">./colors/empty.xml</include>', '    <include name="acik" displayName="${s_ac}">./colors/empty.xml</include>', "  </subset>"]
t += [f'  <include if="{v}">./layouts/{LAYOUT_FILE[k]}.xml</include>' for k, v in kip.items()]
open(f"{OUT}/theme.xml", "w").write("\n".join(t) + "\n</theme>\n")
if os.path.isdir("ttf"):
    for a, b in (("ttf/Medium.ttf", "Medium.ttf"), ("ttf/Bold.ttf", "Bold.ttf"), ("font/package/LICENSE", "OFL.txt")):
        shutil.copy(a, f"{OUT}/fonts/{b}")
