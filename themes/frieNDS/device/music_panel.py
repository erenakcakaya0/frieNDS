#!/usr/bin/env python3
"""frieNDS: shows the Music panel on the bottom screen over whatever runs (Anbernic key + R3), and afterwards puts
everything back as it was: the game's full screen, touch, the bottom screen's power and focus.
With "Pause the game while the panel is open" (default) the menu or game is stopped while the panel is up
(SIGSTOP / SIGCONT), so the buttons only reach the panel. Started by the music player through music.sh."""
import json, os, signal, subprocess, sys, time

D = os.environ.get("FRIENDS_DIR", "/storage/.config/frieNDS")
TOP = os.environ.get("FRIENDS_TOP", "DSI-2")
BOTTOM = os.environ.get("FRIENDS_BOTTOM", "DSI-1")
TOUCH = "1046:911:Goodix_Capacitive_TouchScreen"
LOG = f"{D}/frieNDS.log"
OURS = {"frieNDS-music", "frieNDS-compani", "sway", "swaymsg", "python3", "pipewire", "wireplumber", "systemd"}


def log(*a):
    try:
        with open(LOG, "a") as f: f.write(time.strftime("%Y-%m-%d %H:%M:%S ") + "music panel: " + " ".join(map(str, a)) + "\n")
    except OSError: pass

def sway(*args, get=None):
    rt = os.environ.get("XDG_RUNTIME_DIR", "/var/run/0-runtime-dir")
    socks = [f for f in os.listdir(rt) if f.startswith("sway-ipc.") and f.endswith(".sock")] if os.path.isdir(rt) else []
    env = dict(os.environ, SWAYSOCK=os.path.join(rt, socks[0])) if socks else os.environ
    cmd = ["swaymsg"] + (["-t", get] if get else []) + list(args)
    try:
        r = subprocess.run(cmd, env=env, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, timeout=5)
        return json.loads(r.stdout) if get else r.returncode == 0
    except (OSError, ValueError, subprocess.TimeoutExpired): return None if get else False

def nodes(n):
    yield n
    for c in n.get("nodes", []) + n.get("floating_nodes", []): yield from nodes(c)

def setting(name, default):
    try:
        for l in open(f"{D}/music.ini"):
            if l.startswith(name + "="): return l.split("=", 1)[1].strip()
    except OSError: pass
    return default

def alive(pidfile):
    try: os.kill(int(open(pidfile).read().strip()), 0); return True
    except (OSError, ValueError): return False

def foreground():
    """The menu and everything it started (the game and its helpers): the processes to hold while the panel is up."""
    procs = {}
    for p in filter(str.isdigit, os.listdir("/proc")):
        try:
            s = open(f"/proc/{p}/stat").read(); comm = s[s.index("(") + 1:s.rindex(")")]
            procs[int(p)] = (int(s[s.rindex(")") + 2:].split()[1]), comm)
        except (OSError, ValueError, IndexError): pass
    es = [p for p, (pp, c) in procs.items() if c == "emulationstatio"]
    keep, todo = set(es), list(es)
    while todo:
        k = todo.pop()
        for p, (pp, c) in procs.items():
            if pp == k and p not in keep: keep.add(p); todo.append(p)
    me = os.getpid()
    return sorted(p for p in keep if procs[p][1] not in OURS and p != me)

def main():
    if alive("/tmp/frieNDS-music-app.pid"): return   # the full Music app is open anyway
    tree, outs, inputs = sway(get="get_tree"), sway(get="get_outputs"), sway(get="get_inputs")
    if not tree or not outs: log("no Sway"); return
    out = next((o for o in outs if o.get("name") == BOTTOM), None)
    if not out: log("no bottom screen", BOTTOM); return
    playing = os.path.exists("/tmp/frieNDS-playing")
    power = out.get("power", out.get("dpms", True))
    touch = next((i for i in inputs or [] if i.get("identifier") == TOUCH), None)
    touch_on = not touch or touch.get("libinput", {}).get("send_events", "enabled") == "enabled"
    # a full-screen window on the bottom screen would hide the panel: take it out of full screen for a moment
    fulls = []
    for o in tree.get("nodes", []):
        if o.get("name") != BOTTOM: continue
        for n in nodes(o):
            if n.get("fullscreen_mode") == 1 and n.get("type") == "con": fulls.append(n["id"])
    stopped = []
    try:
        sway("output", BOTTOM, "power", "on")
        for c in fulls: sway(f"[con_id={c}]", "fullscreen", "disable")
        sway("input", TOUCH, "events", "enabled"); sway("input", TOUCH, "map_to_output", BOTTOM)
        sway("input", TOUCH, "calibration_matrix", "1 0 0 0 1 0")
        if setting("pause_game", "1") != "0":
            for p in foreground():
                try: os.kill(p, signal.SIGSTOP); stopped.append(p)
                except OSError: pass
        env = dict(os.environ, SDL_VIDEODRIVER="wayland")
        w, h = os.environ.get("FRIENDS_PANEL_SIZE", "640x480").split("x")
        panel = subprocess.Popen([f"{D}/frieNDS-music", "--panel", "--size", f"{w}x{h}"], env=env, stdout=subprocess.DEVNULL, stderr=open(LOG, "a"))
        def close(*_):
            try: panel.terminate()
            except OSError: pass
        signal.signal(signal.SIGTERM, close)   # the same buttons again (the player sends this)
        rx, ry = out["rect"]["x"], out["rect"]["y"]
        for _ in range(40):   # place it once it exists: floating over the bottom screen, see-through where possible
            if sway('[app_id="^frieNDS-music-panel$"]', "floating", "enable,", "border", "none,", "sticky", "enable,",
                    "resize", "set", w, h + ",", "move", "absolute", "position", str(rx), str(ry) + ",", "focus"): break
            if panel.poll() is not None: break
            time.sleep(.1)
        log("open", "(game paused)" if stopped else "")
        panel.wait()
    finally:
        for p in stopped:
            try: os.kill(p, signal.SIGCONT)
            except OSError: pass
        for c in fulls: sway(f"[con_id={c}]", "fullscreen", "enable")
        if playing:   # back to the game's own layout
            sway("input", TOUCH, "events", "enabled" if touch_on else "disabled")
            if not power: sway("output", BOTTOM, "power", "off")
            sway("focus", "output", TOP)
        else:         # the menu spreads touch over both screens
            sway("input", TOUCH, "map_to_output", "*"); sway("input", TOUCH, "calibration_matrix", "0.5 0 0.5 0 1 0")
            sway('[app_id="^emulationstation$"]', "focus")
        log("closed")

if __name__ == "__main__":
    main()
