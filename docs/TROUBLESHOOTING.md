# Troubleshooting

Moved out of the root `CLAUDE.md` on 2026-12-27. For dated investigations see [handoffs](handoffs/README.md); for open bugs see the [tracker](exec-plans/tech-debt-tracker.md).

## Distro Fails to Start
**Check:**
- Distro path exists: `ls /data/.stowaway/`
- `distros.conf` entry is correct
- Installation log: `cat /data/adb/kaos-service.log | tail -30`

## Installation Is Empty / Cut Short

> `kaos-chroot-install` is not trusted for restores. Prefer the manual method in the [2026-11-06 handoff](handoffs/SESSION_HANDOFF_2026-11-06.md).

If `ls /data/.stowaway/kali/` returns nothing after an install attempt:
1. Check the argument parser version on device:
   ```bash
   grep -n 'CMD=\|ARG1=\|awk' /system/bin/kaos-chroot-install | head -5
   # Should show: CMD="$2"; ARG1="$3"; ARG2="$4"  (NOT awk-based)
   ```
2. Re-push if stale: `adb push kaos/scripts/kaos-chroot-install /system/bin/`
3. Re-run via bridge: `echo 'kaos-chroot-install --distro kali -c restore <archive> /data/.stowaway/kali' | nc -U /dev/kaos/root.sock`

## Kaos Apps Not Finding Root
**Check the root service** (refusals are in `adb logcat -s kaos-rootd`)**:**
```bash
adb shell "ls -l /dev/kaos/root.sock"
```

**Fix:** Restart the root service
```bash
adb shell "stop kaos-rootd && start kaos-rootd"
```

## HybridOS Boot Fails
**Common issues:**
1. Missing rootfs → Check `/data/.stowaway/<distro>`
2. Init binary not found → Check `distros.conf` init path
3. /data mount failed → Check the mount logic in `system/extras/multirom/trampoline/trampoline.c`
4. Shell script init rejected → Pre-flight check now accepts `#!` scripts (fixed April 2026)
5. `set_policy_failed:/data/.stowaway` → Missing `encryption=None` on mkdir in init.kaos.rc. Fix from recovery: `mount /data && sed -i 's/mkdir \/data\/.stowaway 0755 root root$/& encryption=None/' /mnt/system/system/etc/init/init.kaos.rc`

**Verify:**
```bash
# Check boot flag
adb shell "ls /mnt/vendor/persist/hybridos_boot"

# Simulate pre-flight check (without rebooting)
adb shell "echo 'head -c4 /data/.stowaway/sailfish/sbin/preinit | od -A n -t x1' | nc -U /dev/kaos/root.sock"
# Expected: 23 21 2f 62 (#!/b = shell script, OK)

# Trigger deep reboot into SailfishOS (CAUTION: reboots device)
adb reboot
```

## Cold-Boot ROM Selector
The cold-boot menu is shown by trampoline's "INIT WRAPPER" mode (`run_init_second_stage()`
in `system/extras/multirom/trampoline/trampoline.c`) — trampoline installed as
`/system/bin/init`, intercepting `second_stage`.

**Correction (2026-09-17, verified against current source — this section previously
said the opposite):** this mechanism is *not* unconditional. `run_init_second_stage()`
mounts persist, then at Step 2 does `stat(BOOT_FLAG_FILE)` where `BOOT_FLAG_FILE` is
`/mnt/vendor/persist/trampoline_primary` — if that file is missing, it takes the fast
path straight to `exec_android_init()` and the menu never runs at all:
```c
/* Step 2: Check boot menu flag - if absent, fast path to Android */
if (stat(BOOT_FLAG_FILE, &st) != 0) {
    INFO("trampoline: no boot flag - fast path to Android\n");
    ...
    exec_android_init(argc, argv);
}
```
So the flag *is* required, and it's the same file/macro name the now-removed
`first_stage_init.cpp` hook used to touch — not a separate, unrelated mechanism as
previously described here. Enable with:
```bash
touch /mnt/vendor/persist/trampoline_primary
```

