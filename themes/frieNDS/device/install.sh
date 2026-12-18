#!/bin/bash
# Installs frieNDS for both screens. Nothing outside /storage is changed and uninstall.sh puts everything back.
# Usage: bash install.sh [--force] [--no-reboot]
K="$(cd "$(dirname "$0")" && pwd)"
. /etc/profile
. "${K}/common.sh"
MODEL=$(tr -d '\0' </sys/firmware/devicetree/base/model 2>/dev/null)
case "${MODEL} $*" in
  *"RG DS"*|*--force*) ;;
  *) echo "This installer is for the Anbernic RG DS and RG DS Plus (found: ${MODEL:-unknown}). The theme works on one screen without it."; exit 1 ;;
esac
SYSD=/storage/.config/system.d
EVENTS=${ES_DIR}/scripts
# Versions up to 3.1 were called Mentese: take over their account, play times and settings, then remove what they had set up
OLD=/storage/.config/mentese
if [ -d "${OLD}" ] || [ -f "${SYSD}/essway.service.d/mentese.conf" ]; then
  rm -f "${SYSD}/essway.service.d/mentese.conf" "${SYSD}/sway.service.d/mentese.conf" "${SYSD}/sway-touch.service.d/mentese.conf"
  rm -f "${EVENTS}/game-start/mentese.sh" "${EVENTS}/theme-changed/mentese.sh" "${ES_DIR}/es_systems_mentese.cfg" /storage/roms/ports/Mentese.sh
  if [ -d "${OLD}" ] && [ ! -d "${D}" ]; then mv "${OLD}" "${D}" && [ -f "${D}/mentese.ini" ] && mv "${D}/mentese.ini" "${D}/frieNDS.ini"; rm -f "${D}/Mentese.sh" "${D}/libmentese.so"; fi
  [ -d /storage/roms/mentese ] && [ ! -d /storage/roms/frieNDS ] && mv /storage/roms/mentese /storage/roms/frieNDS
  log "taken over from Mentese"; echo "Your Mentese settings were kept. The old theme folder roms/themes/mentese can be deleted."
fi
for d in "${SYSD}"/essway.service.d/*.conf; do
  [ -f "$d" ] && [ "${d##*/}" != "frieNDS.conf" ] && grep -q '^ExecStart=' "$d" && { echo "Another dual-screen setup was found: $d. Remove it first."; exit 1; }
done
mkdir -p "${D}/data" "${SYSD}/essway.service.d" "${EVENTS}/game-start" "${EVENTS}/game-end" "${EVENTS}/theme-changed" /storage/roms/frieNDS
# Files of the first version had other names
rm -f "${D}/baslat.sh" "${D}/ortak.sh" "${D}/kur.sh" "${D}/kaldir.sh" "${D}/sway-ayar.sh" "${D}/oyun-basladi.sh" "${D}/tema-degisti.sh" "${D}/kapak.py" "${D}/ilk" "${D}/eski-tammenu" "${D}/kapak-kapali"
# each file is written next to the old one and then renamed over it: programs that are running (the add-on in the menu,
# the music player in the background) keep their old copy instead of crashing on a half-written one
for f in "${K}"/*.sh "${K}"/*.py "${K}"/*.so "${K}"/frieNDS-companion "${K}"/frieNDS-music; do
  [ -f "$f" ] || continue
  cp "$f" "${D}/.new.${f##*/}" && mv -f "${D}/.new.${f##*/}" "${D}/${f##*/}" || exit 1
done
chmod 755 "${D}"/*.sh "${D}/frieNDS-companion" || exit 1
[ -f "${D}/frieNDS-music" ] && chmod 755 "${D}/frieNDS-music"
# An empty server.conf in the package never replaces one that is filled in
if grep -q '^api_key=.' "${K}/server.conf" 2>/dev/null || [ ! -f "${D}/server.conf" ]; then cp "${K}/server.conf" "${D}/server.conf"; fi
[ -f "${D}/frieNDS.ini" ] || (umask 077; printf 'haptics=2\nmenu_haptics=1\nlaunch_anim=2\nshake=1\nscrape=1\nra_sync=1\n' > "${D}/frieNDS.ini")
printf '[Service]\nExecStart=\nExecStart=/bin/bash /storage/.config/frieNDS/launch.sh\n' > "${SYSD}/essway.service.d/frieNDS.conf"
if [ -f /usr/lib/systemd/system/sway.service ]; then
  mkdir -p "${SYSD}/sway.service.d" "${SYSD}/sway-touch.service.d"
  printf '[Service]\nExecStartPre=-/bin/sh /storage/.config/frieNDS/sway-setup.sh\n' > "${SYSD}/sway.service.d/frieNDS.conf"
  # The stock service maps touch to the top screen at boot; sway-setup.sh does the mapping instead
  printf '[Service]\nExecStart=\nExecStart=/bin/true\n' > "${SYSD}/sway-touch.service.d/frieNDS.conf"
fi
ln -sf "${D}/game-start.sh" "${EVENTS}/game-start/frieNDS.sh"
ln -sf "${D}/game-end.sh" "${EVENTS}/game-end/frieNDS.sh"
ln -sf "${D}/theme-changed.sh" "${EVENTS}/theme-changed/frieNDS.sh"
touch "${D}/first-run"
# The Ports entry was only needed to install; removing frieNDS is in Account > Settings (uninstall.sh puts the entry back)
cp /storage/roms/ports/frieNDS.sh "${D}/ports-entry.sh" 2>/dev/null
rm -f /storage/roms/ports/frieNDS.sh
log "installed: ${MODEL}, $(sed -n 's/^OS_VERSION=//p' /etc/os-release)"
sync
case "$*" in *--no-reboot*) echo "frieNDS is installed. Reboot to start it." ;; *) echo "frieNDS is installed. Rebooting..."; sleep 3; systemctl reboot ;; esac
