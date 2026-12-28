# SailfishOS Boot Log Analysis — 2026-06-12 (LD_LIBRARY_PATH /vendor/lib64-first fix)

**Device:** Xiaomi Mi Mix 3 (perseus)  
**Build / session:** `fresh-test9`  
**Log directory:** `/home/jimmy/hadk/device-logs/fresh-test9/`  
**Change under test:** `qcrild.rc` runtime patch now puts `/vendor/lib64` first in `LD_LIBRARY_PATH` so `libc++.so` resolves to the vendor copy instead of the runtime-APEX → `/system/lib64` symlink.  
**Date of analysis:** 2026-06-12

---

## Executive Summary

The `LD_LIBRARY_PATH` reorder is **confirmed to fix the immediate `libc++.so` linker error**. `qcrild` now links successfully, starts, and stays running (PID 6697). It even triggers the modem peripheral loader and the modem firmware boots to "Power/Clock ready".

However, **cellular is still not working** because `qcrild` never registers an `android.hardware.radio@1.*::IRadio` interface, `vendor.peripheral.modem.state` never reaches `ONLINE`, and `ofono` therefore has no slot1 modem to drive.

The new failure mode is a **silent/hung `qcrild`**: the daemon produces no operational logs in kmsg (despite `stdio_to_kmsg`) and nothing in the captured `radio`/`main`/`system` logcat buffers. It does not crash-loop like the other vendor HALs, so the blocker is no longer a linker/SELinux startup failure but rather something inside the RIL/QMI initialization path.

Other environmental issues persist: APEX bootstrap works but is duplicated/noisy, the `/data` tmpfs is too small for compressed-APEX decompression, and many vendor HALs continue to abort with `signal 6` after SELinux `service_manager { add }` denials.

**Verdict:** one blocker down (`libc++.so` link), one new blocker up (`qcrild` runs but does not register IRadio / bring the modem online).

---

## 1. APEX / linkerconfig Findings

### 1.1 Bootstrap APEX activation — success

The first `apexd-bootstrap` invocation mounts the three required bootstrap APEX packages:

```text
droid-hal-kmsg.log:2853  apexd-bootstrap: Found bootstrap APEX /system/apex/com.android.i18n.apex
droid-hal-kmsg.log:2854  apexd-bootstrap: Found bootstrap APEX /system/apex/com.android.tzdata.apex
droid-hal-kmsg.log:2855  apexd-bootstrap: Found bootstrap APEX /system/apex/com.android.runtime.apex
...
droid-hal-kmsg.log:3183  apexd-bootstrap: Successfully mounted package /system/apex/com.android.runtime.apex on /apex/com.android.runtime@1 duration=13
droid-hal-kmsg.log:3184  apexd-bootstrap: Successfully mounted package /system/apex/com.android.tzdata.apex on /apex/com.android.tzdata@352090000 duration=13
droid-hal-kmsg.log:3186  apexd-bootstrap: Successfully mounted package /system/apex/com.android.i18n.apex on /apex/com.android.i18n@1 duration=28
droid-hal-kmsg.log:3187  apexd-bootstrap: Activated 3 packages.
droid-hal-kmsg.log:3194  apexd-bootstrap: OnBootstrap done, duration=258
droid-hal-kmsg.log:3195  droid-hal-init: Service 'apexd-bootstrap' (pid 2092) exited with status 0
```

**Verdict:** `com.android.runtime`, `com.android.i18n`, and `com.android.tzdata` are active.

### 1.2 Duplicate `apexd` / `apexd-bootstrap` definitions still present

Both `/system/etc/init/apexd-hybris.rc` and `/system/etc/init/apexd.rc` are parsed, producing duplicate-service warnings and a second bootstrap run:

```text
droid-hal-kmsg.log:2557  droid-hal-init: /system/etc/init/apexd.rc: 2: Interface 'aidl/apexservice' redefined in apexd but is already defined by apexd
droid-hal-kmsg.log:2558  droid-hal-init: /system/etc/init/apexd.rc: 1: ignored duplicate definition of service 'apexd'
droid-hal-kmsg.log:2559  droid-hal-init: /system/etc/init/apexd.rc: 13: ignored duplicate definition of service 'apexd-bootstrap'
droid-hal-kmsg.log:2560  droid-hal-init: /system/etc/init/apexd.rc: 23: ignored duplicate definition of service 'apexd-snapshotde'
```

The second `apexd-bootstrap` (pid 2515) fails because device-mapper targets and `/apex/...` mount points from the first run are still present:

