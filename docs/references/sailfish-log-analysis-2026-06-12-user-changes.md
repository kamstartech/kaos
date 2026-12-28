# SailfishOS Boot Log Analysis — 2026-06-12 (User changes after `fresh-test9`)

**Device:** Xiaomi Mi Mix 3 (perseus)  
**Build / session:** `fresh-test10`  
**Log directory:** `/home/jimmy/hadk/device-logs/fresh-test10/`  
**Change under test:** User-made changes applied after the `fresh-test9` LD_LIBRARY_PATH fix boot. The exact source delta is not recorded in the logs, but the resulting boot shows new diagnostic artifacts (`sfos-diag*.log`) and an apparently relabeled `/dev/hwbinder`.  
**Date of analysis:** 2026-06-12

---

## Executive Summary

The user changes do **not** produce a functional cellular improvement over `fresh-test9`. `qcrild` still starts, stays running, and triggers the modem peripheral loader, but it **never registers an `android.hardware.radio@1.*::IRadio` interface**, `vendor.peripheral.modem.state` **never reaches `ONLINE`**, and `ofono` therefore has no slot1 modem.

What the changes *did* provide is **much better diagnostic visibility**:

* A new set of `sfos-diag*.log` snapshots shows that `qcrild` is alive, has QMI/hwbinder sockets open, and that `rmt_storage` / `qrtr-ns` are running.
* `/dev/hwbinder` is now correctly labeled `u:object_r:hwbinder_device:s0` in the running system (it was empty at boot time in `fresh-test9`).
* The Sailfish journal shows `ofonod` reacting to `hwservicemanager` appearing and actively trying to register for notifications on `IRadio` / `IRadioConfig`, but failing because the interfaces are not registered.
* The same journal confirms `hwservicemanager` is present, so the failure is not a missing binder device.

The most actionable new finding is a **TRD-018 libbinder SYST/VNDR mix inside `qcrild`**: the diagnostic snapshot shows `qcrild` mapping *both* `/system/lib64/libbinder.so` *and* `/vendor/lib64/libbinder.so` simultaneously. This is exactly the Parcel compatibility hazard the TRD-018 mitigation was intended to prevent, and it is a plausible root cause for `qcrild` silently stalling before IRadio registration.

**Verdict:** no functional regression, no functional progress on cellular. The user changes improved observability and may have fixed `/dev/hwbinder` labeling, but the modem remains blocked on `qcrild` not completing its initialization / hwbinder registration. The libbinder mix and the SELinux `service_manager { find }` denial for `android.system.suspend.ISystemSuspend/default` are the two highest-probability causes to fix next.

---

## 1. APEX / linkerconfig Findings

### 1.1 Bootstrap APEX activation — unchanged success

The first `apexd-bootstrap` invocation mounts the three required bootstrap APEX packages:

```text
droid-hal-kmsg.log:2826  apexd-bootstrap: Found bootstrap APEX /system/apex/com.android.i18n.apex
droid-hal-kmsg.log:2827  apexd-bootstrap: Found bootstrap APEX /system/apex/com.android.tzdata.apex
droid-hal-kmsg.log:2828  apexd-bootstrap: Found bootstrap APEX /system/apex/com.android.runtime.apex
...
droid-hal-kmsg.log:2849  apexd-bootstrap: Successfully mounted package /system/apex/com.android.runtime.apex on /apex/com.android.runtime@1 duration=15
droid-hal-kmsg.log:2853  apexd-bootstrap: Successfully mounted package /system/apex/com.android.tzdata.apex on /apex/com.android.tzdata@352090000 duration=15
droid-hal-kmsg.log:2855  apexd-bootstrap: Successfully mounted package /system/apex/com.android.i18n.apex on /apex/com.android.i18n@1 duration=15
droid-hal-kmsg.log:2856  apexd-bootstrap: Activated 3 packages.
```

**Verdict:** unchanged from `fresh-test9`; the bootstrap APEX scaffolding is solid.

### 1.2 Duplicate `apexd` / `apexd-bootstrap` definitions still present

Both `/system/etc/init/apexd-hybris.rc` and `/system/etc/init/apexd.rc` are parsed, producing duplicate-service warnings and a second bootstrap run that fails:

