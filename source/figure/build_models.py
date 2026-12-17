"""Builds the frieNDS 3D avatar: every part is an original shape described by signed distance functions (SDF),
turned into a mesh with marching cubes and written to one binary file that avatar3d.c uploads as is.

Usage: build_models.py OUT_DIR      -> OUT_DIR/avatar3d.bin
"""
import struct, sys, numpy as np
from skimage.measure import marching_cubes

V = lambda *a: np.array(a, float)
HC = 1.50                                     # head centre height
SHOULDER, ELBOW, WRIST = V(.215, 1.035, 0), V(.375, .905, 0), V(.525, .785, 0)
HIP, KNEE, ANKLE = V(.105, .56, 0), V(.115, .33, .005), V(.12, .10, 0)
MIR = V(-1, 1, 1)
SKIN, HAIR, TOP, TOP2, PANTS, SHOE, WHITE, DARK, ACCENT, GLASS = range(10)    # materials, coloured in avatar3d.c

# ---- SDF helpers: p is (n,3)
L = lambda a: np.sqrt((a * a).sum(-1))
def ell(p, c, r): q = (p - c) / r; k = L(q); m = L(q / r); return np.where(m > 1e-9, k * (k - 1) / np.maximum(m, 1e-9), -min(r))
def sph(p, c, r): return L(p - c) - r
def cap(p, a, b, ra, rb=None):
    rb = ra if rb is None else rb; d = b - a; t = np.clip(((p - a) @ d) / (d @ d), 0, 1); return L(p - a - t[:, None] * d) - (ra + (rb - ra) * t)
def box(p, c, h, r): q = np.abs(p - c) - (np.array(h) - r); return L(np.maximum(q, 0)) + np.minimum(q.max(-1), 0) - r
def tor(p, c, n, R, r): n = np.array(n, float) / np.linalg.norm(n); q = p - c; h = q @ n; return np.sqrt((L(q - h[:, None] * n) - R) ** 2 + h * h) - r
def U(a, b, k=0.0):
    if k <= 0: return np.minimum(a, b)
    h = np.clip(.5 + .5 * (b - a) / k, 0, 1); return b + (a - b) * h - k * h * (1 - h)
def I(a, b, k=0.0): return -U(-a, -b, k)
def S(a, b, k=0.0): return I(a, -b, k)        # a minus b
def chain(p, pts, k=.03):
    d = None
    for (a, ra), (b, rb) in zip(pts, pts[1:]): c = cap(p, V(*a), V(*b), ra, rb); d = c if d is None else U(d, c, k)
    return d
sym = lambda p: np.column_stack([np.abs(p[:, 0]), p[:, 1], p[:, 2]])
def lathe(p, prof, zs=1.0, k=.04):
    """Body of revolution-like shape: profile [(y, radius)], flattened in z by zs"""
    y = np.array([a for a, _ in prof]); r = np.array([b for _, b in prof]); R = np.interp(p[:, 1], y, r)
    d = np.sqrt(p[:, 0] ** 2 + (p[:, 2] / zs) ** 2) - R; d *= .8 * min(1, zs); return I(I(d, p[:, 1] - y[-1], k), y[0] - p[:, 1], k)

# ---- head
def skull(p, i):
    c = V(0, HC, 0)
    if i == 0: return ell(p, c, V(.345, .345, .325))
    if i == 1: return U(ell(p, c + V(0, .04, 0), V(.335, .32, .32)), ell(p, c + V(0, -.12, .01), V(.30, .24, .29)), .10)     # long
    if i == 2: return U(ell(p, c + V(0, .05, 0), V(.35, .31, .325)), ell(p, c + V(0, -.16, .04), V(.205, .20, .24)), .14)    # pointed chin
    return U(box(p, c + V(0, -.02, 0), (.312, .312, .285), .215), ell(p, c + V(0, .06, 0), V(.335, .30, .315)), .06)            # square
