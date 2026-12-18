#!/bin/sh
# Runs when a game starts: $1 = path of the game
[ -n "${FRIENDS_SHIM}" ] && exit 0   # called by EmulationStation; libfrieNDS.so calls it again after the cartridge animation
. /storage/.config/frieNDS/common.sh
theme_selected || exit 0
# Sway: open the game on the top panel and switch the bottom one off for single-screen games (DraStic and portrait games switch it on themselves).
# Supported games (companion.sh) keep the bottom screen for the second-screen panel instead.
case "$1" in */frieNDS/utilities/*) exit 0 ;; esac   # frieNDS's own apps (Music, Chromium) arrange the screens themselves
if [ "$(compositor)" = "sway" ]; then
  . /storage/.config/profile.d/001-device_config 2>/dev/null
  [ -f /storage/.config/profile.d/095-sway ] && . /storage/.config/profile.d/095-sway
  sway_cmd focus output "${WLR_CON:-DSI-2}"
  case "$1" in */frieNDS/3ds/*) exit 0 ;; esac   # 3DS games (Pocket Native) decide about both screens themselves
  if sh /storage/.config/frieNDS/companion.sh prepare "$1"; then
    setsid sh /storage/.config/frieNDS/companion.sh run >>/storage/.config/frieNDS/frieNDS.log 2>&1 </dev/null &
  else
    sway_cmd output "${DEVICE_SECOND_SCREEN:-DSI-1}" power off
    # A touch on the dark bottom screen would land on the menu behind the game, take the focus and pause RetroArch.
    # DS games and Ports (Chromium...) use touch; game-end.sh switches it back on.
    case "$1" in
      */nds/*|*/ndsiware/*|*.nds|*.NDS|*/ports/*|*/tools/*) ;;
      *) sway_cmd input "${TOUCH}" events disabled ;;
    esac
  fi
fi
case "$1" in
  */nds/*|*/ndsiware/*|*.nds|*.NDS) ;;
  *) exit 0 ;;
esac
[ -f /storage/.config/frieNDS/no-lid ] && exit 0
# DraStic's "Hinge" key is empty on ROCKNIX: bind it to Pause (256 + scancode 72). A key you set yourself is left alone.
C=/storage/.config/drastic/config/drastic.cfg
[ -f "${C}" ] && sed -i 's/^controls_a\[CONTROL_INDEX_HINGE\] = 65535/controls_a[CONTROL_INDEX_HINGE] = 328/' "${C}"
setsid python3 -I /storage/.config/frieNDS/lid.py >>/storage/.config/frieNDS/frieNDS.log 2>&1 </dev/null &
