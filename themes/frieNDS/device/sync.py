#!/usr/bin/env python3
"""frieNDS background service: RetroAchievements data, friends, artwork and game info.
Only the Python standard library is used. The UI (libfrieNDS.so) reads the TSV files written to data/.

Usage: sync.py boot | account | game ID | friend-add NAME | friend-remove NAME | after-game ROM | scrape [force]
Updates and apps:                    sync.py update-check | update-apply | app-install chromium | app-remove chromium
frieNDS account (needs server.conf): sync.py register | login | reset | delete-account   values come from stdin, one per line
                                     sync.py mail-check | mail-send | mail-cancel | push | logout | link-start NAME | link-check | link-remove
"""
import contextlib, fcntl, hashlib, html, json, os, platform, re, shutil, subprocess, sys, time, unicodedata, zipfile, zlib
import urllib.error, urllib.parse, urllib.request
import xml.etree.ElementTree as ET
from concurrent.futures import ThreadPoolExecutor

HOME = os.environ.get("FRIENDS_HOME", "/storage/.config/frieNDS")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))   # python3 -I leaves the script folder out
import ed25519
DATA, IMG = f"{HOME}/data", f"{HOME}/data/img"
ES_CFG = os.environ.get("FRIENDS_ES", "/storage/.config/emulationstation")
SYSTEM_CFG = "/storage/.config/system/configs/system.cfg"
RA = os.environ.get("FRIENDS_RA", "https://retroachievements.org/API/")
RA_MEDIA = os.environ.get("FRIENDS_RA_MEDIA", "https://media.retroachievements.org")
THUMBS = os.environ.get("FRIENDS_THUMBS", "https://thumbnails.libretro.com")
GH_THUMBS = os.environ.get("FRIENDS_GH_THUMBS", "https://raw.githubusercontent.com/libretro-thumbnails")   # same pictures, other host
META = os.environ.get("FRIENDS_META", "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat")
WIKI = os.environ.get("FRIENDS_WIKI", "https://%s.wikipedia.org")
ES_API = os.environ.get("FRIENDS_ES_API", "http://127.0.0.1:1234")
AUTH = os.environ.get("FRIENDS_AUTH", "https://identitytoolkit.googleapis.com/v1")
TOKEN = os.environ.get("FRIENDS_TOKEN", "https://securetoken.googleapis.com/v1")
STORE = os.environ.get("FRIENDS_STORE", "https://firestore.googleapis.com/v1")
THEME = os.environ.get("FRIENDS_THEME", "/storage/roms/themes/frieNDS")
PORTS = os.environ.get("FRIENDS_PORTS", "/storage/roms/ports")
APPS = os.environ.get("FRIENDS_APPS", "/storage/frieNDS-apps")
ALPINE = os.environ.get("FRIENDS_ALPINE", "https://dl-cdn.alpinelinux.org/alpine")
AGENT = {"User-Agent": "frieNDS/3.3 (EmulationStation theme for Anbernic RG DS)"}


class Offline(Exception): pass
class BadKey(Exception): pass
class Refused(Exception): pass   # carries the key of the message shown on the screen


LOG = f"{HOME}/frieNDS.log"
def log(*a):
    try:
        if os.path.getsize(LOG) > 256 << 10: os.replace(LOG, LOG + ".1")
    except OSError: pass
    try:
        with open(LOG, "a") as f: print(time.strftime("%F %T"), "sync:", *a, file=f)
    except OSError: pass

def ini():
    try: return dict(l.rstrip("\n").split("=", 1) for l in open(f"{HOME}/frieNDS.ini", encoding="utf-8") if "=" in l)
    except OSError: return {}

def write(name, rows):
    """Atomic TSV write; tabs and newlines inside cells become spaces."""
    p = f"{DATA}/{name}"
    with open(p + ".new", "w", encoding="utf-8") as f:
        for r in rows: f.write("\t".join(re.sub(r"[\t\r\n]+", " ", str("" if c is None else c)) for c in r) + "\n")
    os.replace(p + ".new", p)

def read(name):
    try: return [l.rstrip("\n").split("\t") for l in open(f"{DATA}/{name}", encoding="utf-8")]
    except OSError: return []

def status(busy=None, error=None, scrape=None):
    """status.tsv: first row = busy|idle, error key; second row = scrape progress"""
    with open(f"{DATA}/.status.lock", "w") as k:
        fcntl.flock(k, fcntl.LOCK_EX)
        r = read("status.tsv") or [["idle", ""]]
        if len(r) < 2: r.append(["scrape", ""])
        r[0] = (r[0] + [""])[:2]
        if busy is not None: r[0][0] = "busy" if busy else "idle"
        if error is not None: r[0][1] = error
        if scrape is not None: r[1] = ["scrape", scrape]
        write("status.tsv", r)

def single(name):
    """Only one job of a kind runs at a time; the lock is released when the process ends."""
    f = open(f"{DATA}/.{name}.lock", "w")
    try: fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError: return None
    return f

def get(url, timeout=20, data=None, head=None):
    for k in range(3):
        try:
            with urllib.request.urlopen(urllib.request.Request(url, data=data, headers={**AGENT, **(head or {})}), timeout=timeout) as r: return r.read()
        except urllib.error.HTTPError as e:
            if e.code in (401, 403, 419, 422): raise BadKey(e.code)
            if e.code == 404: return None
            if e.code == 429 and k < 2: time.sleep(5 * (k + 1)); continue
            if k == 2: raise Offline(str(e))
        except (urllib.error.URLError, OSError) as e:
            if k == 2: raise Offline(str(e))
        time.sleep(1 + k)

def image(path):
    """Returns the local path of a RetroAchievements image and remembers it for download."""
    if not path: return ""
    p = f"{IMG}/" + re.sub(r"[^A-Za-z0-9._-]", "_", path.strip("/"))
    if not os.path.exists(p): WANTED[p] = RA_MEDIA + path
    return p

WANTED = {}
def fetch_images():
    """Downloads missing images; True if something new arrived (tables are then rewritten so the UI reloads them)."""
    if not WANTED: return False
    def one(i):
        try: b = get(i[1])
        except (Offline, BadKey): return 0
        if not b or b[:4] not in (b"\x89PNG", b"\xff\xd8\xff\xe0", b"\xff\xd8\xff\xe1", b"\xff\xd8\xff\xdb"): return 0
        with open(i[0] + ".new", "wb") as f: f.write(b)
        os.replace(i[0] + ".new", i[0]); return 1
    with ThreadPoolExecutor(4) as h: n = sum(h.map(one, list(WANTED.items())))
    WANTED.clear(); return n > 0


# ---------------------------------------------------------------- RetroAchievements
def api(method, **kw):
    c = ini(); b = get(f"{RA}API_{method}.php?" + urllib.parse.urlencode({"y": c.get("ra_key", ""), **kw}))
    try: return json.loads(b) if b else None
    except ValueError: raise Offline("unexpected reply")

def num(v):
    try: return int(v or 0)
    except (TypeError, ValueError): return 0

def ra_user(): return session_table().get("ra_user", "") if server() else ini().get("ra_user", "")
def linked(): return bool(ini().get("ra_key") and ra_user())

def summary(user, achievements=0):
    s = api("GetUserSummary", u=user, g=1, a=achievements)
    return s if isinstance(s, dict) and s.get("User") else None

def account():
    me = ra_user(); s = summary(me, 10)
    if not s: status(error="err_user"); return
    def profile(): write("profile.tsv", [("user", s["User"]), ("points", num(s.get("TotalPoints")) or num(s.get("TotalSoftcorePoints"))), ("rank", s.get("Rank") or ""), ("total", s.get("TotalRanked") or ""), ("motto", s.get("Motto")), ("since", s.get("MemberSince")), ("rich", s.get("RichPresenceMsg")), ("pic", image(s.get("UserPic")))])
    recent = []
    ra = s.get("RecentAchievements") or {}
    for g in (ra.values() if isinstance(ra, dict) else []):
        recent += g.values() if isinstance(g, dict) else g
    recent.sort(key=lambda a: a.get("DateAwarded") or "", reverse=True)
    def recents(): write("recent.tsv", [(a.get("Title"), a.get("Description"), a.get("Points"), image(f"/Badge/{a.get('BadgeName')}.png"), a.get("GameTitle"), a.get("DateAwarded")) for a in recent[:10]])
    games, o = [], 0
    while True:
        p = api("GetUserCompletionProgress", u=me, c=500, o=o) or {}; r = p.get("Results") or []; games += r; o += len(r)
        if not r or o >= num(p.get("Total")): break
    def gamelist(): write("ra_games.tsv", [(g["GameID"], g.get("Title"), g.get("ConsoleName"), num(g.get("NumAwarded")), num(g.get("MaxPossible")), num(g.get("NumAwardedHardcore")), image(g.get("ImageIcon")), g.get("MostRecentAwardedDate")) for g in games])
    if ra_user() != me: return   # unlinked or switched to another account meanwhile
    for f in (profile, recents, gamelist): f()
    if fetch_images(): profile(); recents(); gamelist()
    friends()

CODE = re.compile(r"AVT-[A-Z2-9]{5}-[A-Z2-9]{5}")   # 3D avatar code a friend put in the motto
def my_friends():
    try: return [l.strip() for l in open(f"{HOME}/friends.txt", encoding="utf-8") if l.strip()]
    except OSError: return []

