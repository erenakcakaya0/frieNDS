#!/bin/bash
# Removes the dual-screen setup. Games, saves, downloaded artwork and the theme folder stay.
# Usage: bash uninstall.sh [--purge]     --purge also deletes your avatar, play-time log, friends, sign-in, Account settings and Chromium from this device
. /etc/profile
. /storage/.config/frieNDS/common.sh
rm -f /storage/.config/system.d/essway.service.d/frieNDS.conf /storage/.config/system.d/sway.service.d/frieNDS.conf /storage/.config/system.d/sway-touch.service.d/frieNDS.conf
rm -f /storage/.config/emulationstation/scripts/game-start/frieNDS.sh /storage/.config/emulationstation/scripts/game-end/frieNDS.sh /storage/.config/emulationstation/scripts/theme-changed/frieNDS.sh
C=/storage/.config/drastic/config/drastic.cfg
[ -f "${C}" ] && sed -i 's/^controls_a\[CONTROL_INDEX_HINGE\] = 328/controls_a[CONTROL_INDEX_HINGE] = 65535/' "${C}"
[ -f "${SWAY_CFG}" ] && sh /storage/.config/frieNDS/sway-setup.sh off
# RetroArch network commands: put back the value the second-screen panel changed, if a game was still running
R=/storage/.config/retroarch/retroarch.cfg
for k in network_cmd_enable pause_nonactive; do
  [ -f "${D}/backup.$k" ] && [ -f "${R}" ] || continue
  v=$(cat "${D}/backup.$k")
  if [ "$v" = "unset" ]; then sed -i "/^$k *=/d" "${R}"; else sed -i "s|^$k *=.*|$k = \"$v\"|" "${R}"; fi
  rm -f "${D}/backup.$k"
done
PURGE=""; case "$*" in *--purge*) PURGE=1 ;; esac
# the music player and Soulseek stop; downloaded songs stay in roms/music
[ -x "${D}/frieNDS-music" ] && "${D}/frieNDS-music" --cmd quit >/dev/null 2>&1
[ -S /tmp/frieNDS-slsk/slsk.sock ] && python3 -c "import socket; s=socket.socket(socket.AF_UNIX); s.connect('/tmp/frieNDS-slsk/slsk.sock'); s.sendall(b'quit\n')" 2>/dev/null
rm -rf /storage/roms/frieNDS/utilities
# Chromium: the Ports entry needs frieNDS, so it goes; the browser folder stays unless --purge (sync.py unmounts before deleting)
rm -f /storage/roms/ports/Chromium.sh
# put the Ports entry back so frieNDS can be installed again later
[ -f "${D}/ports-entry.sh" ] && mkdir -p /storage/roms/ports && cp "${D}/ports-entry.sh" /storage/roms/ports/frieNDS.sh
[ -n "${PURGE}" ] && python3 -I "${D}/sync.py" app-remove chromium
# ES settings are written after ES has stopped, otherwise ES overwrites them on exit
cat > /tmp/frieNDS-finish.sh <<EOF
sleep 3; systemctl stop essway.service
. /storage/.config/frieNDS/common.sh
[ "\$(es_get ThemeSet)" = frieNDS ] && es_del ThemeSet
es_restore string FullScreenMenu; es_restore bool UseOSK; es_restore string HiddenSystems
rm -f /storage/.config/emulationstation/es_systems_frieNDS.cfg
python3 -I /storage/.config/frieNDS/sync.py ports-3ds undo   # 3DS games go back to Ports
rm -rf /storage/roms/frieNDS/3ds
[ -n "${PURGE}" ] && rm -rf /storage/.config/frieNDS/data /storage/.config/frieNDS/account
[ -n "${PURGE}" ] && rm -f /storage/.config/frieNDS/frieNDS.ini /storage/.config/frieNDS/session.json /storage/.config/frieNDS/server.conf /storage/.config/frieNDS/friends.txt /storage/.config/frieNDS/avatar.png /storage/.config/frieNDS/avatar_full.png /storage/.config/frieNDS/name.png /storage/.config/frieNDS/music.tsv /storage/.config/frieNDS/music.ini /storage/.config/frieNDS/soulseek.ini /storage/.config/frieNDS/soulseek-downloads.json
rm -rf /storage/.config/frieNDS/update /storage/.config/frieNDS/previous-theme /storage/.config/frieNDS/broken-theme
rm -f /storage/.config/frieNDS/*.sh /storage/.config/frieNDS/*.py /storage/.config/frieNDS/libfrieNDS.so /storage/.config/frieNDS/frieNDS-companion /storage/.config/frieNDS/frieNDS-music /storage/.config/frieNDS/no-companion /storage/.config/frieNDS/first-run /storage/.config/frieNDS/no-lid /storage/.config/frieNDS/no-shim
rmdir /storage/.config/frieNDS 2>/dev/null
sync; [ -n "${FRIENDS_TEST}" ] || systemctl reboot
EOF
echo "frieNDS is removed. Rebooting..."
systemd-run --no-block --collect sh /tmp/frieNDS-finish.sh
