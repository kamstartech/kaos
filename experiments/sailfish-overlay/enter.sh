#!/bin/sh
# Runs inside Kali's namespaces, in a private mount namespace: builds the sandbox, then runs /tmp/in.sh as uid 1000
set -e; trap "rm -f /dev/sfx-dev" EXIT
B=/system/bin/busybox_kaos; R=/run/sfx; S=/run/sfx-src
$B mount --make-rprivate /
mkdir -p $R $S; $B mknod /dev/sfx-dev b 259 6
$B mount -t ext4 /dev/sfx-dev $S; $B mount --bind $S/.stowaway/sailfish $R; $B mount -o remount,ro,bind $R; $B umount $S; rm /dev/sfx-dev
m(){ $B mount -t tmpfs -o "$2" tmpfs $R/$1; }
m dev mode=755; m run mode=755; m tmp mode=1777; m home mode=755; m var/lib/dbus mode=755
for d in null zero full random urandom tty kgsl-3d0 ion; do : > $R/dev/$d; $B mount --bind /dev/$d $R/dev/$d; done
mkdir $R/dev/__properties__ $R/dev/shm; $B mount --bind /dev/__properties__ $R/dev/__properties__; $B mount -t tmpfs -o mode=1777 tmpfs $R/dev/shm
ln -s /proc/self/fd $R/dev/fd
mkdir $R/dev/pts; $B mount -t devpts -o newinstance,ptmxmode=666,mode=620 devpts $R/dev/pts; ln -s pts/ptmx $R/dev/ptmx
$B mount --rbind /system $R/system; $B mount --rbind /vendor $R/vendor; $B mount --rbind /linkerconfig $R/linkerconfig
$B mount -t proc proc $R/proc; $B mount --rbind /sys $R/sys
mkdir -p $R/run/user/1000 $R/run/display $R/run/dbus $R/run/host $R/home/defaultuser; mkdir -p /run/sfh; $B mount -t tmpfs -o mode=700,uid=1000,gid=1000 tmpfs /run/sfh; $B mount --bind /run/sfh $R/run/host
printf "[core]\nxwayland=false\n\n[output:HEADLESS-1]\nmode = 1080x2340\nscale = ${SCALE:-1}\n" > /run/sfh/phoc.ini; mkdir -p $R/home/defaultuser/.config
cp -r /usr/lib/hybris $R/tmp/klib; cp /usr/local/lib/kaos-tls-padding.so $R/tmp/ 2>/dev/null || true
Q=usr/share/lipstick-jolla-home-qt5/system/StartupScreenBlanker.qml; sed 's/busyIndicator.running = true/hide()/' $R/$Q > $R/tmp/blanker.qml; $B mount --bind $R/tmp/blanker.qml $R/$Q
Q=usr/share/lipstick-jolla-home-qt5/lockscreen/LockScreen.qml; sed 's/value: (!startupWizardExpiry.running || Lipstick.compositor.appLayer.opaque)/value: true || (!startupWizardExpiry.running)/' $R/$Q > $R/tmp/lock.qml; $B mount --bind $R/tmp/lock.qml $R/$Q
mkdir -p $R/run/systemd/boot-status; : > $R/run/systemd/boot-status/init-done
install -m 755 /root/sfb/launch.sh $R/tmp/launch.sh; for x in sailjail invoker; do $B mount --bind $R/tmp/launch.sh $R/usr/bin/$x; done
D=usr/share/dbus-1/services; cp -r $R/$D $R/tmp/services
for u in ambienced:com.jolla.ambienced:/usr/bin/ambienced dconf:ca.desrt.dconf:/usr/libexec/dconf-service profiled:com.nokia.profiled:/usr/bin/profiled phone:com.jolla.voicecall.ui:'/usr/bin/voicecall-ui -prestart' messages:org.sailfishos.Messages:'/usr/bin/jolla-messages -prestart' messages2:org.nemomobile.qmlmessages:'/usr/bin/jolla-messages -prestart'; do
  n=${u#*:}; f=$(grep -lx "Name=${n%%:*}" $R/tmp/services/* | head -1); [ -n "$f" ] || { echo "no service file for $n"; continue; }; sed -i "s#^Exec=.*#Exec=/tmp/launch.sh ${n#*:}#; /^SystemdService/d" "$f"; done
chmod -R a+rX $R/tmp/services; $B mount --bind $R/tmp/services $R/$D
cp /root/sfb/shim.so $R/tmp/shim.so; cp /root/sfb/in2.sh $R/tmp/in.sh; chmod 755 $R/tmp/in.sh; mkdir -p $R/home/.system/var/lib/sailjail/settings $R/run/systemd/seats $R/run/systemd/sessions $R/run/systemd/users $R/run/systemd/machines
printf 'ACTIVE=c1\nACTIVE_UID=100000\nSESSIONS=c1\nUIDS=100000\n' > $R/run/systemd/seats/seat0; printf 'UID=100000\nUSER=defaultuser\nACTIVE=1\nSTATE=active\nSEAT=seat0\nTYPE=wayland\nCLASS=user\n' > $R/run/systemd/sessions/c1
ln -s 1000 $R/run/user/100000; mkdir -p $R/run/user/1000/dbus; ln -s ../bus $R/run/user/1000/dbus/user_bus_socket
mkdir -p /run/sfh/sfd; chown 100000 /run/sfh/sfd; chmod 711 /run/sfh
chown -R 100000:100000 $R/run/user/1000 $R/run/display $R/home/defaultuser $R/home/.system; chmod 700 $R/run/user/1000
echo "sandbox ready; writable check: $(touch $R/etc/x 2>&1 | tail -c 24)"
if [ -n "$DIRECT" ]; then PH=
  mkdir -p $R/dev/input $R/dev/socket; $B mount --bind /mnt/android-dev-socket $R/dev/socket
  for t in /sys/class/input/event*; do [ "$(cat $t/device/name)" = kaos-touch ] || continue; e=/dev/input/${t##*/}; : > $R$e; $B mount --bind $e $R$e; echo $e > $R/tmp/touchdev; done
  rm -f $R/tmp/klib/libhwc2.so*
  gcc -O2 -fPIC -shared -Wl,-soname,libhwc2.so.1 -o $R/tmp/klib/libhwc2.so.1 /root/sfb/kaos-hwc2.c -ldl -lpthread || exit 1
  systemctl stop kaos-ui-stream
else
E=$(tr '\0' '\n' </proc/$(pidof phoc)/environ | grep -E '^(EGL_PLATFORM|WLR_|LD_|HYBRIS_|LIBSEAT|XDG_SEAT|XDG_VTNR|XDG_SESSION_ID|USER|SHELL|container)' | grep -v ' ')
setpriv --reuid 1000 --regid 1000 --init-groups env -i PATH=/usr/bin:/bin HOME=/run/sfh $E LD_PRELOAD=/usr/local/lib/sf-grab.so:/usr/local/lib/kaos-tls-padding.so:/usr/local/lib/kaos-libseat-fake.so XDG_RUNTIME_DIR=/run/sfh DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus phoc -C /run/sfh/phoc.ini > /run/sfh/phoc.log 2>&1 &
PH=$!; trap 'kill $PH $MC $SJ 2>/dev/null; rm -f /dev/sfx-dev' EXIT
for i in $(seq 30); do [ -S /run/sfh/wayland-0 ] && break; sleep .2; done; ls /run/sfh/wayland-0 || tail -5 /run/sfh/phoc.log
fi
python3 /root/sfb/mce.py $((${RUN:-24} + 20)) >&2 & MC=$!
sh /root/sfb/sailjaild.sh /run/sfx & SJ=$!
if [ -n "$DIRECT" ]; then :
elif [ -n "$LIVE" ]; then
  systemctl stop kaos-ui-stream
  (cd /; while kill -0 $PH 2>/dev/null; do setpriv --reuid 1000 --regid 1000 --init-groups env -i PATH=/usr/bin:/bin XDG_RUNTIME_DIR=/run/sfh WAYLAND_DISPLAY=wayland-0 /usr/local/bin/kaos-ui-capture; sleep 1; done) &
else export SF_DUMP=1 WAYLAND_DEBUG=client; python3 /root/sfb/touch.py & fi
python3 -c '
import socket,os
s=socket.socket(socket.AF_UNIX); os.environ.get("DIRECT") or s.connect("/run/sfh/wayland-0"); os.set_inheritable(s.fileno(),True); os.environ["HOSTFD"]=str(s.fileno())
os.execvp("chroot",["chroot","--userspec=100000:100000","--groups=","/run/sfx","/bin/sh","/tmp/in.sh"])'

grep GRAB /run/sfh/phoc.log
echo "phoc: $(grep -ciE "error" /run/sfh/phoc.log) errors"; rm -rf /root/sfb/out; cp -r /run/sfh/sfd /root/sfb/out; cp /run/sfh/phoc.log /root/sfb/out/
