#!/bin/sh
# Prepares the Sway config for two screens, or puts it back:  sway-setup.sh [on|off]   (default: depends on the selected theme)
# ROCKNIX rewrites this file on every boot; this runs before sway.service starts, so no reload is needed.
[ -f /etc/profile ] && . /etc/profile
[ -f /storage/.config/profile.d/095-sway ] && . /storage/.config/profile.d/095-sway
. "$(dirname "$0")/common.sh"
[ -f "${SWAY_CFG}" ] || exit 0
action=$1
if [ -z "${action}" ]; then
  if theme_selected && ! external_display; then action=on; else action=off; fi
fi

if [ "${action}" = "off" ]; then
  grep -q '^# frieNDS' "${SWAY_CFG}" && [ -f "${SWAY_CFG}.before-frieNDS" ] && mv "${SWAY_CFG}.before-frieNDS" "${SWAY_CFG}"
  exit 0
fi
grep -q '^# frieNDS' "${SWAY_CFG}" && exit 0

TOP=${WLR_CON:-DSI-2}; BOTTOM=${DEVICE_SECOND_SCREEN:-DSI-1}; P=$(panel_size); W=${P%x*}; H=${P#*x}
[ -n "${W}" ] && [ -n "${H}" ] || exit 0
cp "${SWAY_CFG}" "${SWAY_CFG}.before-frieNDS"
# Drops the reload on every ES window (a freeze of about 2 s) and the line that turns the bottom screen off
sed -i -e '/for_window \[app_id="emulationstation"\] reload/d' -e '/emulationstation.*focus output.*power off/d' "${SWAY_CFG}"
cat >> "${SWAY_CFG}" <<EOF
# frieNDS: one ES window covers both panels. The third panel width is off screen, so ES menus are centred on the bottom screen.
floating_maximum_size $((W * 3)) x ${H}
output ${TOP} position 0 0
output ${BOTTOM} position ${W} 0
seat seat0 attach "${TOUCH}"
for_window [app_id="^emulationstation$"] floating enable, fullscreen disable, border none, resize set $((W * 3)) ${H}, move absolute position 0 0, focus
# second-screen panel for supported games (companion.sh): bottom screen, full screen, never takes the focus from the game
no_focus [app_id="^frieNDS-companion$"]
for_window [app_id="^frieNDS-companion$"] move to output ${BOTTOM}, fullscreen enable, border none
# frieNDS Music: the app spans both screens like the menu; the in-game panel floats over the bottom screen
for_window [app_id="^frieNDS-music$"] floating enable, border none, resize set $((W * 2)) ${H}, move absolute position 0 0, focus
for_window [app_id="^frieNDS-music-panel$"] floating enable, border none, sticky enable
for_window [app_id="^emulationstation$"] output ${BOTTOM} power on, output ${TOP} position 0 0, output ${BOTTOM} position ${W} 0, input "${TOUCH}" map_to_output *, input "${TOUCH}" calibration_matrix 0.5 0 0.5 0 1 0
EOF
