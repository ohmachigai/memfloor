#!/bin/sh
set -eu
cd "$(dirname "$0")"
[ -d /run/systemd/system ] || { echo "A running systemd host is required" >&2; exit 1; }
make -B memfloor
./memfloor --check
if [ "$(id -u)" = 0 ]; then
    make install
else
    sudo make install
fi
