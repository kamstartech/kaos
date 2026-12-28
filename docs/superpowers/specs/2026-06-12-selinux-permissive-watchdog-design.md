# SELinux Permissive Watchdog for SailfishOS

**Date:** 2026-06-12  
**Author:** Kimi Code CLI (brainstorming session)  
**Device:** Xiaomi Mi Mix 3 (perseus)  
**Status:** Superseded — watchdog removed on 2026-06-13. The `TRD-016` libselinux spoof marker (`/dev/.hybris_selinux_real`) provides the same userspace permissive view without a polling loop.

---

## Problem Statement

On SailfishOS 5.0.0.76 for perseus, vendor HAL services crash during boot because SELinux is effectively enforcing despite multiple attempts to set it permissive:

- `hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh` already writes `echo 0 > /sys/fs/selinux/enforce`.
- `system/core/init/selinux.cpp` has a `HYBRIS_BUILD` path that calls `security_setenforce(0)` in `SetupSelinux()` before exec'ing the second stage.
- Nevertheless, live diagnostics show:
  - `/sys/fs/selinux/enforce` reads `0`.
  - `/system/bin/getenforce` returns `Enforcing`.
  - Kernel AVCs show `permissive=0` and every vendor HAL is denied `{ add }` to `default_android_vndservice`, then SIGABRTs.

The result is that `hwservicemanager`/`vndservicemanager` register **zero** HIDL services, so `qcrild` cannot publish `IRadio` and `ofono` sees no modems (TRD-010). Sensors, audio HALs, and other vendor services are blocked as well.

---

## Goal

Make SELinux reliably permissive during SailfishOS boot and capture exactly when, and by what process/action, it flips back to enforcing. This is intentionally a **diagnostic + mitigation** change confined to `droid-hal-startup.sh`, with no init or kernel rebuild.

---

## Non-Goals

- This design does **not** add proper sepolicy allow rules for vendor HALs.
- It does **not** change kernel cmdline or rebuild `system/core/init`.
- It does **not** restart or abort services when a flip-back is detected.

---

## Design

### New helper: `ensure_permissive()`

Add a POSIX-shell helper near the top of `droid-hal-startup.sh`:

```sh
ensure_permissive() {
    local tag="${1:-unknown}"
    local i=0
    local max=5
    local sys_state ge_state

    while [ "$i" -lt "$max" ]; do
        sys_state=$(cat /sys/fs/selinux/enforce 2>/dev/null || echo '?')
        ge_state=$(/system/bin/getenforce 2>/dev/null || echo 'Unknown')

        if [ "$sys_state" = "0" ] && { [ "$ge_state" = "Permissive" ] || [ "$ge_state" = "Unknown" ]; }; then
            [ "$i" -gt 0 ] && log "ensure_permissive[$tag]: stable after $i attempt(s)"
            return 0
        fi

        log "ensure_permissive[$tag]: sys=$sys_state getenforce=$ge_state -> forcing permissive (attempt $((i+1))/$max)"
        echo 0 > /sys/fs/selinux/enforce 2>/dev/null || log "WARN: ensure_permissive[$tag]: cannot write /sys/fs/selinux/enforce"
        i=$((i + 1))
        sleep 0.2
    done

    log "WARN: ensure_permissive[$tag]: could not stabilize permissive after $max attempts"
    return 1
}
```

### Attribution helpers

```sh
# Static: list any init.rc lines that mention setenforce or writing the enforce node.
scan_selinux_setters() {
    log "SELinux setter scan:"
    grep -RsnE 'setenforce|write[[:space:]]+/sys/fs/selinux/enforce' \
        /system/etc/init /system/etc/init/hw /vendor/etc/init /vendor/etc/init/hw \
        /usr/libexec/droid-hybris/system/etc/init /usr/libexec/droid-hybris/system/etc/init/hw \
        2>/dev/null | while read -r line; do
        log "  setter: $line"
    done
}

# Dynamic: capture context the moment we detect a flip-back.
snapshot_on_flip() {
    local tag="$1"
    log "SELinux flip-back detected at $tag"
    # pgrep -a is available on BusyBox; fall back to plain ps if not.
    log "  processes: $(pgrep -a 2>/dev/null | tr '\n' ';' || ps 2>/dev/null | tr '\n' ';')"
    log "  dmesg tail: $(dmesg | tail -n 30 | tr '\n' '|')"
    log "  startup log tail: $(tail -n 20 "$LOGF" | tr '\n' '|')"
}
```

### Background polling loop

```sh
poll_permissive() {
    set +e
    local duration=120
    local interval=2
    local elapsed=0
    local last_sys last_ge

    last_sys=$(cat /sys/fs/selinux/enforce 2>/dev/null || echo '?')
    last_ge=$(/system/bin/getenforce 2>/dev/null || echo 'Unknown')

    while [ "$elapsed" -lt "$duration" ]; do
        sleep "$interval"
        elapsed=$((elapsed + interval))

        local sys_state ge_state
        sys_state=$(cat /sys/fs/selinux/enforce 2>/dev/null || echo '?')
        ge_state=$(/system/bin/getenforce 2>/dev/null || echo 'Unknown')

        if [ "$sys_state" != "$last_sys" ] || [ "$ge_state" != "$last_ge" ]; then
            log "poll_permissive: state changed sys=$last_sys->$sys_state getenforce=$last_ge->$ge_state"
            if [ "$sys_state" = "1" ] || [ "$ge_state" = "Enforcing" ]; then
                snapshot_on_flip "poll+$elapsed"
                ensure_permissive "poll+$elapsed"
            fi
            last_sys="$sys_state"
            last_ge="$ge_state"
        fi
    done

    log "poll_permissive: watchdog exiting after ${duration}s"
}
```

