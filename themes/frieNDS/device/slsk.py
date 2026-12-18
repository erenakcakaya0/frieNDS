#!/usr/bin/env python3
"""frieNDS: a small Soulseek client for the Music app (search and download only; nothing is shared).
Written from the public protocol description (Nicotine+ doc/SLSKPROTOCOL.md). It runs in the background while
searches or downloads need it and stops by itself when idle.
   python3 -I slsk.py serve      (started by the Music app; commands arrive on <run>/slsk.sock, one line each)
Commands: login<TAB>user<TAB>password, logout, search<TAB>text, download<TAB>user<TAB>path<TAB>size, retry<TAB>id,
          cancel<TAB>id, clear, quit
State for the app (tab separated): <run>/status.tsv, <run>/results.tsv, <run>/downloads.tsv
Downloads go to <music>/Soulseek/<the uploader's folder name>/<file>."""
import asyncio, hashlib, json, os, random, re, socket, struct, sys, time, urllib.request, zlib

HOME = os.environ.get("FRIENDS_HOME", "/storage/.config/frieNDS")
RUN = os.environ.get("FRIENDS_SLSK_DIR", "/tmp/frieNDS-slsk")
MUSIC = os.environ.get("FRIENDS_MUSIC", "/storage/roms/music")
SERVER = os.environ.get("FRIENDS_SLSK_SERVER", "server.slsknet.org:2242")
PORTS = [int(p) for p in os.environ.get("FRIENDS_SLSK_PORTS", "2234 2235 2236 2237 2238").split()]
ACCOUNT = f"{HOME}/soulseek.ini"
SAVED = f"{HOME}/soulseek-downloads.json"
LOG = f"{HOME}/frieNDS.log"
VERSION, MINOR = 177, 3   # 177: the protocol's number for small and experimental clients
AUDIO = (".mp3", ".flac", ".ogg", ".oga", ".opus", ".m4a", ".aac", ".wav", ".wma", ".ape", ".alac", ".aiff")
IDLE = 600          # seconds without the app and without downloads before stopping
SEARCH_TIME = 40    # results are collected this long
MAX_RESULTS = 400


def log(*a):
    try:
        with open(LOG, "a", encoding="utf-8") as f: f.write(time.strftime("%Y-%m-%d %H:%M:%S ") + "slsk: " + " ".join(str(x) for x in a) + "\n")
    except OSError: pass

def write_tsv(name, rows):
    os.makedirs(RUN, exist_ok=True)
    p = f"{RUN}/{name}"
    with open(p + ".new", "w", encoding="utf-8") as f:
        for r in rows: f.write("\t".join(str(x).replace("\t", " ").replace("\n", " ") for x in r) + "\n")
    os.replace(p + ".new", p)

def read_account():
    d = {}
    try:
        for l in open(ACCOUNT, encoding="utf-8"):
            if "=" in l: k, v = l.rstrip("\n").split("=", 1); d[k] = v
    except OSError: pass
    return d.get("user", ""), d.get("password", "")

def save_account(user, password):
    os.makedirs(HOME, exist_ok=True)
    fd = os.open(ACCOUNT + ".new", os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "w", encoding="utf-8") as f: f.write(f"user={user}\npassword={password}\n")
    os.replace(ACCOUNT + ".new", ACCOUNT)


# ---------------------------------------------------------------- packing
u8 = lambda v: struct.pack("<B", v)
u32 = lambda v: struct.pack("<I", v & 0xFFFFFFFF)
u64 = lambda v: struct.pack("<Q", v)
def st(t): b = t.encode("utf-8") if isinstance(t, str) else t; return u32(len(b)) + b
def server_msg(code, *parts): b = b"".join(parts); return u32(len(b) + 4) + u32(code) + b
peer_msg = server_msg
def init_msg(code, *parts): b = b"".join(parts); return u32(len(b) + 1) + u8(code) + b

class Reader:
    def __init__(s, b): s.b, s.i = b, 0
    def u8(s): v = s.b[s.i]; s.i += 1; return v
    def u32(s): v = struct.unpack_from("<I", s.b, s.i)[0]; s.i += 4; return v
    def u64(s): v = struct.unpack_from("<Q", s.b, s.i)[0]; s.i += 8; return v
    def bool(s): return s.u8() != 0
    def raw(s): n = s.u32(); v = s.b[s.i:s.i + n]; s.i += n; return v
    def str(s):
        v = s.raw()
        try: return v.decode("utf-8")
        except UnicodeDecodeError: return v.decode("latin-1")
    def ip(s): return socket.inet_ntoa(struct.pack("!I", s.u32()))
    def left(s): return len(s.b) - s.i

