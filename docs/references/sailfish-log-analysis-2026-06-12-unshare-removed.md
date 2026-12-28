# SailfishOS Boot Log Analysis — 2026-06-12 (unshare removed)

**Device:** Xiaomi Mi Mix 3 (perseus)  
**Build / session:** `fresh-test8`  
**Log directory:** `/home/jimmy/hadk/device-logs/fresh-test8/`  
**Change under test:** `droid-hal-init` is no longer launched inside `unshare --mount`; it now runs in the SailfishOS service mount namespace so APEX mounts are visible to the startup script and to dynamically-linked Android tools.  
**Date of analysis:** 2026-06-12

## Executive Summary

Removing the `unshare --mount` wrapper produced a **mixed but important step forward**:

* **APEX bootstrap works as before:** `com.android.runtime`, `com.android.i18n`, and `com.android.tzdata` mount successfully; `hybris-linkerconfig` restores `/linkerconfig/ld.config.txt`; `apex-post-setup.sh` confirms the three bootstrap APEXes are mountpoints.
* **`setprop ctl.start vendor.qcrild` now succeeds.** In the previous `fresh-test7` session `qcrild` was never started at all because `class_start main` was stripped and no explicit trigger existed. This time `droid-hal-startup.sh` explicitly starts `vendor.qcrild` and `droid-hal-init` reports `Processed ctl.start for 'vendor.qcrild'`.
* **However, `qcrild` crashes immediately on every start** with `CANNOT LINK EXECUTABLE "/vendor/bin/hw/qcrild": library "libc++.so" ... is not accessible for the namespace "(default)"`. The root cause is a linker-namespace mismatch: the persisted Android `ld.config.txt` puts vendor binaries in a namespace whose `permitted_paths` do **not** include `/system/lib64`, while `qcrild` is linked against `/system/lib64/libc++.so` and the `qcrild.rc` patch deliberately omits `/system/lib64` from `LD_LIBRARY_PATH` (TRD-018 libbinder mix mitigation).
* **Consequences:** no `IRadio` registration, no `vendor.peripheral.modem.state = ONLINE`, and `ofono` has no modem. Many other vendor HALs also crash with `signal 6` (636 total), and `vold` exits repeatedly (65×).

**Verdict:** unshare removal achieved its intended goal (APEX/runtime visibility), but it exposed a linker-config regression for vendor processes that need `/system/lib64/libc++.so`. Fixing `libc++.so` accessibility in the vendor namespace is now the highest-priority blocker for cellular.

---

## 1. Namespace / unshare findings

### 1.1 The unshare wrapper is gone and `droid-hal-init` runs in the service namespace

`droid-hal-startup.sh` now launches `droid-hal-init` directly:

```text
droid-hal-startup.sh:687-690
  log "Starting droid-hal-init (Mesa KMS mode — no HWC2 required)..."
  # Run droid-hal-init in the same mount namespace as this service. APEX mounts
  # made by apexd will then be visible to the startup script ...
  /sbin/droid-hal-init >> $LOGF 2>&1 &
```

There are no `unshare`, `nsenter`, or `setns` messages in the logs, and `droid-hal-init` later reports:

```text
droid-hal-kmsg.log:6400  droid-hal-init: Switched to default mount namespace
```

**Verdict:** `droid-hal-init` is running in the SailfishOS service mount namespace; APEX bind-mounts made by `apexd` are visible to it and to the startup script.

### 1.2 No sailjail/firejail or mount-propagation regressions

A search for `sailjail`, `firejail`, `mount propagation`, and `MS_SHARED|MS_PRIVATE` returned no matches. The only mount-related noise is the pre-existing `systemd[1]: linkerconfig.mount: Directory /linkerconfig to mount over is not empty, mounting anyway.` (kmsg:2184), which is harmless.

---

## 2. APEX / linkerconfig findings

### 2.1 Bootstrap APEX activation — success

The first `apexd-bootstrap` invocation mounts the three required bootstrap APEX packages:

```text
droid-hal-kmsg.log:2823  apexd-bootstrap: Found bootstrap APEX /system/apex/com.android.runtime.apex
droid-hal-kmsg.log:2821  apexd-bootstrap: Found bootstrap APEX /system/apex/com.android.i18n.apex
droid-hal-kmsg.log:2822  apexd-bootstrap: Found bootstrap APEX /system/apex/com.android.tzdata.apex
...
droid-hal-kmsg.log:3161  apexd-bootstrap: Successfully mounted package /system/apex/com.android.i18n.apex on /apex/com.android.i18n@1 duration=20
droid-hal-kmsg.log:3163  apexd-bootstrap: Successfully mounted package /system/apex/com.android.runtime.apex on /apex/com.android.runtime@1 duration=20
droid-hal-kmsg.log:3165  apexd-bootstrap: Successfully mounted package /system/apex/com.android.tzdata.apex on /apex/com.android.tzdata@352090000 duration=24
droid-hal-kmsg.log:3166  apexd-bootstrap: Activated 3 packages.
droid-hal-kmsg.log:3174  droid-hal-init: Service 'apexd-bootstrap' (pid 2097) exited with status 0
```

