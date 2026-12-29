#!/bin/bash
# Installs or updates the files that let Ubuntu Touch run beside Android. Needs adb root; Kali must be installed (it has the compiler).
set -euo pipefail
cd "$(dirname "$0")"
if adb shell 'grep -qs "^overlay /data/rootfs " /proc/mounts'; then echo "Stop Ubuntu Touch first: kaos-service --distro ubuntu-touch stop" >&2; exit 1; fi
adb shell 'rm -rf /data/local/tmp/kaos-ubuntu-touch && mkdir -p /data/local/tmp/kaos-ubuntu-touch'
adb push -q ../sailfish/kaos-hwc2.c ../sailfish/kaos-dropcaps.c ../sailfish/kaos-net.c ../sailfish/kaos-notify.c ./*.c compile.sh make-layer.sh layer /data/local/tmp/kaos-ubuntu-touch/
adb shell 'sh /data/local/tmp/kaos-ubuntu-touch/make-layer.sh /data/local/tmp/kaos-ubuntu-touch; r=$?; rm -rf /data/local/tmp/kaos-ubuntu-touch; exit $r'
