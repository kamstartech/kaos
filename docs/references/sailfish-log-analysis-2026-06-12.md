# SailfishOS Boot Log Analysis — 2026-06-12

**Device:** Xiaomi Mi Mix 3 (perseus)  
**Build / session:** `fresh-test7`  
**Log directory:** `/home/jimmy/hadk/device-logs/fresh-test7/`  
**Date of analysis:** 2026-06-12

## Executive Summary

The previous SailfishOS boot reached the Android userspace bring-up stage, but **cellular modem support did not come up** because `qcrild` was never started. The recent APEX/linkerconfig changes are largely working as intended: the three bootstrap APEX modules (`com.android.runtime`, `com.android.i18n`, `com.android.tzdata`) were activated, the `hybris-linkerconfig` stub restored `/linkerconfig/ld.config.txt` from persist, and `apex-post-setup.sh` ran inside `droid-hal-init`'s mount namespace and populated a `com.android.conscrypt` fallback. However, `perform_apex_config` still fails with "Failed to find current mount namespace", and the duplicate `apexd` / `apexd-bootstrap` definitions cause a harmless but noisy second bootstrap failure.

The most urgent finding is that **`qcrild` is defined as `disabled` in `/vendor/etc/init/qcrild.rc` and `class_start main` is never executed**, so the IRadio service is never registered and `ofono` has no modem to drive.

---

## 1. APEX / linkerconfig Findings

### 1.1 Bootstrap APEX activation — partial success

The first `apexd-bootstrap` invocation successfully mounted the three bootstrap APEX packages required before the linker namespace is usable:

```text
droid-hal-kmsg.log:2826  apexd-bootstrap: Found bootstrap APEX /system/apex/com.android.i18n.apex
droid-hal-kmsg.log:2827  apexd-bootstrap: Found bootstrap APEX /system/apex/com.android.tzdata.apex
droid-hal-kmsg.log:2828  apexd-bootstrap: Found bootstrap APEX /system/apex/com.android.runtime.apex
...
droid-hal-kmsg.log:2851  apexd-bootstrap: Successfully mounted package /system/apex/com.android.tzdata.apex on /apex/com.android.tzdata@352090000 duration=10
droid-hal-kmsg.log:2855  apexd-bootstrap: Successfully mounted package /system/apex/com.android.i18n.apex on /apex/com.android.i18n@1 duration=16
droid-hal-kmsg.log:2857  apexd-bootstrap: Successfully mounted package /system/apex/com.android.runtime.apex on /apex/com.android.runtime@1 duration=24
droid-hal-kmsg.log:2858  apexd-bootstrap: Activated 3 packages.
droid-hal-kmsg.log:2866  droid-hal-init: Service 'apexd-bootstrap' (pid 2078) exited with status 0
```

**Verdict:** `com.android.runtime`, `com.android.i18n`, and `com.android.tzdata` were mounted successfully.

### 1.2 Second, duplicate `apexd-bootstrap` invocation fails

A second `apexd-bootstrap` is started shortly after the first one exits:

```text
droid-hal-kmsg.log:3100  droid-hal-init: starting service 'apexd-bootstrap'...
droid-hal-kmsg.log:3180  droid-hal-init: ... started service 'apexd-bootstrap' has pid 2490
```

This instance fails because device-mapper targets and mount points from the first run are still present:

```text
droid-hal-kmsg.log:4151  apexd-bootstrap: DM_DEV_CREATE failed for [com.android.i18n]: Device or resource busy
droid-hal-kmsg.log:4184  apexd-bootstrap: DM_DEV_CREATE failed for [com.android.conscrypt]: Device or resource busy
...
droid-hal-kmsg.log:4220  apexd-bootstrap: Failed to activate /system/apex/com.android.i18n.apex(com.android.i18n@1): /apex/com.android.i18n@1 is not empty: Success
droid-hal-kmsg.log:4223  apexd-bootstrap: Failed to activate bootstrap apex files : Failed to activate 3 APEX packages.
droid-hal-kmsg.log:4224  droid-hal-init: Service 'apexd-bootstrap' (pid 2490) exited with status 1
```