```text
droid-hal-kmsg.log:2548  droid-hal-init: /system/etc/init/apexd.rc: 2: Interface 'aidl/apexservice' redefined in apexd but is already defined by apexd
droid-hal-kmsg.log:2549  droid-hal-init: /system/etc/init/apexd.rc: 1: ignored duplicate definition of service 'apexd'
droid-hal-kmsg.log:2550  droid-hal-init: /system/etc/init/apexd.rc: 13: ignored duplicate definition of service 'apexd-bootstrap'
droid-hal-kmsg.log:2551  droid-hal-init: /system/etc/init/apexd.rc: 23: ignored duplicate definition of service 'apexd-snapshotde'
...
droid-hal-kmsg.log:4163  apexd-bootstrap: DM_DEV_CREATE failed for [com.android.configinfrastructure]: Device or resource busy
...
droid-hal-kmsg.log:4217  apexd-bootstrap: Failed to activate /system/apex/com.android.i18n.apex(com.android.i18n@1): /apex/com.android.i18n@1 is not empty: Success
```

**Verdict:** unchanged noisy-but-harmless behavior.

### 1.3 `perform_apex_config` / real `linkerconfig` still fails

```text
droid-hal-kmsg.log:3024  droid-hal-init: Command 'perform_apex_config --bootstrap' action=early-init (/system/etc/init/hw/init.rc:84) took 61ms and failed: Failed to find current mount namespace
droid-hal-kmsg.log:4225  droid-hal-init: Command 'perform_apex_config --bootstrap' action=early-init (/usr/libexec/droid-hybris/system/etc/init/hw/init.rc:84) took 11ms and failed: Failed to find current mount namespace
droid-hal-kmsg.log:8507  droid-hal-init: Command 'perform_apex_config' action=post-fs-data (/system/etc/init/hw/init.rc:1040) took 21ms and failed: Failed to find current mount namespace
```

The `hybris-linkerconfig` stub restores `/linkerconfig/ld.config.txt` from persist (230430 bytes) each time.

**Verdict:** unchanged; the stub is still required.

### 1.4 `com.android.conscrypt.capex` decompression still fails

```text
droid-hal-kmsg.log:6990  ziparchive: Zip: unable to allocate 7184384 bytes at offset 0: No space left on device
droid-hal-kmsg.log:6991  apexd: Failed to process compressed APEX: Failed to decompress : /system/apex/com.android.conscrypt.capex ...
```

`apex-post-setup.sh` continues to provide a fallback copy from `/system/lib64`.

**Verdict:** unchanged; not the cellular blocker.

---

## 2. qcrild / Modem Findings

### 2.1 `qcrild` still starts and stays running

`droid-hal-startup.sh` patches `qcrild.rc` and triggers `vendor.qcrild`:

```text
droid-hal-debug.log:36   startup: Patched qcrild.rc: seclabel + LD_LIBRARY_PATH (apex i18n) + stdio_to_kmsg (TRD-010)
droid-hal-debug.log:77   startup: Started vendor.qcrild via setprop
droid-hal-kmsg.log:8425  droid-hal-init: starting service 'vendor.qcrild'...
droid-hal-kmsg.log:8427  droid-hal-init: ... started service 'vendor.qcrild' has pid 6527
droid-hal-kmsg.log:8428  droid-hal-init: Control message: Processed ctl.start for 'vendor.qcrild'
droid-hal-debug.log:80   startup: qcrild process detected after 1s
droid-hal-debug.log:81   startup: DIAG: qcrild PID 6527 domain = u:r:rild:s0
```

There are **no** `CANNOT LINK EXECUTABLE`, `exited with status`, or `received signal` lines for `vendor.qcrild`, exactly like `fresh-test9`.

A later `sfos-diag.log` snapshot shows a long-running `qcrild` PID 5098:

```text
sfos-diag.log:31   --- qcrild pid=5098 ---
sfos-diag.log:32   State: S (sleeping)
sfos-diag.log:33   Uid: 1001 1001 1001 1001
```

**Verdict:** `qcrild` links, starts, and survives. No change from `fresh-test9`.

### 2.2 `qcrild` is still silent through Android logging

Despite `stdio_to_kmsg` and a running `logd` capture, `qcrild` emits no operational logs:

* `droid-hal-kmsg.log` contains no `qcrild` lines after startup.
* `qcril-logcat.log` (43,777 lines) is still dominated by `powerhal-libperfmgr` crash dumps; a search for `qcrild`, `IRadio`, `RIL`, `QMI`, or `modem` returns **zero** matches.

```text
qcril-logcat.log tag summary (top): 5035 x "to read", 1312 x "read Node[N]'s", 328 x "HAL AIDL", 53 x "Power HAL"
```