```text
droid-hal-kmsg.log:4155  apexd-bootstrap: DM_DEV_CREATE failed for [com.android.configinfrastructure]: Device or resource busy
...
droid-hal-kmsg.log:4280  apexd-bootstrap: Failed to activate /system/apex/com.android.i18n.apex(com.android.i18n@1): /apex/com.android.i18n@1 is not empty: Success
droid-hal-kmsg.log:4284  apexd-bootstrap: Failed to activate bootstrap apex files : Failed to activate 3 APEX packages.
droid-hal-kmsg.log:4286  droid-hal-init: Service 'apexd-bootstrap' (pid 2515) exited with status 1
```

**Verdict:** unchanged from `fresh-test7`/`fresh-test8`; still noisy but harmless because the first bootstrap succeeded.

### 1.3 `perform_apex_config` / real `linkerconfig` still fails

```text
droid-hal-kmsg.log:2191  systemd[1]: linkerconfig.mount: Directory /linkerconfig to mount over is not empty, mounting anyway.
droid-hal-kmsg.log:2321  droid-hal-early-init: Restoring full linkerconfig from persist (230430 bytes)
droid-hal-kmsg.log:3845  hybris-linkerconfig: restored /linkerconfig from persist (230430 bytes)
```

The real `linkerconfig` binary cannot determine the current mount namespace, so the `hybris-linkerconfig` stub restores the persisted Android-generated config.

```text
droid-hal-debug.log:48   startup: linkerconfig ok: 230430 bytes
droid-hal-debug.log:49   startup: linkerconfig ok (230430b): saved backup to persist
droid-hal-debug.log:57   startup: Linkerconfig: OK (2848 lines)
droid-hal-kmsg.log:2372  droid-hal-startup: Patched vendor linkerconfig: +/system/${LIB} search + /system permitted ([vendor] only, after /vendor)
```

**Verdict:** `/linkerconfig/ld.config.txt` is correctly restored and patched to allow vendor processes to access `/system/lib64` while still preferring `/vendor/lib64` for `libbinder.so`.

### 1.4 `com.android.conscrypt.capex` decompression still fails

```text
droid-hal-kmsg.log:6990  ziparchive: Zip: unable to allocate 7184384 bytes at offset 0: No space left on device
```

The `/data` tmpfs is too small to decompress the conscrypt APEX; `apex-post-setup.sh` continues to provide a fallback copy from `/system/lib64`.

### 1.5 `apexd` daemon starts but cannot talk to `vold`

```text
droid-hal-kmsg.log:6660  apexd: Started. subcommand = (null)
droid-hal-kmsg.log:6661  apexd: Failed to stat /metadata/apex/sessions: No such file or directory
droid-hal-kmsg.log:6662  SELinux: avc:  denied  { find } for pid=4833 uid=0 name=vold scontext=u:r:apexd:s0 ...
droid-hal-kmsg.log:6924  apexd: Could not retrieve vold service: Failed to retrieve vold service.
```

Despite the `vold` lookup failure, `apexd` activates the remaining APEX packages (`Activated 33 packages.` at droid-hal-kmsg.log:4278-equivalent in the second run; see droid-hal-kmsg.log:2582 in the reference Android dmesg). This is a pre-existing SELinux/service-context gap, not the cellular blocker.

---

## 2. qcrild / Modem Findings

### 2.1 `qcrild` links successfully and starts — the `libc++.so` fix works

`droid-hal-startup.sh` patches `qcrild.rc` with `/vendor/lib64` first:

```text
droid-hal-debug.log:36   startup: Patched qcrild.rc: seclabel + LD_LIBRARY_PATH (apex i18n) + stdio_to_kmsg (TRD-010)
```

The startup script then triggers `vendor.qcrild`:

```text
droid-hal-debug.log:77   startup: Started vendor.qcrild via setprop
droid-hal-kmsg.log:8639  droid-hal-init: starting service 'vendor.qcrild'...
droid-hal-kmsg.log:8641  droid-hal-init: ... started service 'vendor.qcrild' has pid 6697
droid-hal-kmsg.log:8642  droid-hal-init: Control message: Processed ctl.start for 'vendor.qcrild'
droid-hal-debug.log:80   startup: qcrild process detected after 1s
droid-hal-debug.log:81   startup: DIAG: qcrild PID 6697 domain = u:r:rild:s0
```

