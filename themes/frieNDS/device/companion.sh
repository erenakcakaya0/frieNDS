#!/bin/sh
# Second-screen panel for supported games (for now: Pokemon Emerald, US). Read only: it never changes the game.
#   companion.sh prepare ROM   called by game-start.sh before the emulator starts; exit 0 = this game gets the panel
#   companion.sh run           runs in the background: waits for RetroArch, shows the panel, cleans up afterwards
#   touch /storage/.config/frieNDS/no-companion   turns it off
. /storage/.config/frieNDS/common.sh
RA_CFG=/storage/.config/retroarch/retroarch.cfg
STATE=/tmp/frieNDS-companion.port

game_code() { # 4-letter code from the cartridge header (offset 0xAC) of a .gba, or of the .gba inside a .zip
  case "$1" in
    *.gba | *.GBA) dd if="$1" bs=1 skip=172 count=4 2>/dev/null ;;
    *.zip | *.ZIP) unzip -p "$1" 2>/dev/null | dd bs=1 skip=172 count=4 2>/dev/null ;;
  esac
}
ra_get() { sed -n "s/^$1 *= *\"\{0,1\}\([^\"]*\)\"\{0,1\}.*/\1/p" "${RA_CFG}" 2>/dev/null | head -n1; }
ra_set() {
  [ -f "${RA_CFG}" ] || return 0
  if grep -q "^$1 *=" "${RA_CFG}"; then sed -i "s|^$1 *=.*|$1 = \"$2\"|" "${RA_CFG}"; else echo "$1 = \"$2\"" >> "${RA_CFG}"; fi
}
# RetroArch settings changed for the panel; the old values come back when the game ends
ra_change() { # key value
  if [ "$(ra_get "$1")" != "$2" ]; then
    [ -f "${D}/backup.$1" ] || { v=$(ra_get "$1"); echo "${v:-unset}" > "${D}/backup.$1"; }
    ra_set "$1" "$2"
  fi
}
restore_ra() {
  for k in network_cmd_enable pause_nonactive; do
    [ -f "${D}/backup.$k" ] || continue
    v=$(cat "${D}/backup.$k")
    if [ "$v" = "unset" ]; then sed -i "/^$k *=/d" "${RA_CFG}"; else ra_set "$k" "$v"; fi
    rm -f "${D}/backup.$k"
  done
}

[ -f "${D}/backup.network_cmd" ] && mv "${D}/backup.network_cmd" "${D}/backup.network_cmd_enable"   # name used by 0.1

case "$1" in
prepare)
  [ -f "${D}/no-companion" ] && exit 1
  [ -x "${D}/frieNDS-companion" ] || exit 1
  case "$2" in */gba/*) ;; *) exit 1 ;; esac
  [ "$(game_code "$2")" = "BPEE" ] || exit 1
  if [ "$(compositor)" != "sway" ]; then
    log "companion: only the Sway session is supported for now (ROCKNIX nightly shows its own lowerdeck panel)"
    exit 1
  fi
  # RetroArch answers memory reads on this port while the game runs. A tap on the panel takes the focus for a moment:
  # RetroArch must not pause then.
  ra_change network_cmd_enable true
  ra_change pause_nonactive false
  p=$(ra_get network_cmd_port); echo "${p:-55355}" > "${STATE}"
  exit 0
  ;;
run)
  [ -f "${STATE}" ] || exit 0
  PORT=$(cat "${STATE}")
  . /storage/.config/profile.d/001-device_config 2>/dev/null
  [ -f /storage/.config/profile.d/095-sway ] && . /storage/.config/profile.d/095-sway
  TOP=${WLR_CON:-DSI-2}; BOTTOM=${DEVICE_SECOND_SCREEN:-DSI-1}
  i=0; until pidof retroarch >/dev/null; do i=$((i + 1)); [ $i -gt 60 ] && { rm -f "${STATE}"; restore_ra; exit 0; }; sleep 0.5; done
  sleep 1
  sway_cmd output "${BOTTOM}" power on
  sway_cmd input "${TOUCH}" map_to_output "${BOTTOM}"
  sway_cmd input "${TOUCH}" calibration_matrix 1 0 0 0 1 0
  log "companion: start (port ${PORT})"
  SDL_VIDEODRIVER=wayland SDL_VIDEO_WAYLAND_WMCLASS=frieNDS-companion FRIENDS_THEME="$(theme_dir)" FRIENDS_TOP="${TOP}" \
    nice -n 5 "${D}/frieNDS-companion" --port "${PORT}" --size "$(panel_size)" >> /storage/.config/frieNDS/frieNDS.log 2>&1 &
  PID=$!
  # the window rules in the Sway config put it on the bottom screen; repeat them here in case the config is older.
  # RetroArch may open across both screens (full screen over all outputs) or on the bottom one: it belongs on the top
  # screen only, so the bottom one shows nothing but the panel. Checked again for a while: RetroArch can come back.
  sleep 1
  n=0
  while [ $n -lt 12 ] && kill -0 ${PID} 2>/dev/null; do
    where=$(sway_tree | python3 -I -c '
import json, sys
def walk(n, out=None):
    if n.get("type") == "output": out = n.get("name")
    yield n, out
    for c in n.get("nodes", []) + n.get("floating_nodes", []): yield from walk(c, out)
t = json.load(sys.stdin)
for n, out in walk(t):
    a = (n.get("app_id") or (n.get("window_properties") or {}).get("class") or "").lower()
    if "retroarch" in a: print(out, n.get("fullscreen_mode", 0)); break
' 2>/dev/null)
    if [ -n "${where}" ] && [ "${where}" != "${TOP} 1" ]; then
      [ $n -eq 0 ] && log "companion: RetroArch was on ${where% *} (full screen mode ${where#* }), moved to ${TOP}"
      sway_cmd '[app_id="(?i)retroarch"]' fullscreen disable
      sway_cmd '[app_id="(?i)retroarch"]' move to output "${TOP}", fullscreen enable
    fi
    sway_cmd '[app_id="^frieNDS-companion$"]' move to output "${BOTTOM}", fullscreen enable
    sway_cmd focus output "${TOP}"
    n=$((n + 1)); sleep 1
  done
  wait ${PID}
  if pidof retroarch >/dev/null; then
    # the panel closed while the game still runs: dark bottom screen and no touch, as for other games (game-end.sh restores)
    log "companion: closed early"
    sway_cmd output "${BOTTOM}" power off
    sway_cmd input "${TOUCH}" events disabled
    while pidof retroarch >/dev/null; do sleep 2; done
  fi
  sh "${D}/game-end.sh"
  restore_ra
  rm -f "${STATE}"
  log "companion: stop"
  ;;
esac
