# SailfishOS Live SSH Diagnostics — Consolidated Findings

**Date:** 2026-06-12  
**Device:** Xiaomi Mi Mix 3 (perseus)  
**Session:** `defaultuser@192.168.2.15` via tmux pane `0:4.1`  
**Method:** Four focused agent tasks run sequentially over the existing SSH session.

---

## Executive Summary

Live SSH diagnostics shifted several tech-debt items from "unknown" to "pointed hypothesis":

1. **TRD-010 (Modem/Radio)** — `qcrild` now boots the modem successfully, but **no HIDL services register at all** because SELinux is effectively enforcing for `service_manager` despite `/sys/fs/selinux/enforce` reading `0`. Every vendor HAL crashes on registration. `qcrild` additionally stalls after `IPC_RTR: Server 00001002 create rejected, version = 0`.
2. **TRD-011 (Sensors)** — Adaptor plugins load fine. The Android sensors HAL returns **zero usable sensors**, most likely because `sensorfwd` starts before `sscrpcd` (Qualcomm Sensor Subsystem RPC daemon) is ready.
3. **TRD-017 / TRD-019 (Audio amps)** — TAS2557 looks nominally up but needs a playback test + fresh boot dmesg. WSA881x SoundWire devices enumerate but **firmware files are missing** and `vendor.audio.feature.wsa.enable=false`.
4. **TRD-018 (libbinder mix)** — No fresh `Parcel: Mixing copies of libbinder?` warnings this boot. `qcrild` resolves `/vendor/lib64/libbinder.so` first; the `/system/lib64` copy is the same inode via bind-mount.

---

## Cross-Cutting Blockers

- **No root from SSH:** `sudo` missing, `devel-su` needs interactive password, `/proc` is `hidepid=2,gid=3009`.
- **SELinux state mismatch:** `/sys/fs/selinux/enforce` reads `0`, but `getenforce` returns `Enforcing` and kernel AVCs show `permissive=0`. This single issue breaks the entire vendor HAL/service registration layer.
- **Limited observability:** `journalctl` blocked by group, `logcat` permission denied, `/proc/<pid>` inaccessible, `lshal` not installed.

---

## Per-Area Findings

### TRD-010 — Modem/Radio

| Aspect | Finding |
|--------|---------|
| `qcrild` state | Alive, boots modem (MBA done, out of reset, QMI readiness, SSCTL connected). |
| HIDL services | **Zero** services registered with `hwservicemanager`; `service list` shows 0 services. |
| SELinux | `qcrild` denied `{ find }` for `android.system.suspend.ISystemSuspend/default`; every vendor HAL denied `{ add }` to `default_android_vndservice`, then SIGABRT. |
| QMI IPC-router | Repeated `IPC_RTR: Server 00001002 create rejected, version = 0` right when `qcrild` goes silent. |
| `ofono` | Active, no modems exposed; only `binderplugin.so` present, `ril` plugin disabled. |
| `qseecomd` | Running, trustlets loaded. |

**Leading hypothesis:** The modem subsystem is healthy, but `qcrild` cannot complete HIDL/IRadio registration because the Android service layer is crippled by SELinux enforcing + vendor HAL crashes. The QMI IPC-router rejection may be a secondary or consequential failure.

### TRD-011 — Sensors

| Aspect | Finding |
|--------|---------|
| `sensorfwd` | Running, drop-in waits for `android.hardware.sensors` process. |
| Adaptor plugins | All present, dependencies resolve, `loadPlugin` returns `true`. |
| Available sensors | Only `magnetometersensor`, `pressuresensor`, `rotationsensor` listed; physical sensors absent. |
| HAL process | `android.hardware.sensors@1.0-service` (PID 3843) stable. |
| `sscrpcd` | PID 4498, started **after** the HAL process. |

**Leading hypothesis:** `sensorfwd` waits for the HAL process but not `sscrpcd`. The HAL's `getSensorsList()` returns empty when SSC isn't ready, and `sensorfw` never retries.

### TRD-017 / TRD-019 — Audio

| Component | Finding |
|-----------|---------|
| TAS2557 | Driver bound to I2C `2-004c`, firmware present, ASoC codec node exists, PulseAudio speaker port available. Boot/probe dmesg rolled out. |
| WSA881x | Four SoundWire devices enumerated, driver bound, **but no `wsa881x*` firmware found anywhere** and `vendor.audio.feature.wsa.enable=false`. |
| PulseAudio | User service running, `module-droid-card` loaded, `sink.primary_output` with `output-speaker` port. |

**Leading hypothesis:** WSA881x probe failures are due to missing firmware. TAS2557 needs a playback test + fresh boot dmesg to confirm it actually outputs sound.

### TRD-018 — libbinder Mix

| Aspect | Finding |
|--------|---------|
| `LD_LIBRARY_PATH` for `qcrild` | **Not injected.** Only `seclabel u:r:rild:s0` + `stdio_to_kmsg`. |
| `libbinder.so` files | `/system/lib64/libbinder.so` and `/vendor/lib64/libbinder.so` are the **same inode** (bind-mount active). |
| Resolution order | `linker64 --list` shows `/vendor/lib64/libbinder.so` first for qcrild. |
| Live warnings | **No fresh** `Parcel: Mixing copies of libbinder?` warnings in dmesg/journal this boot. |

**Conclusion:** Current TRD-018 mitigation is holding. The bind-mount is a safe short-term fix because the files are identical. Camera/display HALs remain disabled and must be namespace-fixed before re-enable.

---

## Recommended Priority Order

1. **Fix SELinux enforcing state / add sepolicy rules** — this is the biggest systemic blocker and likely unblocks TRD-010 plus many other HAL services.
2. **Re-run modem diagnostics** after SELinux fix to see if IRadio registers and whether the QMI IPC-router rejection persists.
3. **Fix sensor startup race** by waiting for `sscrpcd` in `99-wait-droid-hal.conf`.
4. **Provide WSA881x firmware** and enable `vendor.audio.feature.wsa.enable=true`.
5. **Functional audio test + fresh boot dmesg** for TAS2557.

---

## Agent Reports

- Modem: `docs/references/sfos-journal-2026-06-12-1336-ssh-diag-modem.md`
- Sensors: `docs/references/sfos-journal-2026-06-12-1336-ssh-diag-sensors.md`
- Audio: `docs/references/sfos-journal-2026-06-12-1336-ssh-diag-audio.md`
- libbinder: `docs/references/sfos-journal-2026-06-12-1336-ssh-diag-libbinder.md`
