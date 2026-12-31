#!/bin/sh
# There is no USB or WiFi access in a direct start, so save what matters every 30 s for five minutes
O=/var/log/kaos-direct-diag.log
: > $O
for i in 1 2 3 4 5 6 7 8 9 10; do
    sleep 30
    {
        echo "######## $(cut -d' ' -f1 /proc/uptime) s"
        systemctl --failed --no-legend --plain
        systemctl list-jobs --no-legend
        ps -eo pid,user,stat,etimes,args | grep -iE 'lightdm|lomiri|composer|allocator|repowerd|NetworkManager|minisf' | grep -v grep
        loginctl list-sessions --no-legend
        ls /dev/input /sys/class/net | tr '\n' ' '
        cat /sys/class/backlight/*/brightness /sys/class/leds/lcd-backlight/brightness 2>/dev/null
    } >> $O 2>&1
    sync
done