def head(p, i):
    s = sym(p); ex = (.335, .325, .335, .33)[i]
    d = skull(p, i); e = ell(s, V(ex + .012, HC - .02, -.01), V(.045, .075, .055)); e = S(e, ell(s, V(ex + .045, HC - .02, .03), V(.026, .046, .04)), .02); d = U(d, e, .03)
    d = U(d, ell(p, V(0, HC - .045, .325 if i != 3 else .31), V(.030, .026, .034)), .030)
    return U(d, cap(p, V(0, 1.02, -.01), V(0, 1.28, -.01), .095, .09), .05)

# ---- hair
def scalp(p, t, front=.15, side=-.03, back=-.20, k=.03, i=0):
    """Cap of thickness t above a hairline that drops from the forehead to the neck"""
    z = p[:, 2]; line = HC + np.interp(z, [-.36, -.12, .06, .16, .34], [back, back * .6 + side * .4, side, side + (front - side) * .62, front])
    return I(ell(p, V(0, HC + .012, -.012), V(.345 + t, .345 + t, .325 + t)), line - p[:, 1], k)
def waves(p, a, f): return a * np.sin(np.arctan2(p[:, 0], p[:, 2] + .001) * f)
def hair(p, i):
    s = sym(p)
    if i == 1:  # short, brushed up
        d = scalp(p, .045, .17, -.02, -.20); return U(d, chain(p, [((-.17, HC + .24, .20), .06), ((.0, HC + .32, .22), .085), ((.16, HC + .29, .18), .06)]), .05) + waves(p, .004, 18)
    if i == 2:  # side-swept fringe
        d = scalp(p, .055, .16, -.07, -.24); d = U(d, chain(p, [((-.14, HC + .33, .14), .10), ((.04, HC + .27, .27), .095), ((.21, HC + .13, .27), .065), ((.32, HC - .01, .15), .022)]), .035)
        return U(d, chain(p, [((-.14, HC + .33, .15), .085), ((-.25, HC + .20, .20), .06), ((-.325, HC + .04, .10), .02)]), .03)
    if i == 3:  # spikes
        d = scalp(p, .05, .17, -.03, -.22)
        for x, y, z, a, b, c in ((0, .30, .20, .02, .50, .30), (-.16, .27, .16, -.24, .46, .22), (.16, .27, .16, .27, .44, .22), (-.27, .14, .05, -.47, .28, .03), (.27, .14, .05, .47, .27, .03), (0, .32, -.02, -.07, .56, .0), (-.17, .27, -.10, -.30, .46, -.16), (.17, .27, -.10, .30, .46, -.16), (0, .25, -.22, .04, .42, -.40), (-.25, .03, -.16, -.42, .05, -.28), (.25, .03, -.16, .42, .05, -.28), (0, .05, -.30, 0, .10, -.50)):
            d = U(d, cap(p, V(x, HC + y, z), V(a * .9, HC + b * .93, c * .9), .115, .030), .045)
        return d
    if i == 4:  # long, parted in the middle
        d = scalp(p, .05, .20, -.02, -.22); d = U(d, chain(s, [((.02, HC + .33, .18), .06), ((.20, HC + .21, .25), .065), ((.335, HC - .02, .14), .06), ((.345, HC - .28, .06), .065), ((.31, HC - .50, .04), .035)]), .04)
        return U(d, I(ell(p, V(0, HC - .16, -.16), V(.36, .48, .22)), p[:, 1] - HC - .1, .05), .05) + waves(p, .006, 14)
    if i == 5:  # two buns
        d = scalp(p, .045, .18, -.02, -.20); d = U(d, chain(s, [((.0, HC + .32, .20), .05), ((.18, HC + .22, .24), .05), ((.31, HC + .04, .13), .03)]), .04); return U(d, sph(s, V(.30, HC + .30, -.05), .135) + .006 * np.sin(L(s - V(.30, HC + .36, .02)) * 70), .012)
    if i == 6:  # bob with straight fringe
        d = scalp(p, .06, .08, -.30, -.36, .035); f = I(ell(p, V(0, HC + .02, .0), V(.385, .37, .375)), np.maximum(HC + .085 - p[:, 1], .10 - p[:, 2]), .03); d = U(d, f, .02)
        return U(d, chain(s, [((.345, HC + .10, .08), .06), ((.36, HC - .14, .07), .06), ((.335, HC - .29, .09), .035)]), .04) + waves(p, .005, 16)
    if i == 7:  # top bun
        d = scalp(p, .04, .19, .0, -.16); return U(d, sph(p, V(0, HC + .46, -.04), .135) + .005 * np.sin(L(p - V(.05, HC + .56, .02)) * 75), .012) + waves(p, .003, 26)
    if i == 8:  # curls
        n = 60; k = np.arange(n) + .5; ph = np.arccos(1 - 2 * k / n); th = np.pi * (1 + 5 ** .5) * k; c = np.column_stack([np.cos(th) * np.sin(ph), np.cos(ph), np.sin(th) * np.sin(ph)]); d = scalp(p, .08, .20, -.06, -.26)
        for q in c:
            if q[1] < -.45 or (q[2] > .35 and q[1] < .52) or (q[2] > .05 and q[1] < -.02): continue
            d = U(d, sph(p, V(0, HC + .03, -.03) + q * V(.375, .37, .355), .105), .012)
        return d
    if i == 9:  # ponytail
        d = scalp(p, .045, .18, -.02, -.19); d = U(d, chain(p, [((.12, HC + .31, .17), .065), ((-.10, HC + .23, .27), .06), ((-.28, HC + .06, .17), .035)]), .04)
        return U(d, chain(p, [((0, HC + .16, -.40), .07), ((0, HC + .14, -.54), .115), ((0, HC - .10, -.60), .10), ((0, HC - .30, -.52), .02)]), .03)
