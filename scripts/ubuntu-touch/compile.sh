#!/bin/sh
# Compiles the programs of the Ubuntu Touch layer in the current folder. Used by make-layer.sh and package-beside.sh.
set -e
gcc -O2 -Wall -fPIC -shared -Wl,-soname,libhwc2.so.1 -o libhwc2.so.1.0.0 kaos-hwc2.c -ldl -lpthread
gcc -O2 -Wall -o kaos-dropcaps kaos-dropcaps.c
gcc -O2 -Wall -fPIC -shared -o kaos-nominisf.so kaos-nominisf.c -ldl
gcc -O2 -Wall -fPIC -shared -fno-builtin -o kaos-fixes.so kaos-fixes.c -ldl
gcc -O2 -Wall -DDNS_ONLY -o kaos-net kaos-net.c -lpthread
gcc -O2 -Wall -DICON=\"notification\" -o kaos-notify kaos-notify.c $(pkg-config --cflags dbus-1) -ldbus-1
strip kaos-net kaos-notify libhwc2.so.1.0.0 kaos-dropcaps kaos-nominisf.so kaos-fixes.so
