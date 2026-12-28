# qcrild Fix Analysis — fresh-test2 logs

## Executive Summary

**The SELinux context fix WORKED for the first start** — qcrild executes successfully, initializes its database, and reads SIM ICCIDs. **However, qcrild still cannot register IRadio because hwservicemanager is non-functional in the SailfishOS namespace.** Additionally, the restart wrapper logic has a bug that causes qcrild to fail with exit status 126 on the second start.

---

## 1. Log Pull Status

| Log | Pulled | Size | Notes |
|-----|--------|------|-------|
| droid-hal-debug.log | ✅ | 5,001 bytes | Ends at "sleeping 15s" |
| droid-hal-kmsg.log | ✅ | 757,572 bytes | 9,981 lines |
| qcrild.log | ✅ | 0 bytes | Empty (qcrild uses logd, not stderr) |
| qcrild.log.prev | ✅ | 0 bytes | Wrapper ran but log was empty |
| tombstones-ls.txt | ✅ | 131 bytes | Empty dir (from current Android boot) |
| dmesg.log | ✅ | 440,070 bytes | From **current** Android boot, not SailfishOS boot |

---

## 2. qcrild Startup Analysis

### First Start (pid 4540) — SUCCESS

```
Line 7875: droid-hal-init: ... started service 'vendor.qcrild' has pid 4540
Line 7880: droid-hal-startup: qcrild.real process detected after 1s
```

- qcrild **starts successfully** and runs for ~20 seconds before being killed by signal 9 (restart logic).
- **No AVC denials** for qcrild anywhere in the kmsg.
- **No "cannot execv" or Permission denied** errors for qcrild.
- qcrild created its runtime database (`/data/vendor/radio/qcril.db`, `qcril_backup.db`) and read SIM card data (`iccid_0`, `iccid_1`) during this run. This proves the real binary executed and performed initialization.

### Second Start (pid 4773) — FAILS with status 126

```
Line 9973: droid-hal-init: Service 'vendor.qcrild' (pid 4773) exited with status 126
```

**Root cause: broken restart wrapper logic.**

On the first call to `install_qcrild_wrapper()`:
- `/vendor/bin/hw/qcrild` is the **real binary**
- `cp -af "$real" "$bak"` copies the real binary to `/tmp/qcrild.real` ✅
- Wrapper is created and bound ✅

On the second call (restart path):
- `/vendor/bin/hw/qcrild` is **still bound to the first wrapper**
- `cp -af "$real" "$bak"` copies the **wrapper script** to `/tmp/qcrild.real` ❌
- The new wrapper does `exec /tmp/qcrild.real`
- `/tmp/qcrild.real` is now a shell script whose last line is `exec /tmp/qcrild.real`
- This creates an **infinite interpreter recursion loop**
- The kernel limits interpreter recursion (`BINPRM_MAX_RECURSION`, typically 4 levels)
- After the limit is hit, `execve()` fails with ELOOP/ENOEXEC
- The shell exits with status **126** ("Command invoked cannot execute")

### Third Start (pid 6170)

Init restarts qcrild again with pid 6170 immediately after the 126 exit. The log ends before we see the outcome, but the same recursion bug would apply because the bind mount is never cleaned up.

---

## 3. SELinux Context Analysis

### What we see

- `patch_rc_qcrild` was successfully removed — vendor `/vendor/etc/init/qcrild.rc` has **no `seclabel` directive**.
- The startup script applies `chcon u:object_r:rild_exec:s0` to both `/tmp/qcrild-wrapper` and `/tmp/qcrild.real`.
- No "WARN: chcon wrapper failed" or "WARN: chcon backup failed" in debug.log → **chcon succeeded**.
- qcrild starts and runs without SELinux blocking it.

### Conclusion

**ComputeContextFromExecutable + `rild_exec` labeling works.** qcrild transitions to the `rild` domain and executes successfully on the first start. We cannot directly observe the context in kmsg (no `sid=u:r:rild:s0` log in this boot), but the behavioral evidence (successful execution, database creation, no AVCs) is conclusive.

---

## 4. hwservicemanager Status — CRITICAL FAILURE

This is the **real blocker** preventing qcrild from registering IRadio.

### Evidence

