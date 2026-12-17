#!/bin/bash
# Started by essway.service. Falls back to the stock EmulationStation when frieNDS is not selected, an external display is connected or something goes wrong.
. /etc/profile
. /storage/.config/frieNDS/common.sh
CRASHES=/tmp/frieNDS-crashes
COMP=$(compositor)

kwin_rule() { # on|off
  [ -f "${KWIN_RULES}" ] || return 1
  local pos size
  pos=$(sed -n '/^\[rocknix-span\]/,/^size=/s/^position=//p' "${KWIN_RULES}" | head -n1)
  size=$(sed -n '/^\[rocknix-span\]/,/^size=/s/^size=//p' "${KWIN_RULES}" | head -n1)
  # Removes only its own section: ROCKNIX may reorder the sections when it rewrites the file
  awk '/^\[/ { skip = ($0 == "[frieNDS]") } !skip' "${KWIN_RULES}" | sed 's/^Order=frieNDS,/Order=/' > /tmp/frieNDS-rules && cat /tmp/frieNDS-rules > "${KWIN_RULES}"
  if [ "$1" = "on" ]; then
    [ -n "${pos}" ] && [ -n "${size}" ] || return 1
    SIZE="${size/,/ }"
    sed -i 's/^Order=/Order=frieNDS,/' "${KWIN_RULES}"
    cat >> "${KWIN_RULES}" <<EOF
[frieNDS]
Description=EmulationStation on both panels
wmclass=emulationstation
wmclassmatch=1
types=1
fullscreen=false
fullscreenrule=2
decorationpolicy=none
decorationpolicyrule=2
position=${pos}
positionrule=2
size=${size}
sizerule=2
EOF
  fi
  dbus-send --bus="unix:path=${XDG_RUNTIME_DIR}/bus" --type=method_call --print-reply --dest=org.kde.KWin /KWin org.kde.KWin.reconfigure >/dev/null 2>&1
  return 0
}

stock() {
  log "stock EmulationStation: $1"
  [ "${COMP}" = "kwin" ] && grep -q '^\[frieNDS\]' "${KWIN_RULES}" 2>/dev/null && kwin_rule off
  if [ "${COMP}" = "sway" ] && grep -q '^# frieNDS' "${SWAY_CFG}" 2>/dev/null; then
    sh /storage/.config/frieNDS/sway-setup.sh off; sway_cmd reload
  fi
  es_restore string FullScreenMenu; es_restore bool UseOSK; rm -f "${ES_DIR}/es_systems_frieNDS.cfg"
  exec /usr/bin/start_es.sh
}

if [ -f /storage/.config/frieNDS/first-run ]; then # first start after installing: settings are written while ES is not running
  es_set string ThemeSet frieNDS; es_set bool EnableSounds true; rm -f /storage/.config/frieNDS/first-run
fi
theme_selected || stock "another theme is selected"
external_display && stock "external display connected"
N=$(cat ${CRASHES} 2>/dev/null || echo 0)
[ "${N}" -ge 2 ] && stock "EmulationStation crashed twice"
es_backup FullScreenMenu; es_backup UseOSK

case ${COMP} in
  kwin)
    kwin_rule on || stock "no KWin rule for two screens"
    es_set string FullScreenMenu true      # menus use both screens
    ;;
  sway)
    if ! grep -q '^# frieNDS' "${SWAY_CFG}"; then sh /storage/.config/frieNDS/sway-setup.sh on; sway_cmd reload; fi
    P=$(panel_size); SIZE="$((${P%x*} * 3)) ${P#*x}"
    es_set string FullScreenMenu false
    ;;
  *) stock "no supported compositor found" ;;
esac

THEME=$(theme_dir); SHIM="${D}/libfrieNDS.so"; PRE=""
if [ "${N}" -eq 0 ] && [ -f "${SHIM}" ] && [ ! -f "${D}/no-shim" ]; then
  # libfrieNDS.so adds the cartridge animation, bottom keyboard, vibration and the Account screens to the stock EmulationStation.
  # After a crash it is left out for one start, so a problem in it can never lock you out of the menu.
  PRE="env LD_PRELOAD=${SHIM} FRIENDS_THEME=${THEME} "
  es_set bool UseOSK false
  LNG=$(sed -n 's/^system\.language=\(..\).*/\1/p' /storage/.config/system/configs/system.cfg 2>/dev/null | head -n1)
  TXT="${THEME}/lang/${LNG:-en}.txt"; [ -f "${TXT}" ] || TXT="${THEME}/lang/en.txt"
  mkdir -p "${D}/account" "${D}/data"; [ -f "${D}/account/Account.txt" ] || echo "Open this from the Account icon." > "${D}/account/Account.txt"
  cat > "${ES_DIR}/es_systems_frieNDS.cfg" <<EOF
<?xml version="1.0"?>
<systemList><system><name>hesap</name><fullname>$(sed -n 's/^account=//p' "${TXT}")</fullname><manufacturer></manufacturer><release>2026</release><hardware>system</hardware><path>${D}/account</path><extension>.txt</extension><command>true open-account</command><platform>ignore</platform><theme>hesap</theme></system></systemList>
EOF
  [ -f /tmp/frieNDS-booted ] || { touch /tmp/frieNDS-booted; setsid nice -n 15 python3 -I "${D}/sync.py" boot </dev/null >/dev/null 2>&1 & }
else
  es_restore bool UseOSK; rm -f "${ES_DIR}/es_systems_frieNDS.cfg"; log "starting without libfrieNDS.so"
fi

# ROCKNIX's own start script with only the window size (and the line above) added, so it stays current after system updates
sed -e 's|\$(dirname \$0)|/usr/bin|g' -e "s|^\(exec \)\{0,1\}\(emulationstation .*\)|\1${PRE}\2 --windowed --resolution ${SIZE}|" /usr/bin/start_es.sh > /tmp/frieNDS-es.sh
grep -q -- '--resolution' /tmp/frieNDS-es.sh || stock "start_es.sh has an unknown layout"
log "two screens (${COMP}) ${SIZE}"
t0=${SECONDS}
bash /tmp/frieNDS-es.sh; code=$?
case ${code} in
  0|130|137|143) echo 0 > ${CRASHES} ;;                        # normal end or stopped by the system
  4|6|7|8|11|132|134|135|136|139) echo $((N + 1)) > ${CRASHES}; log "EmulationStation crashed (${code})" ;;
  *) if [ $((SECONDS - t0)) -lt 15 ]; then echo $((N + 1)) > ${CRASHES}; log "EmulationStation ended early (${code})"; else echo 0 > ${CRASHES}; fi ;;
esac
exit ${code}
