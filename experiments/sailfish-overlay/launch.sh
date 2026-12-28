#!/bin/sh
# Stands in for sailjail and invoker inside the sandbox: skips their options and starts the program directly
while [ $# -gt 0 ]; do case "$1" in
  --) shift; break ;;
  -p|-t|-d) shift 2 ;;
  -*) shift ;;
  *) break ;;
esac; done
. /tmp/svc.env; unset WAYLAND_SOCKET HOSTFD LIVE RUN
export LD_PRELOAD=/tmp/kaos-tls-padding.so QT_QPA_PLATFORM=wayland
echo "$(date +%T) $*" >> /tmp/launch.log
exec "$@" >> /tmp/apps.log 2>&1
