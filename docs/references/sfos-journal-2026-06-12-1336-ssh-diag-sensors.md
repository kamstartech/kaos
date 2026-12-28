# SailfishOS Sensors Diagnostics Report

**Device:** Xiaomi Mi Mix 3 (perseus)  
**Session:** `defaultuser@192.168.2.15` via tmux pane `0:4.1`  
**Tech-debt item:** TRD-011 (SailfishOS Sensors Dead)  
**Date:** 2026-06-12 (device timestamps are wrong; ignored)

---

## 1. Executive summary

`sensorfwd` starts and stays running, but **none of the hybris-backed physical sensors are usable**. The hybris adaptor plugins themselves load, but the corresponding *sensor* plugins are never registered because the Android sensors HAL returns **no usable sensor handles** to `sensorfwd`. The result is the persistent log line:

```
sensorfw: Plugin not available: "proximitysensor"
sensorfw: SensorManagerError:  "plugin not available"
```

and the same for ALS, orientation and wakeup.

The most probable root cause is a **race / missing dependency between `sensorfwd` and the Qualcomm Sensor Subsystem Control RPC daemon (`sscrpcd`)**. `sensorfwd`'s startup drop-in already waits for the Android sensors HAL process (`android.hardware.sensors@1.0-service`) to appear, but it does **not** wait for `sscrpcd` (PID 4498), which started *after* the HAL process (PID 3843). The HAL's `getSensorsList()` likely returns an empty list when `sscrpcd` is not yet ready, and `sensorfw` never retries.

A restart of `sensorfwd` after `sscrpcd` is fully up is the quickest verification of this hypothesis. This session could not perform that restart because `defaultuser` lacks the privileges to control system services.

---

## 2. Commands run and key outputs

### 2.1 `sensorfwd` service status

```bash
systemctl status sensorfwd --no-pager
```

```text
● sensorfwd.service - Sensor daemon for sensor framework
   Loaded: loaded (/usr/lib/systemd/system/sensorfwd.service; disabled; vendor preset: enabled)
  Drop-In: /etc/systemd/system/sensorfwd.service.d
           └─99-wait-droid-hal.conf
   Active: active (running) since Thu 2026-03-12 10:02:25 EET; 26min ago
  Process: 2120 ExecStartPre=/bin/sh -c i=0; while [ $i -lt 30 ] && ! /usr/bin/pgrep -f "[a]ndroid.hardware.sens
ors" >/dev/null 2>&1; do sleep 1; i=$((i+1)); done; sleep 2; exit 0 (code=exited, status=0/SUCCESS)
 Main PID: 5020
    Tasks: 2 (limit: 4915)
   Memory: 4.1M
 CGroup: /system.slice/sensorfwd.service
           └─5020 /usr/sbin/sensorfwd -c=/etc/sensorfw/primaryuse.conf --systemd --log-level=warning --no-magne…on
Warning: The unit file, source configuration file or drop-ins of sensorfwd.service changed on disk. Run 'systemc
tl daemon-reload' to reload units.
```

The TRD-011 drop-in `99-wait-droid-hal.conf` is present and loaded. The `ExecStartPre` succeeded (status 0) and ran from `10:02:18` to `10:02:25` (≈7 s), so it did wait for the HAL process to appear.

### 2.2 `journalctl` for `sensorfwd`

```bash
journalctl -u sensorfwd --no-pager -n 200
```

```text
Hint: You are currently not seeing messages from other users and the system.
      Users in groups 'adm', 'systemd-journal', 'wheel' can see all messages.
      Pass -q to turn off this notice.
No journal files were opened due to insufficient permissions.
```

`defaultuser` is not in `systemd-journal`/`adm`/`wheel`, so live journal access is blocked. Historical sensor log was read from `/var/log/sfos-diag-sensors.log` (see §2.9).

### 2.3 Sensor plugin directory

```bash
find /usr -name '*hybris*sensor*' -o -name '*adaptor*.so' 2>/dev/null
```

All expected hybris adaptor plugins are present in `/usr/lib64/sensord-qt5/`:

```text
/usr/lib64/libhybrissensorfw-qt5.so
/usr/lib64/sensord-qt5/libhybrisproximityadaptor-qt5.so
/usr/lib64/sensord-qt5/libhybrisalsadaptor-qt5.so
/usr/lib64/sensord-qt5/libhybrisorientationadaptor-qt5.so
/usr/lib64/sensord-qt5/libhybriswakeupadaptor-qt5.so
/usr/lib64/sensord-qt5/libhybrisaccelerometeradaptor-qt5.so
/usr/lib64/sensord-qt5/libhybrisgyroscopeadaptor-qt5.so
/usr/lib64/sensord-qt5/libhybrismagnetometeradaptor-qt5.so
...
```