**Root cause:** both `/system/etc/init/apexd-hybris.rc` and `/system/etc/init/apexd.rc` are parsed, and `init.rc` contains an `early-init` action that starts `apexd-bootstrap`. The duplicate service definitions generate warnings:

```text
droid-hal-kmsg.log:2548  droid-hal-init: /system/etc/init/apexd.rc: 2: Interface 'aidl/apexservice' redefined in apexd but is already defined by apexd
droid-hal-kmsg.log:2549  droid-hal-init: /system/etc/init/apexd.rc: 1: ignored duplicate definition of service 'apexd'
droid-hal-kmsg.log:2550  droid-hal-init: /system/etc/init/apexd.rc: 13: ignored duplicate definition of service 'apexd-bootstrap'
```

The second failure is **harmless** because the bootstrap APEXes are already active, but it adds noise and may delay subsequent actions.

### 1.3 `perform_apex_config` / `linkerconfig` still fails

`droid-hal-init` invokes `perform_apex_config --bootstrap` during `early-init` and `perform_apex_config` during `post-fs-data`. Both fail with the same namespace error:

```text
droid-hal-kmsg.log:3032  droid-hal-init: Command 'perform_apex_config --bootstrap' action=early-init (/system/etc/init/hw/init.rc:84) took 61ms and failed: Failed to find current mount namespace
droid-hal-kmsg.log:4227  droid-hal-init: Command 'perform_apex_config --bootstrap' action=early-init (/usr/libexec/droid-hybris/system/etc/init/hw/init.rc:84) took 14ms and failed: Failed to find current mount namespace
droid-hal-kmsg.log:8509  droid-hal-init: Command 'perform_apex_config' action=post-fs-data (/system/etc/init/hw/init.rc:1040) took 22ms and failed: Failed to find current mount namespace
```

**Verdict:** the real `linkerconfig` binary cannot determine the current mount namespace in the hybris container. The `hybris-linkerconfig` stub is the current workaround.

### 1.4 `hybris-linkerconfig` stub successfully restores `/linkerconfig/ld.config.txt`

The stub is installed at `/usr/libexec/droid-hybris/system/bin/linkerconfig` and restores the full config from `/mnt/vendor/persist/ld.config.txt`:

```text
droid-hal-kmsg.log:3019  hybris-linkerconfig: restored /linkerconfig from persist (230430 bytes)
droid-hal-kmsg.log:4226  hybris-linkerconfig: restored /linkerconfig from persist (230430 bytes)
droid-hal-kmsg.log:8508  hybris-linkerconfig: restored /linkerconfig from persist (230430 bytes)
```

`droid-hal-startup.sh` also independently backs up and validates the config:

```text
droid-hal-debug.log:47   startup: linkerconfig ok: 230430 bytes
droid-hal-debug.log:49   startup: linkerconfig ok (230430b): saved backup to persist
droid-hal-debug.log:59   startup: Linkerconfig: OK (2846 lines)
```

**Verdict:** `/linkerconfig/ld.config.txt` is correctly restored from `/mnt/vendor/persist/ld.config.txt` every time `linkerconfig` is invoked.

### 1.5 `droid-hal-early-init.sh` still mounts `/apex` tmpfs manually

The early-init script still creates a tmpfs on `/apex` so that `apexd` has a writable mount point:

```text
droid-hal-kmsg.log:2304  droid-hal-early-init: Mounting tmpfs on /apex for Android 15 APEX
droid-hal-kmsg.log:2305  droid-hal-early-init: Restoring full linkerconfig from persist (230430 bytes)
droid-hal-kmsg.log:2307  droid-hal-early-init: Done: system=ok vendor=ok apex_tmpfs=ok
```

The script also restores the linkerconfig as a fallback before `droid-hal-startup.sh` runs.

**Verdict:** manual `/apex` tmpfs creation is still required and is still performed by `droid-hal-early-init.sh`.

### 1.6 `apex-post-setup.sh` runs in `droid-hal-init`'s namespace and populates conscrypt fallback

