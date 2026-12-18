#!/bin/sh
# Runs when a game ends (libfrieNDS.so calls it; the EmulationStation event is the fallback without the add-on).
# Gives the menu back its layout: bottom screen on, touch on and spread over both screens so it lands on the bottom one.
[ -n "${FRIENDS_SHIM}" ] && exit 0
. /storage/.config/frieNDS/common.sh
[ "$(compositor)" = "sway" ] || exit 0
. /storage/.config/profile.d/001-device_config 2>/dev/null
[ -f /storage/.config/profile.d/095-sway ] && . /storage/.config/profile.d/095-sway
sway_cmd output "${DEVICE_SECOND_SCREEN:-DSI-1}" power on
sway_cmd input "${TOUCH}" events enabled
sway_cmd input "${TOUCH}" map_to_output '*'
sway_cmd input "${TOUCH}" calibration_matrix 0.5 0 0.5 0 1 0
exit 0
