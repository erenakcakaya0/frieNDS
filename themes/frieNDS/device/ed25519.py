"""Ed25519 signatures (RFC 8032) in plain Python, so the device needs nothing extra to check that an update
really comes from the frieNDS author. Slow but fine for one signature."""
import hashlib, os

p = 2 ** 255 - 19
L = 2 ** 252 + 27742317777372353535851937790883648493
d = -121665 * pow(121666, p - 2, p) % p
I = pow(2, (p - 1) // 4, p)


def _inv(x): return pow(x, p - 2, p)
def _h(m): return hashlib.sha512(m).digest()


def _add(P, Q):  # extended coordinates
    A = (P[1] - P[0]) * (Q[1] - Q[0]) % p
    B = (P[1] + P[0]) * (Q[1] + Q[0]) % p
    C = 2 * P[3] * Q[3] * d % p
    D = 2 * P[2] * Q[2] % p
    E, F, G, H = B - A, D - C, D + C, B + A
    return (E * F % p, G * H % p, F * G % p, E * H % p)


def _mul(s, P):
    Q = (0, 1, 1, 0)
    while s > 0:
        if s & 1: Q = _add(Q, P)
        P = _add(P, P)
        s >>= 1
    return Q


def _equal(P, Q):
    return (P[0] * Q[2] - Q[0] * P[2]) % p == 0 and (P[1] * Q[2] - Q[1] * P[2]) % p == 0


def _x(y, sign):
    if y >= p: return None
    x2 = (y * y - 1) * _inv(d * y * y + 1) % p
    if x2 == 0: return None if sign else 0
    x = pow(x2, (p + 3) // 8, p)
    if (x * x - x2) % p: x = x * I % p
    if (x * x - x2) % p: return None
    if (x & 1) != sign: x = p - x
    return x


_gy = 4 * _inv(5) % p
_gx = _x(_gy, 0)
G = (_gx, _gy, 1, _gx * _gy % p)


def _compress(P):
    z = _inv(P[2])
    x, y = P[0] * z % p, P[1] * z % p
    return (y | (x & 1) << 255).to_bytes(32, "little")


def _decompress(s):
    if len(s) != 32: return None
    y = int.from_bytes(s, "little")
    sign, y = y >> 255, y & ((1 << 255) - 1)
    x = _x(y, sign)
    return None if x is None else (x, y, 1, x * y % p)


def _expand(secret):
    h = _h(secret)
    a = int.from_bytes(h[:32], "little")
    a &= (1 << 254) - 8
    a |= 1 << 254
    return a, h[32:]


def new_secret(): return os.urandom(32)
def public_key(secret): return _compress(_mul(_expand(secret)[0], G))


def sign(secret, msg):
    a, prefix = _expand(secret)
    A = _compress(_mul(a, G))
    r = int.from_bytes(_h(prefix + msg), "little") % L
    R = _compress(_mul(r, G))
    k = int.from_bytes(_h(R + A + msg), "little") % L
    return R + ((r + k * a) % L).to_bytes(32, "little")


def verify(public, msg, sig):
    if len(public) != 32 or len(sig) != 64: return False
    A, R = _decompress(public), _decompress(sig[:32])
    if A is None or R is None: return False
    s = int.from_bytes(sig[32:], "little")
    if s >= L: return False
    k = int.from_bytes(_h(sig[:32] + public + msg), "little") % L
    return _equal(_mul(s, G), _add(R, _mul(k, A)))