def hair_tie(p, i):
    if i == 5: return tor(sym(p), V(.245, HC + .245, -.04), (.55, .6, 0), .085, .022)
    if i == 7: return tor(p, V(0, HC + .365, -.035), (0, 1, 0), .085, .024)
    return tor(p, V(0, HC + .165, -.425), (0, .15, 1), .062, .026)

# ---- body
TORSO = [(.56, .205), (.66, .205), (.80, .200), (.95, .205), (1.04, .190), (1.10, .135), (1.14, .10)]
def arm(p, r0, r1, end=1.0, k=.02):
    s = sym(p); w = ELBOW + (WRIST - ELBOW) * end; return U(cap(s, SHOULDER, ELBOW, r0, (r0 + r1) / 2), cap(s, ELBOW, w, (r0 + r1) / 2, r1), k)
def hand(p):
    s = sym(p); d = (WRIST - ELBOW) / np.linalg.norm(WRIST - ELBOW); c = WRIST + d * .055; h = ell(s, c, V(.073, .073, .056)); h = U(h, cap(s, c + V(-.01, .0, .03), c + V(.022, .012, .078), .024, .022), .02)
    return U(h, cap(s, ELBOW, WRIST + d * .02, .05, .042), .03)
def legs(p, r0, r1, end, k=.02): s = sym(p); return U(cap(s, HIP, KNEE, r0, (r0 + r1) / 2), cap(s, KNEE, V(*(KNEE + (ANKLE - KNEE) * end)), (r0 + r1) / 2, r1), k)
def hips(p, grow=0): return lathe(p, [(.47, .12 + grow), (.50, .18 + grow), (.60, .200 + grow), (.70, .195 + grow)], .76, .02)
def shoe(p): s = sym(p); d = ell(s, V(.125, .085, .055), V(.085, .075, .145)); d = U(d, cap(s, V(.12, .09, -.02), V(.12, .15, -.015), .075), .03); return I(d, .052 - p[:, 1], .012)
def sole(p): s = sym(p); d = ell(s, V(.125, .035, .055), V(.095, .10, .158)); return I(I(d, p[:, 1] - .052, .01), .002 - p[:, 1], .01)
def collar(p, y=1.105, R=.108, r=.018): return tor(p, V(0, y, -.005), (0, 1, -.12), R, r)
tee = lambda p, g=0: U(lathe(p, [(y, r + .014 + g) for y, r in TORSO[:-1]] + [(1.125, .112 + g)], .78), arm(p, .088 + g, .10 + g, 0.0), .045)
def short_sleeve(p, g=0): s = sym(p); m = SHOULDER + (ELBOW - SHOULDER) * .62; d = (ELBOW - SHOULDER) / np.linalg.norm(ELBOW - SHOULDER); a = I(cap(s, SHOULDER, ELBOW, .085 + g, .098 + g), (s - m) @ d, .012); return U(lathe(p, [(y, r + .014 + g) for y, r in TORSO[:-1]] + [(1.125, .112 + g)], .78), a, .045)
long_sleeve = lambda p, g=0: U(lathe(p, [(y, r + .016 + g) for y, r in TORSO[:-1]] + [(1.125, .112 + g)], .78), arm(p, .085 + g, .072 + g, .93), .045)
def cuffs(p, r=.066, t=.018): s = sym(p); d = (WRIST - ELBOW) / np.linalg.norm(WRIST - ELBOW); c = ELBOW + (WRIST - ELBOW) * .94; return tor(s, c, d, r, t)
def hem(p, y=.575, r=.205, t=.020): q = p * V(1, 1, 1 / .78); return (np.sqrt((np.sqrt(q[:, 0] ** 2 + q[:, 2] ** 2) - r) ** 2 + (p[:, 1] - y) ** 2) - t) * .8
def front(p): return -p[:, 2]
def jacket(p): d = long_sleeve(p, .012); return S(d, np.maximum(np.abs(p[:, 0]) - (.035 + .05 * np.clip((p[:, 1] - .6) / .5, 0, 1)), -p[:, 2] + .02), .015)
def hood(p): return S(S(ell(p, V(0, 1.15, -.13), V(.20, .13, .13)), ell(p, V(0, 1.20, -.10), V(.15, .12, .10)), .03), cap(p, V(0, 1.0, 0), V(0, 1.4, 0), .10), .02)
def pocket(p): q = p * V(1, 1, 1 / .78); sh = np.abs(np.sqrt(q[:, 0] ** 2 + q[:, 2] ** 2) - np.interp(p[:, 1], [.5, .95], [.228, .226])) * .8 - .016; return I(I(sh, np.abs(p[:, 0]) - np.interp(p[:, 1], [.62, .76], [.135, .085]), .012), np.maximum(np.maximum(.615 - p[:, 1], p[:, 1] - .765), .05 - p[:, 2]), .012)
def dress(p): return U(short_sleeve(p), lathe(p, [(.36, .335), (.40, .325), (.60, .245), (.80, .214), (.90, .19)], .82, .02) + waves(p, .010, 10) * np.clip((.75 - p[:, 1]) / .35, 0, 1), .03)
def bib(p):
    q = p * V(1, 1, 1 / .78); sh = np.abs(np.sqrt(q[:, 0] ** 2 + q[:, 2] ** 2) - np.interp(p[:, 1], [.5, .95, 1.06], [.232, .228, .205])) * .8 - .011; s = sym(p)
    a = I(sh, np.maximum(np.maximum(np.abs(p[:, 0]) - .125, p[:, 1] - .92), np.maximum(.55 - p[:, 1], -p[:, 2])), .012)
    strap = chain(s, [((.10, .90, .185), .022), ((.125, 1.02, .150), .022), ((.125, 1.10, .06), .022), ((.115, 1.10, -.06), .022), ((.10, .98, -.165), .022), ((.05, .80, -.185), .022), ((.03, .62, -.18), .022)], .01)
    return U(a, strap, .012)
