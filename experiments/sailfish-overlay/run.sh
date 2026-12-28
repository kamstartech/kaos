#!/bin/bash
# run.sh build | live [seconds] | stop | log | sh (script on stdin, runs in the sandbox) | clean   (Kali must be running beside Android)
cd "$(dirname "$0")"; K=/data/.stowaway/kali/root
kali(){ adb shell "cat > $K/q.sh"; adb shell 'I=$(ps -A -o PID,PPID | awk -v u=$(pidof unshare_kaos) "\$2==u{print \$1}"); nsenter -t $I -m -p -u /bin/sh /root/q.sh; rm -f '$K'/q.sh'; }
P='export PATH=/usr/sbin:/usr/bin:/sbin:/bin'
case $1 in
build) adb shell mkdir -p $K/sfb; adb push enter.sh in2.sh launch.sh sailjaild.sh mce.py touch.py shim.c grab.c ../../scripts/sailfish/kaos-hwc2.c xdg-shell.c xdg-shell.h $K/sfb/ | tail -1
  kali <<<"$P; cd /root/sfb; gcc -shared -fPIC -O1 -g -o shim.so shim.c xdg-shell.c -Wl,--no-as-needed -lwayland-client -ldl && gcc -shared -fPIC -O1 -Wall -o grab.so grab.c -ldl && chmod 755 /root/sfb && install -m 644 grab.so /usr/local/lib/sf-grab.so && echo built" ;;
live) S=${2:-900}
  kali <<<"$P; systemctl reset-failed sf-live 2>/dev/null; systemd-run --unit=sf-live --collect -E LIVE=1 -E DIRECT=$DIRECT -E RUN=$S -p TimeoutStopSec=4 -p RuntimeMaxSec=$((S+60)) -p 'ExecStopPost=/usr/bin/systemctl --no-block start kaos-ui-stream' /system/bin/busybox_kaos unshare -m /bin/sh /root/sfb/enter.sh" ;;
stop) kali <<<"$P; systemctl kill -s KILL sf-live 2>/dev/null; sleep 1; systemctl stop sf-live 2>/dev/null; systemctl start kaos-ui-stream; systemctl is-active kaos-ui-stream phosh" ;;
log) kali <<<"$P; systemctl is-active sf-live; journalctl -b -u sf-live -o cat --no-pager | tail -${2:-40}" ;;
sh) { echo "$P; "'L=$(pgrep -x lipstick); cat > /proc/$L/root/tmp/x.sh <<"XEOF"'; echo 'export LD_PRELOAD=/tmp/kaos-tls-padding.so; unset WAYLAND_SOCKET HOSTFD LIVE RUN'; cat; echo XEOF; echo 'tr "\0" "\n" </proc/$L/environ | grep -E "^[A-Z_0-9]+=" | grep -vE "^LD_PRELOAD|WAYLAND_SOCKET" | sed "s/=\(.*\)/=\x27\1\x27/; s/^/export /" > /proc/$L/root/tmp/x.env
nsenter -t $L -m -r -S 100000 -G 100000 /usr/bin/env -i /bin/sh -c ". /tmp/x.env; . /tmp/x.sh"'; } | kali ;;
clean) kali <<<"$P; systemctl kill -s KILL sf-live 2>/dev/null; rm -rf /root/sfb /usr/local/lib/sf-grab.so; ls /root" ;;
*) sed -n 2p "$0" ;;
esac
