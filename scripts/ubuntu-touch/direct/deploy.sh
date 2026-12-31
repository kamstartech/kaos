#!/bin/bash
# Makes or updates the copy of Ubuntu Touch that starts on its own. Needs adb root and the Android NDK; read setup.sh first.
set -euo pipefail
cd "$(dirname "$0")"
SPARSE=../../../../hybris/droid-configs/sparse; T=/data/local/tmp/kaos-ut-direct; S=usr/lib/systemd/system
CC=$(ls -d "${ANDROID_NDK:-$HOME/Android/Sdk/ndk}"/*/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android34-clang | tail -1)
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
"$CC" -O1 -Wall -o "$W/iso" iso.c
cp setup.sh "$W/"; cp -r files "$W/"; cp ../layer/usr/bin/aa-exec ../../device.conf "$W/"
mkdir "$W/sparse"
tar -C $SPARSE -cf - kaos.init $S/{system_root,system,vendor,vendor-firmware_mnt,vendor-bt_firmware,system_ext,product,odm,mnt-vendor-persist}.mount \
    $S/kaos-droid-hal-{prepare,init}.service usr/local/sbin/kaos-droid-hal-{prepare,init}.sh usr/libexec/droid-hybris/system/bin/linkerconfig \
    usr/share/perseus-audio-policy/audio_policy_configuration.xml | tar -C "$W/sparse" -xf -
adb shell "rm -rf $T"; adb push -q "$W/." $T
adb shell "chmod 755 $T/iso; nohup sh $T/setup.sh $T > $T/log 2>&1 < /dev/null; echo exit \$? >> $T/log" &
for _ in $(seq 1 300); do sleep 1; adb shell "grep -q '^exit' $T/log" 2>/dev/null && break; done
adb shell "cat $T/log"; adb shell "grep -q '^exit 0' $T/log" && adb shell "rm -rf $T"