def skirt(p):
    w = waves(p, .009, 12) * np.clip((.64 - p[:, 1]) / .28, 0, 1); d = lathe(p, [(.345, .318), (.38, .310), (.52, .250), (.66, .207), (.69, .20)], .80, .015) + w
    return S(d, lathe(p, [(.25, .31), (.345, .290), (.52, .222), (.60, .16)], .79, .012) + w, .008)
trousers = lambda p: U(hips(p), legs(p, .105, .096, .80), .03)
shorts = lambda p: U(hips(p), I(legs(p, .112, .128, .35), .315 - p[:, 1], .012), .03)
def belt(p): q = p * V(1, 1, 1 / .76); return (np.sqrt((np.sqrt(q[:, 0] ** 2 + q[:, 2] ** 2) - .195) ** 2 + ((p[:, 1] - .64) * .7) ** 2) - .018) * .8

# ---- accessories
def glasses(p, dark):
    s = sym(p); c = V(.125, HC + .02, .335); R = .088; d = tor(s, c, (.22, 0, 1), R, .012); d = U(d, cap(s, V(0, HC + .035, .365), V(.045, HC + .035, .355), .010), .01); return U(d, chain(s, [((.21, HC + .035, .30), .011), ((.335, HC + .03, .12), .011), ((.36, HC + .02, -.02), .011)], .005), .005)
