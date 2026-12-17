#!/bin/sh
# EmulationStation "theme-changed" event: $1 = new, $2 = old. The canvas size changes, so ES restarts.
[ "$1" = "$2" ] && exit 0
case "$1:$2" in frieNDS:*|*:frieNDS) systemd-run --no-block --collect sh -c 'sleep 2; systemctl restart essway.service' ;; esac