### 2.4 Library dependencies

```bash
ldd /usr/lib64/sensord-qt5/libhybris{proximity,als,orientation,wakeup,accelerometer}adaptor-qt5.so
```

All dynamic dependencies resolve; no `not found` entries.

### 2.5 Sensor configuration

```bash
cat /etc/sensorfw/primaryuse.conf
```

```ini
[plugins]
accelerometeradaptor = hybrisaccelerometeradaptor
alsadaptor = hybrisalsadaptor
proximityadaptor = hybrisproximityadaptor
magnetometeradaptor = hybrismagnetometeradaptor
gyroscopeadaptor = hybrisgyroscopeadaptor
orientationadaptor = hybrisorientationadaptor
```

```bash
cat /etc/sensorfw/sensord.conf.d/20-sensors-default.conf
```

Relevant entries:

```ini
accelerometersensor=Feature_AccelerationSensor
alssensor=Feature_LightSensor
orientationsensor=Feature_GyroSensor|Feature_AccelerationSensor
proximitysensor=Feature_ProximitySensor
...
wakeupsensor=False
```

`wakeupsensor=False` is intentional. Proximity, ALS and orientation default to enabled when no `ssu-sysinfo` feature flags override them (no perseus-specific feature file exists in `/usr/share/ssu/features.d/`).

### 2.6 Android sensors HAL state

```bash
systemctl status droid-hal-init --no-pager | grep -i sensor
```

```text
           ├─ 3843 /vendor/bin/hw/android.hardware.sensors@1.0-service
           ├─ 3889 /vendor/bin/hw/vendor.qti.hardware.sensorscalibrate@1.0-service
           ├─ 4498 /vendor/bin/sscrpcd sensorspd
```

The HIDL 1.0 sensors HAL service is alive and stable (PID 3843 has not changed/restarted). The Qualcomm sensors-calibrate service and `sscrpcd` are also running, but **notice the PID ordering**: `sscrpcd` (4498) started *after* the HAL process (3843).

```bash
getprop | grep -i sensor
```

```text
[init.svc.vendor.sensors-hal-1-0]: [running]
[init.svc.sensorscal-hal-1-0]: [running]
[init.svc.vendor.sensors]: [running]
[ro.vendor.display.sensortype]: [2]
```

The HAL services report themselves as running.

Binder nodes are present and world-writable:

```bash
ls -la /dev/hwbinder /dev/binder /dev/vndbinder
```

```text
crw-rw-rw-    1 root     root       10,  54 Mar 12 10:02 /dev/hwbinder
crw-rw-rw-    1 root     root       10,  55 Mar 12 10:02 /dev/binder
crw-rw-rw-    1 root     root       10,  53 Mar 12 10:02 /dev/vndbinder
```

### 2.7 D-Bus sensor manager introspection

`com.nokia.SensorService` is registered on the system bus.

```bash
gdbus call --system --dest com.nokia.SensorService --object-path /SensorManager \
    --method local.SensorManager.availableSensorPlugins
```

```text
(['magnetometersensor', 'pressuresensor', 'rotationsensor'],)
```

Only magnetometer, pressure and rotation register as available. The failing sensors (proximity, ALS, orientation, wakeup) are absent.

```bash
gdbus call --system --dest com.nokia.SensorService --object-path /SensorManager \
    --method local.SensorManager.pluginAvailable 'hybrisproximityadaptor'
gdbus call --system --dest com.nokia.SensorService --object-path /SensorManager \
    --method local.SensorManager.loadPlugin 'hybrisproximityadaptor'
```

Both return `(true,)`. This confirms the **adaptor plugin loads fine**; the failure is at sensor registration level.

```bash
gdbus call --system --dest com.nokia.SensorService --object-path /SensorManager \
    --method local.SensorManager.requestSensor 'magnetometersensor' $$
gdbus call --system --dest com.nokia.SensorService --object-path /SensorManager \
    --method org.freedesktop.DBus.Properties.Get 'local.SensorManager' 'errorString'
```

```text
(-1,)
(<"requested sensor id 'magnetometersensor' not registered'",)
```

Even the "available" magnetometer cannot be requested; the underlying sensor handle is missing.

### 2.8 HAL files / modules

```bash
find /vendor -name 'sensors.*.so' 2>/dev/null
```

```text
/vendor/lib64/sensors.elliptic.so
/vendor/lib64/sensors.halls.so
/vendor/lib64/sensors.ssc.so
/vendor/lib64/sensors.touch.so
```

