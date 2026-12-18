#!/bin/sh
# frieNDS Music
#   music.sh           the app (Utilities > Music): now playing on the top screen, library and buttons on the bottom one
#   music.sh overlay   the see-through panel over a running game; the player starts it on Anbernic key + R3
. /storage/.config/frieNDS/common.sh
. /storage/.config/profile.d/001-device_config 2>/dev/null
[ -f /storage/.config/profile.d/095-sway ] && . /storage/.config/profile.d/095-sway
B="${D}/frieNDS-music"
[ -x "${B}" ] || { log "music: player missing"; exit 1; }
export FRIENDS_THEME="$(theme_dir)" FRIENDS_DIR="${D}" FRIENDS_TOP="${WLR_CON:-DSI-2}" FRIENDS_BOTTOM="${DEVICE_SECOND_SCREEN:-DSI-1}"
P=$(panel_size); W=${P%x*}; H=${P#*x}
[ -n "${W}" ] && [ -n "${H}" ] || { W=640; H=480; }

case "$1" in
overlay)
  [ "$(compositor)" = "sway" ] || { log "music: the in-game panel needs the Sway session"; exit 0; }
  export FRIENDS_PANEL_SIZE="${W}x${H}"
  exec python3 -I "${D}/music_panel.py"
  ;;
*)
  if [ "$(compositor)" = "sway" ]; then
    # one window over both screens, like the menu: the left half is the top screen, the right half the bottom one
    ( for i in $(seq 1 40); do
        SWAYSOCK="$(ls "${XDG_RUNTIME_DIR}"/sway-ipc.*.sock 2>/dev/null | head -n1)" swaymsg "[app_id=\"^frieNDS-music\$\"]" \
          floating enable, border none, resize set $((W * 2)) "${H}", move absolute position 0 0, focus >/dev/null 2>&1 && break
        sleep 0.25
      done ) &
    log "music: start"
    SDL_VIDEODRIVER=wayland "${B}" --size "$((W * 2))x${H}" >> "${LOG}" 2>&1
  else
    "${B}" --size "${W}x${H}" >> "${LOG}" 2>&1
  fi
  log "music: closed"
  ;;
esac
