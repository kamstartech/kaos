#!/bin/bash
# Installs or updates the files that let SailfishOS run beside Android. Needs adb root; Kali must be installed (it has the compiler).
set -euo pipefail
cd "$(dirname "$0")"
if adb shell 'grep -qs "^overlay /data/rootfs " /proc/mounts'; then echo "Stop SailfishOS first: kaos-service --distro sailfish stop" >&2; exit 1; fi
adb shell 'rm -rf /data/local/tmp/kaos-sailfish && mkdir -p /data/local/tmp/kaos-sailfish'
adb push -q ./*.c compile.sh make-layer.sh layer /data/local/tmp/kaos-sailfish/
adb shell 'sh /data/local/tmp/kaos-sailfish/make-layer.sh /data/local/tmp/kaos-sailfish; r=$?; rm -rf /data/local/tmp/kaos-sailfish; exit $r'
