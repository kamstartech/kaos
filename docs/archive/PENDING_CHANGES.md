> **Archived 2026-12-27, may be wrong.** Current: [STATUS.md](../STATUS.md)

# Pending Changes Map

*State of the workspace: Local modifications and untracked files.*

## external/kexec-tools
- **[M ]**: `exec/arch/arm64/kexec-arm64.c`
- **[ M]**: `kexec/dt-ops.c`
- **[ M]**: `kexec/kexec.c`
- **[ M]**: `kexec/kexec.h`
- **[ M]**: `kexec/zlib.c`
- **[ M]**: `purgatory/arch/arm64/entry.S`
- **[ M]**: `purgatory/purgatory.c`
- **[ M]**: `util_lib/include/elf_info.h`
- **[??]**: `Android.bp`
- **[??]**: `config.h`
- **[??]**: `purgatory/include/sys/`

## external/phh-superuser
- **[D ]**: `ndroid.mk`
- **[ M]**: `Superuser/.project`
- **[ M]**: `Superuser/jni/Android.mk`
- **[ M]**: `Superuser/jni/libselinux/Android.mk`
- **[ M]**: `Superuser/jni/libsepol/Android.mk`
- **[ m]**: `Widgets`
- **[??]**: `Android.mk.disabled`

## system/extras/libbootimg
- **[D ]**: `ndroid.mk`
- **[ M]**: `include/boot_img_hdr.h`
- **[ M]**: `src/bbootimg.c`
- **[ M]**: `src/libbootimg.c`
- **[??]**: `Android.bp`

## rpm
- **[M ]**: `roid-hal-perseus.spec`

## device/xiaomi/perseus/kaos/nethunter-term
- **[M ]**: `eoTermBridge/build.gradle`
- **[ M]**: `build.gradle`
- **[ M]**: `gradlew`
- **[ M]**: `nhterm/src/main/AndroidManifest.xml`
- **[ M]**: `nhterm/src/main/assets/bin_aarch64/android-su`
- **[ M]**: `nhterm/src/main/assets/bin_aarch64/kali`
- **[ M]**: `nhterm/src/main/assets/bin_armv7l/android-su`
- **[ M]**: `nhterm/src/main/assets/bin_armv7l/kali`
- **[ M]**: `nhterm/src/main/java/com/offsec/nhterm/component/config/comp.kt`
- **[ M]**: `nhterm/src/main/java/com/offsec/nhterm/component/config/defaults.kt`
- **[ M]**: `nhterm/src/main/java/com/offsec/nhterm/component/pm/helper.kt`
- **[ M]**: `nhterm/src/main/java/com/offsec/nhterm/component/session/shell.kt`
- **[ M]**: `nhterm/src/main/java/com/offsec/nhterm/ui/term/NeoTermActivity.kt`
- **[ M]**: `nhterm/src/main/java/com/offsec/nhterm/utils/utils.kt`
- **[ M]**: `nhterm/src/main/res/values/strings.xml`
- **[??]**: `.github/.soong_ignore`
- **[??]**: `Android.bp`
- **[??]**: `Android.mk.gradle-bak`
- **[??]**: `android-sdk-cache`
- **[??]**: `nhterm/src/main/java/com/offsec/nhterm/component/pm/SourceManager.java`
- **[??]**: `nhterm/src/main/res/layout/dialog_ssh_credentials.xml`

## hybris/droid-hal-version-perseus
- **[??]**: `documentation.list`

## hybris/mw/community-adaptation
- **[??]**: `documentation.list`

## hybris/mw/qt5-qpa-hwcomposer-plugin
- **[??]**: `documentation.list`
- **[??]**: `hwcomposer/.qmake.cache`
- **[??]**: `hwcomposer/config.log`
- **[??]**: `hwcomposer/config.tests/hwcomposer2/hwcomposer2`
- **[??]**: `hwcomposer/lib/`
- **[??]**: `hwcomposer/mkspecs/`
- **[??]**: `hwcomposer/plugins/`

## hybris/mw/pulseaudio-modules-droid-hidl
- **[M ]**: `pm/pulseaudio-modules-droid-hidl.spec`
- **[??]**: `.tarball-version`
- **[??]**: `documentation.list`

## hybris/mw/mce-plugin-libhybris
- **[??]**: `documentation.list`
- **[??]**: `hybris.so`
- **[??]**: `plugin-api.pic.o`
- **[??]**: `plugin-config.pic.o`
- **[??]**: `plugin-logging.pic.o`
- **[??]**: `plugin-quirks.pic.o`
- **[??]**: `sysfs-led-bacon.pic.o`
- **[??]**: `sysfs-led-binary.pic.o`
- **[??]**: `sysfs-led-f5121.pic.o`
- **[??]**: `sysfs-led-hammerhead.pic.o`
- **[??]**: `sysfs-led-htcvision.pic.o`
- **[??]**: `sysfs-led-main.pic.o`
- **[??]**: `sysfs-led-mind2-v1.pic.o`
- **[??]**: `sysfs-led-mind2-v2.pic.o`
- **[??]**: `sysfs-led-redgreen.pic.o`
- **[??]**: `sysfs-led-util.pic.o`
- **[??]**: `sysfs-led-vanilla.pic.o`
- **[??]**: `sysfs-led-white.pic.o`
- **[??]**: `sysfs-val.pic.o`

## hybris/mw/pulseaudio-modules-droid
- **[M ]**: `pm/pulseaudio-modules-droid.spec`
- **[??]**: `.tarball-version`
- **[??]**: `documentation.list`

## hybris/mw/libhybris
- **[m ]**: `ibhybris`

## hybris/droid-configs
- **[M ]**: `parse/usr/bin/droid/droid-hal-early-init.sh`
- **[??]**: `documentation.list`
- **[??]**: `installroot/`
- **[??]**: `sparse/etc/profile.d/`
- **[??]**: `sparse/etc/systemd/system.conf.d/`
- **[??]**: `sparse/usr/bin/droid/droid-hal-startup.sh`
- **[??]**: `sparse/usr/lib/environment.d/`
- **[??]**: `sparse/usr/lib/tmpfiles.d/`
- **[??]**: `tmp/`

## bootable/recovery/multirom
- **[M ]**: `ndroid.bp`
- **[D ]**: `multirom/cp_xattrs/Android.mk`
- **[D ]**: `multirom/cp_xattrs/cp_xattrs.cpp`
- **[D ]**: `multirom/cp_xattrs/libcp_xattrs.cpp`
- **[D ]**: `multirom/cp_xattrs/libcp_xattrs.h`
- **[D ]**: `multirom/cp_xattrs/ls_xattrs.cpp`
- **[D ]**: `multirom/cp_xattrs/teamwin_mrom`
- **[??]**: `Process.cpp`
- **[??]**: `Process.h`
- **[??]**: `cp_xattrs/`
- **[??]**: `gui_compat.cpp`
- **[??]**: `mrominstaller.cpp`
- **[??]**: `mrominstaller.cpp.bak.1774791045`
- **[??]**: `mrominstaller.h`
- **[??]**: `multirom.cpp`
- **[??]**: `multirom.cpp.bak.1774791045`
- **[??]**: `multirom.h`
- **[??]**: `multirom_Zip.cpp`
- **[??]**: `multirom_Zip.h`
- **[??]**: `multirom_hooks.h`
- **[??]**: `multiromedify.cpp`
- **[??]**: `multiromedify.cpp.bak.1774791045`
- **[??]**: `multiromedify.h`
- **[??]**: `prebuilt/map_super_partitions.sh`

