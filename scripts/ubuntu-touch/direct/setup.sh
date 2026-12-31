#!/system/bin/sh
# Runs on the phone as root: makes a copy of Ubuntu Touch that starts on its own, without Android.
# Usage: setup.sh <folder with these sources>. The installed Ubuntu Touch and Kali are only read.
set -e
umask 022
SRC=$1; TOP=/data/.stowaway; UT=$TOP/ubuntu-touch; KALI=$TOP/kali; NAME=ubuntu-touch-direct; R=$TOP/$NAME; A=usr/lib/aarch64-linux-gnu
[ -f "$SRC/sparse/kaos.init" ] && [ -d "$UT/$A/mir1" ] && [ -d "$KALI/usr/lib/hybris" ] || { echo "sources, Ubuntu Touch or Kali missing"; exit 1; }
grep -qE " ($TOP/$NAME|/data/rootfs)" /proc/mounts && { echo "stop the running system first"; exit 1; }

if [ ! -f "$R/.kaos-copied" ]; then
    [ ! -e "$R" ] || { echo "$R exists but is not a finished copy"; exit 1; }
    mkdir "$R"; echo "copying Ubuntu Touch"
    # GNU tar from Kali keeps file rights that Android's own tools drop
    chroot $KALI /bin/true && "$SRC/iso" sh -c "mount --bind $TOP $KALI/mnt && chroot $KALI /bin/sh -c 'cd /mnt/ubuntu-touch && tar --xattrs --xattrs-include=* --acls -cf - . | tar --xattrs --xattrs-include=* --acls -C /mnt/$NAME -xpf -'"
    touch "$R/.kaos-copied"
fi

# The image links these into its Android container; here Android's partitions are mounted on them
for d in system vendor apex odm product data metadata; do [ ! -L "$R/$d" ] || rm "$R/$d"; mkdir -p "$R/$d"; done
mkdir -p "$R/system_ext" "$R/system_root" "$R/mnt/vendor/persist" "$R/android"
for d in system vendor apex odm product data metadata; do ln -sfn "/$d" "$R/android/$d"; done

# The same hardware start as Kali
S=usr/lib/systemd/system; W=etc/systemd/system
put() { [ ! -d "$R/$3" ] || rm -r "$R/$3"; mkdir -p "$(dirname "$R/$3")"; cp "$SRC/$2" "$R/$3"; chmod "$1" "$R/$3"; }
put 755 sparse/kaos.init kaos.init
put 644 device.conf usr/local/share/kaos/device.conf
mkdir -p "$R/$W/local-fs.target.wants" "$R/$W/graphical.target.wants"
for u in system_root system vendor vendor-firmware_mnt vendor-bt_firmware system_ext product odm mnt-vendor-persist; do
    put 644 sparse/$S/$u.mount $S/$u.mount; ln -sfn /$S/$u.mount "$R/$W/local-fs.target.wants/$u.mount"
done
for u in kaos-droid-hal-prepare kaos-droid-hal-init; do
    put 755 sparse/usr/local/sbin/$u.sh usr/local/sbin/$u.sh; put 644 sparse/$S/$u.service $S/$u.service
    ln -sfn /$S/$u.service "$R/$W/graphical.target.wants/$u.service"
done
put 755 sparse/usr/libexec/droid-hybris/system/bin/linkerconfig usr/libexec/droid-hybris/system/bin/linkerconfig
# The compositor is in /usr/sbin and apps are elsewhere, so the rule for /usr/bin/ is too narrow here
sed -i 's#dir\.system = /usr/bin/#dir.system = /usr/#g; s#\^dir\\\.system = /usr/bin/#^dir\\.system = /usr/#g' "$R/usr/local/sbin/kaos-droid-hal-prepare.sh" "$R/usr/libexec/droid-hybris/system/bin/linkerconfig"