**Verdict:** `com.android.runtime`, `com.android.i18n`, and `com.android.tzdata` are active.

### 2.2 Second, duplicate `apexd-bootstrap` still fails harmlessly

Same as `fresh-test7`: both `/system/etc/init/apexd-hybris.rc` and `/system/etc/init/apexd.rc` are parsed, producing duplicate service warnings and a second bootstrap run that fails because device-mapper targets are already active:

```text
droid-hal-kmsg.log:2554  droid-hal-init: /system/etc/init/apexd.rc: 2: Interface 'aidl/apexservice' redefined in apexd but is already defined by apexd
droid-hal-kmsg.log:2555  droid-hal-init: /system/etc/init/apexd.rc: 1: ignored duplicate definition of service 'apexd'
droid-hal-kmsg.log:2556  droid-hal-init: /system/etc/init/apexd.rc: 13: ignored duplicate definition of service 'apexd-bootstrap'
droid-hal-kmsg.log:4122  apexd-bootstrap: DM_DEV_CREATE failed for [com.android.configinfrastructure]: Device or resource busy
...
droid-hal-kmsg.log:5228  apexd-bootstrap: Failed to activate bootstrap apex files : Failed to activate 3 APEX packages.
droid-hal-kmsg.log:5229  droid-hal-init: Service 'apexd-bootstrap' (pid 2551) exited with status 1
```

**Verdict:** unchanged from `fresh-test7`; still noisy but harmless.

### 2.3 `perform_apex_config` / `linkerconfig` still fails

The real `linkerconfig` binary cannot determine the current mount namespace in the hybris container:

```text
droid-hal-kmsg.log:3716  droid-hal-init: Command 'perform_apex_config --bootstrap' action=early-init (/system/etc/init/hw/init.rc:84) took 86ms and failed: Failed to find current mount namespace
droid-hal-kmsg.log:5232  droid-hal-init: Command 'perform_apex_config --bootstrap' action=early-init (/usr/libexec/droid-hybris/system/etc/init/hw/init.rc:84) took 8ms and failed: Failed to find current mount namespace
```

**Verdict:** same as `fresh-test7`; the `hybris-linkerconfig` stub is still required.

### 2.4 `hybris-linkerconfig` stub restores `/linkerconfig/ld.config.txt`

The stub is invoked three times and restores the full 230430-byte config from `/mnt/vendor/persist/ld.config.txt`:

```text
droid-hal-kmsg.log:3711  hybris-linkerconfig: restored /linkerconfig from persist (230430 bytes)
droid-hal-kmsg.log:5231  hybris-linkerconfig: restored /linkerconfig from persist (230430 bytes)
droid-hal-debug.log:44   startup: linkerconfig ok: 230430 bytes
droid-hal-debug.log:48   startup: linkerconfig ok (230430b): saved backup to persist
droid-hal-debug.log:56   startup: Linkerconfig: OK (2846 lines)
```

**Verdict:** `/linkerconfig/ld.config.txt` is correctly restored.

### 2.5 `apex-post-setup.sh` runs and confirms APEX mountpoints

`droid-hal-startup.sh` executes the post-setup helper inside the `droid-hal-init` mount namespace:

```text
droid-hal-kmsg.log:5730  droid-hal-startup: Running APEX post-setup
droid-hal-kmsg.log:5735  apex-post-setup: Starting APEX post-setup
...
droid-hal-kmsg.log:8303  apex-post-setup: apexd activated after 11s
droid-hal-kmsg.log:8304  apex-post-setup: Populating com.android.conscrypt fallback from /system/lib64
droid-hal-kmsg.log:8305  apex-post-setup: copied lib64/libcrypto.so
droid-hal-kmsg.log:8306  apex-post-setup: copied lib64/libssl.so
droid-hal-kmsg.log:8307  apex-post-setup: /apex/com.android.runtime is a mountpoint
droid-hal-kmsg.log:8308  apex-post-setup: /apex/com.android.i18n is a mountpoint
droid-hal-kmsg.log:8309  apex-post-setup: /apex/com.android.tzdata is a mountpoint
droid-hal-kmsg.log:8310  apex-post-setup: APEX summary: runtime=ok
droid-hal-kmsg.log:8311  apex-post-setup: APEX summary: i18n=ok
droid-hal-kmsg.log:8312  apex-post-setup: APEX summary: tzdata=ok
droid-hal-kmsg.log:8313  apex-post-setup: APEX summary: conscrypt=fallback
droid-hal-kmsg.log:8314  apex-post-setup: APEX post-setup done
```