def lenses(p): s = sym(p); n = V(.22, 0, 1) / np.linalg.norm(V(.22, 0, 1)); q = s - V(.125, HC + .02, .338); h = q @ n; return np.maximum(L(q - h[:, None] * n) - .088, np.abs(h) - .012)
def capp(p): d = I(ell(p, V(0, HC + .05, -.01), V(.40, .40, .39)), HC + .12 - p[:, 1], .02); return S(d, ell(p, V(0, HC + .02, -.01), V(.36, .37, .35)), .01)
def visor(p): q = p - V(0, HC + .14, .30); y = q[:, 1] + .75 * q[:, 0] ** 2 + .42 * np.clip(q[:, 2], 0, 1); d = np.sqrt((q[:, 0] / .27) ** 2 + (q[:, 2] / .24) ** 2); return np.maximum(np.maximum((d - 1) * .22, np.abs(y) - .014), -q[:, 2] - .02)
def band(p): q = p - V(0, HC + .0, -.01); d = np.sqrt((np.sqrt(q[:, 0] ** 2 + q[:, 1] ** 2) - .43) ** 2 + (q[:, 2] * .7) ** 2) - .024; return I(d, .02 - q[:, 1], .02)
def cups(p): s = sym(p); q = s - V(.415, HC - .02, -.01); h = q[:, 0]; return box(np.column_stack([np.zeros(len(q)) + h, np.sqrt(q[:, 1] ** 2 + q[:, 2] ** 2), np.zeros(len(q))]), V(0, 0, 0), (.05, .115, .05), .03)
def bow(p):
    q = p - V(.20, HC + .345, .19); a = np.array([[.92, -.38, 0], [.38, .92, 0], [0, 0, 1]]); q = q @ a.T; s = sym(q)
    d = U(cap(s, V(.02, 0, 0), V(.105, 0, 0), .028, .078), ell(s, V(.12, 0, 0), V(.05, .098, .055)), .02); d = np.maximum(d, np.abs(q[:, 2]) - .045); d = S(d, ell(s, V(.10, 0, .07), V(.075, .030, .045)), .02); return U(d, ell(q, V(0, 0, .01), V(.040, .048, .056)), .006)
def beard(p): d = S(ell(p, V(0, HC - .12, .03), V(.365, .325, .365)), ell(p, V(0, HC + .10, .10), V(.40, .235, .42)), .03); d = S(d, -.02 - p[:, 2] + .02, .03); d = S(d, ell(p, V(0, HC - .165, .36), V(.095, .050, .16)), .02); return U(d, chain(sym(p), [((.0, HC - .098, .345), .022), ((.07, HC - .108, .340), .028), ((.15, HC - .16, .315), .020)], .02), .02) + .002 * np.sin(p[:, 0] * 60)
def cat(p): s = sym(p); return U(U(cap(s, V(.18, HC + .28, 0), V(.25, HC + .50, .0), .11, .012) , cap(s, V(.12, HC + .30, 0), V(.25, HC + .50, 0), .06, .012), .03), cap(s, V(.28, HC + .20, 0), V(.25, HC + .50, 0), .05, .012), .03)
def cat_in(p): s = sym(p); return cap(s, V(.19, HC + .30, .075), V(.243, HC + .44, .030), .052, .010)

