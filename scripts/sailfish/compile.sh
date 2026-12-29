#!/bin/sh
# Compiles the programs of the SailfishOS layer in the current folder. Used by make-layer.sh and package-beside.sh.
set -e
gcc -O2 -Wall -fPIC -shared -Wl,-soname,libhwc2.so.1 -o libhwc2.so.1.0.0 kaos-hwc2.c -ldl -lpthread
gcc -O2 -Wall -o kaos-mce kaos-mce.c $(pkg-config --cflags dbus-1) -ldbus-1 -lpthread -lm
gcc -O2 -Wall -o kaos-notify kaos-notify.c $(pkg-config --cflags dbus-1) -ldbus-1
gcc -O2 -Wall -o kaos-net kaos-net.c $(pkg-config --cflags dbus-1) -ldbus-1 -lpthread
gcc -O2 -Wall -o kaos-dropcaps kaos-dropcaps.c
strip libhwc2.so.1.0.0 kaos-mce kaos-net kaos-notify kaos-dropcaps