def friends():
    names, hidden = my_friends(), {l[1:].lower() for l in my_friends() if l.startswith("-")}
    names = [n for n in names if not n.startswith("-")]
    try:  # people followed on the website, minus those removed here
        f = api("GetUsersIFollow", c=100) or {}
        names += [x["User"] for x in f.get("Results", []) if x["User"].lower() not in hidden and x["User"].lower() not in {n.lower() for n in names}]
    except (BadKey, Offline, KeyError, AttributeError, TypeError): pass
    rows, old = [], {r[0].lower(): r for r in read("friends.tsv")}
    for n in names[:50]:
        try: s = summary(n)
        except Offline: s = None
        if not s:
            if n.lower() in old: rows.append((old[n.lower()], None))
            continue
        g = next(iter(s.get("RecentlyPlayed") or []), None) or s.get("LastGame") or {}
        rows.append((None, (s["User"], num(s.get("TotalPoints")) or num(s.get("TotalSoftcorePoints")), num(s.get("TotalSoftcorePoints")), s.get("Rank") or 0, s.get("UserPic"), g.get("Title") or "-", g.get("ConsoleName") or "", g.get("ImageIcon"), s.get("RichPresenceMsg") or CODE.sub("", s.get("Motto") or "").strip(), (CODE.search(s.get("Motto") or "") or [""])[0], str(s.get("ULID") or ""))))
    people = linked_people([r[1][10] for r in rows if r[1]])
    rows.sort(key=lambda r: -num((r[0] or r[1])[1]))
    def out(): write("friends.tsv", [o or (*n[:4], image(n[4]), n[5], n[6], image(n[7]), n[8], people.get(n[10], ("", ""))[1] or n[9], people.get(n[10], ("", ""))[0]) for o, n in rows])
    out()
    if fetch_images(): out()

def friend_add(name):
    name = name.strip()
    s = summary(name) if re.fullmatch(r"[A-Za-z0-9_]{2,26}", name) else None
    if not s: status(error="err_user"); return
    f = [x for x in my_friends() if x.lstrip("-").lower() != s["User"].lower()]
    with open(f"{HOME}/friends.txt", "w", encoding="utf-8") as o: o.write("\n".join(f + [s["User"]]) + "\n")
    friends(); push_later()

def friend_remove(name):
    f = [x for x in my_friends() if x.lstrip("-").lower() != name.lower()]
    with open(f"{HOME}/friends.txt", "w", encoding="utf-8") as o: o.write("\n".join(f + ["-" + name]) + "\n")
    write("friends.tsv", [r for r in read("friends.tsv") if r[0].lower() != name.lower()]); push_later()

def game(gid):
    d = api("GetGameInfoAndUserProgress", g=int(gid), u=ra_user()) or {}; a = d.get("Achievements") or {}; a = list(a.values()) if isinstance(a, dict) else a
    earned = lambda x: 2 if x.get("DateEarnedHardcore") else 1 if x.get("DateEarned") else 0
    a.sort(key=lambda x: (earned(x) == 0, num(x.get("DisplayOrder")), num(x.get("ID"))))
    def out(): write(f"ach_{int(gid)}.tsv", [(x.get("ID"), x.get("Title"), x.get("Description"), x.get("Points"), image(f"/Badge/{x.get('BadgeName')}{'' if earned(x) else '_lock'}.png"), earned(x), x.get("DateEarnedHardcore") or x.get("DateEarned") or "") for x in a])
    out()
    if fetch_images(): out()

def ra_job(f, *a):
    """Runs a RetroAchievements job and turns failures into a message on the screen."""
    if not linked(): return
    status(busy=True, error="")
    try: f(*a)
    except BadKey as e: log(f.__name__, "rejected", e); status(error="err_key")
    except Refused as e: log(f.__name__, "refused", e); status(error=str(e))
    except Offline as e: log(f.__name__, "offline", e); status(error="err_offline")
    finally: status(busy=False)


# ---------------------------------------------------------------- frieNDS account (Firebase) and the RetroAchievements link
# session.json holds the sign-in token (never the password); data/cloud.tsv is what the UI shows.
SESSION = f"{HOME}/session.json"
MESSAGES = {"EMAIL_EXISTS": "err_mailused", "EMAIL_NOT_FOUND": "err_login", "INVALID_PASSWORD": "err_login", "INVALID_LOGIN_CREDENTIALS": "err_login", "USER_DISABLED": "err_login",
            "INVALID_EMAIL": "err_mail", "MISSING_EMAIL": "err_mail", "WEAK_PASSWORD": "err_weak", "PASSWORD_DOES_NOT_MEET_REQUIREMENTS": "err_weak", "MISSING_PASSWORD": "err_weak", "TOO_MANY_ATTEMPTS_TRY_LATER": "err_many", "QUOTA_EXCEEDED": "err_many"}
SIGNED_OUT = ("TOKEN_EXPIRED", "USER_DISABLED", "USER_NOT_FOUND", "INVALID_REFRESH_TOKEN")

def server():
    """Values of server.conf, or None when accounts stay on the device."""
    c = {}
    try:
        for l in open(f"{HOME}/server.conf", encoding="utf-8"):
            k, e, v = l.strip().partition("=")
            if e and not k.startswith("#"): c[k.strip()] = v.strip().strip('"')
    except OSError: return None
    return c if c.get("api_key") and c.get("project") and c.get("verifier") else None

def call(url, body=None, bearer=None, method=None, timeout=25):
    """JSON request; returns (HTTP status, reply). Only a missing connection raises Offline."""
    h = {**AGENT, "X-Firebase-Locale": language()}; data = None
    if isinstance(body, dict): data = json.dumps(body).encode(); h["Content-Type"] = "application/json"
    elif body is not None: data = body; h["Content-Type"] = "application/x-www-form-urlencoded"
    if bearer: h["Authorization"] = "Bearer " + bearer
    try:
        with urllib.request.urlopen(urllib.request.Request(url, data, h, method=method), timeout=timeout) as r: code, b = r.status, r.read()
    except urllib.error.HTTPError as e: code, b = e.code, e.read()
    except (urllib.error.URLError, OSError) as e: raise Offline(str(e))
    try: j = json.loads(b or b"{}")
    except ValueError: j = None
    return code, j

def reason(j):
    try: return j["error"]["message"].split()[0]
    except (KeyError, TypeError, AttributeError, IndexError): return ""

def identity(method, **body):
    code, j = call(f"{AUTH}/accounts:{method}?key={server()['api_key']}", body)
    if code == 200 and isinstance(j, dict): return j
    log("sign-in service:", method, code, reason(j)); raise Refused(MESSAGES.get(reason(j), "err_server"))

