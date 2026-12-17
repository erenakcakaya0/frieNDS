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
restore_network_cmd() {
  [ -f "${D}/backup.network_cmd" ] || return 0
  ra_set network_cmd_enable "$(cat "${D}/backup.network_cmd")"
  rm -f "${D}/backup.network_cmd"
}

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
  # RetroArch answers memory reads on this port while the game runs; the old value comes back when the panel closes
  if [ "$(ra_get network_cmd_enable)" != "true" ]; then
    [ -f "${D}/backup.network_cmd" ] || { v=$(ra_get network_cmd_enable); echo "${v:-false}" > "${D}/backup.network_cmd"; }
    ra_set network_cmd_enable true
  fi
  p=$(ra_get network_cmd_port); echo "${p:-55355}" > "${STATE}"
  exit 0
  ;;
run)
  [ -f "${STATE}" ] || exit 0
  PORT=$(cat "${STATE}")
  . /storage/.config/profile.d/001-device_config 2>/dev/null
  [ -f /storage/.config/profile.d/095-sway ] && . /storage/.config/profile.d/095-sway
  TOP=${WLR_CON:-DSI-2}; BOTTOM=${DEVICE_SECOND_SCREEN:-DSI-1}
  i=0; until pidof retroarch >/dev/null; do i=$((i + 1)); [ $i -gt 60 ] && { rm -f "${STATE}"; restore_network_cmd; exit 0; }; sleep 0.5; done
  sleep 1
  sway_cmd output "${BOTTOM}" power on
  sway_cmd input "${TOUCH}" map_to_output "${BOTTOM}"
  sway_cmd input "${TOUCH}" calibration_matrix 1 0 0 0 1 0
  log "companion: start (port ${PORT})"
  SDL_VIDEODRIVER=wayland SDL_VIDEO_WAYLAND_WMCLASS=frieNDS-companion FRIENDS_THEME="$(theme_dir)" \
    nice -n 5 "${D}/frieNDS-companion" --port "${PORT}" --size "$(panel_size)" >> /var/log/frieNDS.log 2>&1 &
  PID=$!
  # the window rules in the Sway config put it on the bottom screen; repeat them here in case the config is older
  sleep 1
  sway_cmd '[app_id="^frieNDS-companion$"]' move to output "${BOTTOM}", fullscreen enable
  sway_cmd focus output "${TOP}"
  wait ${PID}
  # back to the EmulationStation layout: touch spans both screens and lands on the bottom one
  sway_cmd input "${TOUCH}" map_to_output '*'
  sway_cmd input "${TOUCH}" calibration_matrix 0.5 0 0.5 0 1 0
  restore_network_cmd
  rm -f "${STATE}"
  log "companion: stop"
  ;;
esac