```bash
cat /vendor/etc/sensors/hals.conf
```

```text
sensors.ssc.so
sensors.elliptic.so
sensors.halls.so
sensors.touch.so
```

```bash
ls -la /vendor/lib64/hw/ | grep sensor
```

```text
-rw-r--r--    1 root     root         56928 Jan  1  2009 android.hardware.sensors@1.0-impl.so
-rw-r--r--    1 root     root         24976 Jan  1  2009 vendor.qti.hardware.sensorscalibrate@1.0-impl.so
```

The HAL implementation and all listed sensor modules are present on disk.

### 2.9 Historical sensor diagnostics log

```bash
cat /var/log/sfos-diag-sensors.log
```

Shows identical failures on two boots:

```text
Mar 12 08:59:20 localhost sensorfwd[6308]: sensorfw: Plugin not available: "proximitysensor"
Mar 12 08:59:20 localhost sensorfwd[6308]: sensorfw: SensorManagerError:  "plugin not available"
Mar 12 08:59:20 localhost sensorfwd[6308]: sensorfw: Plugin not available: "alssensor"
...
-- Reboot --
Mar 12 10:02:25 localhost sensorfwd[5020]: sensorfw: Plugin not available: "proximitysensor"
...
/usr/bin/droid/sfos-diag.sh: line 122: /usr/bin/test_sensors: not found
```

No `test_sensors` binary exists on the device.

### 2.10 Other observations

- `lshal` is not installed.
- `/system/bin/logcat` exists but returns `Permission denied` for `defaultuser`.
- `/proc/<pid>` is inaccessible (`hidepid=2,gid=3009`), so `strace`, `/proc/<pid>/maps`, `/proc/<pid>/environ`, `ps -A` for system processes, etc. are unavailable.
- `systemctl stop/start/restart sensorfwd` fails with `Interactive authentication required.` / PolicyKit error for `defaultuser`.
- SELinux is currently **permissive** (`/sys/fs/selinux/enforce = 0`). Many unrelated AIDL HALs crash on `vndservicemanager` registration, but those denials are not enforced and are not sensor-specific.
- `dmesg` buffer has rolled past boot; no sensor-specific kernel messages are present in the live ring buffer or `/var/log/droid-hal-kmsg.log`.

---

## 3. Interpretation

### 3.1 What the symptoms mean

The sensor framework loads adaptor plugins (`libhybris*adaptor-qt5.so`) successfully, but each sensor plugin constructor calls `HybrisManager::handleForType()`. That function looks up the sensor type in a map that is populated only from the list returned by the Android HAL's `getSensorsList()` binder call. If the HAL returns no sensors (or none of the expected types), the handle lookup returns `-1`, the adaptor is marked invalid with `setValid(false)`, and the sensor plugin is never registered. `sensorfwd` then emits the observed `Plugin not available` warnings.

### 3.2 Why the adaptor plugins are not the problem

- `ldd` shows no missing dependencies.
- `availablePlugins` lists every adaptor plugin, including all `hybris*` variants.
- `pluginAvailable('hybrisproximityadaptor')` and `loadPlugin('hybrisproximityadaptor')` both return `true`.

The failure is therefore below the adaptor layer, in the Android HAL / sensor subsystem.

### 3.3 Most likely root cause: missing wait for `sscrpcd`

The current `99-wait-droid-hal.conf` drop-in waits for the HAL *process* only:

```bash
/usr/bin/pgrep -f "[a]ndroid.hardware.sensors"
```

On this boot the HAL process (PID 3843) existed well before `sscrpcd` (PID 4498). The Qualcomm `sensors.ssc.so` module talks to the Sensor Subsystem Core over FastRPC via `sscrpcd`. If `sensorfwd` calls `getSensorsList()` before `sscrpcd` has finished initializing, the HAL legitimately returns an empty sensor list. `sensorfw` caches that empty list and never re-queries, so the sensors remain dead for the whole session.

This hypothesis explains:
- Why the HAL process is alive and stable.
- Why the adaptor plugins load.
- Why no sensors are registered.
- Why the failure is consistent across boots (the empty-list path in `HybrisManager::getSensorList()` does not retry).

### 3.4 Alternative / contributing causes

If waiting for `sscrpcd` does not restore sensors, investigate:

