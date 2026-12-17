#!/usr/bin/env python3
"""frieNDS lid helper: also tells the running DS game that the lid was closed.

ROCKNIX suspends the RG DS when the lid closes, but the game inside DraStic never sees the DS being folded.
This script runs only while a DS game is open: on lid close it presses Pause on a virtual keyboard and, once the
lid is open and DraStic runs again, releases it after HOLD seconds. It uses no CPU while nothing happens."""
import fcntl
import os
import re
import select
import struct
import subprocess
import sys
import time

EV_SYN, EV_KEY, EV_SW, SW_LID, KEY_PAUSE = 0, 1, 5, 0, 119
EVENT = struct.Struct("llHHi")
HOLD = 1.2


def lid_device(text=None):
    if text is None:
        with open("/proc/bus/input/devices") as f:
            text = f.read()
    for block in text.split("\n\n"):
        sw = re.search(r"^B: SW=([0-9a-f ]+)$", block, re.M)
        ev = re.search(r"event\d+", block)
        if sw and ev and int(sw.group(1).split()[-1], 16) & (1 << SW_LID):
            return "/dev/input/" + ev.group(0)
    return None


def drastic_pid():
    for p in filter(str.isdigit, os.listdir("/proc")):
        try:
            with open(f"/proc/{p}/comm") as f:
                if f.read().strip() == "drastic":
                    return int(p)
        except OSError:
            pass
    return None


def is_stopped(pid):
    """Is the process frozen with SIGSTOP? ROCKNIX does that during sleep."""
    try:
        with open(f"/proc/{pid}/stat") as f:
            return f.read().rsplit(")", 1)[1].split()[0] in "Tt"
    except OSError:
        return False


def keys_grabbed():
    """Software sleep locks the inputs with 'evtest --grab'; a key released meanwhile would be lost."""
    return subprocess.run(["pgrep", "-f", "evtest --grab"], stdout=subprocess.DEVNULL).returncode == 0


class VirtualKey:
    def __init__(self):
        self.fd = os.open("/dev/uinput", os.O_WRONLY | os.O_NONBLOCK)
        fcntl.ioctl(self.fd, 0x40045564, EV_KEY)      # UI_SET_EVBIT
        fcntl.ioctl(self.fd, 0x40045565, KEY_PAUSE)   # UI_SET_KEYBIT
        ident = struct.pack("80sHHHHi", b"frieNDS lid", 3, 0x1209, 0x0D51, 1, 0)
        os.write(self.fd, ident + bytes(4 * 64 * 4))  # struct uinput_user_dev
        fcntl.ioctl(self.fd, 0x5501)                  # UI_DEV_CREATE

    def __call__(self, down):
        os.write(self.fd, EVENT.pack(0, 0, EV_KEY, KEY_PAUSE, int(down)) + EVENT.pack(0, 0, EV_SYN, 0, 0))


def watch(fd, pid, key, hold=HOLD, grabbed=keys_grabbed, stopped=is_stopped):
    pfd = os.pidfd_open(pid)
    poller = select.poll()
    poller.register(fd, select.POLLIN)
    poller.register(pfd, select.POLLIN)
    down, release_at, asleep = False, None, False
    while True:
        timeout = None if release_at is None else max(0, int((release_at - time.monotonic()) * 1000) + 1)
        ready = dict(poller.poll(timeout))
        if pfd in ready:                               # DraStic ended
            return
        if fd in ready:
            data = os.read(fd, EVENT.size * 64)
            if not data:
                return
            for i in range(0, len(data) - EVENT.size + 1, EVENT.size):
                _, _, etype, code, value = EVENT.unpack_from(data, i)
                if etype != EV_SW or code != SW_LID:
                    continue
                if value:
                    release_at = None
                    if not down:
                        key(True)
                        down = True
                elif down:
                    release_at = time.monotonic() + hold
        elif release_at is not None and time.monotonic() >= release_at:
            if stopped(pid) or grabbed():                # the device is not awake yet
                asleep, release_at = True, time.monotonic() + .2
            elif asleep:                               # just woke up: let the game see the closed lid for 'hold' seconds
                asleep, release_at = False, time.monotonic() + hold
            else:
                key(False)
                down, release_at = False, None


def main():
    path = lid_device()
    if not path:
        sys.exit("no lid sensor found")
    deadline = time.monotonic() + 40
    pid = drastic_pid()
    while pid is None:                                 # the game does not use DraStic: leave quietly
        if time.monotonic() > deadline:
            return
        time.sleep(.5)
        pid = drastic_pid()
    watch(os.open(path, os.O_RDONLY), pid, VirtualKey())


if __name__ == "__main__":
    main()