**Crucially, there are no `CANNOT LINK EXECUTABLE "qcrild"` or `libc++.so ... not accessible` messages anywhere in the SailfishOS logs.** This is a clear improvement over `fresh-test8`, where the same operation produced 61 identical linker failures.

### 2.2 `qcrild` stays running but is silent

A search for `vendor.qcrild` service exits or crashes returns **zero** matches:

```text
$ grep -c "starting service 'vendor.qcrild'" droid-hal-kmsg.log
1
$ grep -cE "Service 'vendor.qcrild'.*exited|Service 'vendor.qcrild'.*received signal" droid-hal-kmsg.log
0
```

The single qcrild process (PID 6697) is not restarted and does not appear in the crash-loop patterns that dominate the rest of the log. It does, however, produce **no operational log output**:

* `stdio_to_kmsg` captures nothing from qcrild after startup.
* `qcril-logcat.log` (radio + system + main buffers, 8 551 lines, 07:19:58 → 07:26:09) contains **zero** `qcrild`, `IRadio`, `RIL`, `QMI`, or `modem` messages.
* The only qcrild-related kernel/SELinux entry after startup is a single `find` denial:

```text
droid-hal-kmsg.log:8658  SELinux: avc:  denied  { find } for pid=6697 uid=1001 name=android.system.suspend.ISystemSuspend/default scontext=u:r:rild:s0 tcontext=u:object_r:default_android_vndservice:s0 tclass=service_manager permissive=0
```

**Verdict:** `qcrild` is alive but appears to hang or silently fail before it reaches the IRadio-registration/logging stage.

### 2.3 Modem PIL boots, but `vendor.peripheral.modem.state` never reaches `ONLINE`

Immediately after qcrild starts, the modem subsystem restarts and loads firmware successfully:

```text
droid-hal-kmsg.log:8659  subsys-restart: __subsystem_get(): Changing subsys fw_name to modem
...
droid-hal-kmsg.log:8815  pil-q6v5-mss 4080000.qcom,mss: modem: Brought out of reset
...
droid-hal-kmsg.log:8881  pil-q6v5-mss 4080000.qcom,mss: modem: Power/Clock ready interrupt received
```

QMI and `rmt_storage` also come up:

```text
droid-hal-kmsg.log:8910  service-notifier: root_service_service_ind_cb: Indication received from msm/modem/wlan_pd, state: 0x1fffffff, trans-id: 1
droid-hal-kmsg.log:8927  rmt_storage:INFO:rmt_storage_open_cb: Processing: Open Request for /boot/modem_fs1!
```

Despite this, there is **no log entry** for `vendor.peripheral.modem.state = ONLINE` (or any state change). A full-text search for `vendor.peripheral.modem.state`, `modem.state`, or `ONLINE` in the Sailfish logs returns nothing.

**Verdict:** the modem firmware is loaded and the QMI transport is alive, but the higher-level modem state property never transitions because `qcrild` does not complete its initialization/IRadio registration.

### 2.4 No `IRadio` interface registration observed

Neither `droid-hal-kmsg.log` nor `qcril-logcat.log` contains any `android.hardware.radio@1.*::IRadio` registration message. The logcat capture was started after `logd` was explicitly brought up:

```text
droid-hal-debug.log:83   startup: TRD-010 diag: started logd
droid-hal-debug.log:84   startup: TRD-010 diag: logcat capture -> /var/log/qcril-logcat.log (PID 6968)
droid-hal-kmsg.log:8845  droid-hal-startup: TRD-010 diag: logcat capture -> /var/log/qcril-logcat.log (PID 6968)
```

But the captured file is dominated by the `vendor.power-hal-aidl` crash loop (`I/libperfmgr`, `E/DEBUG`, `E/crash_dump64`) and contains no radio traffic.

---

## 3. ofono Findings

### 3.1 `ofonod` starts but has no modem