**Verdict:** unchanged silent/hung behavior. The daemon is alive but not reaching its normal logging/IRadio-registration path.

### 2.3 Modem PIL still boots, but `vendor.peripheral.modem.state` never reaches `ONLINE`

The modem subsystem restarts after `qcrild` starts and the firmware loads successfully:

```text
droid-hal-kmsg.log:7567  subsys-restart: __subsystem_get(): Changing subsys fw_name to modem
...
droid-hal-kmsg.log:7587  pil-q6v5-mss 4080000.qcom,mss: MBA boot done
...
droid-hal-kmsg.log:7713  pil-q6v5-mss 4080000.qcom,mss: modem: Brought out of reset
...
droid-hal-kmsg.log:7770  pil-q6v5-mss 4080000.qcom,mss: modem: Power/Clock ready interrupt received
```

QMI readiness arrives and `rmt_storage` starts serving modem EFS requests:

```text
droid-hal-kmsg.log:7718  ipc_router_log_msg: Modem QMI Readiness RX cmd:0x2 ADDR:0x0
droid-hal-kmsg.log:7720  service-notifier: root_service_service_arrive: Connection established between QMI handle and 180 service
droid-hal-kmsg.log:7722  rmt_storage:INFO:rmt_storage_open_cb: Processing: Open Request for /boot/modem_fs1!
```

However, there is **no log entry** for `vendor.peripheral.modem.state = ONLINE` or any state change. A full-text search for `vendor.peripheral.modem.state`, `modem.state`, or `ONLINE` in the Sailfish logs returns nothing.

**Verdict:** unchanged from `fresh-test9`. The modem firmware and QMI transport are alive, but the higher-level state property never transitions because `qcrild` does not complete initialization.

### 2.4 New: `qcrild` has QMI/hwbinder sockets open

The `sfos-diag.log` snapshot is the first time we see `qcrild`'s file-descriptor state:

```text
sfos-diag.log:35-53  open sockets/qmi/hwbinder fds (multiple anonymous sockets)
sfos-diag.log:55     srwx------ 1 radio radio 0 Mar 12 08:32 qcril_radio_config0
sfos-diag.log:56     srw-rw---- 1 radio radio 0 Mar 12 08:32 ril_ipc
sfos-diag.log:57     srwx------ 1 radio radio 0 Mar 12 08:32 rild_sync_0
sfos-diag.log:59     rmt_storage pid: 3439   qrtr-ns pid: 3433
```

This tells us `qcrild` is not dead-locked at the very first binder open; it has progressed far enough to create QMI sockets and the `rild_sync_0` / `ril_ipc` sockets. The stall happens later in initialization.

### 2.5 New: TRD-018 libbinder SYST/VNDR mix detected inside `qcrild`

This is the most important new finding. `sfos-diag.log` reports:

```text
sfos-diag.log:102  --- REAL mix: processes mapping BOTH /system AND /vendor libbinder.so ---
sfos-diag.log:103  REAL-MIX: main [5098] /system libbinder.so=4 /vendor libbinder.so=4
sfos-diag.log:105  qcrild [5098]:
sfos-diag.log:106      /system/lib64/libbinder.so
sfos-diag.log:107      /system/lib64/libbinder_ndk.so
sfos-diag.log:108      /vendor/lib64/libbinder.so
```

`droid-hal-debug.log` claims the TRD-018 bind mount was set up:

```text
droid-hal-debug.log:58   startup: TRD-018: bound /vendor/lib64/libbinder.so -> /system/lib64/libbinder.so
```

Yet `qcrild` maps both paths. If the bind mount were effective in `qcrild`'s mount namespace, `/vendor/lib64/libbinder.so` and `/system/lib64/libbinder.so` would resolve to the same inode and would not appear as separate mappings. The fact that both are mapped means either:

1. The bind mount is not visible in `qcrild`'s mount namespace (e.g., `droid-hal-init` runs in a different namespace than the startup script, or a later mount propagation event broke it).
2. `qcrild` loaded one copy before the bind mount was applied and dlopened the other afterwards.
3. The `LD_LIBRARY_PATH` ordering is causing `qcrild` to pull `libbinder.so` from `/system/lib64` transitively while also loading a vendor HAL that pulls it from `/vendor/lib64`.

This SYST/VNDR mix is a known cause of silent binder failures because the `/system` and `/vendor` `libbinder.so` builds have different `Parcel` layout/behavior.