1. **HAL module loading failure** – `sensors.ssc.so` and friends are in `/vendor/lib64/` rather than `/vendor/lib64/hw/`. Verify the HIDL 1.0 implementation actually finds and `dlopen`s them. A root shell with `strace -f -e trace=openat,dlopen_dlsym -p <hal_pid>` would confirm.
2. **Missing `/persist/sensors/` calibration data** – the directory does not exist on this device. Some QTI HALs refuse to expose sensors until calibration files are present.
3. **AIDL `vndservicemanager` crashes affecting sensor stack** – while SELinux is permissive now, the repeated crashes of `vendor.*` AIDL HALs indicate the vendor binder namespace is unhealthy. The sensors HIDL path may be indirectly affected.
4. **Empty sensor list from HAL** – even with `sscrpcd` up, the HAL might return 0 sensors due to firmware / DSP / SEE issues.

---

## 4. Recommended next steps for TRD-011

### 4.1 Immediate verification (needs root / service control)

1. **Run `systemctl daemon-reload` and restart `sensorfwd`** after the device has been up for at least 60 seconds (so `sscrpcd` is guaranteed ready):
   ```bash
   systemctl daemon-reload
   systemctl restart sensorfwd
   ```
2. Check whether proximity/ALS/orientation appear in `availableSensorPlugins` and whether `requestSensor` returns a valid session ID.
3. If restart fixes it, the diagnosis is confirmed.

### 4.2 Fix the startup race

Update `/etc/systemd/system/sensorfwd.service.d/99-wait-droid-hal.conf` (and the source copy in `hybris/droid-configs/sparse/etc/systemd/system/sensorfwd.service.d/`) so the `ExecStartPre` waits for **both** the HAL process and `sscrpcd` before starting `sensorfwd`.

Example replacement:

```ini
[Service]
ExecStartPre=/bin/sh -c '\
    i=0; \
    while [ $i -lt 30 ] && \
          ( ! /usr/bin/pgrep -f "[a]ndroid.hardware.sensors" >/dev/null 2>&1 || \
            ! /usr/bin/pgrep -f "sscrpcd" >/dev/null 2>&1 ); do \
        sleep 1; i=$((i+1)); \
    done; \
    sleep 2; exit 0'
```

Also consider waiting for `vendor.qti.hardware.sensorscalibrate@1.0-service` if the HAL requires calibration to be ready.

### 4.3 Add observability

- Change `sensorfwd` log level from `warning` to `info` or `debug` temporarily to capture `HybrisManager` connection and `getSensorList` results.
- Add a small `ExecStartPre` probe that queries the HAL's sensor count (e.g. via a tiny `gbinder` test tool) and logs it, so future races are visible in `/var/log/sfos-diag-sensors.log`.

### 4.4 Verify HAL module loading

With root access:

```bash
strace -f -e trace=openat,dlopen_dlsym -p $(pgrep android.hardware.sensors@1.0-service) 2>&1 | grep -i sensor
```

Confirm that `sensors.ssc.so` is opened and that its FastRPC / `libsdsprpc.so` initialization succeeds.

### 4.5 Check `/persist/sensors/`

On a working Android build for perseus, compare the contents of `/persist/sensors/` and `/mnt/vendor/persist/sensors/`. If calibration data is required, ensure the SailfishOS image preserves or recreates it.

---

## 5. Blockers and risks

| Blocker | Impact |
|---------|--------|
| No root / `sudo` / `devel-su` password in this session | Cannot restart `sensorfwd`, cannot `strace` the HAL, cannot read `/proc/<pid>/maps` or environment. |
| `journalctl` blocked by group membership | Cannot see live `sensorfwd` debug logs; reliance on historical `/var/log/sfos-diag-sensors.log`. |
| `/proc` `hidepid=2` | Cannot see system processes with `ps`, cannot inspect HAL process state. |
| `logcat` permission denied | Cannot read Android-side HAL logs that would show `getSensorsList` failure reason. |
| `systemctl cat` reports drop-in changed on disk | A `daemon-reload` may be needed before the next restart; not a functional issue now but could confuse future edits. |

**Risk:** If the empty sensor list is *not* caused by the `sscrpcd` race (e.g. the HAL module fails to load regardless of timing), restarting `sensorfwd` will not help and the fix will need to address HAL initialization / calibration / vendor binder namespace health.

---

## 6. Conclusion

The observed "Plugin not available" errors are a **symptom**, not the disease. The disease is that the Android sensors HAL exposes **zero usable sensors** to `sensorfw`. The leading hypothesis is an **incomplete startup dependency**: `sensorfwd` waits for the HAL process but not for the Qualcomm `sscrpcd` daemon that the HAL needs to enumerate sensors. Updating the `99-wait-droid-hal.conf` drop-in to wait for both services (and verifying with a restart) is the recommended next step for TRD-011.