# ---- mesh
def mesh(f, lo, hi, h):
    lo, hi = np.array(lo, float), np.array(hi, float); n = np.ceil((hi - lo) / h).astype(int) + 1; ax = [lo[i] + np.arange(n[i]) * h for i in range(3)]
    P = np.stack(np.meshgrid(*ax, indexing="ij"), -1).reshape(-1, 3); F = np.concatenate([f(P[i:i + 200000]) for i in range(0, len(P), 200000)]).reshape(n)
    v, t, _, _ = marching_cubes(F, 0, spacing=(h,) * 3); v = v + lo; e = h * .25
    g = lambda v: np.column_stack([f(v + np.eye(3)[i] * e) - f(v - np.eye(3)[i] * e) for i in range(3)]) / (2 * e)
    for _ in range(2): N = g(v); v = v - (np.clip(f(v), -h, h) / np.maximum((N * N).sum(1), .25))[:, None] * N
    N = g(v); N /= np.maximum(np.linalg.norm(N, axis=1), 1e-6)[:, None]
    c = np.cross(v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]])
    if (c * N[t].sum(1)).sum() < 0: t = t[:, ::-1]
    area = np.linalg.norm(np.cross(v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]]), axis=1); return v, N, t[area > h * h * 1e-3]

BODY = lambda p: np.minimum.reduce([skull(p, 0), long_sleeve(p), trousers(p), shoe(p), hand(p)])
BARE = lambda p: np.minimum.reduce([skull(p, 0), short_sleeve(p), I(hips(p), .50 - p[:, 1]), shoe(p), hand(p)])   # around bare arms and legs
def occlusion(f, v, N, around):
    o = np.zeros(len(v))
    for k, d in enumerate((.03, .07, .13, .20)): q = v + N * d; o += (.62 ** k) * np.clip(1 - np.minimum(f(q), around(q)) / d, 0, 1)
    return np.clip(1 - .34 * o, .3, 1)

def weights(v, kind):
    """Two bones per vertex: 0 hips 1 chest 2 head 3/4 arm L 5/6 arm R 7/8 leg L 9/10 leg R"""
    s = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1)); x = np.abs(v[:, 0]); left = v[:, 0] > 0; n = len(v)
    b0, b1, w = np.full(n, 1), np.full(n, 1), np.zeros(n)
    if kind == "head": return b0 + 1, b1 + 1, w
    if kind == "neck": return np.full(n, 1), np.full(n, 2), s(1.14, 1.24, v[:, 1])
    if kind == "torso":
        t = ((np.column_stack([x, v[:, 1], v[:, 2]]) - SHOULDER) @ (ELBOW - SHOULDER)) / ((ELBOW - SHOULDER) @ (ELBOW - SHOULDER)); a = s(-.10, .32, t) * s(.60, .80, v[:, 1] + .4 * np.clip(x - .2, 0, 1)); d = WRIST - ELBOW; e = ((np.column_stack([x, v[:, 1], v[:, 2]]) - ELBOW) @ d) / (d @ d); e = s(-.18, .18, e) * (x > .30); q = np.column_stack([x, v[:, 1], v[:, 2]]); near = 1 - s(.122, .165, np.minimum(cap(q, SHOULDER, ELBOW, 0), cap(q, ELBOW, WRIST, 0))); a = a * near; e = e * near
        up, lo = np.where(left, 3, 5), np.where(left, 4, 6); far = e > 0; b1 = np.where(far, lo, up); b0 = np.where(far, up, 1); w = np.where(far, e, a); low = v[:, 1] < .62; return np.where(low & ~far, 0, b0), b1, np.where(low & ~far, np.maximum(s(.50, .62, v[:, 1]) * (b1 == 1), 0), w)
    if kind == "hand": d = WRIST - ELBOW; e = ((np.column_stack([x, v[:, 1], v[:, 2]]) - ELBOW) @ d) / (d @ d); return np.where(left, 3, 5), np.where(left, 4, 6), s(-.18, .18, e)
    if kind == "leg":
        k = 1 - s(.27, .39, v[:, 1]); h = 1 - s(.46, .60, v[:, 1]); far = k > 0; return np.where(far, np.where(left, 7, 9), 0), np.where(far, np.where(left, 8, 10), np.where(left, 7, 9)), np.where(far, k, h * s(.0, .05, x))
    if kind == "hip": return np.zeros(n, int), np.where(left, 7, 9), .45 * (1 - s(.34, .60, v[:, 1])) * s(.0, .16, x)
    if kind == "foot": return np.where(left, 8, 10), np.where(left, 8, 10), w
    raise KeyError(kind)