**Verdict:** the libbinder mix is a strong candidate for why `qcrild` stalls without logging.

### 2.6 New: `IPC_RTR` QMI server registration rejected

A previously unseen message appears shortly after QMI readiness:

```text
droid-hal-kmsg.log:7763  IPC_RTR: process_new_server_msg: Server 00001002 create rejected, version = 0
```

The `00001002` service ID in the QMI router is typically the radio/SMS/EFS server range. A rejected server registration can prevent `qcrild` from publishing its QMI services, which in turn prevents the higher-level IRadio registration from completing. This may be related to the libbinder mix or to a missing `qcrild2` instance.

**Verdict:** new warning, medium severity, may be a symptom of the same root cause.

### 2.7 New: SELinux `find` denial for `ISystemSuspend` still blocks `qcrild`

Immediately after `qcrild` starts:

```text
droid-hal-kmsg.log:7566  SELinux: avc:  denied  { find } for pid=6527 uid=1001 name=android.system.suspend.ISystemSuspend/default scontext=u:r:rild:s0 tcontext=u:object_r:default_android_vndservice:s0 tclass=service_manager permissive=0
```

On the reference Android boot, the same lookup **succeeds**:

```text
android-dmesg.log:3595  servicemanager: Caller(pid=954,uid=1001,sid=u:r:rild:s0) Found android.system.suspend.ISystemSuspend/default in framework VINTF manifest.
```

The difference is that Android's `servicemanager` resolves the service via the VINTF manifest, while SailfishOS's `hwservicemanager`/`servicemanager` context returns a denial against `default_android_vndservice`. If `qcrild` waits for `ISystemSuspend` before proceeding with IRadio registration, this denial is a direct blocker.

**Verdict:** unchanged from `fresh-test9`, but the Android reference now proves the lookup is required and expected to succeed.

---

## 3. ofono Findings

### 3.1 `ofonod` starts and sees `hwservicemanager`, but IRadio interfaces are missing

```text
sfos-diag-journal.log:7   Mar 12 08:32:07 Mix3 ofonod[2026]: oFono version 1.29
sfos-diag-journal.log:33  Mar 12 08:32:11 Mix3 ofonod[2026]: [gbinder] Service manager /dev/hwbinder has appeared
sfos-diag-journal.log:34  Mar 12 08:32:11 Mix3 ofonod[2026]: [gbinder] WARNING! registerForNotifications(android.hardware.radio.config@1.0::IRadioConfig) failed
sfos-diag-journal.log:35  Mar 12 08:32:11 Mix3 ofonod[2026]: [gbinder] WARNING! registerForNotifications(android.hardware.radio@1.4::IRadio) failed
sfos-diag-journal.log:36  Mar 12 08:32:11 Mix3 ofonod[2026]: [gbinder] WARNING! registerForNotifications(android.hardware.radio@1.2::IRadio) failed
```

This is new visibility. In previous reports we only saw the `capability` warning for `ofonod`. Now we can see that:

1. `hwservicemanager` is functional enough for `ofonod`'s `gbinder` to see it.
2. `ofonod` actively tries to register for IRadio notifications.
3. The registrations fail because the IRadio services are not registered.

**Verdict:** `ofono` is healthy and reactive; the fault lies entirely upstream in `qcrild` not registering IRadio.

### 3.2 No slot1 modem discovered

`sfos-diag-radio.log` is empty and no slot1 registration appears anywhere. `sfos-diag.log` summarizes:

```text
sfos-diag.log:29  ########## TRD-010: modem / qcrild IRadio not registered ##########
```

**Verdict:** no modem registration.

---

## 4. Android Reference Logs (current boot)

`android-dmesg.log` and `android-logcat-all.log` were captured from the current Android boot. Key reference points:

* Both `vendor.qcrild` **and** `vendor.qcrild2` start:

  ```text
  android-dmesg.log:2659  init: starting service 'vendor.qcrild'...
  android-dmesg.log:2660  init: ... started service 'vendor.qcrild' has pid 954
  android-dmesg.log:2661  init: starting service 'vendor.qcrild2'...
  android-dmesg.log:2662  init: ... started service 'vendor.qcrild2' has pid 955
  ```

  SailfishOS only starts `vendor.qcrild`.

* `qcrild` successfully finds `ISystemSuspend` via the VINTF manifest:

  ```text
  android-dmesg.log:3595  servicemanager: Caller(pid=954,uid=1001,sid=u:r:rild:s0) Found android.system.suspend.ISystemSuspend/default in framework VINTF manifest.
  ```

  In Sailfish the same lookup is denied by SELinux.