Separately, both `trampoline.c`'s own `lookup_distro_rootfs()` and
`multirom_load_hybridos_distros()` in `system/extras/multirom/multirom.c` only list a
`distros.conf` entry if its `status=` is exactly `installed` (`status=available` is
silently excluded from the menu entirely, even with the flag present). Confirmed live
2026-09-17: the flag was already present on-device from an earlier session, but every
`distros.conf` entry had `status=available`, so the menu had nothing to list ("no
distro" symptom) until `status=installed` was set for the distros actually present.
Fixed end-to-end and reboot-tested the same night: SailfishOS booted successfully from
the cold-boot selector after the `status=installed` correction.

To keep a system but leave it out of the app and the menu, set `status=hidden`
(`available` does not work: the app sets it back while the folder exists).

## SailfishOS lipstick Crashes on Cold Boot
**Symptoms:** `g_signal_handlers_disconnect_matched: assertion 'G_TYPE_CHECK_INSTANCE (instance)' failed` / pulseaudio SIGABRT  
**Root cause chain:** `vendor.audio-hal` crash-loops → pulseaudio `module-droid-card` fails to open output stream → pulseaudio `pa_hashmap_isempty` assertion on shutdown → lipstick NULL GObject GLib assertion.  
**Fix 1 — linkerconfig:** The static 869-byte linkerconfig only has `lib64` paths. 32-bit vendor binaries can't find `/vendor/lib`. Solution: copy the full 230KB Android-generated linkerconfig to `/mnt/vendor/persist/ld.config.txt` (done from Android mode). `droid-hal-startup.sh` restores it each boot.
```bash
adb root
adb pull /linkerconfig/ld.config.txt /tmp/ld.config.txt   # from Android mode
adb push /tmp/ld.config.txt /mnt/vendor/persist/ld.config.txt
```
**Fix 2 — audio policy:** `primary output` and `deep_buffer` mix ports declare only `AUDIO_FORMAT_PCM_24_BIT_PACKED`. `pulseaudio-modules-droid` doesn't support this format. Fix: `hybris/droid-configs/sparse/usr/share/perseus-audio-policy/audio_policy_configuration.xml` adds `AUDIO_FORMAT_PCM_16_BIT` profiles and is bind-mounted over `/vendor/etc/audio_policy_configuration.xml` at boot.

## SailfishOS USB Developer Mode Not Activating
**Status:** Upstream usb-moded configfs backend (July 2026). Replaces the TRD-007 force-RNDIS stack, which drained battery by keeping the UDC bound with no cable.  
**Key facts:**
- Function name: `gsi.rndis` (SDM845), interface: `rndis0`, UDC: `a600000.dwc3`
- `rndis_bam.rndis` was only usb-moded's compiled-in **default** for `function_rndis` — overridden in `hybris/droid-configs/sparse/etc/usb-moded/usb-moded-configfs-perseus.ini` (`[configfs] function_rndis = gsi.rndis` + `[android]` VID/PID)
- Cable detection: usb-moded udev defaults already match SDM845 (`/sys/class/power_supply/usb`, extcon tracking on)
- Dyn-mode: `hybris/droid-configs/sparse/etc/usb-moded/dyn-modes/developer_mode.ini`
- `usb-moded-args.conf` is **owned by `jolla-rnd-device` RPM** — do NOT add to sparse tree
- `usb-rndis-up.sh` is now a **cable-gated fallback**: waits 45s for usb-moded, then forces the gadget only if a cable is present and RNDIS never enumerated. No cable → gadget stays unbound → USB PHY power-collapses.
- connman still ignores rndis0 (`CONNMAN_ARGS=-I rndis0`); revisit if usb-moded's connman integration fails to configure the network
**Debug:** `cat /var/log/usb-rndis.log` (fallback decision) and `journalctl -u usb-moded --no-pager`.

## fastboot Flash Failures
**Symptom:** "Write to device failed (No such device)" during `fastboot flash boot`.
**Cause:** USB connection dropped during transfer. Device uses userspace fastbootd (not legacy).
**Fix:** Reboot to bootloader again and retry. Always verify flash succeeded before rebooting.


## Systemd Units Fail in a Namespace on Kernel 4.9

`kaos-service` runs the rootfs's real systemd on kernel 4.9. It only falls back to `kaos-init` when the rootfs has no systemd or no private cgroup hierarchy could be mounted. `Selected init: /sbin/init` in `ns-entry.log` is therefore normal.

| Exit status | Meaning | Where to look |
|---|---|---|
| `226/NAMESPACE` | Mount sandboxing failed | Fixed in the kernel, [2026-09-18](handoffs/SESSION_HANDOFF_2026-09-18.md) |
| `243/CREDENTIALS` | Credential setup failed (Kali, systemd 262) | Fixed by the kernel's `openat2()` and mount API changes (2026-12-27) |

## Android Sound Stops While or After a Distro Runs

Check `cat /proc/sys/kernel/pid_max`. Above 65535, Android's 32-bit services can freeze, and `dumpsys media.audio_flinger` shows `Blocked in write: yes`. Debian and Kali raise it through `50-pid-max.conf`.

`kaos-service` has locked the limit since 2026-12-28. To recover, `echo 65535 > /proc/sys/kernel/pid_max`, then restart `android.hardware.audio.service` and `audioserver`. Don't run `debuggerd` on a 32-bit service first; it starts an endless chain of crash dumps.

## The Phone Never Sleeps on Wi-Fi

`dmesg` shows `Wakeup pending, aborting suspend` and `active wakeup source: mgmt_txrx tx_cmp` at every try. The kernel leaves the Wi-Fi network before sleeping unless WoWLAN is set, and sending the goodbye message keeps the phone awake.

- Check: `iw phy phy0 wowlan show`. "Disabled" means this problem.
- Try it at once: `iw phy phy0 wowlan enable magic-packet`. It lasts until a restart.
- Lasting fix: give `wpa_supplicant` `wowlan_triggers=magic_pkt`. Android does so in its overlay file, `kaos-ios-wifi` since 2027-01-01. Systems with their own Wi-Fi setup may need it too; Kali is not checked.
- The USB cable also keeps the phone awake, so test without it.

## GNOME Is Black or Has Missing Parts
Debian's GNOME needs all of these, set up by `kaos-service` and `build-mesa-kgsl-chroot.sh`:
- **Black picture:** Mesa must be built with `MESA_GLVND=enabled`. mutter uses libglvnd's `libGL`, whose calls go nowhere with a non-glvnd `libEGL`.
- **Blank frames, missing shadows or thumbnails:** `ZINK_DEBUG=sync`. `noreorder` is not enough.
- **Missing cells in Firefox pages:** `TU_DEBUG=sysmem`.
- **Is it really the GPU?** `llvmpipe` threads in `gnome-shell` mean it is drawing on the CPU.
- **No picture:** check `journalctl -u kaos-gnome -u kaos-ui-stream` inside the distro. Set `KAOS_TIMING=1` on `kaos-ui-stream` to log frames per second.

## SailfishOS Cold Boot Validation
```bash
# Boot into SailfishOS (from Android)
adb reboot

# Wait ~60s then pull logs
adb root
adb pull /data/.stowaway/sailfish/var/log/droid-hal-debug.log /tmp/
adb pull /data/.stowaway/sailfish/var/log/journal/f4b9acf99d6e41c9b567b181bc864ae0/system.journal /tmp/sailfish-system.journal

# Analyse
journalctl --file /tmp/sailfish-system.journal --no-pager | grep -E 'lipstick|pulseaudio|droid-sink' | grep -v Linking
```

**Key log checks:**
- `linkerconfig restored from persist` — full linkerconfig in use
- `Patched audio_policy_configuration.xml` — PCM_16_BIT fix applied
- No `Failed to open output stream` in pulseaudio — audio streams open
- No `g_signal_handlers_disconnect_matched` — lipstick stable
- `jolla-startupwizard` notification in MCE — UI rendered

## SailfishOS hybris Configuration (droid-configs sparse tree)
- `hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh` - Pre-init for Android HALs; patches RC files, restores linkerconfig from persist, bind-mounts audio policy override
- `hybris/droid-configs/sparse/usr/share/perseus-audio-policy/audio_policy_configuration.xml` - Patched audio policy with PCM_16_BIT added to primary output and deep_buffer ports
- `hybris/droid-configs/sparse/etc/usb-moded/usb-moded-configfs-perseus.ini` - usb-moded configfs backend: `function_rndis=gsi.rndis`, Android VID/PID (the upstream USB fix)
- `hybris/droid-configs/sparse/etc/usb-moded/dyn-modes/developer_mode.ini` - USB RNDIS mode: `sysfs_value=gsi.rndis`, `network_interface=rndis0`
- `hybris/droid-configs/sparse/etc/systemd/system/usb-moded.service.d/10-usb-configfs.conf` - configfs gadget structure pre-build (g1 skeleton before usb-moded starts; needed because Android's init.qcom.usb.rc never runs in switch_root boot)
- `hybris/droid-configs/sparse/usr/bin/droid/usb-rndis-up.sh` - cable-gated RNDIS fallback (only fires if cable present and usb-moded failed to enumerate)
- `hybris/droid-configs/sparse/usr/bin/droid/wait_for_keymint` - device override of sparse-15 template: waits for fingerprint@2.1 HAL on hwbinder (bounded 120s) instead of KeyMint AIDL that keymaster@4.0 vendor never provides. Fingerprint stack: `sailfish-devicelock-fpd` comes from the official jolla repo (replaces `jolla-devicelock-daemon-encsfa` — mutually exclusive); `sailfish-fpd-community` + `droid-biometry-fp` + `droid-fake-crypt` build from `hybris/mw/sailfish-fpd-community` (Android side: `make libbiometry_fp_api fake_crypt`, `rpm/copy-hal.sh`) — see TODO-11 in hybris/droid-configs/TODO-sfos-verification.md
- `hybris/droid-configs/sparse/usr/libexec/droid-hybris/system/etc/init/disabled_services.rc` - Services disabled in hybris: surfaceflinger, audioserver, vendor.audio-hal, etc.
- `/mnt/vendor/persist/ld.config.txt` - **Backup of full Android linkerconfig** (230KB, `${LIB}`-capable). Restored by startup.sh each SailfishOS boot. Regenerate from Android mode: `adb pull /linkerconfig/ld.config.txt && adb push to persist`
