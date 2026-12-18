#!/bin/sh
# Restarts the interface (after a language change).
# restart-ui.sh set NAME VALUE [NAME VALUE ...] also changes EmulationStation settings while it is stopped (appearance, accent color):
# EmulationStation writes its settings when it quits, so they can only be changed in between.
if [ "$1" = "set" ]; then
  shift
  : > /tmp/frieNDS-es-set
  while [ $# -ge 2 ]; do
    case "$1$2" in *[!A-Za-z0-9._-]*) ;; *) echo "$1 $2" >> /tmp/frieNDS-es-set ;; esac
    shift 2
  done
  cat > /tmp/frieNDS-restart.sh <<'END'
. /storage/.config/frieNDS/common.sh
systemctl stop essway.service
while read -r n v; do es_set string "$n" "$v"; done < /tmp/frieNDS-es-set
rm -f /tmp/frieNDS-es-set
systemctl start essway.service
END
  systemd-run --no-block --collect sh /tmp/frieNDS-restart.sh
else
  systemd-run --no-block --collect systemctl restart essway.service
fi