def save_session(d):
    f = os.open(SESSION + ".new", os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(f, "w") as o: json.dump(d, o)
    os.replace(SESSION + ".new", SESSION)

def session(unconfirmed=False):
    """The signed-in account; one that still waits for its e-mail code counts only when asked for."""
    if not unconfirmed and session_table().get("uid") == "": return None
    try: d = json.load(open(SESSION)); return d if d.get("uid") and d.get("refresh") else None
    except (OSError, ValueError, AttributeError): return None

def begin(j): d = dict(uid=j["localId"], mail=j.get("email", ""), refresh=j["refreshToken"], id=j["idToken"], until=time.time() + num(j.get("expiresIn"))); save_session(d); return d

def token():
    d = session(True)
    if not d: raise Refused("err_session")
    if d.get("id") and d.get("until", 0) > time.time() + 120: return d["id"]
    code, j = call(f"{TOKEN}/token?key={server()['api_key']}", urllib.parse.urlencode({"grant_type": "refresh_token", "refresh_token": d["refresh"]}).encode())
    if code != 200:
        log("session refresh:", code, reason(j))
        if reason(j) in SIGNED_OUT: forget_session(); raise Refused("err_session")
        raise Refused("err_server")
    d.update(refresh=j["refresh_token"], id=j["id_token"], until=time.time() + num(j.get("expires_in"))); save_session(d); return d["id"]

def session_table(): return {r[0]: r[1] for r in read("cloud.tsv") if len(r) > 1}
def show(**kw):
    t = session_table(); d = session()
    if d and not t.get("uid"): t.update(uid=d["uid"], mail=d["mail"])
    t.update(kw); write("cloud.tsv", t.items())
def forget_session():
    for p in (SESSION, f"{DATA}/.push"):
        try: os.unlink(p)
        except OSError: pass
    write("cloud.tsv", [("uid", "")])

def doc(path, value=None, method=None):
    """Reads (value=None), writes or deletes one Firestore document."""
    body = None if value is None else {"fields": {k: {"stringValue": v} if isinstance(v, str) else {"arrayValue": {"values": [{"stringValue": x} for x in v]}} for k, v in value.items()}}
    code, j = call(f"{STORE}/projects/{server()['project']}/databases/(default)/documents/{path}", body, token(), method or ("GET" if value is None else "PATCH"))
    if code == 404 and value is None: return None
    if code != 200: log("database:", method or "", path.split("/")[0], code); raise Refused("err_many" if code == 429 else "err_server")
    return {k: v.get("stringValue", [x.get("stringValue", "") for x in v.get("arrayValue", {}).get("values", [])]) for k, v in (j.get("fields") or {}).items()}

def verifier(action, **kw):
    code, j = call(server()["verifier"], {"action": action, "token": token(), **kw}, timeout=60)
    if not isinstance(j, dict) or "ok" not in j: log("verifier:", action, code, "no valid reply"); raise Refused("err_server")
    if not j["ok"]: raise Refused(j.get("error") or "err_server")
    return j

def pull():
    """Which RetroAchievements account belongs to this frieNDS account? The server decides, not the device."""
    s = session()
    if not s: raise Refused("err_session")
    o = doc(f"owners/{s['uid']}") or {}
    if o.get("user", "") != session_table().get("ra_user") or not session_table().get("uid"): show(ra_user=o.get("user", ""))

def push_profile():
    c = ini(); s = session(); name = (c.get("ad") or "").strip()[:24]; code = c.get("avatar_code", "")
    if not s: return
    if name and CODE.fullmatch(code): doc(f"profiles/{s['uid']}", {"name": name, "avatar": code}); show(name=name, avatar=code)
    doc(f"users/{s['uid']}", {"friends": my_friends()[-200:]})
    try: os.unlink(f"{DATA}/.push")
    except OSError: pass

def push_later():
    """Changes made without a connection are sent at the next start."""
    if not server() or not session(): return
    open(f"{DATA}/.push", "w").close()
    try: push_profile()
    except (Offline, Refused) as e: log("changes stay on the device for now:", e)

def enter(d):
    """The account is usable: bring everything that belongs to it to this device."""
    p, u, o = doc(f"profiles/{d['uid']}") or {}, doc(f"users/{d['uid']}") or {}, doc(f"owners/{d['uid']}") or {}
    since = num((identity("lookup", idToken=token()).get("users") or [{}])[0].get("createdAt")) // 1000
    have = my_friends(); low = {x.lstrip("-").lower() for x in have}; f = have + [x for x in u.get("friends", []) if x.lstrip("-").lower() not in low]
    if f:
        with open(f"{HOME}/friends.txt", "w", encoding="utf-8") as x: x.write("\n".join(f) + "\n")
    write("cloud.tsv", [("uid", d["uid"]), ("mail", d["mail"]), ("since", since), ("name", p.get("name", "")), ("avatar", p.get("avatar", "")), ("ra_user", o.get("user", ""))])

def pend(j, name="", code=""):
    """Signed in, but the e-mail address is not confirmed yet: uid stays empty, so nothing else uses the account."""
    write("cloud.tsv", [("uid", ""), ("verify", j.get("email", "")), ("verify_by", ""), ("name", name), ("avatar", code)]); begin(j)

def mail_send():
    try:
        if verifier("mail-send", lang=language()).get("done"): return finish()
        show(verify_by="code"); status(error="ok_mailsent")
    except Refused as e:
        if str(e) != "err_mailquota": raise
        identity("sendOobCode", requestType="VERIFY_EMAIL", idToken=token()); show(verify_by="link"); status(error="ok_maillink")

def mail_check(code): verifier("mail-check", code=re.sub(r"\D", "", code)); finish()

def finish():
    d = session(True); t = session_table()
    if t.get("name") and CODE.fullmatch(t.get("avatar", "")):
        doc(f"profiles/{d['uid']}", {"name": t["name"][:24], "avatar": t["avatar"]}); doc(f"users/{d['uid']}", {"friends": my_friends()[-200:]})
    enter(d)

def mail_cancel():
    """Another address: the unconfirmed account is removed so that the address is free again."""
    d = session(True)
    if d and not session() and doc(f"verified/{d['uid']}") is None: identity("delete", idToken=token())
    forget_session()

def register(mail, password, name, code):
    if len(password) < 8: raise Refused("err_weak")
    try: j = identity("signUp", email=mail, password=password, returnSecureToken=True)
    except Refused as e:
        if str(e) != "err_mailused": raise
        try: j = identity("signInWithPassword", email=mail, password=password, returnSecureToken=True)   # an earlier attempt that was never confirmed?
        except Refused: raise Refused("err_mailused")
        write("cloud.tsv", [("uid", "")]); d = begin(j)
        if doc(f"verified/{d['uid']}") is not None: forget_session(); raise Refused("err_mailused")
    pend(j, name[:24], code); mail_send()

def login(mail, password):
    j = identity("signInWithPassword", email=mail, password=password, returnSecureToken=True); write("cloud.tsv", [("uid", "")]); d = begin(j)
    try:
        if doc(f"verified/{d['uid']}") is not None: return enter(d)
    except (Offline, Refused): forget_session(); raise
    pend(j); mail_send()

def reset(mail): identity("sendOobCode", requestType="PASSWORD_RESET", email=mail); status(error="ok_reset")

def link_start(name):
    j = verifier("start", user=name.strip()); show(code=j["code"], code_user=j["user"], code_until=int(time.time()) + num(j["seconds"]))
def link_check():
    try: j = verifier("check")
    except Refused as e:
        if str(e) == "err_expired": show(code="", code_until=0)
        raise
    show(code="", code_until=0, ra_user=j["user"])
def link_remove(): verifier("unlink"); show(ra_user="", code="", code_until=0)

def delete_account(password):
    s = session()
    if not s: raise Refused("err_session")
    d = begin(identity("signInWithPassword", email=s["mail"], password=password, returnSecureToken=True))   # a fresh sign-in proves it is the owner
    verifier("forget")
    for p in ("profiles", "users"): doc(f"{p}/{d['uid']}", method="DELETE")
    identity("delete", idToken=d["id"]); forget_session()

def linked_people(ids):
    """RetroAchievements ULIDs -> (frieNDS name, avatar code). Cached for six hours to stay inside the free quota."""
    if not server() or not session(): return {}
    cache = {r[0]: r for r in read("people.tsv") if len(r) > 3}; out = {}
    for i in dict.fromkeys(x for x in ids if re.fullmatch(r"[0-9A-Z]{26}", x)):
        r = cache.get(i)
        if not r or time.time() - num(r[3]) > 6 * 3600:
            try:
                l = doc(f"links/{i}"); p = (doc(f"profiles/{l['uid']}") if l and re.fullmatch(r"\w+", l.get("uid", "")) else None) or {}
                r = cache[i] = [i, p.get("name", ""), p.get("avatar", ""), int(time.time())]
            except (Offline, Refused) as e: log("friend lookup:", e)
        if r: out[i] = (r[1], r[2])
    write("people.tsv", cache.values()); return out

def check_session():
    """The account may have been deleted, or its link removed or moved, on another device."""
    if not server() or not session(): return True
    cloud_job(pull); return bool(session())

def cloud_job(f, *a):
    if not server(): return
    k = open(f"{DATA}/.cloud.lock", "w"); fcntl.flock(k, fcntl.LOCK_EX); status(busy=True, error="")
    try: f(*a)
    except Refused as e: log(f.__name__, "refused:", e); status(error=str(e))
    except Offline as e: log(f.__name__, "offline:", e); status(error="err_offline")
    except Exception as e: log(f.__name__, "failed:", repr(e)); status(error="err_server")
    finally: status(busy=False)


# ---------------------------------------------------------------- artwork and game info
N = "Nintendo - "; S = "Sega - "
SYSTEMS = {  # EmulationStation name: libretro names (thumbnails and metadata)
    "nds": [N + "Nintendo DS"], "3dsnative": [N + "Nintendo 3DS"], "ndsiware": [N + "Nintendo DSi"], "gba": [N + "Game Boy Advance"], "gbc": [N + "Game Boy Color", N + "Game Boy"], "gb": [N + "Game Boy", N + "Game Boy Color"], "gbh": [N + "Game Boy Color", N + "Game Boy"], "gbah": [N + "Game Boy Advance"],
    "snes": [N + "Super Nintendo Entertainment System"], "sfc": [N + "Super Nintendo Entertainment System"], "snesh": [N + "Super Nintendo Entertainment System"], "nes": [N + "Nintendo Entertainment System"], "famicom": [N + "Nintendo Entertainment System"], "nesh": [N + "Nintendo Entertainment System"], "fds": [N + "Family Computer Disk System"],
    "n64": [N + "Nintendo 64"], "n64dd": [N + "Nintendo 64DD"], "gamecube": [N + "GameCube"], "wii": [N + "Wii"], "3ds": [N + "Nintendo 3DS"], "virtualboy": [N + "Virtual Boy"], "pokemini": [N + "Pokemon Mini"], "satellaview": [N + "Satellaview"], "sufami": [N + "Sufami Turbo"],
    "genesis": [S + "Mega Drive - Genesis"], "megadrive": [S + "Mega Drive - Genesis"], "megadrive-japan": [S + "Mega Drive - Genesis"], "genh": [S + "Mega Drive - Genesis"], "segacd": [S + "Mega-CD - Sega CD"], "megacd": [S + "Mega-CD - Sega CD"], "sega32x": [S + "32X"], "mastersystem": [S + "Master System - Mark III"], "gamegear": [S + "Game Gear"], "ggh": [S + "Game Gear"], "sg-1000": [S + "SG-1000"], "dreamcast": [S + "Dreamcast"], "saturn": [S + "Saturn"], "naomi": [S + "Naomi"],
    "psx": ["Sony - PlayStation"], "ps2": ["Sony - PlayStation 2"], "psp": ["Sony - PlayStation Portable", "Sony - PlayStation Portable (PSN)"], "pspminis": ["Sony - PlayStation Portable (PSN)"], "psvita": ["Sony - PlayStation Vita"],
    "pcengine": ["NEC - PC Engine - TurboGrafx 16"], "tg16": ["NEC - PC Engine - TurboGrafx 16"], "pcenginecd": ["NEC - PC Engine CD - TurboGrafx-CD"], "tg16cd": ["NEC - PC Engine CD - TurboGrafx-CD"], "sgfx": ["NEC - PC Engine SuperGrafx"], "pcfx": ["NEC - PC-FX"], "pc-98": ["NEC - PC-98"],
    "ngp": ["SNK - Neo Geo Pocket"], "ngpc": ["SNK - Neo Geo Pocket Color", "SNK - Neo Geo Pocket"], "neocd": ["SNK - Neo Geo CD"], "wonderswan": ["Bandai - WonderSwan"], "wonderswancolor": ["Bandai - WonderSwan Color", "Bandai - WonderSwan"],
    "atari2600": ["Atari - 2600"], "atari5200": ["Atari - 5200"], "atari7800": ["Atari - 7800"], "atarilynx": ["Atari - Lynx"], "atarijaguar": ["Atari - Jaguar"], "atarist": ["Atari - ST"], "atari800": ["Atari - 8-bit Family"], "coleco": ["Coleco - ColecoVision"], "intellivision": ["Mattel - Intellivision"], "vectrex": ["GCE - Vectrex"], "odyssey": ["Magnavox - Odyssey2"], "channelf": ["Fairchild - Channel F"], "supervision": ["Watara - Supervision"], "arduboy": ["Arduboy Inc - Arduboy"],
    "msx": ["Microsoft - MSX"], "msx2": ["Microsoft - MSX2"], "c64": ["Commodore - 64"], "vic20": ["Commodore - VIC-20"], "amiga": ["Commodore - Amiga"], "amigacd32": ["Commodore - CD32"], "zxspectrum": ["Sinclair - ZX Spectrum +3"], "x68000": ["Sharp - X68000"], "x1": ["Sharp - X1"], "3do": ["The 3DO Company - 3DO"], "xbox": ["Microsoft - Xbox"],
    "arcade": ["MAME", "FBNeo - Arcade Games"], "mame": ["MAME", "FBNeo - Arcade Games"], "fbn": ["FBNeo - Arcade Games", "MAME"], "fbneo": ["FBNeo - Arcade Games", "MAME"], "neogeo": ["SNK - Neo Geo", "FBNeo - Arcade Games", "MAME"], "cps1": ["FBNeo - Arcade Games", "MAME"], "cps2": ["FBNeo - Arcade Games", "MAME"], "cps3": ["FBNeo - Arcade Games", "MAME"],
}
REDUMP = {"Sony - PlayStation", "Sony - PlayStation 2", S + "Dreamcast", S + "Saturn", S + "Mega-CD - Sega CD", S + "Naomi", N + "GameCube", N + "Wii", "NEC - PC Engine CD - TurboGrafx-CD", "NEC - PC-FX", "NEC - PC-98", "SNK - Neo Geo CD", "Commodore - CD32", "The 3DO Company - 3DO", "Microsoft - Xbox"}
SKIP_EXT = {".txt", ".xml", ".png", ".jpg", ".jpeg", ".mp4", ".srm", ".sav", ".state", ".cfg", ".dsv", ".bak", ".db", ".old", ".pdf", ".rtc", ".auto", ".opt", ".json"}

def cached(url, name, days=30):
    p = f"{DATA}/index/{name}"
    if os.path.exists(p) and time.time() - os.path.getmtime(p) < days * 86400: return open(p, encoding="utf-8", errors="replace").read()
    b = get(url, 120)
    if b:
        os.makedirs(f"{DATA}/index", exist_ok=True)
        with open(p + ".new", "wb") as f: f.write(b)
        os.replace(p + ".new", p)
    return (b or b"").decode("utf-8", "replace")

def norm(s):
    """'The Legend of Zelda - A Link to the Past (USA) [!].sfc' and 'Legend of Zelda, The - A Link...' meet in the same key"""
    s = re.sub(r"[\(\[].*?[\)\]]", " ", s); s = re.sub(r"^(.*?), (the|a|an|le|la|les|der|die|das|el|los)\b", r"\2 \1", s, flags=re.I)
    s = unicodedata.normalize("NFKD", s.replace("&", " and ").replace("_", " ")).encode("ascii", "ignore").decode().lower()
    s = re.sub(r"^\s*(the|a|an|le|la|les|der|die|das|el|los)\s+", "", s); s = re.sub(r"\b(v|rev)\s?\d+(\.\d+)*\b", " ", s)
    for a, b in ((" iii ", " 3 "), (" ii ", " 2 "), (" iv ", " 4 "), (" vi ", " 6 "), (" vii ", " 7 "), (" viii ", " 8 ")): s = (" " + re.sub(r"[^a-z0-9]+", " ", s) + " ").replace(a, b)
    return re.sub(r"[^a-z0-9]+", "", s)

tags = lambda s: {t.strip().lower() for g in re.findall(r"\(([^)]*)\)", s) for t in g.split(",")}
ALIAS = {"u": "usa", "e": "europe", "j": "japan", "w": "world", "us": "usa", "eu": "europe", "jp": "japan", "eur": "europe"}
BAD = ("beta", "proto", "demo", "sample", "pirate", "aftermarket", "unl", "kiosk")

def best(names, rom, lang):
    """Among same-title releases prefer the region in the file name, then the one that suits the language."""
    want = {ALIAS.get(t, t) for t in tags(rom)}; order = ["usa", "world", "europe", "japan"] if lang == "en" else ["europe", "world", "usa", "japan"]
    def score(n):
        t = tags(n); r = next((i for i, o in enumerate(order) if o in t), 4)
        return (-len(t & want), any(b in x for x in t - want for b in BAD), r, len(n))
    return min(names, key=score)

class Library:
    """Names, CRCs, serials and info of one platform, read from libretro-database; artwork names from the thumbnail server."""
    GAME = re.compile(r"^game \(\n(.*?)^\)", re.S | re.M)
    def __init__(s, names, lang):
        s.names, s.lang, s.title, s.crc, s.serial, s.info, s.art, s.short = names, lang, {}, {}, {}, {}, {}, {}
        s.art_failed = set()   # artwork kinds whose list could not be read this time: those games are tried again soon
        for n in names:
            if n not in ("MAME", "FBNeo - Arcade Games", "SNK - Neo Geo"):
                for g in s.GAME.findall(cached(f"{META}/{'redump' if n in REDUMP else 'no-intro'}/{urllib.parse.quote(n)}.dat", n + ".names")):
                    m = re.search(r'^\tname "(.*)"$', g, re.M)
                    if not m: continue
                    t = m[1]; s.title.setdefault(norm(t), []).append(t)
                    for c in re.findall(r"\bcrc ([0-9A-Fa-f]{8})", g): s.crc.setdefault(int(c, 16), t)
                    for c in re.findall(r'^\tserial "([^"]+)"', g, re.M): s.serial.setdefault(c, t)
                for f, k in (("genre", "genre"), ("developer", "developer"), ("publisher", "publisher"), ("releaseyear", "year"), ("maxusers", "players")):
                    for g in s.GAME.findall(cached(f"{META}/{f}/{urllib.parse.quote(n)}.dat", f"{n}.{f}")):
                        m = re.search(r'^\tcomment "(.*)"$', g, re.M); v = re.search(r'^\t(?:%s|users) "?([^"\n]+)"?$' % f, g, re.M)
                        if m and v: s.info.setdefault(m[1], {})[k] = v[1]; s.info.setdefault(norm(m[1]), {}).setdefault(k, v[1])
            if n == "FBNeo - Arcade Games":
                for g in s.GAME.findall(cached(f"{META}/fbneo-split/{urllib.parse.quote(n)}.dat", n + ".names")):
                    m, z = re.search(r'^\tname "(.*)"$', g, re.M), re.search(r"\bname \"?([a-z0-9_]+)\.zip", g)
                    if not m or not z: continue
                    s.short.setdefault(z[1], m[1]); i = s.info.setdefault(m[1], {})
                    for k, t in (("year", "releaseyear"), ("publisher", "publisher")):
                        v = re.search(r'^\t%s "?([^"\n]+)"?$' % t, g, re.M)
                        if v: i.setdefault(k, v[1])
            for kind in ("Named_Boxarts", "Named_Snaps"):
                if DEAD_HOSTS.get(THUMBS, 0) >= 3: s.art_failed.add(kind); continue   # pictures then come by exact name only
                try: page = cached(f"{THUMBS}/{urllib.parse.quote(n)}/{kind}/", f"{n}.{kind}")
                except (Offline, BadKey) as e:
                    log("artwork list not available:", n, kind, e); s.art_failed.add(kind); DEAD_HOSTS[THUMBS] = 3; continue
                found = re.findall(r'href="(?:\./)?([^"?/]+\.png)"', page)
                if not found and "Index of" not in page:
                    log("artwork list unreadable:", n, kind, len(page)); s.art_failed.add(kind)
                    try: os.unlink(f"{DATA}/index/{n}.{kind}")
                    except OSError: pass
                for h in found:
                    t = html.unescape(urllib.parse.unquote(h))[:-4]; s.art.setdefault(kind, {}).setdefault(norm(t), []).append((t, n))
                log(f"artwork list {n} {kind}: {len(found)} pictures")
    def find(s, path, rom):
        stem = os.path.splitext(rom)[0]
        try:
            if s.names[0] in (N + "Nintendo DS", N + "Nintendo DSi"):
                with (zipfile.ZipFile(path) if path.lower().endswith(".zip") else open(path, "rb")) as f:
                    b = f.open(next(i for i in f.infolist() if i.filename.lower().endswith((".nds", ".dsi")))).read(16) if isinstance(f, zipfile.ZipFile) else f.read(16)
                c = b[12:16].decode("ascii", "replace")
                if c in s.serial and c != "####": return s.serial[c]
            elif s.crc:
                if path.lower().endswith(".zip"): cs = [i.CRC for i in zipfile.ZipFile(path).infolist()]
                elif os.path.getsize(path) <= 48 << 20:
                    b = open(path, "rb").read(); cs = [zlib.crc32(b)] + ([zlib.crc32(b[16:])] if b[:4] == b"NES\x1a" else [zlib.crc32(b[512:])] if len(b) % 1024 == 512 else [])
                else: cs = []
                for c in cs:
                    if c in s.crc: return s.crc[c]
        except (OSError, zipfile.BadZipFile, StopIteration, RuntimeError, NotImplementedError): pass
        k = norm(stem); return best(s.title[k], stem, s.lang) if k in s.title else None
    def picture(s, kind, title):
        """The picture from the thumbnail server's list, else by the exact libretro name; each from the thumbnail server,
        then from its GitHub copy (some networks block or throttle the thumbnail server)."""
        want = []
        l = s.art.get(kind, {}).get(norm(title))
        if l:
            t = best([x[0] for x in l], title, s.lang); want.append((t, next(x[1] for x in l if x[0] == t)))
        for n in s.names: want.append((re.sub(r'[&*/:`<>?\\|"]', "_", title), n))   # libretro file names replace these
        for t, n in dict.fromkeys(want):
            for host, url in ((THUMBS, f"{THUMBS}/{urllib.parse.quote(n)}/{kind}/{urllib.parse.quote(t)}.png"),
                              (GH_THUMBS, f"{GH_THUMBS}/{urllib.parse.quote(n.replace(' ', '_'))}/master/{kind}/{urllib.parse.quote(t)}.png")):
                if DEAD_HOSTS.get(host, 0) >= 3: continue
                try: b = get(url, 40)
                except (BadKey, Offline) as e:
                    DEAD_HOSTS[host] = DEAD_HOSTS.get(host, 0) + 1
                    if DEAD_HOSTS[host] == 3: log("artwork host skipped for this run:", host, e)
                    continue
                if b and b[:4] == b"\x89PNG": return b
        return None

DEAD_HOSTS = {}   # artwork hosts that failed again and again during this run

def describe(title, lang):
    """First paragraph from Wikipedia, only when the article clearly is about this video game."""
    plain = re.sub(r"\s*[\(\[].*", "", title); plain = re.sub(r"^(.*?), (The|A|An)\b", r"\2 \1", plain)
    for t in dict.fromkeys((plain.replace(" - ", ": ", 1), plain.replace(" - ", " "), plain + " (video game)")):
        b = get((WIKI % "en") + "/api/rest_v1/page/summary/" + urllib.parse.quote(t.replace(" ", "_"), safe=""), 15)
        j = json.loads(b) if b else {}
        about = (j.get("description") or "") + " " + (j.get("extract") or "")[:300]
        if j.get("type") != "standard" or not re.search(r"\bvideo ?game|\b(role-playing|platform|puzzle|racing|fighting|action|strategy|adventure) game", about, re.I): continue
        found = norm(j.get("title", "")); k = norm(plain)
        if found != k: continue
        text = j["extract"]
        if lang != "en":
            q = get((WIKI % "en") + "/w/api.php?" + urllib.parse.urlencode(dict(action="query", prop="langlinks", lllang=lang, titles=j["title"], redirects=1, format="json")), 15)
            for p in (json.loads(q) if q else {}).get("query", {}).get("pages", {}).values():
                for l in p.get("langlinks", []):
                    b = get((WIKI % lang) + "/api/rest_v1/page/summary/" + urllib.parse.quote(l["*"].replace(" ", "_"), safe=""), 15); x = json.loads(b) if b else {}
                    if len(x.get("extract") or "") > 60: text = x["extract"]
        return re.sub(r"\s+", " ", text).strip() + " (Wikipedia)"
    return None

def push(system, games):
    """Hands the new info to the running EmulationStation, which updates the screen and its own gamelist.xml."""
    root = ET.Element("gameList")
    for g in games:
        e = ET.SubElement(root, "game")
        for k, v in g.items(): ET.SubElement(e, k).text = v
    try: urllib.request.urlopen(urllib.request.Request(f"{ES_API}/addgames/{system}", ET.tostring(root, encoding="utf-8"), {"Content-Type": "application/xml"}), timeout=30).read(); return True
    except (urllib.error.URLError, OSError) as e: log("EmulationStation did not take the update:", e); return False

def language():
    try: return re.search(r"^system\.language=(\w\w)", open(SYSTEM_CFG, encoding="utf-8").read(), re.M)[1]
    except (OSError, TypeError): return "en"

def systems():
    out = []
    try: out = [(s.findtext("name"), s.findtext("path"), set((s.findtext("extension") or "").lower().split())) for s in ET.parse(f"{ES_CFG}/es_systems_frieNDS.cfg").getroot()]
    except (OSError, ET.ParseError): pass
    for p in (f"{ES_CFG}/es_systems.cfg", "/etc/emulationstation/es_systems.cfg", "/usr/config/emulationstation/es_systems.cfg"):
        try: return [(s.findtext("name"), s.findtext("path"), set((s.findtext("extension") or "").lower().split())) for s in ET.parse(p).getroot()] + out
        except (OSError, ET.ParseError): continue
    return out

def roms(path, exts):
    for d, sub, files in os.walk(path):
        sub[:] = sorted(x for x in sub if not x.startswith(".") and x.lower() not in ("images", "videos", "media", "manuals", "bios", "saves", "savestates"))[: 200 if d.count("/") - path.count("/") < 2 else 0]
        for f in sorted(files):
            e = os.path.splitext(f)[1].lower()
            if not f.startswith(".") and e in exts and e not in SKIP_EXT: yield os.path.join(d, f)

def playing(): return os.path.exists("/tmp/frieNDS-playing")

def scrape(force=False):
    lang, total, done, found = language(), 0, 0, 0
    try: state = json.load(open(f"{DATA}/scraped.json"))
    except (OSError, ValueError): state = {}
    todo = []
    for name, path, exts in systems():
        if name not in SYSTEMS or not path or not os.path.isdir(path): continue
        have = {}
        try:
            for g in ET.parse(f"{path}/gamelist.xml").getroot().iter("game"): have[os.path.normpath(os.path.join(path, g.findtext("path") or ""))] = g
        except (OSError, ET.ParseError): pass
        l = []
        for r in roms(path, exts):
            g = have.get(r); t = lambda k: (g.findtext(k) or "") if g is not None else ""
            ok = lambda k: bool(t(k)) and os.path.exists(os.path.join(path, t(k)))
            need = {k for k, v in (("image", ok("image")), ("thumbnail", ok("thumbnail")), ("desc", t("desc")), ("genre", t("genre")), ("developer", t("developer")), ("publisher", t("publisher")), ("releasedate", t("releasedate")), ("players", t("players"))) if not v}
            wait = (3 if need & {"image", "thumbnail"} else 45) * 86400   # missing pictures are looked for again after 3 days
            if need & {"image", "thumbnail", "desc", "genre"} and (force or time.time() - state.get(r, 0) > wait): l.append((r, need, t("name")))
        if l: todo.append((name, path, l)); total += len(l)
    try:
        for name, path, l in todo:
            status(scrape=f"{done}/{total}"); lib = Library(SYSTEMS[name], lang); batch = []
            for rom, need, shown in l:
                while playing(): time.sleep(5)   # never compete with a running game
                stem = os.path.splitext(os.path.basename(rom))[0]; title = lib.find(rom, os.path.basename(rom))
                title = title or lib.short.get(stem) or shown or stem; g = {"path": "./" + os.path.relpath(rom, path)}; info = lib.info.get(title) or lib.info.get(norm(title)) or {}
                sub = os.path.dirname(os.path.relpath(rom, path)); base = os.path.join("images", sub, stem) if sub else f"images/{stem}"
                for kind, key, suffix in (("Named_Snaps", "image", "image"), ("Named_Boxarts", "thumbnail", "thumb")):
                    if key not in need: continue
                    p = f"{path}/{base}-{suffix}.png"
                    if not os.path.exists(p):
                        b = lib.picture(kind, title)
                        if not b: continue
                        os.makedirs(os.path.dirname(p), exist_ok=True)
                        with open(p + ".new", "wb") as f: f.write(b)
                        os.replace(p + ".new", p)
                    g[key] = f"./{base}-{suffix}.png"
                for k in ("genre", "developer", "publisher"):
                    if k in need and info.get(k): g[k] = info[k]
                if "releasedate" in need and info.get("year"): g["releasedate"] = info["year"][:4] + "0101T000000"
                if "players" in need and info.get("players"): g["players"] = info["players"] if info["players"] == "1" else "1-" + info["players"]
                if "desc" in need:
                    try:
                        d = describe(title, lang)
                        if d: g["desc"] = d
                    except (BadKey, Offline, ValueError, KeyError): pass
                if len(g) > 1:
                    found += 1
                    if not shown or shown == stem: g["name"] = re.sub(r"\s*[\(\[].*", "", title) or stem
                    batch.append(g)
                done += 1
                missing = {{"image": "Named_Snaps", "thumbnail": "Named_Boxarts"}[k] for k in ("image", "thumbnail") if k in need and k not in g}
                if not missing & lib.art_failed: state[rom] = int(time.time())   # a failed artwork list is no reason to wait
                if len(batch) >= 8: push(name, batch); batch = []
                if done % 4 == 0: status(scrape=f"{done}/{total}")
            if batch: push(name, batch)
        status(scrape=f"{done}/{total}" if total else "0")
    except (Offline, BadKey) as e: log("scrape stopped:", e); status(scrape=f"{done}/{total} (offline)")
    finally:
        with open(f"{DATA}/scraped.json.new", "w") as f: json.dump(state, f)
        os.replace(f"{DATA}/scraped.json.new", f"{DATA}/scraped.json"); log(f"scrape: {found} of {done} games updated")


# ---------------------------------------------------------------- play time recorded before frieNDS was installed
def import_playtime():
    if os.path.exists(f"{DATA}/.playtime-imported"): return
    rows = {r[0]: r for r in read("playtime.tsv")}
    for name, path, _ in systems():
        try: games = ET.parse(f"{path}/gamelist.xml").getroot().iter("game")
        except (OSError, ET.ParseError, TypeError): continue
        for g in games:
            s = num(g.findtext("gametime")); p = os.path.normpath(os.path.join(path, g.findtext("path") or ""))
            if s < 10: continue
            m = re.match(r"(\d{4})(\d\d)(\d\d)T(\d\d)(\d\d)(\d\d)", g.findtext("lastplayed") or ""); t = int(time.mktime((*map(int, m.groups()), 0, 0, -1))) if m and int(m[1]) > 1970 else 0
            o = rows.get(p); rows[p] = [p, name, g.findtext("name") or os.path.basename(p), s + num(o[3] if o else 0), num(g.findtext("playcount")) + num(o[4] if o else 0), max(t, num(o[5]) if o else 0)]
    write("playtime.tsv", rows.values()); open(f"{DATA}/.playtime-imported", "w").close()


# ---------------------------------------------------------------- key/value files for the UI (update.tsv, apps.tsv)
def kv(name): return {r[0]: r[1] for r in read(name) if len(r) > 1}

def kv_set(name, **values):
    with open(f"{DATA}/.{name}.lock", "w") as k:
        fcntl.flock(k, fcntl.LOCK_EX)
        d = kv(name); d.update({a: str(b) for a, b in values.items()}); write(name, d.items())

def text(key, **fmt):
    """A text from the theme's language files (the same ones the UI uses)."""
    for code in (language(), "en"):
        try:
            for l in open(f"{THEME}/lang/{code}.txt", encoding="utf-8"):
                if l.startswith(key + "="): return l.split("=", 1)[1].rstrip("\n").format(**fmt)
        except OSError: pass
    return key

def es_notify(msg):
    try: urllib.request.urlopen(urllib.request.Request(f"{ES_API}/notify", msg.encode(), {"Content-Type": "text/plain"}), timeout=5).read()
    except (OSError, urllib.error.URLError): pass

def download(url, path, key, name, size=0):
    """Streams a file to disk and reports progress (0-100) in <name>.tsv under <key>."""
    req = urllib.request.Request(url, headers=AGENT); done, last = 0, -1
    try:
        with urllib.request.urlopen(req, timeout=60) as r, open(path + ".part", "wb") as f:
            size = size or int(r.headers.get("Content-Length") or 0)
            while True:
                b = r.read(1 << 16)
                if not b: break
                f.write(b); done += len(b)
                pct = done * 100 // size if size else 0
                if pct != last: kv_set(name, **{key: pct}); last = pct
    except (urllib.error.URLError, OSError) as e: raise Offline(str(e))
    os.replace(path + ".part", path)

def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""): h.update(b)
    return h.hexdigest()