PARTS = []
def part(name, mat, kind, f, lo, hi, h=.022): PARTS.append((name, mat, kind, f, lo, hi, h))
HB = ((-.62, HC - .62, -.72), (.62, HC + .66, .52)); BB = ((-.64, .28, -.40), (.64, 1.36, .42)); LB = ((-.34, -.02, -.30), (.34, .76, .34))
for i in range(4): part(f"head{i}", SKIN, "neck", lambda p, i=i: head(p, i), (-.45, .95, -.42), (.45, HC + .42, .46), .021)
part("hand", SKIN, "hand", hand, (-.70, .62, -.12), (.70, 1.0, .16), .016)
for i in range(1, 10): part(f"hair{i}", HAIR, "head", lambda p, i=i: hair(p, i), *HB, .021 if i in (3, 8) else .023)
for i in (5, 7, 9): part(f"hair{i}", ACCENT, "head", lambda p, i=i: hair_tie(p, i), (-.45, HC, -.55), (.45, HC + .55, .15), .014)
part("top0", TOP, "torso", short_sleeve, *BB); part("top0", TOP2, "torso", collar, *BB, .014); part("armskin", SKIN, "hand", lambda p: arm(p, .058, .046, 1.0), *BB, .019)
part("top1", TOP, "torso", long_sleeve, *BB); part("top1", TOP2, "torso", lambda p: np.minimum(np.minimum(collar(p, 1.115, .104, .022), cuffs(p)), hem(p)), *BB, .015)
part("top2", TOP, "torso", jacket, *BB, .020); part("top2", WHITE, "torso", lambda p: lathe(p, TORSO[:-1] + [(1.12, .105)], .78), *BB, .024); part("top2", TOP2, "torso", lambda p: np.minimum(np.minimum(S(collar(p, 1.125, .118, .030), np.maximum(np.abs(p[:, 0]) - .07, -p[:, 2]), .01), cuffs(p, .078, .02)), S(hem(p, .575, .217, .022), np.maximum(np.abs(p[:, 0]) - .05, -p[:, 2]), .01)), *BB, .015)
part("top3", TOP, "torso", lambda p: U(long_sleeve(p, .014), hood(p), .025), *BB, .021); part("top3", TOP2, "torso", lambda p: np.minimum(np.minimum(np.minimum(cuffs(p, .080, .02), hem(p, .575, .219, .022)), pocket(p)), collar(p, 1.118, .112, .026)), *BB, .014); part("top3", WHITE, "torso", lambda p: chain(sym(p), [((.055, 1.085, .115), .010), ((.062, 1.0, .185), .010), ((.062, .93, .195), .013)], .004), (-.12, .88, .05), (.12, 1.12, .24), .008)
part("top4", TOP, "torso", dress, *BB, .022); part("top4", TOP2, "torso", lambda p: np.minimum(collar(p), hem(p, .79, .222, .018)), *BB, .014)
part("top5", TOP, "torso", short_sleeve, *BB); part("top5", PANTS, "torso", bib, *BB, .014); part("top5", WHITE, "torso", lambda p: sph(sym(p), V(.100, .885, .203), .020), (-.14, .85, .16), (.14, .92, .25), .008)
part("bot0", PANTS, "leg", trousers, *LB); part("bot1", PANTS, "leg", shorts, *LB); part("bot2", PANTS, "hip", skirt, (-.36, .30, -.32), (.36, .74, .34), .017); part("belt", DARK, "torso", belt, (-.25, .55, -.22), (.25, .72, .22), .014)
part("legskin", SKIN, "leg", lambda p: U(legs(p, .078, .060, .95), hips(p, -.02), .02), *LB, .021); part("sock", WHITE, "leg", lambda p: I(legs(p, .074, .068, .95), p[:, 1] - .235, .012), *LB, .018)
part("shoe", SHOE, "foot", shoe, *LB, .017); part("shoe", WHITE, "foot", sole, *LB, .015); part("shoe", WHITE, "foot", lambda p: np.minimum(cap(sym(p), V(.095, .145, .090), V(.155, .145, .090), .011), cap(sym(p), V(.092, .125, .122), V(.158, .125, .122), .011)), (-.2, .09, .05), (.2, .18, .16), .009)
part("acc1", DARK, "head", lambda p: glasses(p, 0), (-.40, HC - .12, -.06), (.40, HC + .16, .40), .0095); part("acc1", GLASS, "head", lenses, (-.25, HC - .10, .26), (.25, HC + .14, .40), .0075)
part("acc2", DARK, "head", lambda p: U(glasses(p, 1), lenses(p), .004), (-.40, HC - .12, -.06), (.40, HC + .16, .40), .0105)
part("acc3", ACCENT, "head", capp, (-.44, HC + .08, -.44), (.44, HC + .48, .42), .020); part("acc3", DARK, "head", visor, (-.32, HC - .02, .24), (.32, HC + .19, .58), .011); part("acc3", WHITE, "head", lambda p: sph(p, V(0, HC + .452, -.01), .026), (-.05, HC + .40, -.06), (.05, HC + .50, .04), .010)
part("acc4", DARK, "head", band, (-.48, HC - .02, -.08), (.48, HC + .48, .06), .016); part("acc4", ACCENT, "head", cups, (-.50, HC - .16, -.16), (.50, HC + .12, .14), .016)
part("acc5", ACCENT, "head", bow, (-.02, HC + .14, .08), (.42, HC + .56, .30), .012); part("acc6", HAIR, "head", beard, (-.38, HC - .45, -.02), (.38, HC + .02, .40), .017)
part("acc7", DARK, "head", cat, (-.42, HC + .12, -.14), (.42, HC + .56, .14), .017); part("acc7", ACCENT, "head", cat_in, (-.30, HC + .20, -.02), (.30, HC + .48, .14), .013)