* The split IRadio interfaces (e.g., `IRadioData`, `IRadioModem`) are looked up but not declared in the VINTF manifest. This is expected on this device; the monolithic `android.hardware.radio@1.4::IRadio` is the one `ofono`/`gbinder` actually needs.

**Verdict:** the reference confirms that (a) `qcrild2` is normally started, (b) `ISystemSuspend` lookup is required, and (c) the Sailfish failures are environmental, not hardware/firmware issues.

---

## 5. Errors / Warnings Introduced or Exposed by the User Changes

| # | Error / warning | Location | Severity | Notes |
|---|-----------------|----------|----------|-------|
| 1 | `qcrild` maps both `/system/lib64/libbinder.so` and `/vendor/lib64/libbinder.so` (TRD-018 mix) | `sfos-diag.log:102-108` | **Critical** | New finding. Strong candidate for silent stall. |
| 2 | `qcrild` still never registers IRadio / produces no radio logs | `droid-hal-kmsg.log:8425-8433`, `qcril-logcat.log` | **Critical** | Same as `fresh-test9`. |
| 3 | `vendor.peripheral.modem.state` never reaches `ONLINE` | All logs | **Critical** | Same as `fresh-test9`. |
| 4 | `ofono` registerForNotifications for IRadio* fails | `sfos-diag-journal.log:33-36` | High | Symptom, not root cause. |
| 5 | SELinux `service_manager { find }` denial for `android.system.suspend.ISystemSuspend/default` | `droid-hal-kmsg.log:7566` | High | Blocks lookup that succeeds in Android. |
| 6 | `IPC_RTR: process_new_server_msg: Server 00001002 create rejected, version = 0` | `droid-hal-kmsg.log:7763` | Medium | New QMI-router warning. |
| 7 | `/dev/hwbinder` context empty at startup, later correctly labeled | `droid-hal-debug.log:82` empty vs `sfos-diag.log:96` `u:object_r:hwbinder_device:s0` | Low/Medium | Race/late fix; final label is correct. |
| 8 | `qcril-logcat.log` still only power-HAL crash dumps | `qcril-logcat.log` | Low | No early radio logging captured. |
| 9 | Vendor HAL `signal 6` crashes | kmsg (many) | High (pre-existing) | health, lights, power, DRM, NFC, memtrack, vibrator, credstore, lineage_health, system_suspend all abort after SELinux `service_manager { add }` denials. |
| 10 | Duplicate `apexd` / second `apexd-bootstrap` failure | `droid-hal-kmsg.log:2548-2551`, `4163-4217` | Low | Harmless noise. |
| 11 | `com.android.conscrypt.capex` decompression `No space left on device` | `droid-hal-kmsg.log:6990-6991` | Medium | Worked around by fallback. |
| 12 | `perform_apex_config ... Failed to find current mount namespace` | kmsg 3× | Medium | Expected; stub covers it. |

---

## 6. Comparison with Previous Reports

| Finding | `fresh-test7` | `fresh-test8` | `fresh-test9` | `fresh-test10` (this report) |
|---------|---------------|---------------|---------------|------------------------------|
| `qcrild` started? | No | Yes, crashes | Yes, runs | Yes, runs |
| `qcrild` linker error | N/A | `libc++.so` not accessible | None | None |
| `qcrild` crashes | N/A | 61× | 0 | 0 |
| `qcrild` IRadio registered | N/A | No | No | **No** |
| `vendor.peripheral.modem.state` ONLINE | No | No | No | **No** |
| `ofono` slot1 | No | No | No | **No** |
| `/dev/hwbinder` label | Not checked | Empty | Empty at boot | **Correct later**, empty at boot |
| `qcrild` socket/fd state | Not visible | Not visible | Not visible | **Open QMI/hwbinder sockets** |
| TRD-018 libbinder mix | Not detected | Not detected | Not detected | **Detected in qcrild** |
| `ofono` journal IRadio warnings | Not captured | Not captured | Not captured | **Captured** |
| `IPC_RTR` server rejected | No | No | No | **New** |
| APEX bootstrap | Works | Works | Works | Works |
| HAL crash loops | Present | 636 signal 6 | 792 signal 6 | Present |