# ---------------------------------------------------------------- updates
# A release on GitHub carries frieNDS-X.Y.zip, latest.json (version, file name, SHA-256) and latest.json.sig: an Ed25519
# signature made with the author's private key. The device only trusts a latest.json that matches the public key in
# update.conf, and only installs a zip whose SHA-256 matches it.
def vtuple(v): return tuple(int(x) for x in re.findall(r"\d+", str(v))[:4]) or (0,)

def installed_version():
    try: return open(f"{THEME}/version.txt").read().strip()
    except OSError: return "0"

def update_conf():
    for f in (f"{THEME}/device/update.conf", f"{HOME}/update.conf"):
        try: return dict(l.strip().split("=", 1) for l in open(f) if "=" in l and not l.startswith("#"))
        except OSError: pass
    return {}

def update_check(notify=False):
    """Returns (manifest, base URL) when a newer signed release exists, else None. Writes update.tsv for the UI."""
    c = update_conf(); repo, pub = c.get("repo", "").strip(), c.get("pubkey", "").strip()
    cur = installed_version()
    if not re.fullmatch(r"[\w.-]+/[\w.-]+", repo) or "GH_USER" in repo or not re.fullmatch(r"[0-9a-f]{64}", pub):
        kv_set("update.tsv", state="off", current=cur); return None
    base = os.environ.get("FRIENDS_RELEASES", f"https://github.com/{repo}/releases/latest/download")
    kv_set("update.tsv", state="checking", current=cur)
    try: man, sig = get(f"{base}/latest.json"), get(f"{base}/latest.json.sig")
    except (Offline, BadKey): kv_set("update.tsv", state="offline"); return None
    if not man or not sig: kv_set("update.tsv", state="current", checked=int(time.time())); return None
    try: ok = ed25519.verify(bytes.fromhex(pub), man, bytes.fromhex(sig.decode().strip()))
    except ValueError: ok = False
    if not ok:
        log("update: latest.json has a wrong signature, ignored"); kv_set("update.tsv", state="bad"); return None
    m = json.loads(man)
    if not re.fullmatch(r"frieNDS-[\w.]+\.zip", m.get("zip", "")) or not re.fullmatch(r"[0-9a-f]{64}", m.get("sha256", "")):
        kv_set("update.tsv", state="bad"); return None
    newer = vtuple(m.get("version")) > vtuple(cur)
    notes = m.get("notes", {}); notes = notes.get(language()) or notes.get("en", "") if isinstance(notes, dict) else str(notes)
    kv_set("update.tsv", state="available" if newer else "current", version=m.get("version", ""), current=cur,
           checked=int(time.time()), notes=notes, size=m.get("size", 0))
    if newer and notify and kv("update.tsv").get("notified") != m["version"]:
        es_notify(text("upd_notify", v=m["version"])); kv_set("update.tsv", notified=m["version"])
    return (m, base) if newer else None