def main(out):
    idx, vb, ib, nv, ni = [], [], [], 0, 0
    for name, mat, kind, f, lo, hi, h in PARTS:
        v, N, t = mesh(f, lo, hi, h); b0, b1, w = weights(v, kind); ao = occlusion(f, v, N, BARE if name in ("armskin", "legskin", "sock", "hand", "bot1", "bot2", "shoe") else BODY); assert len(v) < 65536, name
        a = np.zeros(len(v), [("p", "<i2", 3), ("ao", "u1"), ("w", "u1"), ("n", "i1", 3), ("z", "i1"), ("b", "u1", 2), ("q", "<u2")])
        a["p"] = np.round(v * 12000); a["ao"] = np.round(ao * 255); a["w"] = np.round(np.clip(w, 0, 1) * 255); a["n"] = np.round(N * 127); a["b"] = np.column_stack([b0, b1])
        idx.append(struct.pack("<12sIIII", name.encode(), mat, nv, ni, t.size)); vb.append(a.tobytes()); ib.append(t.astype("<u2").tobytes()); nv += len(v); ni += t.size
        print(f"{name:8} mat {mat} {len(v):6} vertices {len(t):6} triangles")
    with open(out + "/avatar3d.bin", "wb") as o: o.write(struct.pack("<4sIII", b"MAV1", len(idx), nv, ni) + b"".join(idx) + b"".join(vb) + b"".join(ib))
    print(nv, "vertices", ni // 3, "triangles", (nv * 16 + ni * 2) // 1024, "KB")
if __name__ == "__main__": main(sys.argv[1])