**Progression summary:** each iteration removes one layer of `qcrild` failure. `fresh-test7` could not start it; `fresh-test8` linked it to death; `fresh-test9` got it running; `fresh-test10` provides diagnostic proof that it is running but still stalls before IRadio registration. The stall now correlates with a libbinder SYST/VNDR mix and an `ISystemSuspend` SELinux denial.

---

## 7. Recommendations

### 7.1 Fix the TRD-018 libbinder mix in `qcrild` (urgent)

`qcrild` must map only one `libbinder.so` build. Options, ordered by preference:

1. **Verify the bind mount is visible inside `qcrild`'s mount namespace.** Run `nsenter -t <qcrild-pid> -m cat /proc/mounts | grep libbinder` on a live boot. If the bind mount is missing, move the `mount --bind` into `droid-hal-init`'s namespace or apply it before `droid-hal-init` forks.
2. **Use `LD_LIBRARY_PATH` to force `/vendor/lib64` first for `qcrild` and all vendor radio daemons.** The current patch already does this, but verify it is not being overridden by `ld.config.txt` namespace rules.
3. **Patch the persisted linkerconfig** so the vendor namespace searches `/vendor/lib64` first and treats `/system/lib64/libbinder.so` as a symlink target (it is already bind-mounted to `/vendor/lib64/libbinder.so`).
4. **Restart `qcrild` after confirming the bind mount is active**, not immediately at `07:47:40` when `/dev/hwbinder` is still unlabeled.

### 7.2 Resolve the SELinux `service_manager { find }` denial for `ISystemSuspend`

The reference Android boot proves `qcrild` needs to find `android.system.suspend.ISystemSuspend/default`. Options:

1. Add a `service_contexts` / `hwservice_contexts` entry mapping `android.system.suspend.ISystemSuspend/default` to a type that `rild` is allowed to `find`.
2. Or, if SailfishOS does not need system-suspend mediation, stub the service with a small service that always returns success.

### 7.3 Start `vendor.qcrild2` as well

Android starts both `vendor.qcrild` and `vendor.qcrild2`. On this device (`multisim.config=dsds`) the second instance may be required for slot2 or for the radio stack to complete QMI service registration. Add `setprop ctl.start vendor.qcrild2` in `droid-hal-startup.sh`.

### 7.4 Investigate the `IPC_RTR: Server 00001002 create rejected` warning

After fixing the libbinder mix and `ISystemSuspend`, re-check whether this QMI-router rejection persists. If it does, inspect `qrtr-ns` and `qmuxd` state; the rejected server ID may indicate a missing `qcrild2` or a QMI namespace conflict.

### 7.5 Capture a startup strace of `qcrild`

The `stdio_to_kmsg` approach gives no output. Temporarily wrap the service:

```rc
service vendor.qcrild /system/bin/strace -f -o /data/vendor/radio/qcrild.strace /vendor/bin/hw/qcrild
```

Look for where syscalls stop (deadlock), where binder/ioctl calls fail, or where the process loops on `find`/`add` service lookups.

### 7.6 Re-verify the checklist after the next fix

1. `sfos-diag.log` shows `qcrild` mapping **only** `/vendor/lib64/libbinder.so` (plus legitimate `/system/lib64/libbinder_ndk.so`).
2. No SELinux denial for `android.system.suspend.ISystemSuspend/default`.
3. `getprop vendor.peripheral.modem.state` returns `ONLINE`.
4. `lshal` / `gbinder` shows `android.hardware.radio@1.4::IRadio/slot1` registered.
5. `ofono` journal shows successful `registerForNotifications` and discovers slot1.

---

## 8. Conclusion

The user changes after `fresh-test9` did **not** move the cellular needle: `qcrild` still runs silently and never registers IRadio, the modem state property never reaches `ONLINE`, and `ofono` has no slot1 modem.

What they did provide is the diagnostic clarity that was missing:

* `qcrild` is genuinely alive and has QMI/hwbinder sockets open.
* `/dev/hwbinder` ends up correctly labeled.
* `ofono` is actively trying to use `hwservicemanager` and failing only because IRadio is absent.
* The long-suspected **TRD-018 libbinder SYST/VNDR mix is real inside `qcrild`**.
* The `ISystemSuspend` SELinux denial is blocking a lookup that Android requires.

The next most productive step is to eliminate the libbinder mix and the `ISystemSuspend` denial, then start `vendor.qcrild2` if needed. Once those are resolved, re-evaluate whether `vendor.peripheral.modem.state` reaches `ONLINE` and whether `ofono` registers slot1.