def safe_name(n):
    return not (n.startswith("/") or "\\" in n or ".." in n.split("/"))

def update_apply():
    k = single("update")
    if not k: return
    found = update_check()
    if not found: return
    m, base = found
    tmp = f"{HOME}/update"; os.makedirs(tmp, exist_ok=True); z = f"{tmp}/{m['zip']}"
    try:
        kv_set("update.tsv", state="downloading", progress=0)
        download(f"{base}/{m['zip']}", z, "progress", "update.tsv", int(m.get("size") or 0))
        if sha256(z) != m["sha256"]:
            log("update: SHA-256 does not match, removed"); os.remove(z); kv_set("update.tsv", state="bad"); return
        kv_set("update.tsv", state="installing")
        parent = os.path.dirname(THEME.rstrip("/")); new = f"{parent}/.frieNDS-new"
        shutil.rmtree(new, ignore_errors=True)
        with zipfile.ZipFile(z) as f:
            names = [n for n in f.namelist() if n.startswith(("themes/frieNDS/", "ports/"))]
            if "themes/frieNDS/theme.xml" not in names or not all(safe_name(n) for n in names): raise ValueError("unexpected zip")
            f.extractall(new, names)
            for i in f.infolist():                          # zipfile drops the Unix permissions
                if i.filename in names and i.external_attr >> 16 & 0o111: os.chmod(f"{new}/{i.filename}", 0o755)
        # a server.conf the owner filled in on this device survives the update
        def filled(f):
            try: return bool(re.search(r"^api_key=\S", open(f).read(), re.M))
            except OSError: return False
        old_conf, new_conf = f"{THEME}/device/server.conf", f"{new}/themes/frieNDS/device/server.conf"
        if filled(old_conf) and not filled(new_conf): shutil.copy2(old_conf, new_conf)
        prev = f"{HOME}/previous-theme"; shutil.rmtree(prev, ignore_errors=True)
        shutil.move(THEME, prev)
        try: os.rename(f"{new}/themes/frieNDS", THEME)
        except OSError: shutil.move(prev, THEME); raise
        # the zip's Ports entry is only for first installs: an installed frieNDS keeps it hidden
        shutil.copy2(f"{new}/ports/frieNDS.sh", f"{HOME}/ports-entry.sh") if os.path.exists(f"{new}/ports/frieNDS.sh") else None
        shutil.rmtree(new, ignore_errors=True); os.remove(z)
        # --force: this device already runs frieNDS, so the model check of a first install does not apply
        r = subprocess.run(["bash", f"{THEME}/device/install.sh", "--force", "--no-reboot"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        log("update: install.sh", r.returncode, r.stdout[-400:])
        if r.returncode != 0:                                 # put the working version back
            broken = f"{HOME}/broken-theme"; shutil.rmtree(broken, ignore_errors=True)
            shutil.move(THEME, broken); shutil.move(prev, THEME)
            subprocess.run(["bash", f"{THEME}/device/install.sh", "--force", "--no-reboot"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            kv_set("update.tsv", state="failed", progress=""); return
        kv_set("update.tsv", state="done", current=installed_version(), progress="")
        subprocess.run(["sh", f"{HOME}/restart-ui.sh"])
    except Offline: kv_set("update.tsv", state="offline", progress="")
    except (OSError, ValueError, zipfile.BadZipFile) as e:
        log("update failed:", e); kv_set("update.tsv", state="failed", progress="")

def update_rollback():
    prev = f"{HOME}/previous-theme"
    if not os.path.isfile(f"{prev}/theme.xml"): print("no previous version"); return 1
    broken = f"{HOME}/broken-theme"; shutil.rmtree(broken, ignore_errors=True)
    shutil.move(THEME, broken); shutil.move(prev, THEME)
    subprocess.run(["bash", f"{THEME}/device/install.sh", "--force", "--no-reboot"]); subprocess.run(["sh", f"{HOME}/restart-ui.sh"])
    return 0


# ---------------------------------------------------------------- apps: Chromium inside a small Alpine Linux folder
# ROCKNIX has no web browser. Alpine's Chromium (the same one postmarketOS phones use with touch) runs from its own
# folder through chroot, so nothing in the system changes and removing the folder removes it completely.
ALPINE_PKGS = "chromium wvkbd font-noto font-noto-emoji mesa-dri-gallium mesa-egl mesa-gbm su-exec libpulse"

def mounts_under(root):
    root = os.path.realpath(root)
    try: return [l.split()[1] for l in open("/proc/mounts") if l.split()[1] == root or l.split()[1].startswith(root + "/")]
    except OSError: return []

def unmount_all(root):
    for m in sorted(mounts_under(root), key=len, reverse=True): subprocess.run(["umount", "-l", m])
    return not mounts_under(root)

def app_install(name):
    if name != "chromium": return 2
    k = single("apps")
    if not k: return
    arch = os.environ.get("FRIENDS_ALPINE_ARCH") or {"aarch64": "aarch64", "x86_64": "x86_64"}.get(platform.machine(), "")
    root, tmp = f"{APPS}/alpine", f"{APPS}/download"
    os.makedirs(tmp, exist_ok=True)
    st = os.statvfs(APPS)
    if st.f_bavail * st.f_frsize < 1600 << 20: kv_set("apps.tsv", chromium="nospace"); return
    try:
        kv_set("apps.tsv", chromium="downloading", chromium_progress=0)
        y = get(f"{ALPINE}/latest-stable/releases/{arch}/latest-releases.yaml")
        if not y: raise Offline("no release list")
        rel = None
        for block in y.decode().split("\n-"):
            f = dict(re.findall(r"^\s*(\w+):\s*(.+?)\s*$", block, re.M))
            if f.get("flavor") == "alpine-minirootfs": rel = f; break
        if not rel or not re.fullmatch(r"[\w.-]+\.tar\.gz", rel.get("file", "")): raise Offline("no minirootfs")
        tgz = f"{tmp}/{rel['file']}"
        download(f"{ALPINE}/latest-stable/releases/{arch}/{rel['file']}", tgz, "chromium_progress", "apps.tsv")
        if sha256(tgz) != rel.get("sha256"): os.remove(tgz); kv_set("apps.tsv", chromium="failed"); log("apps: minirootfs checksum"); return
        if not unmount_all(root): kv_set("apps.tsv", chromium="failed"); return
        shutil.rmtree(root, ignore_errors=True); os.makedirs(root)
        subprocess.run(["tar", "-xzf", tgz, "-C", root], check=True); os.remove(tgz)
        branch = "v" + ".".join(rel.get("version", "").split(".")[:2])
        with open(f"{root}/etc/apk/repositories", "w") as f: f.write(f"{ALPINE}/{branch}/main\n{ALPINE}/{branch}/community\n")
        for d in ("etc", "dev", "proc", "sys", "run", "home", "tmp"):   # a link here would point at the real system
            if os.path.islink(f"{root}/{d}"): raise OSError(f"unexpected link {d}")
        if os.path.lexists(f"{root}/etc/resolv.conf"): os.remove(f"{root}/etc/resolv.conf")
        shutil.copy2("/etc/resolv.conf", f"{root}/etc/resolv.conf")
        kv_set("apps.tsv", chromium="installing", chromium_progress=0)
        binds = ["/dev", "/proc"]
        try:
            for b in binds: os.makedirs(root + b, exist_ok=True); subprocess.run(["mount", "-o", "bind", b, root + b], check=True)
            subprocess.run(["chroot", root, "/sbin/apk", "update"], check=True, stdout=subprocess.DEVNULL)
            p = subprocess.Popen(["chroot", root, "/sbin/apk", "add", "--no-progress"] + ALPINE_PKGS.split(), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            for l in p.stdout:
                m = re.match(r"\((\d+)/(\d+)\)", l)
                if m: kv_set("apps.tsv", chromium_progress=int(m.group(1)) * 100 // int(m.group(2)))
            if p.wait(): raise OSError("apk add failed")
            subprocess.run(["chroot", root, "/usr/sbin/adduser", "-D", "-u", "1000", "friends"], stdout=subprocess.DEVNULL)
            subprocess.run(["chroot", root, "/usr/sbin/addgroup", "friends", "video"], stdout=subprocess.DEVNULL)
        finally:
            unmount_all(root)
        with open(os.devnull, "w") as quiet, contextlib.redirect_stdout(quiet): utilities()   # Chromium joins the Utilities menu
        try: urllib.request.urlopen(f"{ES_API}/reloadgames", timeout=10).read()
        except (OSError, urllib.error.URLError): pass
        kv_set("apps.tsv", chromium="installed", chromium_progress="")
    except Offline: kv_set("apps.tsv", chromium="offline", chromium_progress="")
    except (OSError, subprocess.CalledProcessError) as e:
        log("apps: install failed:", e); kv_set("apps.tsv", chromium="failed", chromium_progress="")

def app_remove(name):
    if name != "chromium": return 2
    root = f"{APPS}/alpine"
    for pid in filter(str.isdigit, os.listdir("/proc")):          # still open: leave it alone
        try:
            if os.readlink(f"/proc/{pid}/root") == os.path.realpath(root): kv_set("apps.tsv", chromium="running"); return
        except OSError: pass
    if not unmount_all(root): kv_set("apps.tsv", chromium="failed"); return   # never delete through a mounted /dev or /proc
    shutil.rmtree(root, ignore_errors=True); shutil.rmtree(f"{APPS}/download", ignore_errors=True)
    for p in (f"{PORTS}/Chromium.sh", f"{UTIL}/Chromium.sh"):
        try: os.remove(p)
        except OSError: pass
    with open(os.devnull, "w") as quiet, contextlib.redirect_stdout(quiet): utilities()
    try: urllib.request.urlopen(f"{ES_API}/reloadgames", timeout=10).read()
    except (OSError, urllib.error.URLError): pass
    kv_set("apps.tsv", chromium="none", chromium_progress="")


# ---------------------------------------------------------------- 3DS menu for Pocket Native games in Ports
THREE_DS = os.environ.get("FRIENDS_3DS", "/storage/roms/frieNDS/3ds")
IS_3DS = re.compile(rb"pocket[ _-]?native|pocketnative|azahar|lime3ds|citra|borked3ds|\.3ds\b|\.cci\b|\.cia\b", re.I)

# ---------------------------------------------------------------- play time without sleep
# EmulationStation adds the wall-clock time of a game to its "gametime" (shown on the top screen), so time asleep counts
# too. Before a game its value is noted; after it, it is set to that plus the time actually played, which is also what
# the Account screen counts.
GAMETIME = "/tmp/frieNDS-gametime.json"
def es_game_url(system, rom): return f"{ES_API}/systems/{urllib.parse.quote(system)}/games/{hashlib.md5(rom.encode()).hexdigest()}"

def gametime_before():
    rom, system = (sys.stdin.read().split("\n") + ["", ""])[:2]
    if not rom or not system: return 0
    try: before = int(json.loads(get(es_game_url(system, rom), 5) or b"{}").get("gametime") or 0)
    except (Offline, BadKey, ValueError) as e: log("gametime: not read", e); return 0
    with open(GAMETIME, "w") as f: json.dump(dict(rom=rom, system=system, before=before, at=time.time()), f)
    return 0

def gametime_after():
    rom, system, played = (sys.stdin.read().split("\n") + ["", "", "0"])[:3]
    try: saved = json.load(open(GAMETIME)); os.unlink(GAMETIME)
    except (OSError, ValueError): return 0
    if saved.get("rom") != rom or saved.get("system") != system: return 0
    time.sleep(3)   # EmulationStation writes its own value right after the game; this comes after it
    value = saved["before"] + max(0, int(played or 0))
    try: get(es_game_url(system, rom), 5, data=json.dumps({"gametime": str(value)}).encode(), head={"Content-Type": "application/json"})
    except (Offline, BadKey) as e: log("gametime: not set", e); return 0
    log("gametime:", os.path.basename(rom), value, "s (without sleep)")
    return 0

UTIL = os.environ.get("FRIENDS_UTIL", "/storage/roms/frieNDS/utilities")
def chromium_installed():
    return any(os.path.exists(f"{APPS}/alpine{b}") for b in ("/usr/bin/chromium-browser", "/usr/bin/chromium"))

def utilities():
    """The Utilities menu: frieNDS's own programs (Music, and Chromium once it is installed). Prints its <system>.
    ROCKNIX's own music player is hidden while frieNDS runs (launch.sh)."""
    os.makedirs(UTIL, exist_ok=True)
    apps = [("Music.sh", "sh /storage/.config/frieNDS/music.sh", "app_music", "music")]
    if chromium_installed(): apps.append(("Chromium.sh", "bash /storage/.config/frieNDS/chromium.sh", "app_browser", "browser"))
    keep = {a[0] for a in apps}
    for f in os.listdir(UTIL):
        if f.endswith(".sh") and f not in keep:
            try: os.unlink(os.path.join(UTIL, f))
            except OSError: pass
    try: os.unlink(f"{PORTS}/Chromium.sh")   # it lived in Ports before 0.3
    except OSError: pass
    root = ET.Element("gameList")
    for f, cmd, key, pic in apps:
        body = f'#!/bin/bash\n# frieNDS app\nexec {cmd} "$@"\n'
        p = os.path.join(UTIL, f)
        try: same = open(p).read() == body
        except OSError: same = False
        if not same:
            with open(p, "w") as x: x.write(body)
            os.chmod(p, 0o755)
        g = ET.SubElement(root, "game")
        for k, v in (("path", "./" + f), ("name", text(key)), ("desc", text(key + "_desc")), ("image", f"{THEME}/assets/apps/{pic}.png"),
                     ("thumbnail", f"{THEME}/assets/apps/{pic}.png"), ("genre", text("utilities"))):
            ET.SubElement(g, k).text = v
    ET.ElementTree(root).write(f"{UTIL}/gamelist.xml.new", encoding="utf-8", xml_declaration=True)
    os.replace(f"{UTIL}/gamelist.xml.new", f"{UTIL}/gamelist.xml")
    e = lambda v: html.escape(v, quote=False)
    print(f"<system><name>utilities</name><fullname>{e(text('utilities'))}</fullname><manufacturer>frieNDS</manufacturer><release>2026</release>"
          f"<hardware>system</hardware><path>{e(UTIL)}</path><extension>.sh</extension><command>/usr/bin/bash %ROM%</command>"
          f"<platform>ignore</platform><theme>utilities</theme></system>")
    return 0

def ports_3ds(undo=False):
    """Pocket Native (and other 3DS) launchers in Ports get their own 3DS menu: a small launcher per game in
    roms/frieNDS/3ds that starts the original, and the original is hidden in Ports. Other ports stay where they are.
    Prints the EmulationStation <system> for the menu (nothing when there are no 3DS games)."""
    found = []
    if not undo:
        try: names = sorted(os.listdir(PORTS))
        except OSError: names = []
        for f in names:
            p = os.path.join(PORTS, f)
            if not f.lower().endswith(".sh") or f.startswith(".") or not os.path.isfile(p) or f in ("frieNDS.sh", "Chromium.sh"): continue
            try: head = open(p, "rb").read(65536)
            except OSError: continue
            if IS_3DS.search(head) and f != "PortMaster.sh": found.append(f)
    os.makedirs(THREE_DS, exist_ok=True)
    keep = set(found)
    for f in os.listdir(THREE_DS):   # launchers of games that are gone
        if f.endswith(".sh") and f not in keep:
            try: os.unlink(os.path.join(THREE_DS, f))
            except OSError: pass
    for f in found:
        w = os.path.join(THREE_DS, f); body = f'#!/bin/bash\n# frieNDS: starts the game from Ports\nexec bash "{PORTS}/{f}" "$@"\n'
        try:
            if open(w).read() == body: continue
        except OSError: pass
        with open(w, "w") as x: x.write(body)
        os.chmod(w, 0o755)
    # hide them in Ports (and show again what frieNDS hid before but is no longer a 3DS game); ES is not running now
    mark = f"{DATA}/hidden-ports.txt"
    try: before = set(open(mark, encoding="utf-8").read().split("\n")) - {""}
    except OSError: before = set()
    gl = f"{PORTS}/gamelist.xml"
    try: tree = ET.parse(gl); root = tree.getroot()
    except (OSError, ET.ParseError): tree, root = None, None
    if root is None and keep:
        root = ET.Element("gameList"); tree = ET.ElementTree(root)
    changed = False
    if root is not None:
        games = {os.path.basename(g.findtext("path") or ""): g for g in root.iter("game")}
        for f in keep | before:
            g = games.get(f)
            if f in keep:
                if g is None: g = ET.SubElement(root, "game"); ET.SubElement(g, "path").text = "./" + f; ET.SubElement(g, "name").text = f[:-3]
                if g.findtext("hidden") != "true":
                    h = g.find("hidden") if g.find("hidden") is not None else ET.SubElement(g, "hidden"); h.text = "true"; changed = True
            elif g is not None and g.find("hidden") is not None:
                g.remove(g.find("hidden")); changed = True
        if changed:
            tree.write(gl + ".new", encoding="utf-8", xml_declaration=True); os.replace(gl + ".new", gl)
    with open(mark, "w", encoding="utf-8") as x: x.write("\n".join(sorted(keep)) + "\n")
    if keep: log(f"3DS menu: {len(keep)} games")
    if keep and not undo:
        cmd = ""
        for c in (f"{ES_CFG}/es_systems.cfg", "/etc/emulationstation/es_systems.cfg", "/usr/config/emulationstation/es_systems.cfg"):
            try:
                for x in ET.parse(c).getroot():
                    if x.findtext("name") == "ports": cmd = x.findtext("command") or ""
            except (OSError, ET.ParseError): continue
            if cmd: break
        cmd = (cmd or "/usr/bin/bash %ROM%").replace("%SYSTEM%", "ports")   # started exactly like a port
        e = lambda v: html.escape(v, quote=False)
        print(f"<system><name>3dsnative</name><fullname>Nintendo 3DS</fullname><manufacturer>Nintendo</manufacturer><release>2011</release>"
              f"<hardware>portable</hardware><path>{e(THREE_DS)}</path><extension>.sh .SH</extension><command>{e(cmd)}</command>"
              f"<platform>ports</platform><theme>3ds</theme></system>")
    return 0

def main(a):
    os.makedirs(IMG, exist_ok=True); job = a[0] if a else ""; arg = a[1] if len(a) > 1 else ""
    if job == "boot":
        status(busy=False, error=""); import_playtime()
        time.sleep(float(os.environ.get("FRIENDS_WAIT", 20)))   # let the menu start undisturbed and Wi-Fi connect
        if os.path.exists(f"{DATA}/.push"): push_later()
        if time.time() - float(kv("update.tsv").get("checked") or 0) > 20 * 3600:
            try: update_check(notify=True)
            except Exception as e: log("update check:", e)
        k = single("account")
        if k and check_session(): ra_job(account)
        if k: k.close()
        job = "scrape" if ini().get("scrape", "1") != "0" else ""
    if job == "scrape":
        k = single("scrape")
        if k: scrape(arg == "force")
    elif job in ("account", "after-game"):
        k = single("account")
        if k and check_session(): ra_job(account)
    elif job == "game" and arg.isdigit(): ra_job(game, arg)
    elif job == "friend-add": ra_job(friend_add, arg)
    elif job == "friend-remove": friend_remove(arg)
    elif job in ("register", "login", "reset", "delete-account", "mail-check"):
        v = sys.stdin.read().split("\n"); n = {"register": 4, "login": 2}.get(job, 1)
        if len(v) < n: return 2
        cloud_job({"register": register, "login": login, "reset": reset, "delete-account": delete_account, "mail-check": mail_check}[job], *v[:n])
    elif job == "mail-send": cloud_job(mail_send)
    elif job == "mail-cancel": cloud_job(mail_cancel)
    elif job == "push": push_later()
    elif job == "logout": forget_session()
    elif job == "link-start": cloud_job(link_start, arg)
    elif job == "link-check": cloud_job(link_check)
    elif job == "link-remove": cloud_job(link_remove)
    elif job == "notice":   # the menu came up on one screen because of a problem: say so once it is running
        for _ in range(30):
            time.sleep(4)
            try: urllib.request.urlopen(f"{ES_API}/caps", timeout=3).read()
            except urllib.error.HTTPError: pass
            except (OSError, urllib.error.URLError): continue
            es_notify(text("stock_notice", why=arg)); break
    elif job == "ports-3ds": return ports_3ds(undo=arg == "undo")
    elif job == "gametime-before": return gametime_before()
    elif job == "gametime-after": return gametime_after()
    elif job == "utilities": return utilities()
    elif job == "update-check": update_check()
    elif job == "update-apply": update_apply()
    elif job == "update-rollback": return update_rollback()
    elif job == "app-install": return app_install(arg) or 0
    elif job == "app-remove": return app_remove(arg) or 0
    elif job and job != "boot": print(__doc__); return 2
    return 0


if __name__ == "__main__": sys.exit(main(sys.argv[1:]))