### Checkpoint placement in `droid-hal-startup.sh`

1. **After selinuxfs is mounted and binder nodes are labelled** (around line 112). Baseline before any init.rc patching.
2. **Right before exec'ing `/sbin/droid-hal-init`** (around line 731). Last sanity check before handing off to Android init.
3. **Right after droid-hal-init reports its PID** (around line 733). Catches resets during the first-stage → selinux_setup → second_stage transition.
4. **Immediately before the vendor service-start loop** (around line 793), before `vendor.qti.vibrator` and `vendor.qcrild` are started.
5. **After the 3-second stabilization delay and HAL service starts** (around line 801).
6. **Start `poll_permissive` in the background** after checkpoint 5.

Example insertion points (line numbers refer to the file state as of 2026-06-12):

```sh
# Checkpoint 1: after binder node chcon lines (line ~112)
ensure_permissive "post-selinuxfs-mount"

# ... existing RC patching ...

# Checkpoint 2: before droid-hal-init exec (line ~731)
ensure_permissive "pre-droid-hal-init"
/sbin/droid-hal-init >> $LOGF 2>&1 &

# Checkpoint 3: after droid-hal-init PID is logged (line ~733)
ensure_permissive "post-droid-hal-init-start"

# ... existing hwservicemanager wait, APEX setup, stabilization sleep ...

# Checkpoint 4: before HAL service start loop (line ~793)
ensure_permissive "pre-hal-services"
for svc in vendor.qti.vibrator vendor.qcrild; do
    ...
done

# Checkpoint 5: after stabilization/HAL starts
ensure_permissive "post-hal-services"

# Start background watchdog
poll_permissive &
PERMISSIVE_POLL_PID=$!
```

The static scan `scan_selinux_setters` runs once at checkpoint 1.

---

## Error Handling

- If `/sys/fs/selinux/enforce` is missing or unwritable, the helper logs a warning and returns non-zero; boot continues.
- If `/system/bin/getenforce` is missing, the helper relies solely on the sysfs file.
- The background polling subshell runs with `set +e` and isolated variables; a crash there does not bring down `droid-hal-init`.
- No service is restarted or aborted when a flip-back is detected — the design only logs and re-forces permissive mode.

---

## Testing and Verification

1. Deploy the modified `droid-hal-startup.sh` to the SailfishOS rootfs.
2. Reboot into SailfishOS.
3. Pull `/var/log/droid-hal-debug.log` and check for `ensure_permissive` entries.
4. SSH in and run:
   ```sh
   cat /sys/fs/selinux/enforce
   /system/bin/getenforce
   /system/bin/lshal | head
   ```
5. Verify `lshal` shows registered HIDL services (e.g., `IRadio`, `IRadioConfig`) once the SELinux state is stable.
6. If enforcing flips back, inspect the captured snapshot in the debug log to identify the process/action.
7. Regression check: boot into Android and confirm the change is SailfishOS-only and Android is unaffected.

---

## Success Criteria

- `getenforce` returns `Permissive` within 10 seconds of `droid-hal-init` start.
- Vendor HAL services stop SIGABRTing on `service_manager { add }` denials.
- `qcrild` registers `android.hardware.radio@1.4::IRadio` and `ofono` exposes modems.
- If enforcing flips back during boot, the log contains:
  - the exact time,
  - the process list at that moment,
  - the relevant dmesg tail.

---

## Risks and Mitigations

| Risk | Mitigation |
|------|------------|
| Watchdog misses a very fast flip-back because it only polls every 2 s. | Static scan + checkpoints at known transition points catch most resets; the 2 s poll catches slower race conditions. |
| Writing `/sys/fs/selinux/enforce` fails silently due to mount/permission issues. | Helper retries 5 times and logs each failure; boot continues. |
| Background polling subshell crashes and is not restarted. | Crash is non-fatal; checkpoints already cover the critical boot window. |
| Snapshot data is too noisy to identify the culprit. | Capture is bounded (30 dmesg lines, current process list); follow-up with root access or kernel audit if needed. |

---

## Future Work

Once the culprit that resets enforcing is identified, the durable fix is likely one of:

- Patch `system/core/init/selinux.cpp` to force permissive both in `SetupSelinux()` and at the top of `SecondStageMain()`, with verification.
- Add `androidboot.selinux=permissive` to `BOARD_KERNEL_CMDLINE` and ensure init honors it.

This watchdog design is intentionally a stepping stone toward that durable fix.

---

## Files Modified

- `hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh` — add `ensure_permissive()`, `scan_selinux_setters()`, `snapshot_on_flip()`, `poll_permissive()`, and the six checkpoints.

---

## Related Tech-Debt Items

- TRD-010: SailfishOS Modem/Radio Down (qcrild)
- TRD-011: SailfishOS Sensors Dead
- TRD-017 / TRD-019: Audio amplifier bring-up
- TRD-016: SELinux `service_manager` denials