**Verdict:** same as `fresh-test7`; APEX scaffolding is functional.

---

## 3. qcrild / Modem findings

### 3.1 `qcrild` is now started explicitly — major progress

`droid-hal-startup.sh` now triggers `vendor.qcrild` directly after `hwservicemanager` is ready:

```text
droid-hal-debug.log:76   startup: Started vendor.qti.vibrator via setprop
droid-hal-debug.log:77   startup: Started vendor.qcrild via setprop
droid-hal-kmsg.log:8394  droid-hal-init: starting service 'vendor.qcrild'...
droid-hal-kmsg.log:8396  droid-hal-init: ... started service 'vendor.qcrild' has pid 6549
droid-hal-kmsg.log:8397  droid-hal-init: Control message: Processed ctl.start for 'vendor.qcrild' from pid: 6548 (/system/bin/setprop ctl.start vendor.qcrild)
droid-hal-kmsg.log:8398  droid-hal-startup: Started vendor.qcrild via setprop
```

This is a clear improvement over `fresh-test7`, where `qcrild` was parsed but never started because `class_start main` was stripped and no explicit trigger existed.

### 3.2 `qcrild` crashes immediately on every start — `libc++.so` not accessible

Despite being started, `qcrild` exits with status 1 within milliseconds. The `stdio_to_kmsg` diagnostic patch captures the linker error:

```text
droid-hal-kmsg.log:8401  linker: library "libc++.so" ("/system/lib64/libc++.so") needed or dlopened by "/vendor/bin/hw/qcrild" is not accessible for the namespace: [name="(default)", ld_library_paths="/apex/com.android.i18n/lib64:/apex/com.android.conscrypt/lib64:/apex/com.android.runtime/lib64:/vendor/lib64", default_library_paths="/vendor/lib64:/vendor/lib64/hw:/vendor/lib64/egl", permitted_paths="/odm:/vendor:/system/vendor"]
droid-hal-kmsg.log:8419  linker: CANNOT LINK EXECUTABLE "/vendor/bin/hw/qcrild": library "libc++.so" needed or dlopened by "/vendor/bin/hw/qcrild" is not accessible for the namespace "(default)"
droid-hal-kmsg.log:8425  droid-hal-init: Service 'vendor.qcrild' (pid 6549) exited with status 1
```

This pattern repeats for **all 61 `qcrild` start attempts** in the log:

```bash
qcrild crash count      : 61
total qcrild starts     : 61
```

**Root cause analysis:**

1. `qcrild` is a vendor binary (`/vendor/bin/hw/qcrild`), so the dynamic linker assigns it the `[vendor]` section of `/linkerconfig/ld.config.txt`.
2. The persisted Android linkerconfig defines the vendor default namespace with:
   ```text
   [vendor]
   namespace.default.search.paths = /odm/${LIB} /vendor/${LIB} /vendor/${LIB}/hw /vendor/${LIB}/egl
   namespace.default.permitted.paths = /odm /vendor /system/vendor
   ```
   `/system/lib64` is **not** in `search.paths` or `permitted.paths`.
3. `droid-hal-startup.sh` patches `qcrild.rc` to set:
   ```text
   setenv LD_LIBRARY_PATH /apex/com.android.i18n/lib64:/apex/com.android.conscrypt/lib64:/apex/com.android.runtime/lib64:/vendor/lib64
   ```
   It intentionally **excludes `/system/lib64`** to avoid the TRD-018 libbinder SYST/VNDR mix.
4. `/apex/com.android.runtime/lib64/libc++.so` is a symlink to `/system/lib64/libc++.so`. The runtime APEX does **not** contain its own copy; it relies on the system partition.
5. Therefore `qcrild` resolves `libc++.so` to `/system/lib64/libc++.so`, but the namespace policy rejects that path.

**Verdict:** removing `unshare` made the real Android linkerconfig active for `qcrild`, and that config is stricter than the previous effective configuration. The immediate blocker is no longer "`qcrild` not started" but "`qcrild` cannot link `libc++.so` in the vendor namespace".

### 3.3 Modem PIL never reaches `ONLINE`

