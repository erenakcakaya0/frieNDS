#!/usr/bin/env python3
"""Checks a real frieNDS server: are sign-in, database rules and the verifier set up correctly?
Creates two temporary accounts, tries what a cheater would try, then deletes both.
With your e-mail address it also sends a real code and checks a confirmed account.

Usage: python3 selftest.py server.conf YOUR_E-MAIL
"""
import json, os, secrets, sys, urllib.error, urllib.request

AUTH = os.environ.get("FRIENDS_AUTH", "https://identitytoolkit.googleapis.com/v1")
STORE = os.environ.get("FRIENDS_STORE", "https://firestore.googleapis.com/v1")
path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "server.conf")
my_mail = sys.argv[2] if len(sys.argv) > 2 else ""
conf = dict(l.strip().split("=", 1) for l in open(path, encoding="utf-8") if "=" in l and not l.startswith("#"))
missing = [k for k in ("api_key", "project", "verifier") if not conf.get(k)]
if missing: sys.exit("server.conf is incomplete, missing: " + ", ".join(missing))
DOCS = f"{STORE}/projects/{conf['project']}/databases/(default)/documents"
failed = 0

def call(url, body=None, token=None, method=None):
    h = {"Content-Type": "application/json"}
    if token: h["Authorization"] = "Bearer " + token
    try:
        with urllib.request.urlopen(urllib.request.Request(url, json.dumps(body).encode() if body is not None else None, h, method=method), timeout=60) as r: code, b = r.status, r.read()
    except urllib.error.HTTPError as e: code, b = e.code, e.read()
    except OSError as e: sys.exit(f"Could not connect to {url.split('?')[0]}: {e}")
    try: return code, json.loads(b or b"{}")
    except ValueError: return code, None

def check(text, good, hint=""):
    global failed
    print(("  ok    " if good else "  FAIL  ") + text + ("" if good or not hint else f"\n          -> {hint}"))
    failed += not good
    return good

def fields(**k): return {"fields": {a: {"stringValue": b} for a, b in k.items()}}
def identity(method, **body): return call(f"{AUTH}/accounts:{method}?key={conf['api_key']}", body)
def account(mail=""):
    code, j = identity("signUp", email=mail or f"selftest-{secrets.token_hex(6)}@friends.invalid", password=secrets.token_urlsafe(24), returnSecureToken=True)
    return (j["localId"], j["idToken"]) if code == 200 else (None, json.dumps((j or {}).get("error", {}).get("message", code)))

print("Sign-in"); a, ta = account(my_mail)
if not check("an account can be created", a, f"Firebase said {ta}. Enable Authentication > Sign-in method > Email/Password and check api_key. EMAIL_EXISTS: use an address without a frieNDS account."): sys.exit(1)
b, tb = account(); made = [(a, ta)] + ([(b, tb)] if b else [])
try:
    check("a second account can be created", b, tb)
    P = "Firestore Database > Rules must hold exactly the text printed by setup()."
    AV = "AVT-PQJBG-527CK"
    D = "Deploy verifier.gs as a web app: Execute as Me, access Anyone. After a change choose New version."
    v = lambda **k: call(conf["verifier"], k)[1] or {}
    print("Before the e-mail is confirmed")
    answers = check("the verifier answers", v(action="check", token="x").get("error") == "err_session", D)
    check("no profile can be saved", call(f"{DOCS}/profiles/{a}", fields(name="Test", avatar=AV), ta, "PATCH")[0] == 403, P)
    check("nobody can confirm themselves", call(f"{DOCS}/verified/{a}", fields(at="now"), ta, "PATCH")[0] == 403, P)
    if answers:
        check("no RetroAchievements account can be linked", v(action="start", token=ta, user="Scott").get("error") == "err_unverified")
        check("a made-up code is refused", v(action="mail-check", token=tb, code="123456").get("error") == "err_mailexpired")
    confirmed = False
    if my_mail and answers:
        print("E-mail"); j = v(action="mail-send", token=ta, lang="en")
        if check(f"a code was sent to {my_mail}", j.get("ok"), f"It said {j}. Run setup() again to allow sending e-mail, then deploy a New version."):
            j = v(action="mail-check", token=ta, code=input("          Type the code from the e-mail: ").strip())
            confirmed = check("the code is accepted", j.get("ok"), f"It said {j}.")
    if confirmed:
        print("What an owner may do")
        check("save their own name and avatar", call(f"{DOCS}/profiles/{a}", fields(name="Test", avatar=AV), ta, "PATCH")[0] == 200, P)
        check("save their own friend list", call(f"{DOCS}/users/{a}", {"fields": {"friends": {"arrayValue": {"values": [{"stringValue": "Scott"}]}}}}, ta, "PATCH")[0] == 200, P)
        check("see a friend's name and avatar", call(f"{DOCS}/profiles/{a}", None, tb)[0] == 200, P)
    print("What a cheater must not be able to do")
    link = "0" * 26
    for text, method, where, body, token in (
        ("link a RetroAchievements account without proof", "PATCH", f"links/{link}", fields(uid=b, user="Scott"), tb),
        ("write the owner record directly", "PATCH", f"owners/{b}", fields(ra=link, user="Scott"), tb),
        ("remove a link", "DELETE", f"links/{link}", None, tb),
        ("change someone else's profile", "PATCH", f"profiles/{a}", fields(name="X", avatar=AV), tb),
        ("read someone else's friend list", "GET", f"users/{a}", None, tb),
        ("put extra fields into a profile", "PATCH", f"profiles/{b}", fields(name="X", avatar=AV, ra="Scott"), tb),
        ("list all accounts", "GET", "profiles", None, tb),
        ("read anything without signing in", "GET", f"profiles/{a}", None, None)):
        check(text, call(f"{DOCS}/{where}", body, token, method)[0] in (401, 403), P)
    if confirmed:
        print("RetroAchievements"); j = v(action="start", token=ta, user="Scott")
        if check("a code is given", j.get("ok") and str(j.get("code", "")).startswith("FND-"), f"It said {j}. Run setup() again and look at Executions in Apps Script."):
            check("refused while the code is not in the Motto", v(action="check", token=ta).get("error") == "err_code")
finally:
    for uid, t in made:
        call(conf["verifier"], {"action": "forget", "token": t})
        for c in ("profiles", "users"): call(f"{DOCS}/{c}/{uid}", None, t, "DELETE")
        identity("delete", idToken=t)
print(f"\n{failed} check(s) failed." if failed else "\nEverything is ready." if my_mail else "\nNo problem so far. Run it again with your e-mail address to finish the check.")
sys.exit(bool(failed))