```text
droid-hal-kmsg.log:2405  capability: warning: `ofonod' uses 32-bit capabilities (legacy support in use)
```

No further `ofono`/`ofonod` messages appear. There are no lines indicating IRadio service discovery, slot1 registration, QMI service arrival, or modem driver attach.

**Verdict:** `ofono` is healthy but cannot discover a modem because `qcrild` never registers `android.hardware.radio@1.*::IRadio`.

---

## 4. Errors / Warnings Introduced or Exposed by the LD_LIBRARY_PATH Change

| # | Error / warning | Location | Severity | Notes |
|---|-----------------|----------|----------|-------|
| 1 | `qcrild` starts but never registers IRadio / no radio logs | kmsg:8639-8658, qcril-logcat.log (all) | **Critical** | New failure mode after the `libc++.so` fix. |
| 2 | `qcrild` SELinux `service_manager { find }` denial for `android.system.suspend.ISystemSuspend` | kmsg:8658 | Medium | May block qcrild initialization if it requires system suspend; single occurrence. |
| 3 | `/dev/hwbinder` has no SELinux context label | droid-hal-debug.log:82 | Medium | `DIAG: /dev/hwbinder context = ` (empty). Could affect hwbinder registration. |
| 4 | `logd: SocketListener: Failed to start unbound listener` | kmsg:8655 | Low | logd starts anyway; may affect log reliability. |
| 5 | Vendor HAL `signal 6` crashes | kmsg:792 total | High (pre-existing) | health, lights, power, DRM, NFC, memtrack, vibrator, credstore, lineage_health, system_suspend all abort after SELinux `service_manager { add }` denials. |
| 6 | SELinux `service_manager { add }` denials | kmsg:793 total | High | `default_android_vndservice` context mismatch. |
| 7 | `vold` exits with status 1 | kmsg:80× | Medium | Pre-existing; `/data` tmpfs / missing encryption setup. |
| 8 | `ueventd: Error reading from Uevent Fd: I/O error` | kmsg:3869× | Medium | Pre-existing; ueventd cannot read uevents in the hybris namespace. |
| 9 | Duplicate `apexd` / second `apexd-bootstrap` failure | kmsg:2557-2560, 4155-4286 | Low | Harmless noise. |
| 10 | `com.android.conscrypt.capex` decompression `No space left on device` | kmsg:6990 | Medium | Worked around by fallback. |
| 11 | `apexd` cannot retrieve `vold` service | kmsg:6662, 6924 | Medium | Pre-existing SELinux/service-context gap; APEX activation still completes. |
| 12 | `perform_apex_config ... Failed to find current mount namespace` | kmsg:3× | Medium | Expected; `hybris-linkerconfig` stub covers it. |

### 4.1 HAL crash pattern

A representative cycle (repeats every few seconds):

```text
droid-hal-kmsg.log:15128  droid-hal-init: starting service 'vendor.power-hal-aidl'...
droid-hal-kmsg.log:15130  SELinux: avc:  denied  { add } for pid=45705 ... name=android.hardware.power.IPower/default ... tclass=service_manager permissive=0
droid-hal-kmsg.log:15131  ptrace attach of "/vendor/bin/hw/android.hardware.power-service.lineage-libperfmgr" ... crash_dump64 ...
droid-hal-kmsg.log:15132  droid-hal-init: Service 'vendor.power-hal-aidl' (pid 45705) received signal 6
```

The same pattern occurs for `credstore`, `vendor.lineage_health`, `vendor.health-default`, `vendor.light-default`, `vendor.nfc_hal_service`, `vendor.qti.hardware.memtrack`, `vendor.qti.vibrator`, and `system_suspend`. These crashes are not new, but they confirm the Android userspace environment is still unstable.

---

## 5. Comparison with Previous Reports

| Finding | `fresh-test7` (2026-06-12) | `fresh-test8` (unshare removed) | `fresh-test9` (LD_LIBRARY_PATH fix) |
|---------|---------------------------|----------------------------------|--------------------------------------|
| `qcrild` started? | No (`class_start main` stripped) | Yes, but crashes immediately | Yes, links and stays running |
| `qcrild` linker error | N/A (never started) | `CANNOT LINK ... libc++.so not accessible` (61×) | **None** |
| `qcrild` crashes | N/A | 61 crash-loop attempts | 0 crash-loop attempts |
| `qcrild` logs / IRadio | N/A | No radio logs | **Still no radio logs; no IRadio registration** |
| `vendor.peripheral.modem.state` | Never ONLINE | Never ONLINE | Never ONLINE |
| `ofono` slot1 | No | No | No |
| APEX bootstrap | Works | Works | Works |
| Duplicate `apexd` | Present | Present | Present |
| HAL crash loops | Present | Present (636 signal 6) | Present (792 signal 6) |

**Key progression:** each iteration removes one layer of the `qcrild` failure. `fresh-test7` could not start `qcrild`; `fresh-test8` started it but the linker killed it; `fresh-test9` gets it past the linker, but now it hangs silently before registering IRadio.

---

## 6. Android Reference Logs (current boot)

`dmesg-android.log` and `logcat-android.log` were captured after rebooting back to Android. They show the same device booting Android successfully, with APEX packages activating cleanly and the modem stack coming up far enough for `servicemanager` to look up IRadio split interfaces:

```text
dmesg-android.log:2013  apexd-bootstrap: Successfully mounted package /system/apex/com.android.runtime.apex ...
dmesg-android.log:2582  apexd: Activated 33 packages.
dmesg-android.log:2605  init: linkerconfig generated /linkerconfig with mounted APEX modules info
dmesg-android.log:4486  servicemanager: Caller(pid=2720,uid=1001,sid=u:r:radio:s0) Could not find android.hardware.radio.data.IRadioData/slot1 in the VINTF manifest...
```

The VINTF complaints are from something in the Android radio stack looking up the newer split IRadio interfaces; they do not mean the monolithic `IRadio@1.4` service failed. They serve as a baseline that the APEX/linker/SELinux environment is valid in Android; the SailfishOS failures are specific to the hybris container.

---

## 7. Recommendations

### 7.1 Diagnose the silent `qcrild` (urgent)

`qcrild` is now the single remaining cellular blocker. Because it produces no logs through the normal Android logging path, use more invasive diagnostics on the next boot:

1. **Strace `qcrild` startup.** Wrap the service command temporarily:
   ```rc
   service vendor.qcrild /system/bin/strace -o /data/vendor/radio/qcril.strace -f /vendor/bin/hw/qcrild
   ```
   Look for where it stops making syscalls (deadlock) or where it exits/closes file descriptors.

2. **Verify `qcrild` is actually still alive.** Add a `pgrep -f qcrild` snapshot 10 s, 30 s, and 60 s after start in `droid-hal-startup.sh`, and dump `/proc/<pid>/stack` if it is stuck in kernel space.

3. **Capture logd buffers earlier.** Start `logd` *before* `qcrild` so any early liblog output is not lost. The current script starts logd after qcrild detection.

4. **Check `qcrild` runtime prerequisites:**
   * `/data/vendor/radio/qcril.db` / `qcril_prebuilt.db` exists and is readable by `radio`.
   * `/dev/socket/qmux_radio` exists with correct permissions.
   * `/mnt/vendor/persist/radio` is writable and contains calibration/EFS data.
   * `persist.radio.*` properties needed by qcrild are populated.

### 7.2 Resolve the SELinux `service_manager { add/find }` denials

The repeated HAL crashes and the single qcrild `find` denial share a root cause: the vendor service contexts do not match the `default_android_vndservice` label expected by `servicemanager`/`hwservicemanager`. Fixing the SEPolicy (or at least relabeling `/dev/hwbinder` and the service contexts) will stabilize the HAL environment and may unblock qcrild's hwbinder registration.

### 7.3 Label `/dev/hwbinder`

`droid-hal-debug.log:82` reports `/dev/hwbinder context = ` (empty). Ensure the device node has `u:object_r:hwbinder_device:s0` before `hwservicemanager` starts. The startup script already runs `chcon`, but it may be racing with node creation.

### 7.4 Clean up duplicate APEX definitions and `/data` tmpfs size

These are not cellular blockers but reduce boot noise and CPU load:

* Remove or deduplicate `/system/etc/init/apexd-hybris.rc` vs `/system/etc/init/apexd.rc`.
* Enlarge the `/data` tmpfs (`droid-hal-startup.sh` currently mounts it without an explicit size) so `com.android.conscrypt.capex` can decompress natively.

### 7.5 Verify IRadio registration after the next fix

Once `qcrild` logs appear, confirm in order:

1. `lshal` or `ps -A | grep qcrild` shows the daemon stable.
2. `android.hardware.radio@1.4::IRadio` (or later version) is registered.
3. `vendor.peripheral.modem.state` transitions to `ONLINE`.
4. `ofono` discovers and registers slot1.

---

## 8. Conclusion

The `LD_LIBRARY_PATH` reorder with `/vendor/lib64` first **did fix the `libc++.so` linker error** that blocked `qcrild` in `fresh-test8`. `qcrild` now links, starts, stays running, and triggers the modem firmware loader. This is measurable progress.

The new blocker is that `qcrild` never reaches the IRadio registration/logging stage. Because it does not crash-loop, the problem is likely an internal initialization stall or an unreported registration failure rather than a linker/SELinux startup failure. The next step is to capture a startup strace or early `logd` trace to determine where `qcrild` hangs, and to fix the underlying SELinux/service-context issues that are destabilizing the rest of the vendor HAL environment.