The modem peripheral loader initializes early:

```text
droid-hal-kmsg.log:199   platform 4080000.qcom,mss: assigned reserved memory node modem_region@0x8e400000
droid-hal-kmsg.log:1438  pil-q6v5-mss 4080000.qcom,mss: for modem segments only will be dumped.
droid-hal-kmsg.log:2295  droid-hal-early-init: Mounting modem firmware
```

However, there is **no log entry** for `vendor.peripheral.modem.state` becoming `ONLINE` or changing state. A search for `vendor.peripheral.modem.state`, `modem.state`, or `modem.*ONLINE` returned no matches.

**Verdict:** modem firmware is loaded but the higher-level modem state property never transitions because `qcrild` — which drives the QMI/RIL state machine and reports the property — cannot start.

### 3.4 `qcril-logcat.log` is mostly unrelated power-HAL crash dumps

`qcril-logcat.log` is 597 KB and non-empty (unlike `fresh-test7` where it was 0 bytes). However, 5971 of its 6364 lines are `I/libperfmgr` messages and crash dumps from `powerhal-libperfmgr`; there are **no `qcrild`, `IRadio`, `RIL`, `QMI`, or `modem` messages**. The reason is that `logd` was started by the diagnostic block only after `qcrild` had already been crash-looping for ~20 seconds, so no operational qcril logs were captured.

```text
qcril-logcat.log tag summary:
  5971 I/libperfmgr
   112 I/powerhal-libperfmgr
    56 F/powerhal-libperfmgr
    56 E/DEBUG
    56 E/crash_dump64
```

**Verdict:** the logcat buffer does not help diagnose qcril runtime behavior; the kmsg linker errors are the only actionable signal.

---

## 4. ofono findings

### 4.1 `ofonod` starts but has no modem

