#!/system/bin/sh
# Runs on the phone as root: builds the layer that lets SailfishOS run beside Android.
# Usage: make-layer.sh <folder with these sources>; the installed SailfishOS is only read.
set -e
SRC=$1; KALI=/data/.stowaway/kali; SF=/data/.stowaway/sailfish; TOP=/data/.stowaway/.beside/sailfish
L=$TOP/layer.new
[ -f "$SRC/kaos-hwc2.c" ] && [ -d "$SF/usr/lib64" ] && [ -d "$KALI/usr/lib/hybris" ] || { echo "sources, SailfishOS or Kali missing"; exit 1; }
rm -rf "$L"; mkdir -p "$L/usr/lib64" "$TOP/upper" "$TOP/work"; chmod 755 "$TOP/upper"
cp -r "$SRC"/layer/* "$L/"

# Compile in Kali, which has the only toolchain on the phone
T=$KALI/tmp/kaos-sf; rm -rf "$T"; mkdir -p "$T"; cp "$SRC"/*.c "$T/"
chroot $KALI /bin/sh -ec 'export PATH=/usr/bin:/bin; cd /tmp/kaos-sf
  gcc -O2 -Wall -fPIC -shared -Wl,-soname,libhwc2.so.1 -o libhwc2.so.1.0.0 kaos-hwc2.c -ldl -lpthread
  gcc -O2 -Wall -o kaos-mce kaos-mce.c $(pkg-config --cflags dbus-1) -ldbus-1 -lpthread -lm
  gcc -O2 -Wall -o kaos-notify kaos-notify.c $(pkg-config --cflags dbus-1) -ldbus-1
  gcc -O2 -Wall -o kaos-net kaos-net.c $(pkg-config --cflags dbus-1) -ldbus-1 -lpthread
  gcc -O2 -Wall -o kaos-dropcaps kaos-dropcaps.c
  strip libhwc2.so.1.0.0 kaos-mce kaos-net kaos-notify kaos-dropcaps'

# Newer libhybris under the same file names, visible beside Android only
for f in $KALI/usr/lib/hybris/*.so.*; do cp -P "$f" "$L/usr/lib64/"; done
rm -f "$L"/usr/lib64/libhwc2.so* "$L"/usr/lib64/libandroid-properties.so*
cp "$T/libhwc2.so.1.0.0" "$L/usr/lib64/"; ln -s libhwc2.so.1.0.0 "$L/usr/lib64/libhwc2.so.1"
mkdir -p "$L/usr/lib64/libhybris/linker"
cp $KALI/usr/lib/hybris/libhybris/*.so "$L/usr/lib64/libhybris/"; cp $KALI/usr/lib/hybris/libhybris/linker/*.so "$L/usr/lib64/libhybris/linker/"
# Lipstick is setgid, so libhybris ignores the folder settings and uses its built-in path
mkdir -p "$L/usr/lib/hybris"; ln -s /usr/lib64/libhybris "$L/usr/lib/hybris/libhybris"
cp $KALI/usr/local/lib/kaos-tls-padding.so "$L/usr/lib64/"
{ cat $SF/etc/ld.so.preload 2>/dev/null; echo /usr/lib64/kaos-tls-padding.so; } > "$L/etc/ld.so.preload"
cp "$T/kaos-mce" "$T/kaos-net" "$T/kaos-notify" "$T/kaos-dropcaps" "$L/usr/libexec/kaos/"; rm -rf "$T"

# Allow-list: each start-up list is replaced, so services added by updates stay off too
U=usr/lib/systemd/system
allow() { d=$1; shift; mkdir -p "$L/$d"; setfattr -n trusted.overlay.opaque -v y "$L/$d"; for s in "$@"; do ln -s "/$U/$s" "$L/$d/$s"; done; }
allow $U/sysinit.target.wants systemd-journald.service systemd-journal-flush.service systemd-tmpfiles-setup.service
allow $U/local-fs.target.wants
allow $U/basic.target.wants dbus.service ohmd.service
allow $U/multi-user.target.wants dbus.service initial-bootstate.service oneshot-root.service sailjaild.service systemd-logind.service systemd-user-sessions.service
allow $U/graphical.target.wants init-done.service oneshot-root-late.service start-user-session.service
allow $U/sockets.target.wants dbus.socket systemd-journald.socket systemd-journald-dev-log.socket
allow $U/timers.target.wants systemd-tmpfiles-clean.timer
for t in network getty default syslog; do allow $U/$t.target.wants; done
for t in basic getty local-fs multi-user sockets; do allow etc/systemd/system/$t.target.wants; done
for s in mce connman; do ln -s ../$s.service "$L/etc/systemd/system/multi-user.target.wants/$s.service"; done
mkdir -p "$L/etc/systemd/user/user-session.target.wants"
setfattr -n trusted.overlay.opaque -v y "$L/etc/systemd/user/user-session.target.wants"
ln -s ../kaos-notify.service "$L/etc/systemd/user/user-session.target.wants/kaos-notify.service"
setfattr -n trusted.overlay.opaque -v y "$L/etc/systemd/system.conf.d"
setfattr -n trusted.overlay.opaque -v y "$L/etc/systemd/user/pulseaudio.service.d"

# Block list: these stay off even when another service asks for them
for s in audiosystem-passthrough-dummy-af bluebinder bluetooth connman-vpn dbus-org.bluez droid-bootctl droid-hal-init droid-hal-prepare \
    droid-late-start droid-reclaim-memory dsme kaos-droid-hal-init kaos-droid-hal-prepare kmod-static-nodes limit-cpu nemo-devicelock nfcd ofono \
    packagekit-offline-update perseus-update-csd-macs quota_nld rich-core-early-collect sailfish-devicelock-encsfa-fpd sailfish-fpd-community sensorfwd \
    systemd-binfmt systemd-modules-load systemd-random-seed systemd-remount-fs systemd-resolved systemd-suspend systemd-sysctl systemd-udevd \
    systemd-udev-settle systemd-udev-trigger systemd-update-utmp systemd-vconsole-setup udhcpd udisks2 usb-moded usb-rndis-up wait_for_keymint wpa_supplicant; do
    ln -s /dev/null "$L/etc/systemd/system/$s.service"
done
for s in nemo-devicelock.socket systemd-journald-audit.socket systemd-udevd-control.socket systemd-udevd-kernel.socket tmp.mount \
    proc-sys-fs-binfmt_misc.automount sys-kernel-debug.mount sys-kernel-config.mount dev-binderfs.mount config.mount; do
    ln -s /dev/null "$L/etc/systemd/system/$s"
done
for s in perseus-aibutton perseus-slider; do ln -s /dev/null "$L/etc/systemd/user/$s.service"; done

# These set cgroup and vibrator files that belong to Android
mkdir -p "$L/etc/tmpfiles.d"; for f in sailfishos-cgroups vibrator-permissions; do ln -s /dev/null "$L/etc/tmpfiles.d/$f.conf"; done

# The lock screen waits for SIM information, but the modem stays with Android
Q=usr/share/lipstick-jolla-home-qt5/lockscreen/LockScreen.qml; mkdir -p "$L/${Q%/*}"
sed 's/(PinQueryAgent.simStatus != PinQueryAgent.SimUndefined || PinQueryAgent.simPinCompleted)/true/' $SF/$Q > "$L/$Q"
cmp -s "$SF/$Q" "$L/$Q" && echo "WARNING: the lock screen changed in this SailfishOS version; it may show a spinner forever"

# A plain copy has no file capabilities, so it can start without the right to set Android's clock
mkdir -p "$L/usr/bin" "$L/usr/lib/oneshot.d"; cat $SF/usr/bin/timed > "$L/usr/bin/timed"; chmod 755 "$L/usr/bin/timed"
printf '#!/bin/sh\nexit 0\n' > "$L/usr/lib/oneshot.d/setcaps-timed.sh"; chmod 755 "$L/usr/lib/oneshot.d/setcaps-timed.sh"

# A link here would make kaos-service mount Android's storage onto itself
mkdir -p "$L/sdcard"
chmod 755 "$L"/usr/libexec/kaos/*; find "$L" -type d -exec chmod 755 {} +; find "$L/etc" "$L/var" -type f -exec chmod 644 {} +
rm -rf "$TOP/layer.old"; [ -d "$TOP/layer" ] && mv "$TOP/layer" "$TOP/layer.old"; mv "$L" "$TOP/layer"; rm -rf "$TOP/layer.old"
echo "layer ready: $(find $TOP/layer | wc -l) entries"
