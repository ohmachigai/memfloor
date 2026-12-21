#!/bin/sh
set -eu
unit=memfloor.service
pid() { systemctl show "$unit" -p MainPID --value; }
check_service() {
    systemctl is-enabled --quiet "$unit"
    systemctl is-active --quiet "$unit"
    current=$(pid)
    [ "$current" -gt 1 ]
    [ "$(readlink /proc/"$current"/exe)" = /usr/local/bin/memfloor ]
    echo "Running PID $current"
    grep '^VmRSS:' /proc/"$current"/status
    /usr/local/bin/memfloor --check
}
recover() {
    old=$(pid)
    systemctl kill --kill-who=main --signal="$1" "$unit"
    i=0
    while [ "$i" -lt "$2" ]; do
        sleep 1
        i=$((i+1))
        new=$(pid)
        if [ "$new" -gt 1 ] && [ "$new" != "$old" ]; then
            sleep 12
            [ "$(pid)" = "$new" ] || break
            check_service
            return 0
        fi
    done
    journalctl -u "$unit" -n 25 --no-pager
    return 1
}
[ "$(id -u)" = 0 ] || { echo "Run as root" >&2; exit 1; }
check_service
case ${1:-status} in
    status) ;;
    crash) recover SIGKILL 35 ;;
    hang) recover SIGSTOP 120 ;;
    *) echo "Usage: $0 [status|crash|hang]" >&2; exit 2 ;;
esac