```
Line 5086: droid-hal-init: starting service 'hwservicemanager'...
Line 5087: droid-hal-init: ... started service 'hwservicemanager' has pid 2691
```

**hwservicemanager never logs its startup message.** Compare with:
- servicemanager (pid 2690): `Starting sm instance on /dev/binder` ✅
- vndservicemanager (pid 2692): `Starting sm instance on /dev/vndbinder` ✅
- hwservicemanager (pid 2691): **completely silent** ❌

**hwservicemanager never exits** — no "exited with status" or "received signal" log for pid 2691. It appears to be running but non-functional.

**lshal cannot communicate with it:**
```
Line 7826: droid-hal-startup: WARNING: hwservicemanager not responding to lshal after 30s, starting qcrild anyway
```

Because hwservicemanager is not processing hwbinder transactions, qcrild's `RilServiceModule_1_4` cannot call `registerAsService()`, so `android.hardware.radio@1.4::IRadio/slot1` never appears in `lshal`.

### Possible causes

1. **binderfs mount failure**: In SailfishOS, `dev-binderfs.mount` failed (`exit-code=32`). The startup script creates static device nodes (`/dev/hwbinder` c 10 54), but Android 15's hwservicemanager may require binderfs.
2. **libbinder mismatch**: After qcrild starts, the logs flood with:
   ```
   Parcel: Expecting header 0x53595354 but found 0x564e4452. Mixing copies of libbinder?
   ```
   This indicates system and vendor libbinder binaries are incompatible or being loaded incorrectly. This may affect hwservicemanager's ability to parse hwbinder parcels.
3. **Logd dependency**: hwservicemanager may be failing silently because logd is not running (startup script disables it). However, other services (servicemanager, vndservicemanager) work fine without logd.

---

## 5. Other Issues

### AVC Denials (permissive=0)

Despite `echo 0 > /sys/fs/selinux/enforce` and droid-hal-init also setting permissive, ALL AVC denials in the log show `permissive=0`:

```
SELinux: avc:  denied  { find } for pid=2354 ... scontext=u:r:init:s0 tcontext=u:object_r:hal_power_service:s0 tclass=service_manager permissive=0
```

This repeats in a loop for pid 2354 (likely a power HAL client). **It is unclear whether SELinux is truly enforcing or if the audit log format is misleading.** However, qcrild is not affected by any AVC denials.

### Vendor HAL Crash Loop

Multiple vendor HALs are crash-looping (exited with status 1):
- `vendor.drm-widevine-hal-1-2`
- `qteeconnector-hal-1-0`
- `sensorscal-hal-1-0`
- `vendor.camera-provider-2-4`

These are disabled in init.rc but may be getting restarted by `class_start hal` or `onrestart` triggers. They don't affect qcrild directly.

---

## 6. Recommendations

### Immediate: Fix the restart wrapper bug

In `install_qcrild_wrapper()`, preserve the original binary before the first bind mount:

```sh
install_qcrild_wrapper() {
    local real=/vendor/bin/hw/qcrild
    local wrap=/tmp/qcrild-wrapper
    local bak=/tmp/qcrild.real
    local orig=/tmp/qcrild.orig
    local logf=/mnt/vendor/persist/radio/qcrild.log
    [ -x "$real" ] || return 0
    # Keep a pristine copy before any bind mount taints $real
    if [ ! -x "$orig" ]; then
        cp -af "$real" "$orig" 2>/dev/null || return 0
    fi
    cp -af "$orig" "$bak" 2>/dev/null || return 0
    ...
}
```

### Next: Fix hwservicemanager

qcrild cannot register IRadio until hwservicemanager is functional. Investigate:
1. Mount binderfs at `/dev/binderfs` before droid-hal-init starts (fix the systemd mount unit or add it to `droid-hal-startup.sh`).
2. Ensure `/dev/hwbinder` is a binderfs symlink, not a static devnode, or that hwservicemanager can use the static node.
3. Investigate the "Mixing copies of libbinder" error — verify LD_LIBRARY_PATH and linkerconfig are consistent for system_ext binaries.

### Verify

After fixes, expect to see in kmsg:
```
hwservicemanager: Starting sm instance on /dev/hwbinder
```
...followed by:
```
droid-hal-startup: qcrild @1.4::IRadio/slot1 registered after Xs wait
```
