#!/usr/bin/env python3
"""Gamepad buttons for Chromium (started by chromium.sh). Reads the device's gamepad and types keys on a virtual
keyboard, so the browser can be used without touching the screen:
  D-pad: arrow keys    A: Enter    B: back (Alt+Left)    X or SELECT: show/hide the on-screen keyboard
  Y: address bar (Ctrl+L, shows the keyboard)    L/R: previous/next tab    L2/R2: zoom out/in    START+SELECT: close"""
import fcntl, os, re, select, signal, struct, sys, time

EV_SYN, EV_KEY, EV_ABS = 0, 1, 3
EVENT = struct.Struct("llHHi")
BTN_SOUTH, BTN_EAST, BTN_NORTH, BTN_WEST = 0x130, 0x131, 0x133, 0x134
BTN_TL, BTN_TR, BTN_TL2, BTN_TR2, BTN_SELECT, BTN_START = 0x136, 0x137, 0x138, 0x139, 0x13A, 0x13B
DPAD = {0x220: "UP", 0x221: "DOWN", 0x222: "LEFT", 0x223: "RIGHT"}
K = dict(ENTER=28, LEFTALT=56, LEFTCTRL=29, LEFTSHIFT=42, TAB=15, L=38, MINUS=12, EQUAL=13, LEFT=105, RIGHT=106, UP=103, DOWN=108)


def gamepad(text=None):
    if text is None:
        text = open("/proc/bus/input/devices").read()
    for block in text.split("\n\n"):
        keys = re.search(r"^B: KEY=([0-9a-f ]+)$", block, re.M)
        ev = re.search(r"event\d+", block)
        if not keys or not ev or "frieNDS" in block:
            continue
        words = keys.group(1).split()[::-1]   # lowest word last in the file
        bit = BTN_SOUTH
        if len(words) > bit // 64 and int(words[bit // 64], 16) >> (bit % 64) & 1:
            return "/dev/input/" + ev.group(0)
    return None


class Keyboard:
    def __init__(self):
        self.fd = os.open("/dev/uinput", os.O_WRONLY | os.O_NONBLOCK)
        fcntl.ioctl(self.fd, 0x40045564, EV_KEY)                 # UI_SET_EVBIT
        for code in K.values():
            fcntl.ioctl(self.fd, 0x40045565, code)               # UI_SET_KEYBIT
        os.write(self.fd, struct.pack("80sHHHHi", b"frieNDS browser keys", 3, 0x1209, 0x0D52, 1, 0) + bytes(4 * 64 * 4))
        fcntl.ioctl(self.fd, 0x5501)                             # UI_DEV_CREATE

    def press(self, *names):
        out = b""
        for n in names:
            out += EVENT.pack(0, 0, EV_KEY, K[n], 1)
        for n in reversed(names):
            out += EVENT.pack(0, 0, EV_KEY, K[n], 0)
        os.write(self.fd, out + EVENT.pack(0, 0, EV_SYN, 0, 0))


def signal_pid(path, sig):
    try:
        os.kill(int(open(path).read()), sig)
    except (OSError, ValueError):
        pass


def keyboard(show=None):   # wvkbd: SIGUSR1 hide, SIGUSR2 show, SIGRTMIN toggle
    signal_pid("/tmp/frieNDS-wvkbd.pid", signal.SIGRTMIN if show is None else signal.SIGUSR2 if show else signal.SIGUSR1)


def handle(kb, held, etype, code, value):
    """One gamepad event. held: set of buttons pressed now."""
    if etype == EV_ABS and code in (16, 17):                    # D-pad reported as a hat
        if value:
            kb.press(("LEFT" if value < 0 else "RIGHT") if code == 16 else ("UP" if value < 0 else "DOWN"))
        return
    if etype != EV_KEY:
        return
    if value == 0:
        held.discard(code)
        return
    held.add(code)
    if value != 1:                                             # auto-repeat: only for the D-pad
        if code in DPAD:
            kb.press(DPAD[code])
        return
    if {BTN_START, BTN_SELECT} <= held:
        signal_pid("/tmp/frieNDS-chromium.pid", signal.SIGTERM)
    elif code in DPAD:
        kb.press(DPAD[code])
    elif code == BTN_EAST:
        kb.press("ENTER")
    elif code == BTN_SOUTH:
        kb.press("LEFTALT", "LEFT")
    elif code in (BTN_NORTH, BTN_SELECT):
        keyboard()
    elif code == BTN_WEST:
        kb.press("LEFTCTRL", "L")
        keyboard(True)
    elif code == BTN_TL:
        kb.press("LEFTCTRL", "LEFTSHIFT", "TAB")
    elif code == BTN_TR:
        kb.press("LEFTCTRL", "TAB")
    elif code == BTN_TL2:
        kb.press("LEFTCTRL", "MINUS")
    elif code == BTN_TR2:
        kb.press("LEFTCTRL", "EQUAL")


def main():
    path = gamepad()
    if not path:
        sys.exit("browser keys: no gamepad found")
    fd, kb, held = os.open(path, os.O_RDONLY), Keyboard(), set()
    while True:
        select.select([fd], [], [])
        data = os.read(fd, EVENT.size * 64)
        if not data:
            return
        for i in range(0, len(data) - EVENT.size + 1, EVENT.size):
            _, _, etype, code, value = EVENT.unpack_from(data, i)
            handle(kb, held, etype, code, value)


if __name__ == "__main__":
    main()
