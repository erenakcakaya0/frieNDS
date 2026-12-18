#!/bin/bash
# Starts Chromium from the frieNDS app folder on the bottom (touch) screen.
# Chromium lives in /storage/frieNDS-apps/alpine and runs there through chroot as an ordinary user.
# Buttons while it runs (browser_keys.py): D-pad scroll / move focus, A open, B back, X or SELECT keyboard,
# Y address bar, L/R tabs, L2/R2 zoom, START + SELECT close.
. /storage/.config/frieNDS/common.sh
R="${FRIENDS_APPS:-/storage/frieNDS-apps}/alpine"
B=""
for b in /usr/bin/chromium-browser /usr/bin/chromium; do [ -x "${R}${b}" ] && B=$b && break; done
[ -n "${B}" ] || { log "chromium: not installed (Account > Settings > Chromium)"; exit 1; }

. /storage/.config/profile.d/001-device_config 2>/dev/null
[ -f /storage/.config/profile.d/095-sway ] && . /storage/.config/profile.d/095-sway
TOP=${WLR_CON:-DSI-2}; BOTTOM=${DEVICE_SECOND_SCREEN:-DSI-1}
RUN=${XDG_RUNTIME_DIR:-/var/run/0-runtime-dir}
WL=${WAYLAND_DISPLAY:-$(basename "$(ls "${RUN}"/wayland-? 2>/dev/null | head -n1)")}
U="${R}/run/user/1000"
MOUNTED=""; MODES=""

bind() { # bind SRC DST
  [ -e "$1" ] || return 0
  if [ -d "$1" ]; then mkdir -p "$2"; else mkdir -p "$(dirname "$2")"; [ -e "$2" ] || touch "$2"; fi
  mount -o bind "$1" "$2" && MOUNTED="$2 ${MOUNTED}"
}
open_up() { # lets the browser user reach a host socket or device for as long as Chromium runs
  [ -e "$1" ] || return 0
  MODES="${MODES} $(stat -c %a "$1"):$1"; chmod a+rw "$1"
}
cleanup() {
  [ -n "${KEYS}" ] && kill "${KEYS}" 2>/dev/null
  [ -n "${KB}" ] && kill "${KB}" 2>/dev/null
  for p in /proc/[0-9]*; do [ "$(readlink "$p/root" 2>/dev/null)" = "${R}" ] && kill "${p#/proc/}" 2>/dev/null; done
  sleep 0.3
  for m in ${MOUNTED}; do umount -l "$m" 2>/dev/null; done
  for e in ${MODES}; do chmod "${e%%:*}" "${e#*:}" 2>/dev/null; done
  rm -f /tmp/frieNDS-wvkbd.pid /tmp/frieNDS-chromium.pid
  if [ "$(compositor)" = "sway" ]; then
    sway_cmd input "${TOUCH}" map_to_output '*'
    sway_cmd input "${TOUCH}" calibration_matrix 0.5 0 0.5 0 1 0
  fi
  log "chromium: closed"
}
trap cleanup EXIT INT TERM

for d in etc dev proc sys run home tmp run/user home/friends; do
  [ -L "${R}/$d" ] && { log "chromium: ${R}/$d is a link, refusing to start"; exit 1; }
done
rm -f "${R}/etc/resolv.conf"; cp /etc/resolv.conf "${R}/etc/resolv.conf" 2>/dev/null
for d in /dev /dev/pts /dev/shm /proc /sys; do bind "$d" "${R}$d"; done
mkdir -p "${U}" && chown 1000:1000 "${U}" && chmod 700 "${U}"
bind "${RUN}/${WL}" "${U}/wayland-0"; open_up "${RUN}/${WL}"
bind "${RUN}/pipewire-0" "${U}/pipewire-0"; open_up "${RUN}/pipewire-0"
bind "${RUN}/pulse/native" "${U}/pulse/native"; open_up "${RUN}/pulse/native"
for n in /dev/dri/*; do open_up "$n"; done
mkdir -p /storage/roms/downloads && bind /storage/roms/downloads "${R}/home/friends/Downloads"

if [ "$(compositor)" = "sway" ]; then
  sway_cmd output "${BOTTOM}" power on
  sway_cmd focus output "${BOTTOM}"
  sway_cmd input "${TOUCH}" map_to_output "${BOTTOM}"
  sway_cmd input "${TOUCH}" calibration_matrix 1 0 0 0 1 0
fi

ENV="HOME=/home/friends XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-0 PULSE_SERVER=unix:/run/user/1000/pulse/native LANG=${LANG:-en_US.UTF-8}"
run() { chroot "${R}" /sbin/su-exec friends /usr/bin/env ${ENV} "$@"; }

# on-screen keyboard, hidden until X or SELECT
H=$(( $(panel_size | cut -dx -f2) * 2 / 5 ))
run /usr/bin/wvkbd-mobintl --hidden -L "${H}" >/dev/null 2>&1 &
KB=$!; echo ${KB} > /tmp/frieNDS-wvkbd.pid
python3 -I /storage/.config/frieNDS/browser_keys.py >> /storage/.config/frieNDS/frieNDS.log 2>&1 &
KEYS=$!

FLAGS="--ozone-platform=wayland --enable-wayland-ime --touch-events=enabled --no-first-run --no-default-browser-check
 --password-store=basic --disk-cache-size=67108864 --start-maximized --force-device-scale-factor=${FRIENDS_BROWSER_SCALE:-1}"
URL=${1:-https://duckduckgo.com/}
place() { # put the window on the bottom screen, full screen, once it exists
  for i in $(seq 1 40); do
    sway_cmd '[app_id="(?i)^chromium"]' move to output "${BOTTOM}", fullscreen enable >/dev/null 2>&1 && return
    sleep 0.5
  done
}
[ "$(compositor)" = "sway" ] && place &
log "chromium: start"
START=$(date +%s)
run "${B}" ${FLAGS} "${URL}" >> /tmp/frieNDS-chromium.log 2>&1 &
echo $! > /tmp/frieNDS-chromium.pid; wait $!
# kernels without unprivileged user namespaces cannot give Chromium its sandbox: then it quits at once
if [ $(( $(date +%s) - START )) -lt 5 ] && grep -qi "sandbox" /tmp/frieNDS-chromium.log; then
  log "chromium: no usable sandbox on this kernel, starting without it"
  [ "$(compositor)" = "sway" ] && place &
  run "${B}" ${FLAGS} --no-sandbox "${URL}" >> /tmp/frieNDS-chromium.log 2>&1 &
  echo $! > /tmp/frieNDS-chromium.pid; wait $!
fi
