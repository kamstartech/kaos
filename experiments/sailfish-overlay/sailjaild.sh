#!/bin/sh
# Starts Sailfish's own permission service in the sandbox, with the group its prompt expects
R=$1; for i in $(seq 60); do [ -S $R/run/user/1000/sysbus ] && break; sleep .2; done
G=$(sed -n 's/^privileged:[^:]*:\([0-9]*\):.*/\1/p' $R/etc/group)
exec chroot --userspec=100000:$G --groups= $R /usr/bin/env -i PATH=/usr/bin:/bin HOME=/home/defaultuser DBUS_SYSTEM_BUS_ADDRESS=unix:path=/run/user/1000/sysbus /bin/sh -c 'exec /usr/bin/sailjaild > /tmp/sailjaild.log 2>&1'