# Our libhybris replaces theirs under the same file names, with the real screen library this time
mkdir -p "$R/usr/lib/hybris"; rm -rf "$R/usr/lib/hybris/libhybris"; cp -r $KALI/usr/lib/hybris/libhybris "$R/usr/lib/hybris/"
for f in $KALI/usr/lib/hybris/*.so.*; do cp -P "$f" "$R/usr/lib/hybris/"; done
for f in "$R"/usr/lib/hybris/lib*.so.?; do ln -sfn "/usr/lib/hybris/${f##*/}" "$R/$A/${f##*/}"; done
cp $KALI/usr/local/lib/kaos-tls-padding.so $KALI/usr/local/lib/kaos-selinux-disable.so $TOP/.beside/ubuntu-touch/layer/usr/lib/hybris/kaos-fixes.so "$R/usr/lib/hybris/"
printf '/usr/lib/hybris/%s\n' kaos-tls-padding.so kaos-fixes.so > "$R/etc/ld.so.preload"

cp -r "$SRC"/files/. "$R/"
cp "$SRC/aa-exec" "$R/usr/bin/aa-exec"; chmod 755 "$R/usr/bin/aa-exec" "$R/usr/local/sbin/kaos-direct-diag.sh"
L=usr/share/ubuntu-touch-session/lsc-wrapper
sed '/^export LD_PRELOAD=/d' "$UT/$L" > "$R/$L"
for d in $W etc/systemd/user; do
    mkdir -p "$R/$d/dbus.service.d"; printf '[Service]\nEnvironment=LD_PRELOAD=/usr/lib/hybris/kaos-selinux-disable.so\n' > "$R/$d/dbus.service.d/10-kaos-no-selinux.conf"
done
mkdir -p "$R/$W/service.d"; printf '[Service]\nProtectProc=default\nProcSubset=all\n' > "$R/$W/service.d/kaos-procfs.conf"
ln -sfn /$W/kaos-direct-diag.service "$R/$W/multi-user.target.wants/kaos-direct-diag.service"

# The image scans for devices from its container; without that scan the partitions and the touchscreen stay unknown
mkdir -p "$R/$W/sysinit.target.wants"; ln -sfn /$S/systemd-udev-trigger-real.service "$R/$W/sysinit.target.wants/systemd-udev-trigger-real.service"

# The image has no /tmp mount of its own; ours came too late and hid the folder for X sockets, which stopped the home screen
cp "$R/usr/share/systemd/tmp.mount" "$R/$W/tmp.mount"; chmod 644 "$R/$W/tmp.mount"
mkdir -p "$R/$W/local-fs.target.wants"; ln -sfn ../tmp.mount "$R/$W/local-fs.target.wants/tmp.mount"
# The login screen reads only this file
sed -i '/^HYBRIS_/d' "$R/etc/environment"; cat "$R/etc/environment.d/90-kaos.conf" >> "$R/etc/environment"

put 644 sparse/usr/share/perseus-audio-policy/audio_policy_configuration.xml usr/local/share/kaos/audio_policy_configuration.xml

# Lomiri's closeAllWindows() crashes when a window goes away inside its loop, so close them from here and call it once none are left
D=usr/share/lomiri/Components/Dialogs.qml
sed -e 's/topLevelSurfaceList\.closeAllWindows();/root.kaosCloseAllWindows();/' -e '/^    property var doOnClosedAllWindows:/i\
    function kaosCloseAllWindows() {\
        var ids = [];\
        for (var i = topLevelSurfaceList.count - 1; i >= 0; i--) ids.push(topLevelSurfaceList.idAt(i));\
        for (var j = 0; j < ids.length; j++) {\
            var w = topLevelSurfaceList.windowAt(topLevelSurfaceList.indexForId(ids[j]));\
            if (w) w.close();\
        }\
        kaosCloseTimer.ticks = 0;\
        kaosCloseTimer.start();\
    }\
    Timer {\
        id: kaosCloseTimer\
        property int ticks: 0\
        interval: 100\
        repeat: true\
        onTriggered: {\
            if (topLevelSurfaceList.count === 0) {\
                stop();\
                topLevelSurfaceList.closeAllWindows();\
            } else if (++ticks >= 100) {\
                stop();\
                root.doOnClosedAllWindows();\
            }\
        }\
    }\
' "$UT/$D" > "$R/$D"
[ "$(grep -c 'kaosCloseAllWindows()' "$R/$D")" = 5 ] || { echo "Dialogs.qml has changed, check the restart fix"; exit 1; }

# Lomiri takes anything that is not a phone for a PC, where each press of the power button opens the power menu
rm -f "$R/etc/machine-info"; printf 'PRETTY_HOSTNAME="Xiaomi Mi MIX 3"\nCHASSIS=handset\n' > "$R/etc/machine-info"

# Off: the Android container, services that wait for it, and hardware left for later
for s in lxc lxc-net lxc-monitord lxc-android-config lxc-android-config-mount-apexes lxc-android-config-disable-ssh-socket \
    lxc-android-config-cleanup-boothooks-backup lxc-android-config-apply-sysctls mount-android-system mount-android-partitions mount-halium-overlay \
    android-set-boot-completion-property device-hacks factory-wipe usb-rescue-mode-off boot-hooks-new-version \
    apparmor click-apparmor snapd snapd.apparmor snapd.autoimport snapd.core-fixup snapd.recovery-chooser-trigger snapd.seeded \
    aethercast biometryd update-machine-info-from-deviceinfo mechanicd nfcd ofono sensorfwd usb-moded zram-touch \
    plymouth-start plymouth-read-write plymouth-quit plymouth-quit-wait systemd-repart systemd-firstboot e2scrub_reap ubuntu-advantage ua-reboot-cmds ufw; do
    ln -sfn /dev/null "$R/$W/$s.service"
done
# Copies made before these worked still have them off
for s in hfd-service bluebinder bluetooth bluetooth-touch; do [ "$(readlink "$R/$W/$s.service")" != /dev/null ] || rm "$R/$W/$s.service"; done
for s in snapd.socket force-adb.path; do ln -sfn /dev/null "$R/$W/$s"; done
for g in lxc-android-config-charger-generator snapd-generator systemd-gpt-auto-generator; do ln -sfn /dev/null "$R/etc/systemd/system-generators/$g"; done
mkdir -p "$R/var/log/journal"
for f in kaos.init usr/local/sbin/kaos-droid-hal-prepare.sh usr/local/sbin/kaos-droid-hal-init.sh usr/libexec/droid-hybris/system/bin/linkerconfig; do
    [ -f "$R/$f" ] && [ -x "$R/$f" ] || { echo "$f is not a program"; exit 1; }
done
# adb creates folders that other users cannot list, and the user's services then skip our settings
(cd "$SRC/files" && find . -mindepth 1) | while read -r f; do chmod a+rX "$R/$f"; done
sync; echo "ready: $R"