`droid-hal-startup.sh` executes the post-setup helper inside the `droid-hal-init` mount namespace:

```text
droid-hal-debug.log:76   startup: Running APEX post-setup in droid-hal-init mount namespace (PID 1971)
droid-hal-debug.log:77   startup: APEX post-setup completed
```

From kmsg:

```text
droid-hal-kmsg.log:5741  apex-post-setup: Starting APEX post-setup
droid-hal-kmsg.log:8535  apex-post-setup: apexd activated after 11s
droid-hal-kmsg.log:8536  apex-post-setup: Populating com.android.conscrypt fallback from /system/lib64
droid-hal-kmsg.log:8537  apex-post-setup: copied lib64/libcrypto.so
droid-hal-kmsg.log:8538  apex-post-setup: copied lib64/libssl.so
droid-hal-kmsg.log:8539  apex-post-setup: /apex/com.android.runtime is a mountpoint
droid-hal-kmsg.log:8540  apex-post-setup: /apex/com.android.i18n is a mountpoint
droid-hal-kmsg.log:8541  apex-post-setup: /apex/com.android.tzdata is a mountpoint
droid-hal-kmsg.log:8542  apex-post-setup: APEX summary: runtime=ok
droid-hal-kmsg.log:8543  apex-post-setup: APEX summary: i18n=ok
droid-hal-kmsg.log:8544  apex-post-setup: APEX summary: tzdata=ok
droid-hal-kmsg.log:8545  apex-post-setup: APEX summary: conscrypt=fallback
droid-hal-kmsg.log:8546  apex-post-setup: APEX post-setup done
```

The real `com.android.conscrypt.capex` cannot be decompressed because `/data/apex/decompressed` lives on the tmpfs `/data` mount and runs out of space:

```text
droid-hal-kmsg.log:6990  ziparchive: Zip: unable to allocate 7184384 bytes at offset 0: No space left on device
droid-hal-kmsg.log:6991  apexd: Failed to process compressed APEX: Failed to decompress : /system/apex/com.android.conscrypt.capex Could not decompress to file /data/apex/decompressed/com.android.conscrypt@352090000.decompressed.apex I/O error
```

**Verdict:** `apex-post-setup.sh` works as designed and provides a usable `com.android.conscrypt` fallback.

---

## 2. qcrild / Modem Findings

### 2.1 `qcrild` was parsed but never started

`qcrild.rc` is parsed:

```text
droid-hal-kmsg.log:2691  droid-hal-init: Parsing file /vendor/etc/init/qcrild.rc...
```

However, **no `starting service 'vendor.qcrild'` line appears anywhere in the SailfishOS logs**. The service entries in `/vendor/etc/init/qcrild.rc` are marked `disabled` and belong to `class main`:

```text
service vendor.qcrild /vendor/bin/hw/qcrild
    class main
    user radio
    disabled
    ...
```

A search for `class_start main` in the SailfishOS kmsg returns no matches. The only class starts are:

```text
droid-hal-kmsg.log:5850  droid-hal-init: Command 'class_start hal' ... took 209ms and succeeded
droid-hal-kmsg.log:5887  droid-hal-init: Command 'class_start core' ... took 202ms and succeeded
droid-hal-kmsg.log:6157  droid-hal-init: Command 'class_start hal' ... took 65ms and succeeded
droid-hal-kmsg.log:6333  droid-hal-init: Command 'class_start early_hal' ... took 98ms and succeeded
```

**Verdict:** `qcrild` is `disabled` and `class_start main` is never executed, so the daemon never runs. This is the immediate cause of the missing IRadio interface.

### 2.2 Modem PIL is initialized but never reported `ONLINE`

The modem peripheral loader is initialized early:

```text
droid-hal-kmsg.log:190   platform 4080000.qcom,mss: assigned reserved memory node modem_region@0x8e400000
droid-hal-kmsg.log:1437  pil-q6v5-mss 4080000.qcom,mss: for modem segments only will be dumped.
droid-hal-kmsg.log:2285  droid-hal-early-init: Mounting modem firmware
```

