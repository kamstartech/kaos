#!/system/bin/sh
# Runs on the phone as root: builds the layer that lets Ubuntu Touch run beside Android.
# Usage: make-layer.sh <folder with these sources>; the installed Ubuntu Touch is only read.
set -e
umask 022
SRC=$1; KALI=/data/.stowaway/kali; UT=/data/.stowaway/ubuntu-touch; TOP=/data/.stowaway/.beside/ubuntu-touch
L=$TOP/layer.new; A=usr/lib/aarch64-linux-gnu
[ -f "$SRC/kaos-hwc2.c" ] && [ -d "$UT/$A/mir1" ] && [ -d "$KALI/usr/lib/hybris" ] || { echo "sources, Ubuntu Touch or Kali missing"; exit 1; }
rm -rf "$L"; mkdir -p "$L/$A" "$TOP/upper" "$TOP/work"
# SSH refuses keys when the root folder can be changed by everyone
chmod 755 "$TOP/upper"
cp -r "$SRC"/layer/* "$L/"

# Compile in Kali, which has the only toolchain on the phone
T=$KALI/tmp/kaos-ut; rm -rf "$T"; mkdir -p "$T"; cp "$SRC"/*.c "$T/"
chroot $KALI /bin/sh -ec 'export PATH=/usr/bin:/bin; cd /tmp/kaos-ut
  gcc -O2 -Wall -fPIC -shared -Wl,-soname,libhwc2.so.1 -o libhwc2.so.1.0.0 kaos-hwc2.c -ldl -lpthread
  gcc -O2 -Wall -o kaos-dropcaps kaos-dropcaps.c
  gcc -O2 -Wall -fPIC -shared -o kaos-nominisf.so kaos-nominisf.c -ldl
  gcc -O2 -Wall -fPIC -shared -fno-builtin -o kaos-fixes.so kaos-fixes.c -ldl
  gcc -O2 -Wall -DDNS_ONLY -o kaos-net kaos-net.c -lpthread
  gcc -O2 -Wall -DICON=\"notification\" -o kaos-notify kaos-notify.c $(pkg-config --cflags dbus-1) -ldbus-1
  strip kaos-net kaos-notify libhwc2.so.1.0.0 kaos-dropcaps kaos-nominisf.so kaos-fixes.so'

# Our libhybris replaces theirs under the same file names, visible beside Android only
mkdir -p "$L/usr/lib/hybris"; cp -r $KALI/usr/lib/hybris/libhybris "$L/usr/lib/hybris/"
for f in $KALI/usr/lib/hybris/*.so.*; do cp -P "$f" "$L/usr/lib/hybris/"; done
rm -f "$L"/usr/lib/hybris/libhwc2.so*; cp "$T/libhwc2.so.1.0.0" "$L/usr/lib/hybris/"; ln -s libhwc2.so.1.0.0 "$L/usr/lib/hybris/libhwc2.so.1"
for f in "$L"/usr/lib/hybris/*.so.?; do ln -s "/usr/lib/hybris/${f##*/}" "$L/$A/${f##*/}"; done
cp $KALI/usr/local/lib/kaos-tls-padding.so "$L/usr/lib/hybris/"; printf '/usr/lib/hybris/%s\n' kaos-tls-padding.so kaos-fixes.so > "$L/etc/ld.so.preload"
cp "$T/kaos-nominisf.so" "$T/kaos-fixes.so" "$L/usr/lib/hybris/"; cp "$T/kaos-dropcaps" "$T/kaos-net" "$T/kaos-notify" "$L/usr/libexec/kaos/"; rm -rf "$T"

# The image links these into its Android container; here Android's own folders are mounted on them
for d in system vendor apex odm product data; do mkdir -p "$L/$d"; done
mkdir -p "$L/android"; for d in system vendor apex odm product data; do ln -s "/$d" "$L/android/$d"; done

# No terminals here, and our screen library must be found before the real one
W=usr/share/ubuntu-touch-session/lsc-wrapper; mkdir -p "$L/${W%/*}"
sed 's/--console-provider=vt/--console-provider=none/; s#^export LD_PRELOAD=.*#export LD_PRELOAD="/usr/lib/hybris/libhwc2.so.1 /usr/lib/hybris/kaos-nominisf.so"#' $UT/$W > "$L/$W"
[ "$(grep -cE 'console-provider=none|hybris/libhwc2' "$L/$W")" = 2 ] || { echo "the compositor start script changed in this Ubuntu Touch version"; exit 1; }

# Allow-list: each start-up list is replaced, so services added by updates stay off too
U=usr/lib/systemd/system
allow() { d=$1; shift; mkdir -p "$L/$d"; setfattr -n trusted.overlay.opaque -v y "$L/$d"; for s in "$@"; do ln -s "/$U/$s" "$L/$d/$s"; done; }
allow $U/sysinit.target.wants systemd-journald.service systemd-journal-flush.service systemd-tmpfiles-setup.service
allow $U/multi-user.target.wants dbus.service systemd-logind.service systemd-user-sessions.service ssh.service
allow $U/sockets.target.wants dbus.socket systemd-journald.socket systemd-journald-dev-log.socket
allow $U/timers.target.wants systemd-tmpfiles-clean.timer
allow etc/systemd/system/graphical.target.wants accounts-daemon.service
for t in sysinit basic multi-user sockets timers network-online getty default swap final; do allow etc/systemd/system/$t.target.wants; done

for s in kaos-standins kaos-net; do ln -s "/etc/systemd/system/$s.service" "$L/$U/multi-user.target.wants/$s.service"; done
mkdir -p "$L/etc/systemd/user/graphical-session.target.wants"; ln -s ../kaos-notify.service "$L/etc/systemd/user/graphical-session.target.wants/"
# Android's firewall takes user numbers from 10000 up for apps and blocks them, so phablet gets a lower one
mkdir -p "$L/var/lib/extrausers"
for f in passwd group; do sed 's/:32011/:5500/g' $UT/var/lib/extrausers/$f > "$L/var/lib/extrausers/$f"; chmod 644 "$L/var/lib/extrausers/$f"; done
# The same SSH keys as the other systems
cp $KALI/home/defaultuser/.ssh/authorized_keys "$L/etc/ssh/kaos_authorized_keys"

# Block list: these stay off even when another service asks for them
for s in NetworkManager ModemManager aethercast apparmor bluebinder bluetooth bluetooth-touch click-apparmor hfd-service ldconfig lxc lxc-android-config lxc-net \
    mechanicd mount-android-partitions mount-android-system mount-halium-overlay lxc-android-config-mount-apexes nfcd ofono plymouth-quit plymouth-quit-wait plymouth-start \
    polkit-agent-helper repowerd rild sensorfwd snapd systemd-binfmt systemd-modules-load systemd-networkd systemd-random-seed systemd-remount-fs systemd-resolved \
    systemd-suspend systemd-sysctl systemd-timesyncd systemd-udevd systemd-udev-settle systemd-udev-trigger systemd-update-utmp udisks2 upower urfkill usb-moded \
    wpa_supplicant zram-touch; do
    ln -sf /dev/null "$L/etc/systemd/system/$s.service"
done
for s in systemd-udevd-control.socket systemd-udevd-kernel.socket systemd-journald-audit.socket snapd.socket tmp.mount proc-sys-fs-binfmt_misc.automount; do ln -s /dev/null "$L/etc/systemd/system/$s"; done
mkdir -p "$L/etc/systemd/system-generators"
for g in lxc-android-config-charger-generator netplan openvpn-generator snapd-generator systemd-gpt-auto-generator systemd-cryptsetup-generator; do ln -s /dev/null "$L/etc/systemd/system-generators/$g"; done

# User services for hardware that stays with Android, and one that waits for AppArmor
mkdir -p "$L/etc/systemd/user"
for s in audiosystem-passthrough-af audiosystem-passthrough-qti bluez-mpris-proxy cameraservice-trust-stored mtp-server-usb-moded-watcher \
    nuntium ofono-setup tone-generator wait-for-click-apparmor; do ln -s /dev/null "$L/etc/systemd/user/$s.service"; done

# A link here would make kaos-service mount Android's storage onto itself
mkdir -p "$L/sdcard"
chmod 755 "$L"/usr/libexec/kaos/* "$L/usr/bin/aa-exec" "$L/$W"; find "$L" -type d -exec chmod 755 {} +; find "$L/etc" -type f -exec chmod 644 {} +
rm -rf "$TOP/layer.old"; [ -d "$TOP/layer" ] && mv "$TOP/layer" "$TOP/layer.old"; mv "$L" "$TOP/layer"; rm -rf "$TOP/layer.old"
echo "layer ready: $(find $TOP/layer | wc -l) entries"
