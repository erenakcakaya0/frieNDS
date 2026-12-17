#!/bin/bash
# Ports menu entry: installs frieNDS, or removes it when it is already installed.
if [ -f /storage/.config/frieNDS/uninstall.sh ]; then bash /storage/.config/frieNDS/uninstall.sh; exit; fi
for t in /storage/roms/themes/frieNDS /storage/.config/emulationstation/themes/frieNDS; do
  [ -f "$t/device/install.sh" ] && { bash "$t/device/install.sh"; exit; }
done
echo "Theme not found: copy the frieNDS folder to roms/themes first."