However, there is **no log entry** for `vendor.peripheral.modem.state` becoming `ONLINE` (or any state change). The property is not emitted because `qcrild` — which drives the QMI/RIL state machine and reports the property — is not running.

**Verdict:** modem firmware is loaded but the higher-level modem state property never transitions because `qcrild` is absent.

### 2.3 `qcril-logcat.log` is empty

```text
-rw-r--r-- 1 jimmy jimmy 0 Jun 12 11:29 qcril-logcat.log
```

`droid-hal-startup.sh` explains why:

```text
droid-hal-debug.log:81   startup: TRD-010 diag: could not start logd (logcat capture skipped)
```

Without `logd`, the dedicated qcril logcat buffer could not be captured.

---

## 3. ofono Findings

### 3.1 `ofonod` starts but has no modem

```text
droid-hal-kmsg.log:2386  capability: warning: `ofonod' uses 32-bit capabilities (legacy support in use)
```

No further `ofono` / `ofonod` messages appear in the SailfishOS kernel log. There are no lines indicating:

* IRadio service discovery,
* slot1 registration,
* QMI service arrival, or
* modem driver attach.

**Verdict:** `ofono` starts but cannot find/register an IRadio/slot1 modem because `qcrild` never registered the `vendor.qti.hardware.radio.IRadio` service. The observed behavior matches the startup script's own warning:

```text
droid-hal-debug.log:83   startup: WARNING: qcrild still not running after restart, oFono may fail to find IRadio
droid-hal-kmsg.log:9034  droid-hal-startup: WARNING: qcrild still not running after restart, oFono may fail to find IRadio
```

---

## 4. Errors / Warnings Introduced or Exposed by Recent Changes

| # | Error / warning | Location | Severity | Notes |
|---|-----------------|----------|----------|-------|
| 1 | `perform_apex_config ... failed: Failed to find current mount namespace` | kmsg:3032, 4227, 8509 | Medium | Expected; `hybris-linkerconfig` stub covers it. |
| 2 | Duplicate `apexd` / `apexd-bootstrap` definitions | kmsg:2548-2551 | Low | Harmless but noisy; second bootstrap fails. |
| 3 | Second `apexd-bootstrap` fails (`DM_DEV_CREATE ... Device or resource busy`) | kmsg:4151-4224 | Low | Harmless because first bootstrap succeeded. |
| 4 | `com.android.conscrypt.capex` decompression fails (`No space left on device`) | kmsg:6990-6991 | Medium | Worked around by `apex-post-setup` fallback. Consider enlarging tmpfs `/data` or pre-decompressing. |
| 5 | `AidlLazyServiceRegistrar: Failed to register service apexservice` (SELinux denial) | kmsg:8501-8502 | Medium | `apexd` cannot register its AIDL service; activation still completes via property. |
| 6 | Many HAL services crash with `signal 6` after SELinux `service_manager { add }` denials | kmsg:5888+, e.g. 7675, 8598, 8614 | High (pre-existing) | Not directly caused by APEX changes, but it means the Android userspace is unstable. `vold`, `credstore`, health, lights, power, NFC, DRM HALs all restart in a loop. |
| 7 | `qcrild` never started | kmsg:2691, debug:83 | **Critical** | Direct cause of no modem. |
| 8 | `init_user0_failed` | kmsg:8527 | High | `droid-hal-init` reports a user-0 setup failure; reboot suppressed. Likely fallout from `/data` being a tmpfs and missing encryption/userdata setup. |
| 9 | `logd` not started | debug:81 | Medium | Removes qcril logcat capture and normal Android log buffers. |

### 4.1 HAL crash pattern

A representative crash:

```text
droid-hal-kmsg.log:8580  SELinux: avc:  denied  { add } for pid=6168 uid=1076 name=android.security.identity scontext=u:r:credstore:s0 tcontext=u:object_r:default_android_vndservice:s0 tclass=service_manager permissive=0
droid-hal-kmsg.log:8587  droid-hal-init: Service 'credstore' (pid 6168) received signal 6
```

The same pattern repeats for `vendor.lineage_health`, `vendor.health-default`, `vendor.light-default`, `vendor.power-hal-aidl`, `vendor.nfc_hal_service`, `vendor.qti.hardware.memtrack`, `vendor.qti.vibrator`, `system_suspend`, and `vold` (exits status 1). These crashes are not new in this log set, but they confirm the Android HAL environment is still unhealthy.

---

## 5. Android Reference Logs (current boot)

`android-dmesg.log` and `android-logcat-all.log` were captured from the current Android boot and serve as a baseline. In Android, the same bootstrap APEX packages mount cleanly:

```text
android-dmesg.log:2013  apexd-bootstrap: Successfully mounted package /system/apex/com.android.runtime.apex on /apex/com.android.runtime@1 duration=16
android-dmesg.log:2014  apexd-bootstrap: Successfully mounted package /system/apex/com.android.tzdata.apex on /apex/com.android.tzdata@352090000 duration=16
android-dmesg.log:2015  apexd-bootstrap: Successfully mounted package /system/apex/com.android.i18n.apex on /apex/com.android.i18n@1 duration=16
android-dmesg.log:2016  apexd-bootstrap: Activated 3 packages.
android-dmesg.log:2027  init: linkerconfig generated /linkerconfig with mounted APEX modules info
```

This confirms the APEX payloads and loop-device setup are valid; the SailfishOS failures are environmental (mount namespace, tmpfs `/data` size, missing `class_start main`, SELinux policy gaps).

---

## 6. Recommendations

1. **Start `qcrild` explicitly.** The highest priority fix is to add a `start vendor.qcrild` (or `class_start main`) trigger in the SailfishOS init path. Options:
   * Patch `/vendor/etc/init/qcrild.rc` to remove `disabled` (risky, may affect Android boot).
   * Add an `on property:...` or `on early-boot` action in the hybris `init.rc` overlay that runs `start vendor.qcrild` after `apexd.status=activated`.

2. **Investigate why `class_start main` is missing.** Compare the hybris `init.rc` boot action against stock Android 15. The omission may be intentional to reduce HAL noise, but it now prevents the radio daemon from starting.

3. **Enable qcril logging without `logd`.** Because `logd` cannot start in this environment, pipe `qcrild` stdout/stderr directly to `/dev/kmsg` or a file. `droid-hal-startup.sh` already patches `qcrild.rc` with `stdio_to_kmsg`; verify that patch is taking effect and that the service actually launches.

4. **Resolve the duplicate `apexd` definitions.** Remove or deduplicate `/system/etc/init/apexd-hybris.rc` vs. `/system/etc/init/apexd.rc` so only one `apexd-bootstrap` run occurs.

5. **Address `/data` tmpfs space for compressed APEX.** Either enlarge the tmpfs (`droid-hal-startup.sh` currently mounts it without an explicit size) or pre-decompress `com.android.conscrypt.capex` at build time so the fallback copy is not needed.

6. **Fix SELinux service-manager registrations.** The repeated `avc: denied { add } ... default_android_vndservice` crashes suggest the vendor service contexts are wrong or the policy is still partially enforcing despite the "permissive" intent. Fixing this will stabilize the other HALs and may also unblock `qcrild` registration when it does start.

7. **Monitor `vendor.peripheral.modem.state` after the above fixes.** Once `qcrild` runs, verify the property reaches `ONLINE` and that `ofono` discovers `IRadio/slot1`.

---

## 7. Conclusion

The APEX and linkerconfig scaffolding introduced for Android 15 is functioning at a basic level: bootstrap APEXes mount, `hybris-linkerconfig` restores the persisted config, and `apex-post-setup.sh` compensates for the conscrypt decompression failure. The SailfishOS boot is currently blocked on cellular support not by APEX setup, but by the fact that **`qcrild` is never started**. Fixing the `qcrild` service trigger is the most urgent next step; once that is done, the modem PIL state and `ofono` IRadio registration can be re-evaluated.