```text
droid-hal-kmsg.log:2399  capability: warning: `ofonod' uses 32-bit capabilities (legacy support in use)
```

No further `ofono`/`ofonod` messages appear. There are no lines indicating IRadio service discovery, slot1 registration, QMI service arrival, or modem driver attach.

`droid-hal-startup.sh` itself reports:

```text
droid-hal-debug.log:84   startup: WARNING: qcrild still not running after restart, oFono may fail to find IRadio
droid-hal-kmsg.log:9194  droid-hal-startup: WARNING: qcrild still not running after restart, oFono may fail to find IRadio
```

**Verdict:** `ofono` is healthy but cannot discover a modem because `qcrild` never registers `android.hardware.radio@1.4::IRadio`.

---

## 5. Errors / warnings introduced or exposed by removing unshare

| # | Error / warning | Location | Severity | Notes |
|---|-----------------|----------|----------|-------|
| 1 | `qcrild: CANNOT LINK EXECUTABLE ... libc++.so not accessible for namespace "(default)"` | kmsg:8401, 8419, 8503, 8521, 8608, 8626, ... (61×) | **Critical** | Direct blocker for cellular. Caused by vendor namespace lacking `/system/lib64` combined with `qcrild.rc` excluding `/system/lib64` from `LD_LIBRARY_PATH`. |
| 2 | Vendor HAL `signal 6` crashes (health, lights, power, DRM, NFC, memtrack, vibrator, credstore, lineage_health, system_suspend) | kmsg:5923+ through end (636 total) | High | Many of these are likely the same namespace/SELinux registration issues; they keep `droid-hal-init` busy but are not the cellular blocker. |
| 3 | `vold` exits with status 1 | kmsg:6115, 6244, 6315, ... (65×) | Medium | Pre-existing; related to `/data` being a tmpfs and missing encryption/userdata setup. |
| 4 | SELinux `service_manager { add }` denials for vendor HALs | kmsg:8382, 8431, 8438, ... | Medium | `default_android_vndservice` context mismatches; HALs abort on registration failure. |
| 5 | `perform_apex_config ... failed: Failed to find current mount namespace` | kmsg:3716, 5232 | Medium | Expected; `hybris-linkerconfig` stub covers it. |
| 6 | Duplicate `apexd` / `apexd-bootstrap` definitions | kmsg:2554-2557 | Low | Harmless but noisy. |
| 7 | Second `apexd-bootstrap` fails (`DM_DEV_CREATE ... Device or resource busy`) | kmsg:4122-5228 | Low | Harmless because first bootstrap succeeded. |
| 8 | `com.android.conscrypt.capex` decompression fails (`No space left on device`) | kmsg:7001 | Medium | Worked around by `apex-post-setup` fallback. |
| 9 | `ueventd: Error reading from Uevent Fd: I/O error` | kmsg:6446, 6448, 6458, ... | Medium | Pre-existing; ueventd cannot read uevents in the hybris namespace. |

### 5.1 Why this is different from `fresh-test7`

In `fresh-test7` the headline failure was: **"`qcrild` defined as `disabled`, `class_start main` never executed, so IRadio never registered."**

In `fresh-test8` (unshare removed) the headline failure changed to: **"`qcrild` is started successfully, but cannot link `libc++.so` because the vendor namespace does not permit `/system/lib64`."**

The unshare change therefore moved the failure one stage deeper into userspace bring-up. APEX and linkerconfig scaffolding are working; the remaining issue is a library-path policy problem for vendor daemons.

---

## 6. Recommendations

### 6.1 Fix `libc++.so` accessibility for `qcrild` / vendor namespace (urgent)

Choose **one** of the following, ordered from cleanest to most invasive:

1. **Update the persisted linkerconfig** (`/mnt/vendor/persist/ld.config.txt`) to add `/system/${LIB}` to the vendor default namespace:
   ```text
   [vendor]
   namespace.default.search.paths += /system/${LIB}
   namespace.default.permitted.paths += /system
   ```
   This is the most correct fix because it matches what the minimal fallback generator in `droid-hal-early-init.sh` already does. Since TRD-018 already bind-mounts `/vendor/lib64/libbinder.so` over `/system/lib64/libbinder.so`, adding `/system/lib64` to vendor search paths should not reintroduce the SYST/VNDR libbinder mix.

2. **Use the minimal fallback linkerconfig unconditionally.** Modify `droid-hal-early-init.sh` to skip the persisted config and always generate the minimal fallback (which already includes `/system/lib64` for both `[system]` and `[vendor]`). Risk: the minimal config is much smaller and may miss corner cases needed by other HALs.

3. **Bind-mount `/vendor/lib64/libc++.so` over `/system/lib64/libc++.so`** early in the Sailfish namespace. The files are byte-identical on this device, so `/system/lib64/libc++.so` would still resolve within `/vendor`-permitted paths. This is a narrow workaround but avoids editing the linkerconfig.

4. **Add `/system/lib64` back to `qcrild`'s `LD_LIBRARY_PATH`** *and* update the linkerconfig `permitted.paths` to allow it. This is less desirable because it only fixes `qcrild` and leaves other vendor HALs with the same `libc++.so` issue.

### 6.2 Re-verify after the linker fix

Once `qcrild` links successfully, check in order:

1. `pgrep -f qcrild` stays running.
2. `lshal` or `hwbinder` shows `android.hardware.radio@1.4::IRadio` (or later version).
3. `vendor.peripheral.modem.state` transitions to `ONLINE`.
4. `ofono` discovers and registers slot1.
5. `qcril-logcat.log` contains real radio/QMI traffic instead of power-HAL crash dumps.

### 6.3 Reduce noise from duplicate APEX definitions and HAL crash loops

These are not cellular blockers but should be cleaned up once the modem path works:

* Deduplicate `/system/etc/init/apexd-hybris.rc` vs. `/system/etc/init/apexd.rc`.
* Address SELinux `service_manager { add }` denials so HALs stop crashing on registration.
* Decide whether `vold`, `credstore`, `system_suspend`, NFC, etc. are needed in SailfishOS; if not, disable them to reduce CPU/spam.

### 6.4 Keep `stdio_to_kmsg` for `qcrild` until stable

The `qcrild.rc` `stdio_to_kmsg` diagnostic was essential for identifying the linker failure. Keep it until `qcrild` runs long enough to use `logd`; then switch to the normal radio buffer.

---

## 7. Conclusion

Removing the `unshare --mount` wrapper achieved its purpose: `droid-hal-init` now runs in the service namespace, APEX modules are visible, and `qcrild` can be started explicitly via `setprop ctl.start vendor.qcrild`. The boot progressed past the "`qcrild` never started" failure of `fresh-test7`.

However, the change also made the real Android linker namespace configuration fully effective, and that configuration excludes `/system/lib64` from the vendor default namespace. Because `/apex/com.android.runtime/lib64/libc++.so` is only a symlink to `/system/lib64/libc++.so`, and because the `qcrild.rc` patch intentionally removes `/system/lib64` from `LD_LIBRARY_PATH`, `qcrild` fails to link and exits on every start.

**The next step is to make `/system/lib64/libc++.so` accessible to vendor processes** by updating the persisted linkerconfig (or an equivalent boot-time patch). Once that is done, `qcrild` should start, register IRadio, bring the modem PIL to `ONLINE`, and allow `ofono` to register slot1.
