#!/bin/sh
# frieNDS: brightness of each screen.
#   brightness.sh apply                 finds the two backlights (top/bottom) and sets the saved brightness (at every start)
#   brightness.sh set top|bottom|both N sets N percent
# Which backlight is which screen can be fixed by hand in /storage/.config/frieNDS/backlights.conf:
#   top=/sys/class/backlight/NAME
#   bottom=/sys/class/backlight/NAME
D=/storage/.config/frieNDS
MAP=${D}/data/backlights.tsv
mkdir -p "${D}/data"

find_backlights() {
  if [ -f "${D}/backlights.conf" ]; then cp "${D}/backlights.conf" "${MAP}"; return; fi
  set -- $(ls -d /sys/class/backlight/* 2>/dev/null | sort)
  [ $# -eq 0 ] && { rm -f "${MAP}"; return; }
  bottom=${2:-$1}
  # a backlight whose device path names the second DSI host belongs to the bottom screen (the RG DS's DSI-1)
  for b in "$@"; do
    case "$(readlink -f "$b/device" 2>/dev/null)" in *dsi1*|*dsi-1*|*dsi@1*) bottom=$b ;; esac
  done
  top=$1
  for b in "$@"; do [ "$b" != "${bottom}" ] && { top=$b; break; }; done
  [ $# -eq 1 ] && top=$1
  printf 'top=%s\nbottom=%s\n' "${top}" "${bottom}" > "${MAP}"
}
path_of() { sed -n "s/^$1=//p" "${MAP}" 2>/dev/null; }
set_pct() { # screen percent
  p=$(path_of "$1"); [ -n "$p" ] && [ -w "$p/brightness" ] || return 0
  m=$(cat "$p/max_brightness" 2>/dev/null); [ -n "$m" ] || return 0
  v=$(( m * $2 / 100 )); [ "$v" -lt 1 ] && v=1
  echo "$v" > "$p/brightness"
}
ini() { sed -n "s/^$1=//p" "${D}/frieNDS.ini" 2>/dev/null | tail -n1; }

case "$1" in
  apply)
    find_backlights
    t=$(ini bright_top); b=$(ini bright_bottom)
    [ -n "$t" ] && set_pct top "$t"
    [ -n "$b" ] && set_pct bottom "$b"
    ;;
  set)
    [ -f "${MAP}" ] || find_backlights
    case "$2" in both) set_pct top "$3"; set_pct bottom "$3" ;; top|bottom) set_pct "$2" "$3" ;; esac
    ;;
  *) echo "usage: brightness.sh apply | set top|bottom|both PERCENT"; exit 2 ;;
esac
exit 0
