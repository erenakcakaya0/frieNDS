# frieNDS - shared functions (used by launch.sh, sway-setup.sh, install.sh, uninstall.sh)
D=/storage/.config/frieNDS
ES_DIR=/storage/.config/emulationstation
ES_CFG=${ES_DIR}/es_settings.cfg
SWAY_CFG=/storage/.config/sway/config
KWIN_RULES=/run/rocknix/kwin/kwinrulesrc
TOUCH="1046:911:Goodix_Capacitive_TouchScreen"
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/var/run/0-runtime-dir}"

LOG=/storage/.config/frieNDS/frieNDS.log   # kept across reboots (/var/log is emptied at every start)
log() {
  [ "$(stat -c %s "${LOG}" 2>/dev/null || echo 0)" -gt 262144 ] && mv -f "${LOG}" "${LOG}.1"
  echo "$(date '+%F %T') $*" >> "${LOG}"
}
es_get() { sed -n "s/.*name=\"$1\" value=\"\([^\"]*\)\".*/\1/p" "${ES_CFG}" 2>/dev/null | head -n1; }
es_del() { [ -f "${ES_CFG}" ] && sed -i "/name=\"$1\" /d" "${ES_CFG}"; }
es_set() { # type name value
  grep -q '</config>' "${ES_CFG}" 2>/dev/null || { mkdir -p "${ES_DIR}"; printf '<?xml version="1.0"?>\n<config>\n</config>\n' > "${ES_CFG}"; }
  [ "$(es_get "$2")" = "$3" ] && [ -n "$3" ] && return 0
  sed -i "/name=\"$2\" /d; s|</config>|\t<$1 name=\"$2\" value=\"$3\" />\n</config>|" "${ES_CFG}"
}
es_backup() { [ -f "${D}/backup.$1" ] || es_get "$1" > "${D}/backup.$1"; }   # remember the user's own value once
es_restore() { # type name
  [ -f "${D}/backup.$2" ] || return 0
  v=$(cat "${D}/backup.$2"); if [ -n "${v}" ]; then es_set "$1" "$2" "${v}"; else es_del "$2"; fi; rm -f "${D}/backup.$2"
}
theme_selected() { [ "$(es_get ThemeSet)" = "frieNDS" ]; }
theme_dir() { for t in "${ES_DIR}/themes/frieNDS" /storage/roms/themes/frieNDS; do [ -f "$t/theme.xml" ] && { echo "$t"; return; }; done; }
compositor() {
  if pidof kwin_wayland >/dev/null; then echo kwin
  elif pidof sway >/dev/null; then echo sway
  fi
}
external_display() { # HDMI or USB-C monitor connected?
  for s in /sys/class/drm/card*-HDMI*/status /sys/class/drm/card*-DP*/status; do
    [ "$(cat "$s" 2>/dev/null)" = "connected" ] && return 0
  done
  return 1
}
sway_cmd() { SWAYSOCK="$(ls "${XDG_RUNTIME_DIR}"/sway-ipc.*.sock 2>/dev/null | head -n1)" swaymsg "$@" >/dev/null 2>&1; }
sway_tree() { SWAYSOCK="$(ls "${XDG_RUNTIME_DIR}"/sway-ipc.*.sock 2>/dev/null | head -n1)" swaymsg -t get_tree 2>/dev/null; }
panel_size() { # WxH of the top panel; known even before sway starts
  [ -n "${FRIENDS_PANEL}" ] && { echo "${FRIENDS_PANEL}"; return; }
  cat /sys/class/drm/card*-"${WLR_CON:-DSI-2}"/modes 2>/dev/null | head -n1
}