async def read_msg(reader, init=False):
    n = struct.unpack("<I", await reader.readexactly(4))[0]
    if n > 64 << 20 or n < (1 if init else 4): raise ValueError("bad length")
    b = await reader.readexactly(n)
    return (b[0], b[1:]) if init else (struct.unpack_from("<I", b)[0], b[4:])


# ---------------------------------------------------------------- UPnP: ask the home router to forward our port (best effort)
def upnp_forward(port):
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(2.5)
        s.sendto(b"M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\n"
                 b"ST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n\r\n", ("239.255.255.250", 1900))
        data, addr = s.recvfrom(4096); s.close()
        loc = re.search(rb"(?im)^location:\s*(\S+)", data)
        if not loc: return False
        loc = loc[1].decode()
        desc = urllib.request.urlopen(loc, timeout=4).read().decode("utf-8", "replace")
        for svc in ("WANIPConnection", "WANPPPConnection"):
            m = re.search(r"<serviceType>(urn:schemas-upnp-org:service:%s:\d)</serviceType>.*?<controlURL>([^<]+)</controlURL>" % svc, desc, re.S)
            if not m: continue
            stype, ctrl = m[1], m[2]
            base = re.match(r"(https?://[^/]+)", loc)[1]
            url = ctrl if ctrl.startswith("http") else base + ("" if ctrl.startswith("/") else "/") + ctrl
            t = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); t.connect((addr[0], 1900)); me = t.getsockname()[0]; t.close()
            body = (f'<?xml version="1.0"?><s:Envelope xmlns:s="http://schemas.xmlsoap.org/soap/envelope/" s:encodingStyle="http://schemas.xmlsoap.org/soap/encoding/">'
                    f'<s:Body><u:AddPortMapping xmlns:u="{stype}"><NewRemoteHost></NewRemoteHost><NewExternalPort>{port}</NewExternalPort>'
                    f'<NewProtocol>TCP</NewProtocol><NewInternalPort>{port}</NewInternalPort><NewInternalClient>{me}</NewInternalClient>'
                    f'<NewEnabled>1</NewEnabled><NewPortMappingDescription>frieNDS Soulseek</NewPortMappingDescription>'
                    f'<NewLeaseDuration>7200</NewLeaseDuration></u:AddPortMapping></s:Body></s:Envelope>')
            req = urllib.request.Request(url, body.encode(), {"Content-Type": 'text/xml; charset="utf-8"', "SOAPAction": f'"{stype}#AddPortMapping"'})
            urllib.request.urlopen(req, timeout=4).read()
            return True
    except Exception as e:
        log("upnp:", type(e).__name__, e)
    return False


