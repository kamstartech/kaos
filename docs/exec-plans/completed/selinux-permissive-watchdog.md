# Plan: SELinux Permissive Watchdog for SailfishOS

**Status:** cancelled / removed  
**Started:** 2026-06-12  
**Removed:** 2026-06-13  
**Target:** (Obsolete) SELinux stays permissive during SailfishOS boot; vendor HAL services register and `qcrild` publishes `IRadio`.  
**Reason:** The watchdog helpers (`ensure_permissive`, `scan_selinux_setters`, `snapshot_on_flip`, `poll_permissive`) and their six checkpoints were removed from `droid-hal-startup.sh`. The `TRD-016` libselinux spoof marker (`/dev/.hybris_selinux_real`) already makes userspace report the real permissive kernel state, so the extra polling/re-forcing loop is no longer needed. A single `echo 0 > /sys/fs/selinux/enforce` before `droid-hal-init` is retained.

**Design doc:** `docs/superpowers/specs/2026-06-12-selinux-permissive-watchdog-design.md`

---

## Steps

> These steps are obsolete — the watchdog was removed on 2026-06-13.

- [ ] **Step 1:** Edit `hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh` to add helpers.
  - Add `ensure_permissive()` near the top of the script (after the `log()` function).
  - Add `scan_selinux_setters()` and `snapshot_on_flip()` helpers.
  - Add `poll_permissive()` background watchdog function.

- [ ] **Step 2:** Insert the six checkpoints into `droid-hal-startup.sh`.
  - Checkpoint 1: after selinuxfs mount / binder `chcon` (around line 112); also call `scan_selinux_setters()` here.
  - Checkpoint 2: immediately before `/sbin/droid-hal-init` is exec'd (around line 731).
  - Checkpoint 3: immediately after droid-hal-init PID is logged (around line 733).
  - Checkpoint 4: immediately before the `vendor.qti.vibrator` / `vendor.qcrild` service-start loop (around line 793).
  - Checkpoint 5: after the stabilization delay / HAL service starts (around line 801).
  - Checkpoint 6: start `poll_permissive` in the background after checkpoint 5.

- [ ] **Step 3:** Validate shell syntax and static-check the modified script.
  - Run `sh -n` on the modified file.
  - Review checkpoint ordering against the existing script flow.

- [ ] **Step 4:** Deploy to the SailfishOS rootfs on the device.
  - Push the modified `droid-hal-startup.sh` to `/usr/bin/droid/droid-hal-startup.sh`.
  - Ensure permissions remain `0755 root:root`.
  - Do not overwrite the source sparse copy; keep the source edit separate for build inclusion later.

- [ ] **Step 5:** Reboot into SailfishOS and verify permissive state.
  - Wait for boot to complete.
  - SSH in and run:
    ```sh
    cat /sys/fs/selinux/enforce
    /system/bin/getenforce
    /system/bin/lshal | head
    ```
  - Pull `/var/log/droid-hal-debug.log` and confirm `ensure_permissive` entries.

- [ ] **Step 6:** Verify TRD-010 / TRD-011 / TRD-019 symptoms improve.
  - Check that `lshal` shows registered HIDL services.
  - Check that `qcrild` stays up and, ideally, registers `IRadio`.
  - Check `ofono` D-Bus modems (`dbus-send ... GetModems`).
  - Check `sensorfwd` sensor availability.
  - Check audio HAL / TAS2557 / WSA881x dmesg for any change.

- [ ] **Step 7:** If enforcing flips back, analyze captured snapshots.
  - Inspect `/var/log/droid-hal-debug.log` for `SELinux flip-back detected` entries.
  - Use the captured process list and dmesg tail to identify the resetting process/action.
  - Update this plan and the design doc with findings.

- [ ] **Step 8:** Regression check on Android.
  - Reboot to Android and confirm normal boot.
  - Confirm the change is isolated to the SailfishOS rootfs.

- [ ] **Step 9:** Commit the source change.
  - Commit `hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh`.
  - Update `docs/exec-plans/tech-debt-tracker.md` with the result.
  - Move this exec plan to `docs/exec-plans/completed/`.

---

## Decision Log

- 2026-06-12: Chose startup-script watchdog over kernel-cmdline/init patch because it requires no kernel/init rebuild and gives immediate diagnostic data on when/why enforcing returns.
- 2026-06-12: Agreed not to restart/abort services on flip-back; only log and re-force permissive.

---

## Blockers

- None currently. Root access from SSH is limited, but the script changes only require modifying the rootfs from a build host or via adb root.