# ---------------------------------------------------------------- the client
class Client:
    def __init__(s):
        s.user, s.password = read_account()
        s.state, s.message = "offline", ""
        s.writer = None
        s.port = 0
        s.last_ui = time.time()
        s.addr_wait = {}        # user -> futures waiting for GetPeerAddress
        s.pierce_wait = {}      # token -> (future, user, type) for our indirect connection requests
        s.peers = {}            # user -> writer of our P connection
        s.peer_lock = {}        # user -> asyncio.Lock (one connection attempt at a time)
        s.search_token, s.search_until, s.results, s.results_dirty = 0, 0, [], False
        s.downloads, s.next_id = [], 1
        s.by_token = {}         # transfer token -> download, waiting for its file connection
        s.dl_dirty = True
        s.login_ok = asyncio.Event()
        s.wake = asyncio.Event()    # new account details: stop waiting and sign in again
        s.load_downloads()

    # ---- state for the app
    def status(s, state=None, message=None):
        if state is not None: s.state = state
        if message is not None: s.message = message
        write_tsv("status.tsv", [("state", s.state), ("user", s.user), ("message", s.message), ("port", s.port), ("pid", os.getpid())])

    def load_downloads(s):
        try:
            for d in json.load(open(SAVED, encoding="utf-8")):
                if d.get("state") not in ("done",): d["state"], d["info"] = "waiting", ""
                d["done"] = os.path.getsize(d["dest"] + ".part") if os.path.exists(d["dest"] + ".part") else (d["size"] if d["state"] == "done" else 0)
                s.downloads.append(d); s.next_id = max(s.next_id, d["id"] + 1)
        except (OSError, ValueError, KeyError): pass

    def save_downloads(s):
        try:
            with open(SAVED + ".new", "w", encoding="utf-8") as f: json.dump(s.downloads[-200:], f)
            os.replace(SAVED + ".new", SAVED)
        except OSError: pass

    def publish(s):
        if s.results_dirty:
            s.results_dirty = False
            r = sorted(s.results, key=lambda x: (not x["slot"], x["queue"], -x["speed"], -x["bitrate"]))[:MAX_RESULTS]
            write_tsv("results.tsv", [(x["user"], x["path"], x["size"], x["bitrate"], x["duration"], int(x["slot"]), x["queue"], x["speed"]) for x in r])
        if s.dl_dirty:
            s.dl_dirty = False
            write_tsv("downloads.tsv", [(d["id"], d["user"], d["path"], d["size"], d["done"], d["state"], d.get("info", ""), d["dest"]) for d in reversed(s.downloads)])
            s.save_downloads()

    # ---- server
    def send(s, data):
        if s.writer and not s.writer.is_closing(): s.writer.write(data)

    async def nap(s, seconds):
        s.wake.clear()
        try: await asyncio.wait_for(s.wake.wait(), seconds)
        except asyncio.TimeoutError: pass

    async def run(s):
        while True:
            if not s.user:
                s.status("offline", "")
                await s.nap(60); continue
            s.status("connecting", "")
            try:
                host, port = SERVER.rsplit(":", 1)
                reader, writer = await asyncio.wait_for(asyncio.open_connection(host, int(port)), 20)
            except (OSError, asyncio.TimeoutError) as e:
                log("server not reachable:", e); s.status("error", "mus_sk_err_net"); await s.nap(30); continue
            s.writer = writer
            pw = s.password
            s.send(server_msg(1, st(s.user), st(pw), u32(VERSION), st(hashlib.md5((s.user + pw).encode()).hexdigest()), u32(MINOR)))
            try:
                await s.server_loop(reader)
            except (OSError, asyncio.IncompleteReadError, ValueError, struct.error) as e:
                log("server connection lost:", type(e).__name__, e)
            s.writer = None; s.login_ok.clear()
            for p in list(s.peers.values()): p.close()
            s.peers.clear()
            if s.state == "error": await s.nap(3600 if s.message in ("mus_sk_err_pass", "mus_sk_err_name", "mus_sk_err_relogged") else 30)
            else: s.status("connecting", ""); await s.nap(10)

    async def server_loop(s, reader):
        while True:
            code, b = await read_msg(reader); r = Reader(b)
            if code == 1:   # login answer
                if r.bool():
                    r.str(); r.ip(); s.status("online", ""); s.login_ok.set()
                    s.send(server_msg(2, u32(s.port)))           # SetWaitPort
                    s.send(server_msg(35, u32(0), u32(0)))       # SharedFoldersFiles: nothing shared
                    s.send(server_msg(28, u32(2)))               # SetStatus: online
                    log("signed in as", s.user, "port", s.port)
                    for d in s.downloads:
                        if d["state"] == "waiting": asyncio.ensure_future(s.start_download(d))
                else:
                    why = r.str() if r.left() >= 4 else ""
                    log("sign-in refused:", why)
                    s.status("error", {"INVALIDPASS": "mus_sk_err_pass", "INVALIDUSERNAME": "mus_sk_err_name", "EMPTYPASSWORD": "mus_sk_err_pass"}.get(why, why or "mus_sk_err_net"))
                    raise ValueError("login refused")
            elif code == 3:   # GetPeerAddress
                user, ip, port = r.str(), r.ip(), r.u32()
                for f in s.addr_wait.pop(user, []):
                    if not f.done(): f.set_result((ip, port))
            elif code == 18:  # ConnectToPeer: someone wants us to connect to them
                user, ctype, ip, port, token = r.str(), r.str(), r.ip(), r.u32(), r.u32()
                asyncio.ensure_future(s.pierce(user, ctype, ip, port, token))
            elif code == 1001:  # CantConnectToPeer
                token = r.u32(); w = s.pierce_wait.pop(token, None)
                if w and not w[0].done(): w[0].set_exception(ConnectionError("peer cannot connect"))
            elif code == 41:  # Relogged: signed in somewhere else
                s.status("error", "mus_sk_err_relogged"); raise ValueError("relogged")

    # ---- peer connections
    async def listen(s):
        for p in PORTS:
            try:
                srv = await asyncio.start_server(s.incoming, "0.0.0.0", p); s.port = p
                asyncio.get_running_loop().run_in_executor(None, upnp_forward, p)
                return srv
            except OSError: continue
        log("no free port to listen on"); return None

    async def incoming(s, reader, writer):
        try:
            code, b = await asyncio.wait_for(read_msg(reader, init=True), 30); r = Reader(b)
            if code == 1:   # PeerInit
                user, ctype = r.str(), r.str()
                if ctype == "P": await s.peer_loop(user, reader, writer)
                elif ctype == "F": await s.file_conn(user, reader, writer)
                else: writer.close()
            elif code == 0:   # PierceFireWall: answer to our ConnectToPeer
                w = s.pierce_wait.pop(r.u32(), None)
                if not w: writer.close(); return
                fut, user, ctype = w
                if not fut.done(): fut.set_result((reader, writer))
                else: writer.close()
        except (OSError, asyncio.IncompleteReadError, asyncio.TimeoutError, ValueError, struct.error): writer.close()

    async def pierce(s, user, ctype, ip, port, token):
        try:
            reader, writer = await asyncio.wait_for(asyncio.open_connection(ip, port), 15)
            writer.write(init_msg(0, u32(token)))
        except (OSError, asyncio.TimeoutError):
            s.send(server_msg(1001, u32(token), st(user))); return
        try:
            if ctype == "P": await s.peer_loop(user, reader, writer)
            elif ctype == "F": await s.file_conn(user, reader, writer)
            else: writer.close()
        except (OSError, asyncio.IncompleteReadError, ValueError, struct.error): writer.close()

    async def connect_peer(s, user):
        """Our P connection to a user: direct first, else they connect to us (both asked for at once)."""
        w = s.peers.get(user)
        if w and not w.is_closing(): return w
        lock = s.peer_lock.setdefault(user, asyncio.Lock())
        async with lock:
            w = s.peers.get(user)
            if w and not w.is_closing(): return w
            loop = asyncio.get_running_loop()
            token = random.randint(1, 0x7FFFFFFF)
            pierced = loop.create_future(); s.pierce_wait[token] = (pierced, user, "P")
            addr = loop.create_future(); s.addr_wait.setdefault(user, []).append(addr)
            s.send(server_msg(18, u32(token), st(user), st("P")))
            s.send(server_msg(3, st(user)))
            conn = None
            try:
                ip, port = await asyncio.wait_for(addr, 15)
                if port and ip != "0.0.0.0":
                    reader, writer = await asyncio.wait_for(asyncio.open_connection(ip, port), 8)
                    writer.write(init_msg(1, st(s.user), st("P"), u32(0))); conn = (reader, writer)
            except (OSError, asyncio.TimeoutError): pass
            if not conn:
                try: conn = await asyncio.wait_for(pierced, 25)
                except (OSError, asyncio.TimeoutError, ConnectionError): pass
            s.pierce_wait.pop(token, None)
            if not conn: raise ConnectionError("user not reachable")
            asyncio.ensure_future(s.peer_loop(user, *conn))
            return conn[1]

    async def peer_loop(s, user, reader, writer):
        s.peers.setdefault(user, writer)
        try:
            while True:
                code, b = await read_msg(reader); r = Reader(b)
                if code == 9: s.search_result(b)
                elif code == 40:   # TransferRequest: they are ready to send us a file
                    direction, token, path = r.u32(), r.u32(), r.str()
                    size = r.u64() if direction == 1 and r.left() >= 8 else 0
                    d = next((d for d in s.downloads if d["user"] == user and d["path"] == path and d["state"] in ("queued", "waiting", "transferring")), None)
                    if direction == 1 and d:
                        if size and size != d["size"]:   # a different file now: start over
                            d["size"] = size
                            try: os.remove(d["dest"] + ".part")
                            except OSError: pass
                            d["done"] = 0
                        s.by_token[token] = d; d["state"], d["info"] = "starting", ""; s.dl_dirty = True
                        writer.write(peer_msg(41, u32(token), u8(1)))
                    else: writer.write(peer_msg(41, u32(token), u8(0), st("Cancelled")))
                elif code == 44:   # PlaceInQueueResponse
                    path, place = r.str(), r.u32()
                    for d in s.downloads:
                        if d["user"] == user and d["path"] == path and d["state"] == "queued": d["info"] = str(place); s.dl_dirty = True
                elif code in (46, 50):   # UploadFailed / UploadDenied
                    path = r.str(); why = r.str() if code == 50 and r.left() >= 4 else "failed"
                    for d in s.downloads:
                        if d["user"] == user and d["path"] == path and d["state"] not in ("done", "failed"):
                            if code == 46 and d.get("tries", 0) < 3:   # try again later, as clients do
                                d["tries"] = d.get("tries", 0) + 1; d["state"] = "waiting"; asyncio.get_running_loop().call_later(30, lambda d=d: asyncio.ensure_future(s.start_download(d)))
                            else: d["state"], d["info"] = "failed", why
                            s.dl_dirty = True
                elif code == 4:    # they want our file list: we share nothing
                    writer.write(peer_msg(5, zlib.compress(u32(0) + u32(0) + u32(0))))
                elif code == 15:   # user info
                    writer.write(peer_msg(16, st("frieNDS music player (RG DS)"), u8(0), u32(0), u32(0), u8(0)))
                elif code == 43:   # they ask us for a file
                    writer.write(peer_msg(50, st(r.str()), st("File not shared.")))
        finally:
            if s.peers.get(user) is writer: s.peers.pop(user, None)
            writer.close()

    # ---- search
    def search(s, text):
        s.search_token = random.randint(1, 0x7FFFFFFF); s.search_until = time.time() + SEARCH_TIME
        s.results = []; s.results_dirty = True
        s.send(server_msg(26, u32(s.search_token), st(text)))
        log("search:", text)

    def search_result(s, b):
        try: r = Reader(zlib.decompress(b))
        except zlib.error: return
        user, token, n = r.str(), r.u32(), r.u32()
        if token != s.search_token or time.time() > s.search_until or n > 5000: return
        files = []
        for _ in range(n):
            r.u8(); path = r.str(); size = r.u64(); r.str(); attrs = {}
            for _ in range(r.u32()): k = r.u32(); attrs[k] = r.u32()
            files.append((path, size, attrs))
        slot, speed, queue = r.bool(), r.u32(), r.u32()
        for path, size, attrs in files:
            if not path.lower().endswith(AUDIO) or size <= 0: continue
            s.results.append(dict(user=user, path=path, size=size, bitrate=attrs.get(0, 0), duration=attrs.get(1, 0), slot=slot, speed=speed, queue=queue))
        if len(s.results) > 3000: s.results = s.results[-3000:]
        s.results_dirty = True

    # ---- downloads
    def add_download(s, user, path, size):
        for d in s.downloads:
            if d["user"] == user and d["path"] == path and d["state"] != "failed": return
        parts = path.replace("/", "\\").split("\\")
        folder = re.sub(r'[<>:"|?*\x00-\x1f]', "_", parts[-2] if len(parts) > 1 else "Soulseek").strip(" .") or "Soulseek"
        name = re.sub(r'[<>:"|?*\x00-\x1f/]', "_", parts[-1]).strip(" ") or "file"
        dest = os.path.join(MUSIC, "Soulseek", folder, name)
        d = dict(id=s.next_id, user=user, path=path, size=int(size), done=0, state="waiting", info="", dest=dest)
        s.next_id += 1; s.downloads.append(d); s.dl_dirty = True
        asyncio.ensure_future(s.start_download(d))

    async def start_download(s, d):
        if d["state"] not in ("waiting", "failed"): return
        d["state"], d["info"] = "waiting", ""; s.dl_dirty = True
        await s.login_ok.wait()
        try:
            w = await s.connect_peer(d["user"])
            w.write(peer_msg(43, st(d["path"])))            # QueueUpload
            w.write(peer_msg(51, st(d["path"])))            # PlaceInQueueRequest
            if d["state"] == "waiting": d["state"] = "queued"
            s.dl_dirty = True
        except (ConnectionError, OSError) as e:
            d["state"], d["info"] = "failed", "mus_sk_err_user"; s.dl_dirty = True; log("download", d["path"], "->", e)

    async def file_conn(s, user, reader, writer):
        try:
            token = struct.unpack("<I", await asyncio.wait_for(reader.readexactly(4), 30))[0]   # FileTransferInit
            d = s.by_token.pop(token, None)
            if not d or d["state"] in ("done", "failed"): writer.close(); return
            os.makedirs(os.path.dirname(d["dest"]), exist_ok=True)
            part = d["dest"] + ".part"
            have = os.path.getsize(part) if os.path.exists(part) else 0
            if have > d["size"]: os.remove(part); have = 0
            writer.write(u64(have))                                                          # FileOffset
            d["state"], d["done"] = "transferring", have; s.dl_dirty = True
            with open(part, "ab") as f:
                while d["done"] < d["size"]:
                    b = await asyncio.wait_for(reader.read(min(1 << 16, d["size"] - d["done"])), 120)
                    if not b: break
                    f.write(b); d["done"] += len(b); s.dl_dirty = True
            if d["done"] >= d["size"]:
                dest = d["dest"]
                if os.path.exists(dest):   # keep both
                    stem, ext = os.path.splitext(dest); k = 2
                    while os.path.exists(f"{stem} ({k}){ext}"): k += 1
                    dest = f"{stem} ({k}){ext}"; d["dest"] = dest
                os.replace(part, dest); d["state"], d["info"] = "done", ""; log("downloaded", dest)
            else:
                d["state"], d["info"] = "waiting", ""; asyncio.get_running_loop().call_later(20, lambda: asyncio.ensure_future(s.start_download(d)))
            s.dl_dirty = True
        except (OSError, asyncio.IncompleteReadError, asyncio.TimeoutError) as e:
            log("file transfer from", user, "stopped:", type(e).__name__)
            for d in s.downloads:
                if d["state"] == "transferring" and d["user"] == user:
                    d["state"] = "waiting"; s.dl_dirty = True; asyncio.get_running_loop().call_later(20, lambda d=d: asyncio.ensure_future(s.start_download(d)))
        finally: writer.close()

    # ---- commands from the app
    async def ui(s, reader, writer):
        try:
            line = (await asyncio.wait_for(reader.readline(), 5)).decode("utf-8", "replace").rstrip("\n")
        except (asyncio.TimeoutError, OSError): writer.close(); return
        s.last_ui = time.time()
        p = line.split("\t"); cmd = p[0]
        if cmd == "login" and len(p) >= 3:
            s.user, s.password = p[1].strip(), p[2]; save_account(s.user, s.password)
            if s.writer: s.writer.close()   # sign in again with the new name
            s.status("connecting", ""); s.wake.set()
        elif cmd == "logout":
            s.user = s.password = ""
            try: os.remove(ACCOUNT)
            except OSError: pass
            if s.writer: s.writer.close()
            s.wake.set()
        elif cmd == "search" and len(p) >= 2 and p[1].strip():
            if s.login_ok.is_set(): s.search(p[1].strip())
            else: s.results = []; s.results_dirty = True
        elif cmd == "download" and len(p) >= 4: s.add_download(p[1], p[2], int(p[3] or 0))
        elif cmd in ("retry", "cancel") and len(p) >= 2:
            for d in s.downloads:
                if str(d["id"]) == p[1]:
                    if cmd == "retry": d["tries"] = 0; asyncio.ensure_future(s.start_download(d))
                    elif d["state"] != "done": d["state"], d["info"] = "failed", "Cancelled"
                    s.dl_dirty = True
        elif cmd == "clear": s.downloads = [d for d in s.downloads if d["state"] not in ("done", "failed")]; s.dl_dirty = True
        elif cmd == "quit": s.quit = True
        writer.write(b"ok\n"); await writer.drain(); writer.close()

    async def ticker(s):
        n = 0
        while not getattr(s, "quit", False):
            await asyncio.sleep(1); n += 1
            s.publish()
            if n % 300 == 0: s.send(server_msg(32))   # ServerPing
            if n % 60 == 0:   # ask queued uploaders where we are
                for d in s.downloads:
                    w = s.peers.get(d["user"])
                    if d["state"] == "queued" and w and not w.is_closing(): w.write(peer_msg(51, st(d["path"])))
            busy = any(d["state"] in ("waiting", "queued", "starting", "transferring") for d in s.downloads)
            if not busy and time.time() - s.last_ui > IDLE: break
        s.publish()


async def main():
    os.makedirs(RUN, exist_ok=True)
    sock = f"{RUN}/slsk.sock"
    try: os.unlink(sock)
    except OSError: pass
    c = Client()
    ui = await asyncio.start_unix_server(c.ui, sock); os.chmod(sock, 0o600)
    await c.listen()
    c.status()
    run = asyncio.ensure_future(c.run())
    await c.ticker()
    run.cancel(); ui.close()
    try: os.unlink(sock)
    except OSError: pass
    c.status("offline", "")
    log("stopped")

if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "serve":
        try: asyncio.run(main())
        except KeyboardInterrupt: pass
    else: print(__doc__)
