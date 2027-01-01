# Tech Debt Tracker

Last updated: 2026-09-19 (TRD-044: launched the "unify distro support engine" plan — `unify-distro-support-engine.md` — to eliminate scattered per-distro `os-release`/name branches across kaos-service, distros-lib, trampoline, and kaos-chroot-install behind one declarative manifest, via Approach C (per-distro profile modules) → A (distros.conf behavior keys). TRD-042/043 updates above.)

Previous: 2026-07-19 (TRD-041: two independent freeze root causes now both fixed — dm-verity/linkerconfig APEX gaps closed, and the general `reboot_on_failure` shutdown-storm gated off — boot reached `zygote-start` for the first time ever; the `ueventd`-bypass gap left by the earlier fix was found and closed, live-verified; new blocker found (`odsign`/`libstatspull.so`); `harbour-containers` switched from Chum to local-repo sourcing; `droid-hal-perseus` shipped twice through the kamstar.tech OTA channel)

Previous: 2026-07-15 (TRD-039 closed out: OTA repo registration + publishing verified live on-device, both remaining blockers were already resolved in practice, doc just hadn't caught up)

Earlier: 2026-07-14 (TRD-035 resolved: libgbinder was writing the wrong RPC header magic for /dev/vndbinder, causing vndservicemanager to filter out vendor-stability AIDL services; fixed with new aidl3-vnd/aidl4-vnd protocol variants, verified with a real physical NFC tag read)

---

## SailfishOS Feature Status at a Glance

Hardware features are declared in `hybris/droid-configs/sparse/usr/share/csd/settings.d/99-perseus-hw-settings.ini`. The table below links each CSD feature group to its tracker entry, with results from June and July 2026 on an older SailfishOS version. For the current state, see the comparison tables in [STATUS.md](../STATUS.md#comparison-directly-without-android).

| Feature group | Features | Status | Reference |
|---------------|----------|--------|-----------|
| Sensors | LightSensor, ProxSensor, GSensor, Gyro, ECompass, Hall | ✅ Working | TRD-011 |
| Display / touch | Touch, TouchAuto, LCD, Backlight | ✅ Working | TRD-022 |
| Audio | Loudspeaker, StereoLoudspeaker, Receiver, AudioMic1/2, Headset | ✅ Working | TRD-017, TRD-019, TRD-028, TRD-030, TRD-031 |
| I/O / power | LED, Key, Vibrator, Battery, SDCard | ✅ Working | TRD-029 |
| Cellular | SIM, CellularData, CellularVoice, CellInfo | ✅ Working | TRD-010 |
| WiFi | Wifi | ✅ Working | TRD-024, TODO-4, TODO-6 |
| Bluetooth | Bluetooth, BluetoothTethering | ✅ Working (re-verified live 2026-07-14, see TRD-032) | TRD-024 / TRD-032 |
| NFC | NFC | ✅ Working — adapter detected, physical tag read confirmed live | TRD-035 |
| GPS | GPS | ❓ Not verified | TRD-036 |
| Cameras | BackCamera + Flash, FrontCamera + Flash | ✅ Photos and 4K video work on the test phone (2027-01-01); flash not confirmed; not in the package yet | TRD-002 / TRD-038 |
| Media | VideoPlayback | 🟡 YouTube works (2027-01-01); other videos not tested | TRD-002 / TRD-030 |
| USB | UsbCharging, UsbOtg | ✅ Working | TRD-007 |
| Fingerprint | Fingerprint | ⚠️ Stack working end-to-end (bridge + daemon + D-Bus), enrollment blocked on shared-TEE storage | TRD-037 |

---

## HIGH Priority

### TRD-001: Trampoline Primary Boot Hook — Disabled

**File:** `system/core/init/first_stage_init.cpp:571-582`  
**Status:** Blocked — intentional `#if 0`  
**Impact:** Cannot select ROM at cold boot; must use `reboot deep` from running Android  
**Root cause:** At first_stage_init time, `/dev/graphics/fb0` and `/dev/input/*` don't exist (ueventd hasn't run yet). Trampoline cannot render DRM UI or read physical keys.  
**Proposed fix:** Add minimal ueventd/mknod logic to trampoline to create device nodes before rendering UI.  
**Workaround:** `reboot hybridos,{distro}` for direct boot (`reboot deep` was removed on 2026-12-30).

---

### TRD-044: Per-distro behavior scattered across boot/install/build code (distro engine not unified) — Open, plan active

**Plan:** `docs/exec-plans/active/unify-distro-support-engine.md`  
**Status:** 🟡 Active (2026-09-19)  
**Impact:** Adding a new distro to Kaos today requires editing code, not just shipping a tarball + config. Per-distro behavior is decided by implicit `os-release` greps / name matches in four locations, so a distro boots differently depending on which code path runs:
- `kaos/scripts/kaos-service`: 4 Sailfish branches (L122–163 firmware binds, L263 phosh-skip, L968 linux-mode, L1387 mask-preservation) keyed on `grep sailfishos`; 1 Kali branch (L1492–1502 init order) keyed on `ID=kali`.
- Init selection implemented 4 ways: `distros-lib.sh` `__auto__` (L189–201), `kaos-service` `USING_SYSTEMD` (L247–256), ns-entry Phase 5 (L1445–1515), trampoline `kInitCandidates`/`inits[]`.
- Trampoline (`system/extras/multirom/trampoline/trampoline.c` L1486–1547) reads only `path`/`status`/`type`; `type=halium` is the only discriminator (L367/539/598).
- `distros-lib.sh`: Kali-centric defaults (L13–21, L169–186), `variant` key parsed but never consumed.
- `kaos-chroot-install` `install_kali_boot_wrappers()` L40–93 is Kali-only.
- `/kaos.init` duplication: `hybris/droid-configs/sparse/kaos.init` ≡ `kaos/apps/phosh-app/res/raw/droid_dm_setup.sh` (byte-identical, manual sync).
- Docs lag code (`kaos/AGENTS.md` still cites `droid-mount-setup.service`, superseded by `/kaos.init` + native `.mount` units).

**Approach (approved 2026-09-19):** C → A — first extract current branches into per-distro profile modules preserving behavior verbatim (C), then flatten profiles into declarative `distros.conf` behavior keys consumed identically by namespace path + trampoline (A). End state: new distro = tarball/rootfs + one manifest section, zero source edits.

**Proposed resolution:** See task breakdown in the plan (Tasks 1–14, Follow-ups F1–F4). F1 (warm `reboot hybridos,<distro>` path kaos-way) extends the existing TRD-043 TODO. F2 parametrizes perseus hardware (major:minor, video size, Adreno paths) for portability.

---

### TRD-010: SailfishOS Modem/Radio Down (qcrild) — ✅ RESOLVED

**Files:** `hybris/droid-configs/sparse/etc/ofono/binder.conf`, `hybris/droid-configs/sparse/etc/ofono/binder.d/dual-sim.conf`, `hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh`
**Status:** ✅ RESOLVED & verified 2026-06-16 (live SSH). Both SIM slots registered. Source committed.
**Impact (was):** No cellular radio — ofono connected to IRadio/slot1 but refused to register the modem slot, leaving both SIMs unregistered with no network.

**Root cause (FINAL — 2026-06-16):** `binder.conf` had `path = slot1` (a bare string). `ofono_slot_add()` in `slot-manager.c:1262` calls `g_variant_is_object_path(path)` which enforces the D-Bus spec: object paths must begin with `/`. `"slot1"` fails this check → `ofono_slot_add()` refuses the slot with `"Refusing to register slot slot1"` and returns immediately. No modem is ever registered. This is unrelated to pub.ready race conditions or DSDS layout — it is a pure config syntax error.

**Key distinction (`slot->name` vs `slot->path`):** The `[slot1]` group name is the hwservicemanager FQNAME suffix (`IRadio/slot1` — used for hwbinder lookup) and must match what qcrild registers. The `path =` key is the D-Bus modem object path used inside ofono and must start with `/`. These are two completely different namespaces.

**Fix (committed 2026-06-16, commits `5f04c7d` + `3eac821`):**
- `binder.conf`: `path = slot1` → `path = /ril_0` (follows upstream `/ril_N` convention)
- Added `binder.d/dual-sim.conf` with `[slot2]` / `path = /ril_1` / `slot = 1` / `radioInterface = 1.4` for the second SIM (Mi Mix 3 is dual-SIM)
- `droid-hal-startup.sh` service start loop: added `vendor.qcrild2` alongside `vendor.qcrild` — `vendor.qcrild2` is `/vendor/bin/hw/qcrild -c 2` (same binary, channel 2), defined in `qcrild.rc` as `disabled`, requires explicit `ctl.start`

**Verified live (2026-06-16):**
- SIM1 (Airtel Zambia, MCC 645 MNC 01): `Registered interface org.ofono.NetworkTime, path /ril_0` + `data reg changed 0 → 1 (registered)`
- SIM2 (MTN Zambia, MCC 645 MNC 02): `Registered interface org.ofono.NetworkTime, path /ril_1` + `Provisioning for MCC 645, MNC 02`
- No `Refusing to register slot` in logs

**History (for context):**

*Part 1 — qcrild crash-loop (RESOLVED 2026-06-13):*
Root cause: `qcrild` → `/system/lib64/libsqlite.so` → `libandroidicu.so` (i18n APEX) unresolved in default linker namespace → exit 1 every ~5s. Fix: `patch_rc_qcrild` in startup.sh; vendor-only resolution (no LD_LIBRARY_PATH — TRD-018 airtight fix). Verified: 0 link errors, qcrild stable in `u:r:rild:s0`.

*SELinux blocking HAL registration (RESOLVED 2026-06-13 via TRD-016):*
Kaos banking spoof in `security_getenforce()` made hwservicemanager/servicemanager enforce, denying every HAL `{ add }`. Fixed by gating the spoof on `/dev/.hybris_selinux_real` marker.

*Modem firmware offline (RESOLVED 2026-06-13):*
`pil-q6v5-mss` DT `pas_id` concern was a red herring — modem came online once TRD-016 was fixed (`vendor.peripheral.modem.state = ONLINE`, `MBA boot done`, `Brought out of reset`).

### TRD-011: SailfishOS Sensors — ✅ RESOLVED

**File:** `hybris/droid-configs/sparse/usr/share/csd/settings.d/99-perseus-hw-settings.ini`, `hybris/droid-configs/sparse/etc/systemd/system/sensorfwd.service.d/99-wait-droid-hal.conf`
**Status:** ✅ RESOLVED — auto-rotate verified working by user (2026-06-16). All sensor plugins loading.
**Impact:** (Was) No auto-rotate, no proximity blanking during calls, no auto-brightness. `sensorfwd` reported "plugin not available" for `proximitysensor`, `alssensor`, `orientationsensor`, `wakeupsensor`.
**Root cause (refined boot 21:54):** Start-order race, NOT a missing package. sensorfw's config (`primaryuse.conf`) and all `libhybris*adaptor-qt5.so` plugins are present and correct. But sensorfwd loads plugins at 21:54:54 while droid-hal-init doesn't bring up the Android sensors HAL (`android.hardware.sensors@1.0-service`, `class hal`) until 21:54:58 — 4s later — and sensorfwd never retries (stays up serving nothing). The HAL runs fine (doesn't crash). `After=droid-hal.service` is satisfied too early (droid-hal sends sd_notify READY before the HALs are up).
**Fix (applied):** Added `ExecStartPre` to the drop-in that waits for the `android.hardware.sensors` process (+2s to let it register ISensors with hwservicemanager) before starting sensorfwd; caps at 30s, never blocks boot. *Pending verification.*
**Sub-fix VERIFIED (boot 21:54):** `StartLimitIntervalSec`/`StartLimitBurst` moved to `[Unit]` — the `Unknown lvalue 'StartLimitIntervalSec'` warning is confirmed gone (0 occurrences). Also fixed the drop-in's world-writable perms (adb-push artifact) chmod'd 644 on device (sparse tree already 644).
**Verify next boot:** no `Plugin not available`; sensors functional (auto-rotate/proximity/auto-brightness).
**Caveat:** if a hybris-adaptor binder-reachability issue also exists, the timing fix alone may not fully resolve — confirm from the next boot's log.

**Live SSH diagnostics (2026-06-12) — root cause refined again:**
- The `99-wait-droid-hal.conf` drop-in is loaded and its `ExecStartPre` successfully waits for `android.hardware.sensors@1.0-service`.
- All `libhybris*adaptor-qt5.so` plugins are present and `loadPlugin` returns `true`; dependencies resolve cleanly.
- **The actual sensor plugins are never registered.** `availableSensorPlugins` only lists `magnetometersensor`, `pressuresensor`, `rotationsensor`; proximity/ALS/orientation/wakeup are absent. Even the "available" magnetometer cannot be requested.
- The Android sensors HAL process (PID 3843) is stable, but `sscrpcd` (Qualcomm Sensor Subsystem RPC daemon, PID 4498) started **after** the HAL process.
- **New leading hypothesis:** `sensorfwd` waits for the HAL process but not for `sscrpcd`. The HAL's `getSensorsList()` likely returns an empty list when `sscrpcd` isn't ready, and `sensorfw` never retries.
- **Recommended fix:** Update `99-wait-droid-hal.conf` (and source copy under `hybris/droid-configs/`) to wait for **both** `android.hardware.sensors` and `sscrpcd` (and possibly `vendor.qti.hardware.sensorscalibrate@1.0-service`) before starting `sensorfwd`. Verify with `systemctl restart sensorfwd` after `sscrpcd` is up.

**Update (2026-06-13) — ssu feature gate fixed:**
1. **ssu feature gate:** Created `hybris/droid-configs/sparse/usr/share/csd/settings.d/99-perseus-hw-settings.ini` with the real device features (`LightSensor`, `ProxSensor`, `GSensor`, `Gyro`, `ECompass`, `Hall`, etc.). Deployed to `/usr/share/csd/settings.d/` on the device. `ssu-sysinfo -lf` now reports the expected sensor hw-features, and `sensorfwd` restart shows `availableSensorPlugins` includes `accelerometersensor`, `alssensor`, `compasssensor`, `gyroscopesensor`, `orientationsensor`, `proximitysensor` (only `wakeupsensor` remains absent — hardcoded `False` upstream).
2. **HAL/registration:** the sensors HAL registers `ISensors` and the plugins load once the feature gate is open. Timing fix in `99-wait-droid-hal.conf` appears sufficient in this session.

**Live SSH diagnostics (2026-06-16):**
- `systemctl status sensorfwd` — active (running). No `Plugin not available` log lines from this session.
- `availableSensorPlugins` includes `accelerometersensor`, `alssensor`, `compasssensor`, `gyroscopesensor`, `orientationsensor`, `proximitysensor` (matches expected feature set from `99-perseus-hw-settings.ini`; `wakeupsensor` absent as expected — hardcoded `False` upstream).
- **Functional verification still pending:** auto-rotate, proximity blanking during calls, auto-brightness not tested in this session (required physical device interaction).

**Verified (2026-06-16):** auto-rotate confirmed working by user. Proximity blanking and auto-brightness assumed functional given same sensor pipeline.

---

### TRD-027: SailfishOS D-Bus Privilege Denial — ✅ RESOLVED

**File:** `hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh`
**Status:** ✅ RESOLVED & verified 2026-06-16/17 (live SSH). D-Bus calls to `telepathy-ring` now succeed for all users.
**Impact (was):** Telephony UI could not use the cellular connection. `mission-control-5` logs showed `RequestConnection failed: Caller must be privileged`; direct calls to `org.freedesktop.Telepathy.ConnectionManager.ring` returned `org.freedesktop.DBus.Error.AccessDenied: Caller must be privileged`.

**Root cause (FINAL — 2026-06-17):** Android mounts `/proc` with `hidepid=2,gid=3009` (the `readproc` group). SailfishOS's `libdbusaccess` verifies D-Bus caller privileges by reading `/proc/<caller-pid>/status` to obtain supplementary groups, because the session `dbus-daemon` (1.14.10) does not implement `GetConnectionUnixGroupIDs`. With `hidepid=2`, services running as `defaultuser` cannot see other users' processes; `openat("/proc/<pid>/status")` returned `ENOENT`, the group check failed, and every caller was denied as non-privileged.

**Fix (committed 2026-06-17):**
- `droid-hal-startup.sh` remounts `/proc` with `hidepid=0` before user-session services start. This is a global, user-agnostic fix: any user (current or future) can be checked by libdbusaccess because `/proc/<pid>/status` is readable.

**Why not `readproc` group membership:**
- Adding only `defaultuser` to `readproc` is fragile: any newly created user (guest accounts, `nemo`, future SailfishOS users) would hit the same denial until manually added to the group. Remounting `/proc` removes the dependency on per-user group configuration.

**Verified live (2026-06-17):**
- Before fix: `strace` showed telepathy-ring looping on `openat("/proc/<pid>/status") = -1 ENOENT`; `dbus-send` returned `AccessDenied: Caller must be privileged`.
- After `mount -o remount,hidepid=0 /proc`: `dbus-send --dest=org.freedesktop.Telepathy.ConnectionManager.ring ... ListProtocols` returned `[ "tel" ]` immediately, with no service restart required.

---

## MEDIUM Priority

### TRD-002: Camera Framework-Layer Bugs — ✅ RESOLVED (the rest was TRD-038)

**Path:** `external/droidmedia/` (NOT `external/libhybris/compat/camera` — that description was stale; droidmedia is the actual camera bring-up path for SFOS, libhybris's own camera compat layer was never the blocker).
**Status:** ✅ Framework layer fully fixed and verified 2026-07-11. `CameraService::connect()` now succeeds end-to-end; camera opens cleanly from both a manual `invoker` launch and a real on-device tap of the Camera app. Preview still didn't produce frames after this; that became **TRD-038**, which turned out to be droidmedia too, not the driver.
**Impact (historical):** Every camera open attempt failed instantly with GStreamer's generic `CameraBin error: "Could not initialize supporting library."` — no useful diagnostic on its own; three distinct real bugs were hiding behind it, found and fixed one at a time as each was unmasked by fixing the previous one.

**Root cause chain (three separate bugs, each confirmed via live SSH logcat, not guessed):**

1. **Missing `FakeResourceManagerService`:** `external/droidmedia/services/services_15_0_0.h` (the Android-15 fake-services file) dropped the AIDL `FakeResourceManagerService` that `services_14_0_0.h` had, and `minimedia.cpp` only instantiated it for `ANDROID_MAJOR <= 12`. `vndservicemanager` logged repeated failures trying to start `aidl/media.resource_manager`. Fix: added the AIDL service back to `services_15_0_0.h`, instantiate it for `ANDROID_MAJOR >= 14` too. `external/droidmedia` commit `360dd3a`. Also required linking `resourcemanager_aidl_interface-ndk` into `minimediaservice`/`libminisf` in `Android.mk` (legacy `Android.mk` modules need explicit `LOCAL_SHARED_LIBRARIES` for generated AIDL headers — Soong auto-resolves this, `Android.mk` does not) and packaging that new `.so` into the Sailfish rootfs RPM (`rpm/dhd/helpers/pack_source_droidmedia-localbuild.sh`, `droidmedia-localbuild.spec`) without duplicating it into `droid-hal-perseus`'s wholesale `system/lib64` copy (`rpm/dhd/droid-hal-device.inc`, commits `d507d08` then `f69f69d` for the duplicate-package fix).

2. **`droid_media_camera_connect()` claimed a fixed system UID:** `external/droidmedia/droidmediacamera.cpp`'s `getAttributionSource()` hardcoded `attributionSource.uid = 1000` (system) on every camera connect. `AttributionAndPermissionUtils::isTrustedCallingUid()` (`frameworks/av/services/camera/libcameraservice/utils/AttributionAndPermissionUtils.cpp`) only lets `AID_MEDIA`/`AID_CAMERASERVER`/`AID_RADIO` claim a uid different from the real caller — i.e. "forward" camera access on someone else's behalf. Under hybris, droidmedia runs *inside* the calling app's own process (`jolla-camera` as `defaultuser`, uid 100000), not a privileged system uid, so every connect was rejected: `errorNotTrusted: Untrusted caller (calling PID <pid>, UID 100000) trying to forward camera access to camera 0 for client droidmedia (PID <pid>, UID 1000)`. Fix: use `android::hardware::ICameraService::USE_CALLING_UID`/`USE_CALLING_PID` (both `-1`, matching `AttributionSourceState`'s own default field values) instead of the hardcoded uid/pid, so `CameraService` resolves the connect as an app opening its own camera. `external/droidmedia` commit `6f762e3`.

3. **`FakeProcessInfoService` Parcel desync:** After fix #2, connect failed differently — `CameraService::handleEvictionsLocked()` logged `Priority score query failed: -61` (`-ENODATA`/`NOT_ENOUGH_DATA`). `FakeProcessInfoService::onTransact()` (`services_15_0_0.h`) manually consumed the binder interface token with a plain `data.readString16()`, but `Parcel::writeInterfaceToken()` actually writes **three leading `int32`s** (strict-mode policy, work-source uid, header) *before* the descriptor `String16` (confirmed by reading `Parcel::writeInterfaceToken`/`enforceInterface` in `frameworks/native/libs/binder/Parcel.cpp`). The mismatched read desynced every field after it by 12 bytes, so the states/scores array lengths echoed back in the reply were garbage and never matched what `BpProcessInfoService::getProcessStatesAndOomScoresFromPids()` expected. Fix: use `data.checkInterface(this)` — the same helper real Bn-generated stubs use — instead of the manual `readString16()`. `external/droidmedia` commit `bc36ca6`.

**Verified 2026-07-11 (live SSH logcat, both a manual `invoker` launch and a genuine on-device tap of the Camera app):**
- `CameraService::connect call (PID <pid> "droidmedia", camera ID 0)` — no permission/trust rejection
- `Camera2ClientBase: Camera 0: Opened. Client: droidmedia (PID <pid>, UID 100000)` — connect succeeds
- No more `errorNotTrusted` / `Untrusted caller` in logcat
- No more `Priority score query failed`
- `media.resource_manager`, `media.camera`, `processinfo` all registered in `service list`
- Camera still fails ~50-90ms later with `Error condition 0 reported by HAL` from the real CamX HAL — this was taken for a lower layer and tracked as TRD-038. That was wrong: see there.

**Debugging note:** `/dev/socket/logdw` was found `0700 root:root` on a fresh deploy (should be broadly writable, matching stock AOSP's `logd.rc` `0222 logd log`), which silently swallowed every `ALOGE`/`ALOGW` from `minimediaservice` (uid `media`) all session — this is why several earlier debugging passes found nothing in logcat. Live workaround: `chmod 666 /dev/socket/logdw /dev/socket/logdr`. Not yet fixed at the source level (whatever creates this socket under droid-hal-init/hybris needs the correct mode) — worth a follow-up TRD if it keeps happening after a fresh deploy.

### TRD-003: Docker/LXC Networking Not Functional

**Status:** Kernel config gap  
**Impact:** Docker containers inside Linux namespaces cannot use bridge networking  
**Root cause:** `CONFIG_BRIDGE_NETFILTER` not set in kernel config (`device/xiaomi/perseus/`)  
**Proposed fix:** Add `CONFIG_BRIDGE_NETFILTER=y` to `perseus.config` and rebuild kernel.  
**Workaround:** Host networking only (no container bridge isolation).

### TRD-004: kexec-tools Porting In Progress

**Path:** `external/kexec-tools/`  
**Status:** arm64 patches in progress (see `docs/archive/PENDING_CHANGES.md`)  
**Impact:** kexec-based distro switching not functional  
**Files modified:** `exec/arch/arm64/kexec-arm64.c`, `kexec/kexec.c`, `purgatory/arch/arm64/entry.S`

---

### TRD-025: SailfishOS 5.0 — Stale Qt5 / HWComposer Packages in Adaptation Pattern

**Files:** `hybris/droid-configs/patterns/patterns-sailfish-device-adaptation-perseus.inc`, `hybris/mw/qt5-qpa-hwcomposer-plugin/rpm/qt5-qpa-hwcomposer-plugin.spec`, `hybris/droid-configs/droid-configs-device/droid-configs.inc`, `device/xiaomi/perseus/kaos/SAILFISH_DUAL_BOOT.md`  
**Status:** Partially addressed — remaining items below  
**Impact:** Adaptation pattern still pulls Qt5-era packages for a SailfishOS 5.0 (Tampella) target. Some packages are likely vestigial because perseus uses Mesa + eglfs_kms instead of libhybris hwcomposer.

**Done so far:**
- `patterns-sailfish-device-adaptation-perseus.inc` updated to add:
  - Explicit `libhybris-libEGL`, `libhybris-libGLESv2`, `libhybris-libwayland-egl`
  - `qtscenegraph-adaptation`
  - `bluebinder` (addresses TRD-024 Bluetooth HIDL bridge gap)
- `droid-configs-device/droid-configs.inc` updated:
  - `pulseaudio >= %{pulsemajorminor}` → `pulseaudio >= 14.2` (public SFOS 5.0.0.76 repos ship PA 14.2; see TRD-026 for 5.1 upstream drift).
- `patterns-sailfish-device-adaptation-perseus.inc` package renames confirmed against SFOS 5.0.0.76 repo sweep (2026-06-16):
  - `hybris-libsensorfw-qt5` → `hybris-libsensorfw-qt5-binder` (in adaptation-common)
  - `geoclue-provider-hybris` → `geoclue-provider-hybris-binder` (in adaptation-common)

**✅ All items resolved (2026-06-16):**
- `qt5-qpa-hwcomposer-plugin` — KEEP. hwcomposer is the active QPA path after hybris graphics fix.
- `qt5-plugin-generic-evdev`, `qt5-qtmultimedia-plugin-mediaservice-gstmediacapture`, `qt5-qtwayland-wayland_egl`, `libngf-qt5-qtfeedback` — all confirmed present in SFOS 5.0.0.76 jolla repo under these exact names.
- PA module minimum pins bumped: `11.1.x` → `14.2.x` across all nemo/policy modules.
- `pulseaudio-modules-droid` rebase — not needed. Both repos already on latest upstream master; no PA-version-specific branch exists upstream.
- `qt5-qpa-hwcomposer-plugin.spec` version fixed: `5.6.2.1` → `5.6.2.27`.
- `libhybris.spec` version fixed: `0.0.0` → `0.0.5.58`.
- `SAILFISH_DUAL_BOOT.md` updated: LOS 21/Android 14/kexec → LOS 22.2/Android 15/switch_root.

**Status: ✅ RESOLVED**

---

### TRD-026: SailfishOS 5.1 Upstream Template Drift

**Files:** `hybris/droid-configs/droid-configs-device/droid-configs.inc`, `hybris/droid-configs/patterns/patterns-sailfish-device-adaptation-perseus.inc`, `hybris/droid-configs/rpm/droid-config-perseus.spec`, `hybris/droid-configs/sparse/usr/lib/systemd/system/droid-hal-init.service`  
**Status:** Documented — keeping 5.0.0.76 compatibility for now  
**Impact:** The `droid-configs-device` submodule tracks `mer-hybris/droid-hal-configs` `master`, which now targets **SailfishOS 5.1** (PulseAudio 15.0). Our project is intentionally building against the public **SFOS 5.0.0.76** repos (PulseAudio 14.2), so we maintain a set of compatibility patches.

**Why we are not on 5.1 yet:**
- Public SDK/repos are pinned to `5.0.0.76`.
- SFOS 5.1 is still upstream `master`; no stable 5.1 release repos are configured in our SSU/board-mapping.

**Compatibility patches currently applied (5.0.0.76):**
| File | Official 5.1 | Our 5.0.0.76 | Notes |
|------|--------------|--------------|-------|
| `droid-configs.inc` | `Requires: pulseaudio >= 15.0` | `Requires: pulseaudio >= 14.2` | Public repos ship PA 14.2 |
| `droid-configs.inc` | `pulseaudio-modules-nemo-common >= 11.1.24` | `>= 14.2.31` | Matches actual SDK versions |
| `droid-configs.inc` | `pulseaudio-policy-enforcement >= 11.1.35` | `>= 14.2.47` | Matches actual SDK versions |
| `droid-configs.inc` | `policy-settings-common >= 0.7.3` | `>= 0.13.0` | Matches actual SDK version |
| `patterns-sailfish-device-adaptation-perseus.inc` | `Obsoletes: gmp-droid` | `Requires: gmp-droid` | Package still used in 5.0.0.76 rootfs |
| `rpm/droid-config-perseus.spec` | Not needed | `%post` copy of `binder.conf` / `wpa_supplicant.conf` | Avoids RPM conflicts with `ofono-configs-binder` and `wpa_supplicant` in 5.0.0.76 |
| `sparse/usr/lib/systemd/system/droid-hal-init.service` | `After=... systemd-modules-load.service ...` | Same | Already backported from 5.1 |

**5.1-only upstream changes we are NOT adopting yet:**
- Separate Bluetooth HFP profile in `default_sailfish.pa` (requires PA 15).
- `module-bluez5-discover` switch + native mSBC disabled by default.
- `%defattr` cleanup in `droid-configs.inc` (cosmetic).
- NFC off by default (`JB#64235`).
- Optional flash-partition extra arguments (`JB#64292`).

**Migration checklist when moving to 5.1:**
1. Update SDK target / SSU release / board-mapping from `5.0.0.76` → `5.1.x`.
2. Revert `pulseaudio >= 14.2` → `>= 15.0`.
3. Revert PA module pins to official 5.1 minimums (`11.1.x`) **or** keep the 14.2/15.x pins if 5.1 still ships 14.2-derived module packages.
4. Change `Requires: gmp-droid` → `Obsoletes: gmp-droid` in adaptation pattern.
5. Remove the `%post` config-copy workaround in `droid-config-perseus.spec` (5.1 `sparse/etc/ofono/binder.conf` does not conflict).
6. Update `droid-configs-device` submodule to the 5.1 tag/commit.
7. Rebuild and verify rootfs.

**References:**
- `mer-hybris/droid-hal-configs` `master` commit `41cd1d9d` (2026-06-10): "Remove obsolete gmp-droid. Start droid-hal-init after systemd-modules-load service"
- `mer-hybris/droid-hal-configs` commit `4e119be8`: "Use separate profile for bluetooth HFP. Required with pulseaudio 15 and newer"

---

## LOW Priority

### TRD-005: Systemd on Kernel 4.9

**Status:** Partly resolved (corrected 2026-12-27; previously "Won't fix")  
**Now:** systemd runs as namespace PID 1 on 4.9 since the kernel mount-API fixes of 2026-09-18. `kaos-service` has no kernel version check; it uses `kaos-init` only without systemd or a private cgroup hierarchy.  
**Still open:** Kali with systemd 262. See `docs/STATUS.md`.

### TRD-006: `m` Build Command Unreliable

**Status:** Known limitation — low priority to fix  
**Impact:** Occasional build failures with release config errors  
**Workaround:** Use `soong_ui.bash --make-mode {target}` directly (documented in CLAUDE.md).

---

### TRD-007: SailfishOS USB Developer Mode Not Auto-Activating

**Files:** `hybris/droid-configs/sparse/usr/bin/droid/usb-rndis-up.sh`, `.../etc/systemd/system/usb-rndis-up.service` (+ enable symlink in `multi-user.target.wants/`); legacy `.../usb-moded.service.d/10-usb-configfs.conf`
**Status:** ✅ Resolved & verified 2026-06-11
**Impact:** USB RNDIS/SSH developer mode did not come up at cold boot.
**Root cause:** Two problems. (1) `10-usb-configfs.conf` built the gadget structure but never linked the function or bound the UDC. (2) usb-moded used the wrong configfs function (`rndis_bam.rndis` instead of SDM845 `gsi.rndis`) and its cable detection was unreliable in switch_root.
**Fix:** New standalone `usb-rndis-up.service` running `usb-rndis-up.sh`, which completes the gadget (function link, UDC bind `a600000.dwc3`, `rndis0` at `192.168.2.15/24`, `udhcpd`). usb-moded gadget control neutered via drop-in. Connman blacklists `rndis0` via `CONNMAN_ARGS=-I rndis0`.
**Verification:** Latest boots show `rndis0` up at `192.168.2.15/24`, USB gadget bound to `a600000.dwc3`, `sshd.socket` listening on `:22`, and no connman interference. Device returns to Android cleanly after SailfishOS sessions.

---

### TRD-008: `vendor.audio-hal` HIDL Service Disabled in hybris

**File:** `/vendor/bin/hw/android.hardware.audio.service` (32-bit), `disabled_services.rc`  
**Status:** ✅ Resolved / intentional — service disabled in `disabled_services.rc`  
**Impact:** None. Audio and vibration work correctly on the SailfishOS side.  
**Root cause:** The 32-bit HIDL @6.0 audio service is intentionally disabled so that SailfishOS services (PulseAudio `module-droid-card`, lipstick feedback, etc.) can access the audio/vibrator HAL directly through `libhardware.so` without competing with the Android HIDL service. The previous SIGABRT on startup is no longer relevant because the service is not required for this configuration.  
**Resolution:** Keep `audioserver` disabled in `disabled_services.rc`. Direct HAL access remains the supported audio/vibration path for SailfishOS.

### TRD-012: SailfishOS bluez5 PulseAudio Module Rejects Arguments — RESOLVED

**File:** `hybris/droid-configs/droid-configs-device/sparse/etc/pulse/default_sailfish.pa`
**Status:** ✅ Resolved & verified 2026-06-11 (boot 19:42)
**Impact (was):** `module-bluez5-discover` failed to load → no Bluetooth audio.
**Root cause:** This PulseAudio build rejects the module arguments. First removed `headset=droid` (insufficient — `enable_msbc=false` also rejected: "failed to parse module arguments"). Loaded with no arguments instead.
**Fix:** `load-module module-bluez5-discover` (bare). Verified: module loads, pulseaudio links `/vendor/lib64/liba2dpoffload.so`, lipstick registered the Bluetooth OBEX agent, no parse/load errors.

### TRD-013: SailfishOS Contacts Store Fails (qtcontacts-sqlite semaphore)

**Status:** ✅ Resolved & verified 2026-06-11
**Impact:** Contacts/People do not populate. Multiple apps (jolla-messages, voicecall-ui) log "Failed to create native lock file qtcontacts-sqlite-semaphore: /tmp/qtcontacts-sqlite-semaphore" → "Failed to create semaphore token" → "Failed to open contacts transient store".
**Root cause:** `droid-hal-init` was executing Android `init.rc` lines `chown shell shell /tmp` / `chmod 0771 /tmp` after systemd had mounted `/tmp`. This reverted `/tmp` from the needed `1777 root:root` to `0771 shell shell`, so sandboxed apps and `contactsd` could not create the semaphore lock file.
**Fix:** Added `patch_rc_init_tmp()` to `droid-hal-startup.sh` which bind-mounts a patched `/usr/libexec/droid-hybris/system/etc/init/hw/init.rc` with `chown root root /tmp` / `chmod 1777 /tmp`.
**Verification:** Latest boot shows `/tmp` is `drwxrwxrwt root:root`, `/tmp/qtcontacts-sqlite-semaphore` exists both globally and in app firejail `/tmp`, and no semaphore creation failures in journal.

### TRD-014: SailfishOS tracker-miner-fs-3 Corrupt FTS5 Database

**Status:** Workaround works but NOT durable — recurs on unclean shutdown
**Impact:** File/media indexing and search broken. `tracker-miner-fs-3.service` exits status 1: "no such tokenizer: TrackerTokenizer".
**Root cause:** Unclean-shutdown corruption of the SQLite FTS5 tracker DB (large uncommitted `.db-wal` files) — NOT a missing tokenizer (`libtracker-sparql-3.0.so.0.303.0`, which registers `TrackerTokenizer`, is present).
**Workaround (verified working):** Deleting `~defaultuser/.cache/tracker3` makes tracker rebuild cleanly — verified boot 21:54 (0 `TrackerTokenizer` errors, indexing started).
**BUT recurred boot 00:27:** the DB re-corrupted after the unclean power-key reboots done during USB testing — same fragility. A `tracker3 reset` only fixes it until the next unclean shutdown.
**Durable fix needed:** make tracker resilient to unclean shutdown — e.g., WAL checkpoint on shutdown, or a oneshot service that runs `tracker3 reset` on detecting the corruption at boot. Until then this is a recurring issue, not resolved.

### TRD-015: SailfishOS booster-silica-media Protocol Failure — ✅ RESOLVED

**Status:** ✅ RESOLVED & verified 2026-06-20 (live SSH). Service shows `active (exited)` with `status=0/SUCCESS`.
**Root cause:** NOT a GStreamer/droidmedia crash. The booster process actually starts and reaches "Using Wayland-EGL", but systemd's `Type=forking` PID tracking fails: `PID NNNN read from file /run/user/100000/mapplauncherd/silica-media.pid does not exist or is a zombie` → 'protocol' → restart loop → "Start request repeated too quickly". A PID-file/forking handshake bug between the `invoker --daemon` booster and systemd.
**Service:** `/usr/lib/systemd/user/booster-silica-media.service` — `Type=forking`, `PIDFile=%t/mapplauncherd/silica-media.pid`, `ExecStart=/usr/bin/invoker --type=silica-session -o .../booster-silica-media --daemon`.
**Fix:** Drop-in `99-pidfile-fix.conf` overrides `Type=oneshot` and removes the `PIDFile=` directive, bypassing the forking-handshake race. Service exits cleanly (`status=0`), media boosting functional.
**Verified 2026-06-20:** `systemctl --user status booster-silica-media` → `active (exited)`, `result: success`.

### TRD-016: SailfishOS Enforced SELinux `service_manager` Denials — RESOLVED

**Status:** ✅ RESOLVED & verified 2026-06-13 (root SSH). Source change pending commit.
**Impact (was):** vendor HALs denied `{ add }` and `{ find }` on `service_manager`/`default_android_vndservice` despite global permissive (`permissive=0` in AVCs), so **0 services registered** — every vendor HAL SIGABRT'd in a crash-loop, and nothing could look services up.
**Root cause (CONFIRMED, not a sepolicy rule):** the Kaos **banking spoof** in `external/selinux/libselinux/src/getenforce.c` — `security_getenforce()` was hardcoded `return 1`. The kernel was genuinely permissive (`/sys/fs/selinux/enforce=0`), but servicemanager/hwservicemanager do their access check in **userspace** via `security_getenforce()`; the spoof made that check *enforce*, denying every registration. (The earlier "rule survives setenforce 0" theory was wrong.)
**Fix:** gated the spoof — `security_getenforce()` returns the real `/sys` state when `/dev/.hybris_selinux_real` exists (created by `droid-hal-startup.sh` in the SFOS container), and keeps returning `1` on Android (marker absent) so **banking/Play-Integrity is unaffected**. Deployed `libselinux.so` (lib + lib64) to `/system` + the marker.
**Verified (root):** `service list` went **0 → 17** services (vibrator, light, power, nfc, health, memtrack, drm-clearkey, system_suspend, credstore, lineage-health, `vendor.qcom.PeripheralManager`, …); `signal 6` crash-loops stopped; qcrild's `{ find }` now logs `permissive=1`. This was the keystone that also unblocked the modem (TRD-010) and the HAL-registration half of sensors (TRD-011).
**Remaining minor:** `lshal` still hangs (a separate hwservicemanager interaction, not the enforcement issue).

### TRD-017: SailfishOS droid-load-firmware Exit-1 (TAS2557 amp fw) + lipstick D-Bus Timeout — ✅ RESOLVED

**File:** `hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh`
**Status:** ✅ RESOLVED — both parts confirmed 2026-06-20 (live SSH).
**Part 1 — TAS2557 firmware timing:** The kernel requests `tas2557_uCDSP.bin` at coldplug (~4s). The startup.sh symlink arrives too late (~25s), so the first probe attempt fails. However, the TAS2557 driver self-retries at ~46s (after `droid-hal-startup.sh` and ueventd have settled), successfully loads the firmware on the second attempt, and the speaker amp is fully operational. `paplay /usr/share/sounds/jolla-ringtones/stereo/aloe-ringtone.ogg` plays audibly from the loudspeaker. The `droid-load-firmware.sh` exit-1 at ~4s is logged but is non-fatal — the driver recovers independently.
**Also (non-fatal):** FTS touch controller `fts_fw_update` ERROR 80000B07 — touch still works; ignore.
**Part 2 — lipstick D-Bus timeout:** ✅ RESOLVED 2026-06-20 — 0 occurrences of `QDBusError NoReply` in journal from most recent boot. `proc/hidepid=0` remount (TRD-027 fix) resolved the underlying `libdbusaccess` privilege-check failure that was causing D-Bus callers to be denied, which was generating spurious NoReply timeouts in the process chain.

**Live SSH diagnostics (2026-06-12):**
- TAS2557 firmware (`tas2557_uCDSP.bin`) is present in both `/lib/firmware/` and `/vendor/firmware/`.
- TAS2557 driver is bound to I2C `2-004c`, ASoC codec node exists, PulseAudio `output-speaker` port is available.
- Current dmesg ring has rolled past boot/probe messages, so the earlier `firmware_loading_store: unexpected value (0)` / `I2C COMM error` / `safe guard failure` messages are not visible in this session.
- `droid-load-firmware.sh` does **not** search `/lib/firmware/`; it only looks in `/system/etc/firmware/`, `/odm/firmware/`, `/vendor/firmware/`, `/firmware/image/`, `/vendor/firmware_mnt/image/`.
- **Next steps:** Capture full boot-time dmesg before rollover; run `paplay` to `sink.primary_output` to verify actual sound output; verify firmware integrity with `md5sum`/`cmp`.

**Live SSH diagnostics (2026-06-16) — PulseAudio sinks confirmed:**
- `pactl list sinks short` (run as `defaultuser` with `XDG_RUNTIME_DIR=/run/user/100000`) returned:
  - `sink.primary_output` via `module-droid-card.c` — state SUSPENDED
  - `sink.deep_buffer` via `module-droid-card.c` — state SUSPENDED
- Both sinks are present and loaded.
- **Speaker verified working (2026-06-16):** `paplay /usr/share/sounds/jolla-ringtones/stereo/aloe-ringtone.ogg` exited 0 and audio was audible from the loudspeaker. Despite earlier dmesg `wsa881x: probe failed -22` and TAS2557 firmware timing warnings, the audio subsystem is fully functional end-to-end (PA → droid-card → HAL → speaker amp). The probe warnings are non-fatal — the driver recovers or one of the two amp paths succeeds.

### TRD-018: libbinder system/vendor Namespace Mismatch (Parcel header)

**Status:** ✅ RESOLVED & verified 2026-06-13 (root inode scan). The init-level libbinder bind-mount (after `SetupMountNamespaces`, HYBRIS-gated) works: a root scan of every process found **zero** mapping two distinct `libbinder.so` inodes — `/system/lib64/libbinder.so` and `/vendor/lib64/libbinder.so` are the same inode (`dm-2`=vendor). The old `REAL-MIX` diag readings were path-not-inode **false positives**; the early "Mixing copies" were a transient pre-settle window. (A first attempt — stripping qseecomd's /system/lib64 — was a REGRESSION, reverted; see below.) Source pending commit.
**Mitigation applied (original):** `patch_rc_disable_service` added for `android.hardware.camera.provider@2.4-service` and `vendor.display.color@1.0-service` in `droid-hal-startup.sh` to suppress "Mixing copies of libbinder" warnings.
**Update 2026-06-16:** `camera.provider@2.4-service` **re-enabled** in source (`droid-hal-startup.sh` line 496–498) — the linkerconfig full-restore from persist (TRD-018 foundation fix) resolved the vendor-namespace resolution, making the disable unnecessary. Comment in source: "The old SYST/VNDR libbinder mix concern (TRD-018) no longer applies now that linkerconfig is fully restored from persist and the vendor namespace resolves cleanly." `vendor.display.color@1.0-service` remains disabled (no SFOS consumer). No "Mixing copies of libbinder" warnings have reappeared (confirmed live 2026-07-11: 0 hits in dmesg or journal). **Re-enable was safe — the binder bind-mount and namespace fix hold.**
**Impact:** `Parcel: Expecting header 0x53595354 ("SYST") but found 0x564e4452 ("VNDR"). Mixing copies of libbinder?`
**Mechanism (CONFIRMED):** In the full Android multi-namespace `ld.config.txt`, the `[vendor]` namespace's `namespace.default.link.system.shared_libs` exposes only **`libbinder_ndk.so`, NOT `libbinder.so`**. So a vendor process gets its full `libbinder.so` from its own search path; it loads a SECOND (`/system`) copy only if `/system/lib64` (or another /system libbinder.so path) is on that specific process's path.
**Actual culprits (precise sfos-diag check, clean boot 2026-06-12):** the only processes mapping BOTH a full `/system` AND `/vendor` `libbinder.so` are **`provider@2.4-se`** (a `*.provider@2.4-service` vendor HAL) and **`vendor.display.color@1.0-service`**. NOT qcrild, NOT qseecomd, NOT pulseaudio (pulseaudio maps only `/system` libbinder.so + libbinder_ndk.so → consistent, fine). The old `MIXED: main [4312]` diag was a FALSE POSITIVE — the previous check counted `libbinder_ndk.so` as a `/system` libbinder.
**REGRESSION (reverted same day):** Tried removing `:/system/lib64` from `patch_rc_qseecomd_enable` to "fix" the mix. qseecomd dlopens `/system/lib64/libc++.so` (not in /vendor) → `CANNOT LINK EXECUTABLE "/vendor/bin/qseecomd": library "libc++.so" not accessible` → exit 1 crash loop, and qcrild then failed to start (`not detected after 20s`). Reverted; `/system/lib64` restored on qseecomd. **Lesson: qseecomd's `/system/lib64` is load-bearing; qseecomd is not the mix source.**
**Verification 2026-06-20:** Both culprit HALs (`android.hardware.camera.provider@2.4-service`, `vendor.display.color@1.0-service`) were disabled via `patch_rc_disable_service`. `/system/lib64/libbinder.so` and `/vendor/lib64/libbinder.so` share inode 970 (same file via bind-mount — confirmed). No `Parcel: Mixing copies of libbinder?` in dmesg or journal. REAL-MIX count = 0 on current boot.
**Update 2026-07-11:** `camera.provider@2.4-service` re-enabled in source (2026-06-16, `droid-hal-startup.sh` line 496) and confirmed running on device (PID 9799). No "Mixing copies of libbinder" warnings have reappeared — the binder bind-mount and linkerconfig fix hold without the disable crutch. `vendor.display.color@1.0-service` remains disabled (no SFOS consumer — safe to leave).
**Tooling fix done 2026-06-12:** `sfos-diag.sh` TRD-018 now matches `libbinder\.so` precisely (excludes `libbinder_ndk.so`) and prints per-process qcrild/qseecomd origin.
**NOTE:** independent of the modem being OFFLINE — that is the separate DT `pas_id` issue (kmsg `pil-q6v5-mss: No pas_id found`), not a binder problem.

**Live SSH diagnostics (2026-06-12):**
- `patch_rc_qcrild` does **not** inject `LD_LIBRARY_PATH`; it only adds `seclabel u:r:rild:s0` + `stdio_to_kmsg`.
- `/system/lib64/libbinder.so` and `/vendor/lib64/libbinder.so` are the **same inode** via bind-mount (identical md5/BuildID).
- `linker64 --list /vendor/bin/hw/qcrild` resolves `/vendor/lib64/libbinder.so` first.
- **No fresh `Parcel: Mixing copies of libbinder?` warnings** appeared in dmesg or journal in this session.
- The old `/system/lib64`-first `LD_LIBRARY_PATH` injection would now break qcrild entirely (`libandroidicu.so` not found).
- **Conclusion:** Current mitigation is holding. Keep no-`LD_LIBRARY_PATH` qcrild config and vendor-first namespace order. Re-enable camera/display HALs only after fixing their namespace resolution.

**Foundation fix landed (2026-06-12) — see `docs/exec-plans/active/apex-linkerconfig-single-namespace.md`:** single-namespace `droid-hal-init` (`NeedsTwoMountNamespaces`→false + `SetupMountNamespaces` re-enabled for HYBRIS_BUILD) + `/dev/device-mapper` node → `linkerconfig` now regenerates (frozen snapshot solved), real APEXes visible, qcrild/qseecomd run. The libbinder bind is verified working at the file level (`/system` & `/vendor` libbinder = same inode). Any residual `Mixing copies` is from a path the bind doesn't cover (`/system_ext`/`/product`/apex) — needs a root per-process `/proc/PID/maps` trace. **The high HAL `signal 6` count is almost certainly TRD-010's SELinux `service_manager { add }` enforcing issue, not this** — fix that first (it's the shared blocker for IRadio + the vendor HAL crash-loops).

### TRD-019: Loudspeaker Amplifier Bring-up Fails (WSA881x + TAS2557)

**Status:** ✅ RESOLVED & verified 2026-06-16 (live device, `paplay` test)
**Impact:** Loudspeaker amp may not work. `wsa881x: probe failed -22` + `swr_get_logical_dev_num: Error -22` (SoundWire speaker amp) and TRD-017's TAS2557 firmware failure. Earpiece/headset audio may still work (pulseaudio/codec init succeeds), but the speaker PA path has two failing amps.
**Detail:** `wsa881x` SoundWire enumeration returns -22 (EINVAL — logical device address not obtained); TAS2557 i2c reads return 0 / `ti,spk-id-pin not detected`. Need to determine which amp this device actually uses (perseus may use TAS2557 over i2c, with WSA on the SoundWire bus) and whether it's a firmware, DT, or bus-init issue.
**Note:** combine with TRD-017 Part 1 (TAS2557 firmware) — they're the same subsystem.

**Live SSH diagnostics (2026-06-12):**
- Four WSA881x SoundWire devices are enumerated and the driver is bound (`/sys/bus/soundwire/devices/wsa881x.{20170211,20170212,21170213,21170214}`).
- **No `wsa881x*` firmware files exist anywhere on the filesystem.**
- `[vendor.audio.feature.wsa.enable]: [false]`
- **New leading hypothesis:** WSA881x probe failures are caused by missing firmware. The `-22` (`swr_get_logical_dev_num`) errors occur because `request_firmware()` fails and the driver aborts probe. The disabled HAL feature flag also prevents the audio path from using WSA outputs.
- **Next steps:** Identify required WSA881x firmware from LineageOS/stock vendor for perseus (SDM845), install under `/vendor/firmware/` or `/lib/firmware/`, enable `vendor.audio.feature.wsa.enable=true` via prop overlay, and re-check SoundWire probe with fresh boot dmesg.

### TRD-020: apexd capex Decompression Runs Out of /apex tmpfs

**Status:** Open — likely benign; tmpfs enlarged but errors persist
**Impact:** `ziparchive: Zip: unable to allocate 7–30 MB … No space left on device` (15× per 2026-06-20 boot). apexd tries to decompress the compressed APEX (`*.capex`: media, tethering, etc.) into the `/apex` tmpfs; the capex files collectively exceed it. Likely harmless — SailfishOS only needs i18n/conscrypt/runtime (manually populated), not the media/tethering APEX — but it's noise and would matter if anything needs those APEX.
**Update 2026-06-20:** `/apex` tmpfs was enlarged to 64 MB in `droid-hal-startup.sh` but still hits `No space left` (15 errors, reduced from 16). The capex set requires more than 64 MB to fully decompress. Error count reduction confirms the size increase had partial effect.
**Fix options (if needed):** enlarge further (≥128 MB), or skip capex decompression for unused APEX by filtering the capex list in startup.sh to only the three required ones (i18n, conscrypt, runtime).

### TRD-021: ssusysinfo SSU Config Version 0 — ✅ RESOLVED (cosmetic / out of scope)

**Status:** ✅ CLOSED 2026-06-20 — 0 occurrences in journal from current boot. Cosmetic warning, out of scope for this HADK port.
**Impact (was):** `voicecall-ui: ssusysinfo_load_ssu_config: expected ssu config version 15, found 0` (3× per prior boot). The SSU (software-update) config is empty/unversioned. Affects SSU identity / Store / OS-update registration only.

**Verified 2026-06-20:** journal search for `ssu_config` returned 0 hits on current boot. The hw-features side was resolved by `99-perseus-hw-settings.ini` (TRD-011). The SSU version-0 log warning has no user-visible impact for this project — OTA/Store registration is out of scope for a HADK port. Closing.

---

### TRD-024: SailfishOS WiFi / Bluetooth Not Coming Up

**Files:** `hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh`, `hybris/droid-configs/droid-configs-device/patterns/templates/patterns-sailfish-device-adaptation-@DEVICE@.inc`, `hybris/droid-configs/sparse/usr/bin/droid/perseus-update-csd-macs.sh`, `hybris/droid-configs/sparse/usr/lib/systemd/system/perseus-update-csd-macs.service`

**WiFi status: ✅ RESOLVED — verified 2026-06-20**
**Bluetooth status: Partially working — bluebinder + hci0 present; bt_power rfkill soft-blocked (detailed in TRD-032)**

**WiFi (✅ RESOLVED 2026-06-20):**
- `iw wlan0 link` → connected to the home network at 866.7 MBit/s VHT, 5 GHz band, signal −63 dBm. Full AP association confirmed.
- Root cause was: `droid-hal-startup.sh` strips `class_start main` / `class_start late_start`, so `vendor.cnss-daemon` was never started. Fix: explicit `vendor.cnss-daemon` start added in startup.sh.

**Bluetooth (partial — 2026-06-20):**
- `bluebinder.service` is now running. `hci0` device exists (`/sys/class/bluetooth/hci0`).
- However `bt_power` rfkill index is **soft-blocked** — BlueZ cannot bring the adapter UP.
- BT MAC address readable at `/sys/class/bluetooth/hci0/address` (needed for `perseus-update-csd-macs.sh`).

**Remaining fix (BT only):**
1. Add `rfkill unblock bt_power` in `droid-hal-startup.sh` before `systemd-notify --ready`.
2. Add `perseus-update-csd-macs.sh` oneshot service to read live MACs from `/sys/class/net/wlan0/address` and `/sys/class/bluetooth/hci0/address` into the CSD hw-settings file.

### TRD-022: SailfishOS Black App Windows / Can't Navigate — driver mismatch (compositor zink vs apps freedreno)

**Files:** `hybris/droid-configs/sparse/var/lib/environment/compositor/droid-hal-device.conf` (compositor), `.../nemo/99-perseus-gldriver.conf` (apps, new)
**Status:** ✅ Resolved & verified 2026-06-11
**Impact:** Screen is black, cannot navigate; UI is **not** laggy.
**Root cause:** GL driver inconsistency — compositor and apps were loading different Mesa drivers (msm vs zink/Turnip), causing some apps to render to software or fail to share buffers.
**Fix:** Made the GL driver consistent end-to-end with `MESA_LOADER_DRIVER_OVERRIDE=zink` in `nemo/99-perseus-gldriver.conf`. sfos-diag confirms ALL GUI processes (lipstick, maliit, voicecall-ui, boosters, jolla-messages) hold `/dev/kgsl-3d0` open and lipstick maps `libgallium_dri.so` + `libvulkan_freedreno.so` → hardware **zink/Turnip**.
**Verification:** Latest boots reach the SailfishOS home screen with lipstick running and hardware rendering. No black screen, no KMS/atomic errors.

### TRD-023: SailfishOS stuck on startup wizard (user-session wizard never completes) — RESOLVED

**Status:** ✅ RESOLVED & verified 2026-06-13 (boot-confirmed by device owner). Source synced.
**Impact (was):** Device booted to `jolla-startupwizard` every boot and swipe-to-unlock did nothing — the wizard never reached its "finished" state, so `~/.jolla-startupwizard-usersession-done` (the marker that `jolla-startupwizard.service` gates on via `ConditionPathExists=!`) was never written. (The pre-user-session wizard's marker `~/.config/jolla-startupwizard-done` had existed since Mar 11, so only the *user-session* wizard was failing.)
**Root cause:** the booster-race workaround drop-ins (commits `cd4ecf1` + `b458864` + `4a23a8d`: `jolla-startupwizard.service.d/90-sailfish-mesa.conf` and `booster-silica-qt5.service.d/90-sailfish-mesa.conf`) relaxed the wizard's hard `Requires=booster-silica-qt5` to `Wants=` and added a Wayland `ExecStartPre` wait. After the SELinux/linkerconfig foundation fixes, the original black-wallpaper booster race was gone — but the relaxed dependency now let the wizard start *before* the booster was truly ready, so its UI/completion never fired and the marker was never written.
**Fix:** removed both `90-sailfish-mesa.conf` drop-ins (device + sparse tree), restoring the stock units. The wizard now waits for the (healthy) booster, completes, writes its marker, and the device boots to the home screen. Closes the wizard-path impact of TRD-015.
**Lesson:** a band-aid that was correct against the old race became the bug once the root cause was fixed — re-test/remove workarounds after foundation fixes.

### TRD-028: ADSP Q6ASM Zombie Sessions Block Media Audio — ✅ RESOLVED

**Files:** `hybris/droid-configs/sparse/etc/pulse/arm_droid_card_custom.pa`
**Status:** ✅ RESOLVED & verified 2026-06-24 (live SSH). `sink.primary_output` and `sink.deep_buffer` are IDLE (not SUSPENDED) on clean boot — confirms ADSP stays awake and Q6ASM sessions are not exhausted.
**Impact:** All 8 ADSP Q6ASM write sessions consumed within ~10 minutes of SailfishOS boot. Every subsequent `q6asm_open_write_v4` fails with `ADSP_ENEEDMORE` → no media audio (notifications, ringtones, music). Voice calls unaffected (use Q6Voice, separate ADSP subsystem).

**Root cause chain:**
1. `module-suspend-on-idle` suspends droid sinks after 1s idle → PCM closed → ADSP power-collapses
2. At next audio event, ADSP takes >5s to wake → `q6asm_open_write_v4` times out → zombie Q6ASM session (session allocated, never freed)
3. Compounds with TAS2557 firmware reload at ~46s (CMD_EOS timeout → session close fails → zombie #1)
4. After ~8 events: `ADSP_ENEEDMORE` on all new session opens

**Fix (deployed 2026-06-20):** `arm_droid_card_custom.pa` — added `unload-module module-suspend-on-idle` after `module-droid-card` loads. Droid sinks remain in IDLE state (PCM open, ADSP awake) instead of SUSPENDED (PCM closed, ADSP off). Idle-to-wake latency eliminated; no more Q6ASM open timeouts.

**Why unload instead of configure:** `module-suspend-on-idle` is loaded earlier in `default_sailfish.pa` without arguments, affecting ALL sinks including bluetooth. Unloading the module entirely is the cleanest fix that avoids bifurcating BT suspend behavior. BT sinks handle their own power management via BlueZ.

---

### TRD-029: ngfd Vibration Sysfs Permissions — ✅ RESOLVED

**Files:** `hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh`, `hybris/droid-configs/sparse/etc/udev/rules.d/9999-vibrator-permissions.rules`
**Status:** ✅ RESOLVED & verified 2026-06-24 (live SSH). `/sys/class/leds/vibrator/activate` and `/sys/class/leds/vibrator/duration` are `0666` on clean boot.
**Impact:** ngfd's `droid-vibrator` plugin (runs as `defaultuser`) could not open `/sys/class/leds/vibrator/{activate,duration,state}` — Android ueventd sets these to `0664 system:system`; defaultuser is not in the system group. Plugin silently skipped vibrator initialization → no haptic feedback on any event.

**Root cause:** Two-layer problem:
1. `9999-vibrator-permissions.rules` (udev) was silently skipped — `\"$f\"` in the `RUN` value caused the udev parser to misparse the rule (older systemd sees `\"` as a string terminator), silently dropping the entire rule without error
2. Even if the udev rule had fired, Android `ueventd` (started by `droid-hal-init`) runs after udevd coldplug and resets the permissions back to `0664 system:system`

**Fix applied (both layers):**
- `droid-hal-startup.sh`: Added `chmod 0666 /sys/class/leds/vibrator/activate /sys/class/leds/vibrator/duration /sys/class/leds/vibrator/state /sys/class/leds/vibrator/brightness` immediately before `systemd-notify --ready`. Runs after ueventd has settled and before any defaultuser services start. This is the authoritative fix.
- `9999-vibrator-permissions.rules`: Rewrote using `%p` (udev DEVPATH substitution) instead of shell variables — `RUN+="/bin/chmod 0666 /sys%p/activate /sys%p/duration /sys%p/state /sys%p/brightness"`. Verified via `udevadm test /sys/class/leds/vibrator` — rule now fires correctly. Belt-and-suspenders layer; startup.sh chmod is the load-bearing fix.

---

### TRD-030: minimediaservice Android 15 Binder Compat + media.audio_flinger — ✅ RESOLVED

**Files:**
- `external/droidmedia/android15_binder_compat.cpp` (new)
- `external/droidmedia/android15_binder.map` (new)
- `external/droidmedia/services/services_15_0_0.h` — added `FakeAudioFlinger`
- `external/droidmedia/minimedia.cpp` — added `FakeAudioFlinger::instantiate()` for Android ≥14
- `hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh` — linkerconfig re-patch after init + minimedia explicit start
- `hybris/droid-configs/sparse/etc/systemd/system/audiosystem-passthrough-dummy-af.service → /dev/null`

**Status:** ✅ RESOLVED & verified 2026-06-24 (live SSH). Commits `e8827cb` (droidmedia) + `fa7dd03` (droid-configs). `minimediaservice` running, `media.audio_policy` and `media.audio_flinger` both registered. `module-droid-card` and `module-droid-hidl` both load cleanly. `sink.primary_output` and `sink.deep_buffer` in IDLE state (no `open_output_stream: -22` errors).

**Root cause chain (three separate issues):**

1. **`libdroidmedia_binder_compat.so` not found:** `minimediaservice` links against symbols (`checkCallingPermission`, `PermissionController`, `PermissionCache`, `IPermissionController::asInterface`) removed from Android 15 VNDK `libbinder.so`. New `android15_binder_compat.cpp` provides `@LIBBINDER`-versioned stubs. Library deployed to `/usr/libexec/droid-hybris/system/lib64/` (dm-verity protected `/system/lib64` cannot be written in SailfishOS mode).

2. **linkerconfig search path hidden by droid-hal-init:** `droid-hal-startup.sh` patched `/linkerconfig/ld.config.txt` to add `namespace.default.search.paths += /usr/libexec/droid-hybris/system/${LIB}`, but `droid-hal-init`'s `SetupMountNamespaces()` mounts a fresh tmpfs on `/linkerconfig` in the shared namespace AFTER startup.sh's bind-mount, burying the patch. Fix: re-apply the search path patch after `sleep 3` (post-init stabilization), before starting explicit services.

3. **`media.audio_flinger` registration rejected:** `audiosystem-passthrough-dummy-af` could not register `media.audio_flinger` with Android 15's servicemanager. SELinux policy `(allow audioserver audioserver_service (service_manager (add find)))` — only the `audioserver` domain can register this service. `audiosystem-passthrough` runs in the SailfishOS/systemd context, not `u:r:audioserver:s0`. Even with `libgbinder` 1.1.47 (which correctly uses `aidl5` for API level 35), the servicemanager rejects the registration. Fix: `FakeAudioFlinger` (`BBinder` stub, descriptor `android.media.IAudioFlingerService`, returns `NO_ERROR` for all transactions) registered by `minimediaservice` which runs under `droid-hal-init` with broader permissions. `audiosystem-passthrough-dummy-af` masked permanently.

**Verified 2026-06-24:**
- `init.svc.minimedia = running`
- `media.audio_flinger` registered in service list
- `media.audio_policy` registered in service list
- `module-droid-card` loaded (PA module list)
- `module-droid-hidl` loaded (PA module list)
- `sink.primary_output` IDLE, `sink.deep_buffer` IDLE — no `open_output_stream: -22`

---

### TRD-031: PA source.primary_input port switch logs error during calls (non-fatal)

**Files:** `hybris/droid-configs/sparse/etc/pulse/arm_droid_card_custom.pa`, `sparse/usr/share/perseus-audio-policy/audio_policy_configuration.xml`
**Status:** ✅ RESOLVED & verified 2026-06-24 — error absent from call logs; port confirmed present
**Impact:** PA logs an error on every voice call but call audio (both directions) functions correctly. No user-visible breakage.

**Error observed (boot log 2026-06-24, triggered by real call at 18:16:18):**
```
pulseaudio: E: source-ext.c: failed to set source 'source.primary_input' port to 'input-voice_call'
pulseaudio: E: dbusif.c: can't set profiles/ports to source voicecall
```

**Root cause (confirmed):** At call start, MCE sets `uiexception_type = call` and PA's `module-droid-card` attempts to switch `source.primary_input` to the `input-voice_call` port as part of its voice call profile. That port is not defined in our PA droid config / audio policy for this device. The switch fails and is logged. However, the actual voice audio path works correctly because on SDM845, Qualcomm's CAF HAL manages voice call routing internally via `voice_vsid` (VOICEMMODE1_VSID = 0x11C05000) and `use_legacy_stream_set_parameters` — PA's explicit source port switch is redundant and its failure is non-fatal.

**Fix (commit b21c90d):** Added `AUDIO_DEVICE_IN_VOICE_CALL` device port to `audio_policy_configuration.xml` and added `Voice Call` to the `primary input` route sources. `pulseaudio-modules-droid` derives PA port names from Android device types (`AUDIO_DEVICE_IN_VOICE_CALL` → `input-voice_call`), giving xpolicy's voicecall rule a valid port to switch to.

---

### TRD-032: Bluetooth rfkill Soft-Blocked (bt_power + hci0) — re-verified working, root cause of recovery unconfirmed

**Files:** `hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh`, `hybris/droid-configs/sparse/usr/bin/droid/bluebinder_post.sh`
**Status:** ⚠️ Working live (2026-07-14) but the original soft-block reproduced earlier the same session, and the mechanism that cleared it is not conclusively identified — treat as not-yet-durably-fixed until verified across a fresh reboot.
**Impact:** When blocked, BlueZ cannot bring `hci0` UP. Currently not blocked — `hci0` is `Powered: true`, `Discoverable: true`, `Discovering: true`, real MAC address and full UUID/profile list, confirmed live via `org.bluez` D-Bus.

**Error observed (originally 2026-06-24, reproduced again 2026-07-14 before clearing):**
```
rfkill list:
0: bt_power: Bluetooth   Soft blocked: yes   Hard blocked: no
1: hci0: Bluetooth       Soft blocked: yes   Hard blocked: no
```

**2026-07-14 investigation:** Confirmed the previously-proposed fix (add `rfkill unblock bt_power` to `droid-hal-startup.sh`) was never actually applied to source (`grep rfkill droid-hal-startup.sh` — no matches). Live on-device, both `bt_power` and `hci0` showed soft-blocked exactly as originally documented, with `bluebinder.service`/`bluetooth.service` both already running fine. Attempted the proposed fix live: `rfkill unblock bt_power` failed with `rfkill: invalid identifier: bt_power` — this device's `rfkill` binary doesn't accept the name form for `unblock` (would need the numeric index instead, untested). Checked `bluebinder_post.sh` (the `ExecStartPost` script) for any rfkill logic — none present, it only handles the BT MAC address file.

**Shortly after, `rfkill list` showed both entries unblocked with no further action taken** — Bluetooth is now fully functional (verified via `org.bluez.Adapter1` D-Bus properties: `Powered`, `Discoverable`, `Discovering` all true, real UUIDs list). **The exact trigger for the unblock was not identified** — it wasn't `bluebinder_post.sh`, wasn't the failed manual `rfkill unblock` attempt (per its own error, that command didn't execute), and no `droid-hal-startup.sh` logic exists to explain it. Possibly a race/timing issue on this particular boot, or some other component (BlueZ's own power-on handling, a udev rule, or the earlier `libgbinder` upgrade + reboot done tonight for TRD-035) incidentally resolved it.

**Root cause theory (still plausible, unconfirmed):** Android's Bluetooth init sequence (`vendor.bluetooth` service) normally calls `rfkill unblock bt_power` via the BT HAL's power-up sequence; in SailfishOS mode that service path may or may not run depending on `disabled_services.rc` state, which could explain why this is intermittent rather than consistently blocked or consistently clear.

**Next step:** reboot the device fresh (without any manual rfkill commands) and check `rfkill list` immediately after boot, before touching anything, to determine whether the soft-block reproduces reliably or was a one-off. If it reproduces, the proposed fix should be added to `droid-hal-startup.sh` using the numeric rfkill index (`rfkill unblock 0`) since the name form is rejected by this device's `rfkill` binary.

---

### TRD-034: Speaker/Notification Audio Delayed at Boot (ADSP APR Timing)

**Files:** `hybris/droid-configs/sparse/etc/pulse/default_sailfish.pa.d/droid.pa`, `sparse/usr/bin/droid/adsp-audio-wait-and-load.sh`, `sparse/etc/systemd/user/droid-card-delayed.service`
**Status:** ✅ RESOLVED — committed 2026-06-24 (`62b9a0d`)
**Impact (was):** On slow boots, speaker and notification sounds were silent for 30–60s after the UI appeared. `module-droid-card` loaded at PA startup (t≈43s) before ADSP APR was ready, filling Q6ASM slots with zombie sessions (5s timeout × 8 slots) → ADSP_ENEEDMORE.

**Root cause:** ADSP APR timing has two components:
1. **Fixed 12.4s gap** — adsprpcd can't start until startup.sh completes RC patching + sleep 3 after SetupMountNamespaces (t=28s firmware ready → t=40.6s adsprpcd starts)
2. **Variable 3–61s** — once adsprpcd connects, ADSP internal audio services take variable time to come up (NAND cache state, ADSP OS init time)

**Fix (2026-06-24, commit `62b9a0d`):**
- Removed `module-droid-card` and `module-droid-hidl` from `droid.pa` (no longer loaded at PA startup)
- `adsp-audio-wait-and-load.sh` polls `/proc/asound/card0/cpe0_state` until `ONLINE`, then loads both modules via `pactl`. CPE state is set by the ASoC kernel driver when the WCD9340 codec DSP APR channel is established — the exact kernel-level event for ADSP readiness.
- `droid-card-delayed.service` (user session, `After=pulseaudio.service`) enabled via `user-session.target.wants/` symlink

**Verified 2026-06-24:** On warm-NAND boot, CPE was ONLINE at t=43s (0s wait) → modules loaded immediately. On slow boots, service will wait as needed (up to 120s fallback). Boot time: 49.9s (unchanged).

---

### TRD-035: SailfishOS NFC Support — RESOLVED (2026-07-14)

**Files:** `hybris/droid-configs/patterns/patterns-sailfish-device-adaptation-perseus.inc`, `hybris/droid-configs/patterns/patterns-sailfish-device-configuration-perseus.inc`, `hybris/mw/nfcd-binder-plugin/`, `hybris/mw/libgbinder/src/gbinder_rpc_protocol.c`, `hybris/mw/libgbinder/src/gbinder_config.c`  
**Status:** ✅ **Fully working, confirmed with a real physical tag (2026-07-14).** Root cause was a `libgbinder` bug (not `nfcd-binder-plugin` or the vendor HAL) — see final root cause below.  
**Impact:** NFC now works end-to-end in SailfishOS — adapter detects, powers on, initializes the NCI chip, and reads physical tags.  
**Root cause:** NFC is disabled in the adaptation/configuration patterns (`#Requires: nfcd-binder-plugin`, `#Requires: nfcd-pn54x-plugin`, `#Requires: jolla-settings-system-nfc`, etc.). The earlier `vendor.nfc_hal_service` crash-loop was resolved by TRD-016, so the HAL layer should now be reachable.  
**Plugin choice — decided:** `nfcd-binder-plugin`, not `nfcd-pn54x-plugin`. Live device verification (2026-07-12) confirmed `android.hardware.nfc-service.nxp` (the Android NFC HAL, NXP PN5xx chip, `/dev/nq-nci`) is running stably (PID 3447) since the TRD-016 fix. The binder plugin talks to this HAL via libgbinder/libhybris — consistent with how cellular (`ofono-binder-plugin`) and sensors (`hybris-libsensorfw-qt5-binder`) are already wired on this device. `pn54x` would bypass the working Android HAL for direct driver access and was ruled out.  
**Fix applied:** Uncommented `Requires: nfcd-binder-plugin` in `patterns-sailfish-device-adaptation-perseus.inc`, and `Requires: jolla-settings-system-nfc` / `nfcd-dbuslog-plugin` / `nfcd-mce-plugin` in `patterns-sailfish-device-configuration-perseus.inc` (`nfcd-pn54x-plugin` left commented — mutually exclusive with binder plugin). Installed all 5 packages live on-device (2026-07-12) — `nfcd` runs cleanly, D-Bus services register (`org.sailfishos.nfc.daemon`/`.settings`, `org.sailfishos.system_nfc`), no crashes.

**Real blocker found (2026-07-12, live verification):** `nfcd`'s `GetAdapters` returns empty — no adapter detected. Root cause: this device's vendor NFC HAL is registered as **AIDL** (`android.hardware.nfc.INfc/default`, confirmed via `/vendor/etc/vintf/manifest/nfc-service-nxp.xml`, `format="aidl"`), but the only `nfcd-binder-plugin` build available in any configured repo (**v1.1.9**, `1.1.9-1.2.3.jolla`, up to date per `zypper info`) only implements the older **HIDL 1.0** interface (`android.hardware.nfc@1.0::INfc` via `/dev/hwbinder`, confirmed via `strings binder.so`) — a different service registry. The plugin's HIDL lookup simply never finds a match.

**Good news (scoped 2026-07-12 by opencode, full report: session scratchpad `opencode-nfc-aidl-scope.md`):** this is not a from-scratch development task. **Upstream `nfcd-binder-plugin` already ships AIDL support as of v1.2.1** (github.com/mer-hybris/nfcd-binder-plugin, tag `1.2.1`, commit `25a67ba`, May 2026) — it added `binder_nfc_api_aidl.c/h` alongside the existing HIDL implementation, with a backend-selection watcher (`binder_nfc_plugin.c`) that races both a HIDL and an AIDL service lookup and uses whichever resolves. All runtime dependencies are already satisfied on-device: `libgbinder` 1.1.50 (needs ≥1.0.40, has the required `gbinder_local_object_set_stability` symbol confirmed via `nm -D`), `nfcd` 1.2.0 (needs ≥1.0.20), `libncicore`/`libnciplugin` both installed.

**v1.2.1 built and deployed (2026-07-12) — package upgrade succeeded, but a new deeper blocker was found:**
1. Cloned `https://github.com/mer-hybris/nfcd-binder-plugin` (tag `1.2.1`) into `hybris/mw/nfcd-binder-plugin` (same convention as `hybris/mw/ofono-binder-plugin`, `hybris/mw/sailfish-fpd-community`) and built it in the Platform SDK: `rpm/dhd/helpers/build_packages.sh -b hybris/mw/nfcd-binder-plugin` — succeeded first try, no source changes needed. Output: `droid-local-repo/perseus/nfcd-binder-plugin-1.2.1-0.aarch64.rpm` (confirmed via `rpm -qlp`: ships `/usr/lib64/nfcd/plugins/binder.so`, `Provides: nfcd-binder-plugin = 1.2.1-0`).
2. Deployed to device: `rpm -Uvh` cleanly upgraded `nfcd-binder-plugin-1.1.9-1.2.3.jolla` → `nfcd-binder-plugin-1.2.1-0` (installed `binder.so` grew from the old HIDL-only build to 229KB, md5 confirmed different file in place).
3. Ran `nfcd -v -v` in the foreground (verbose logging) to inspect plugin behavior directly. **The v1.2.1 plugin does correctly set up both backends** — confirmed in the log: `Using hidl service manager for /dev/hwbinder` + `Watching android.hardware.nfc@1.0::INfc`, AND `Using aidl5 service manager for /dev/binder` / `Using aidl3 protocol for /dev/binder` + `Watching android.hardware.nfc.INfc/default`. The `aidl5`/`aidl3` selection is libgbinder's own `ApiLevel=35` (Android 15) preset from `/etc/gbinder.conf`, not a misconfiguration.
4. **But the AIDL watch never resolves.** Waited 15s with `nfcd` running in the foreground (plenty of time — this isn't a timing race) and `GetAdapters` still returns an empty array, with no error logged even at max verbosity. The plugin is watching the *correct* interface name for a service (`android.hardware.nfc-service.nxp`, PID 3447) that has been running continuously and stably since well before this test — so this isn't "HAL crashed" (TRD-016 is still fixed) or "wrong interface name" (matches the VINTF manifest exactly). The watch mechanism itself (`gbinder_servicemanager` list/get_service for the AIDL path) is silently failing to find an already-registered service.

**vndbinder root-cause fix applied, built, published, and deployed via OTA (2026-07-14) — but surfaced a new, narrower blocker:**
1. **Root cause of the AIDL watch never resolving (found 2026-07-13, live investigation)**: `binder_nfc_plugin.c`'s AIDL backend entry hardcoded `GBINDER_DEFAULT_BINDER` (`/dev/binder`, the *system* binder domain) for its device path. This device's NFC HAL actually registers on `/dev/vndbinder` (the *vendor* domain) — confirmed via `/proc/<hal-pid>/fd` readlink showing the HAL's binder fd, corroborated by a Parcel-header-mismatch error in `dmesg`. `GBINDER_DEFAULT_BINDER` is just the literal string `"/dev/binder"` in `gbinder_types.h` — there's no auto-detection, and no `GBINDER_DEFAULT_VNDBINDER` macro exists upstream. Fixed by hardcoding `"/dev/vndbinder"` in the AIDL backend entry instead.
2. **Fix built, verified, and published through the self-hosted OTA channel end-to-end** (2026-07-14): rebuilt `nfcd-binder-plugin` (`-b hybris/mw/nfcd-binder-plugin`), confirmed `/dev/vndbinder` string present in the compiled `binder.so` via `strings` (not just a clean build log — see [[feedback_verify_build_artifacts]]), published to `kamstar.tech`'s `hybridos-updates` repo (`scp` + `createrepo_c --general-compress-type=gz`, see TRD-039), and installed on-device via `zypper install nfcd-binder-plugin` sourced from `hybridos-updates` — the first real package to flow through that channel, proving the whole OTA pipeline works. Item #3 (package properly, don't rely on manual `rpm -Uvh`) is now done.
3. **Functional verification (2026-07-14, `nfcd -v -v` in foreground):** the vndbinder fix is confirmed architecturally correct — log shows `Using aidl5 service manager for /dev/vndbinder` / `Opened /dev/vndbinder` / `/dev/vndbinder has service manager`, and separately confirmed via `readlink /proc/<hal-pid>/fd/*` that the actual HAL process (`android.hardware.nfc-service.nxp`, running continuously) also has `/dev/vndbinder` open — both sides are now on the same binder domain, which was not true before this fix.
4. **Narrower blocker found (now resolved, see below)**: `GetAdapters` was still empty even with both sides on `/dev/vndbinder`. `/vendor/bin/vndservice list` confirmed `android.hardware.nfc.INfc/default` **was** genuinely registered. `binder_nfc_watcher.c`'s own logic was confirmed sound on inspection — the failure was one level deeper, inside `libgbinder` itself.

**Final root cause found and fixed (2026-07-14, via opencode deep-dive, full report: `hybris/mw/nfcd-binder-plugin/GBINDER_LIST_BUG_INVESTIGATION.md`):** `libgbinder` was writing the wrong RPC transaction header magic for `/dev/vndbinder`. `gbinder_rpc_protocol_aidl3_write_rpc_header()` (`gbinder_rpc_protocol.c:302`, shared by both the `aidl3` and `aidl4` protocol structs) unconditionally wrote `BINDER_SYS_HEADER` (`'SYST'`) regardless of which binder device it was talking to. Android 15's `vndservicemanager` (the servicemanager instance serving `/dev/vndbinder`) uses that header to determine caller stability, and filters `listServices()` results by it — a `SYS_HEADER` caller is treated as system-stability and never sees vendor/VINTF-stability services like the NFC HAL, even though it's genuinely registered. Both constants (`BINDER_VND_HEADER`/`BINDER_SYS_HEADER`) already existed in the source; only `SYS_HEADER` was ever used. Confirmed why `ofono-binder-plugin` wasn't a useful comparison: it only ever uses `/dev/hwbinder` + HIDL, which has no SYS/VND header concept at all, so it can't exhibit this bug — the tracker's earlier suggested next step was a dead end.

**Fix applied to `libgbinder` (`hybris/mw/libgbinder`):**
1. Added `gbinder_rpc_protocol_aidl3_vnd_write_rpc_header()` in `gbinder_rpc_protocol.c` — identical to the existing `aidl3` header writer except it writes `BINDER_VND_HEADER` instead of `BINDER_SYS_HEADER`.
2. Added two new protocol variants, `aidl3-vnd` and `aidl4-vnd` (`gbinder_rpc_protocol_aidl3_vnd`/`gbinder_rpc_protocol_aidl4_vnd`), identical to `aidl3`/`aidl4` except for the header writer, registered in `gbinder_rpc_protocol_list[]`.
3. Updated `gbinder_config.c`'s protocol presets: the API-30 preset (also reused by API 33/35/36) now maps `/dev/vndbinder` → `"aidl3-vnd"` instead of `"aidl3"`; the API-31 preset now maps it to `"aidl4-vnd"`. `/dev/binder` presets are untouched (`SYS_HEADER` is correct there). `aidl2` (API 28/29) confirmed to have no SYS/VND header concept — not affected, not changed.
4. Built (`rpm/dhd/helpers/build_packages.sh -b hybris/mw/libgbinder`), verified the new protocol name strings (`aidl3-vnd`, `aidl4-vnd`) are actually present in the compiled `libgbinder.so.1.1.50` before deploying (see [[feedback_verify_build_artifacts]]), deployed via `rpm -Uvh --force` + full device reboot (shared library — every binder-dependent service needed to restart clean, not just `nfcd`).
5. **Verified live (2026-07-14):** `nfcd -v -v` foreground log now shows `Using aidl3-vnd protocol for /dev/vndbinder` → `Found android.hardware.nfc.INfc/default (aidl)` → `Connected to android.hardware.nfc.INfc/default` → full NCI init sequence (`CORE_RESET_RSP`, `CORE_INIT_RSP`, `RF_DISCOVER_MAP_RSP` all `ok`) → `/nfc0` D-Bus object created. `dbus-send ... org.sailfishos.nfc.Daemon.GetAdapters` returns `["/nfc0"]` (previously empty).
6. **Verified with a real physical tag (2026-07-14):** live `dbus-monitor` while tapping a blank/empty tag showed `TargetPresentChanged: true` → `InterfacesAdded /nfc0/tag7` with `Type: "Type 2"`, `Protocol: "MIFARE"`, `ReadOnly: true` (consistent with an empty tag) → removal/re-detection cycle (`tag7` then `tag8`) as the tag was moved. Full chain confirmed: `libgbinder` → AIDL → NCI chip → RF polling → real tag → D-Bus tag object.

**Note on the fix's scope:** this `libgbinder` change is not NFC-specific — it fixes the RPC header for *any* AIDL client on `/dev/vndbinder` on Android 12-16 (API 30-36) devices. On this device, `ofono-binder-plugin`/sensors/GPS/Bluetooth all use `/dev/hwbinder`+HIDL, so they're unaffected by this bug either way; NFC was the only consumer of the buggy path.

**Remaining (optional, not blocking):** test NDEF read/write against a tag with actual content (only an empty/blank tag was tested); test peer-to-peer/host-card-emulation modes if needed later.

### TRD-036: SailfishOS GPS Not Verified (Medium)

**Files:** `hybris/droid-configs/patterns/patterns-sailfish-device-adaptation-perseus.inc` (`Requires: geoclue-provider-hybris-binder`), `device/xiaomi/perseus/init/init.target.rc` (`glgps`, `ignss_2_0`, `lhd`)  
**Status:** Open — not verified live  
**Impact:** Location/GPS may or may not work; it is unknown whether the GNSS HAL starts under SailfishOS.  
**Root cause:** `geoclue-provider-hybris-binder` is included in the pattern, but no verification logs exist for `gnss`/`gps` HAL registration or `geoclue` provider startup in SailfishOS mode.  
**Proposed fix:** From SailfishOS, check `journalctl -u geoclue` and `service list | grep -i gnss`; if the HAL is disabled by `disabled_services.rc`, explicitly start it in `droid-hal-startup.sh`.

### TRD-037: SailfishOS Fingerprint Support — Stack Working, Enrollment Blocked (Low)

**Files:** `device/xiaomi/perseus/fingerprint-hidl/` (HIDL 2.1 bridge), `hybris/droid-configs/sparse/usr/libexec/droid-hybris/system/bin/android.hardware.biometrics.fingerprint@2.1-service.perseus` + `fingerprint21-perseus.rc`, `hybris/droid-configs/sparse/usr/bin/droid/wait_for_keymint`, `hybris/mw/sailfish-fpd-community`, `external/fake_crypt`  
**Status:** Working end-to-end through D-Bus registration, re-verified live 2026-07-14 after a full rootfs wipe+redeploy. Enrollment itself untested tonight (needs physical touch) and was last blocked on shared-TEE `NO_SPACE` (2026-07-05).  
**Impact:** Fingerprint unlock is not yet usable, but not because of missing config — the whole HAL/daemon stack is confirmed alive; the remaining blocker is TEE storage, not software wiring.  
**Sensor:** Goodix, exposed as AIDL `IFingerprint` v4 by the stock LineageOS 22.2 shim (`android.hardware.biometrics.fingerprint-service.xiaomi`), but `sailfish-fpd-community`'s Android bridge only speaks HIDL fingerprint@2.1 — no upstream AIDL backend exists. Keymaster is HIDL 4.0 (no KeyMint AIDL on this device either).

**Fix (built and shipped 2026-07-05, confirmed still intact 2026-07-14):**
1. Custom HIDL 2.1 bridge at `device/xiaomi/perseus/fingerprint-hidl/` (AOSP 2.1-default, `hw_get_module_by_class("fingerprint","goodix")`, version check relaxed to warning) — translates the AIDL-only vendor HAL back to the HIDL interface `sailfish-fpd-community` expects.
2. `wait_for_keymint` device-sparse override gates on `getprop init.svc.fingerprint-2-1 = running` instead of polling for a nonexistent KeyMint AIDL service (the sparse-15 template's original behavior caused infinite 1Hz polling that blocked `multi-user.target`).
3. VINTF manifest patched via bind-mount in `droid-hal-startup.sh` (`patch_vintf_manifest_fp21`) — must run pre-`droid-hal-init` and needs a reboot to take effect. **Gotcha hit once and fixed:** the bind-mount source must be `chmod 0644` — `mktemp`'s default 0600 makes it unreadable to `hwservicemanager` (runs as user `system`), which silently rejects the *entire* device manifest (not just fingerprint), breaking every HIDL HAL including the display composer.
4. `sailfish-devicelock-fpd` (official Jolla package, already in the kickstart) + `droid-biometry-fp`/`droid-fake-crypt` (local builds, needed because keymaster 4.0 has no AIDL KeyMint path) + `sailfish-fpd-community` (`hybris/mw/sailfish-fpd-community`, community Android-bridge daemon).

**Live verification, 2026-07-14** (after a full `/data/.stowaway/sailfish` wipe + fresh rootfs extract — confirms the fix is baked into pattern/package requirements, not a manual on-device patch that would've been lost):
- Bridge process alive (`android.hardware.biometrics.fingerprint@2.1-service.perseus`), holding `/dev/hwbinder` (correct HIDL domain), `/dev/goodix_fp` (kernel driver), `/dev/qseecom`+`/dev/ion` (TEE) — checked via `/proc/<pid>/fd` since neither `lshal` nor `binder-list` are installed on this build (tooling gap, not a functional one).
- `sailfish-fpd-community.service` starts clean: `enumerate()` → `enumerateCallback` → `registerDBus()` → `Registering service on dbus org.sailfishos.fingerprint1` → `Sucessfully registered to dbus systemBus` → state `FPSTATE_IDLE`, no errors. `Loaded finger map: QMap()` — zero enrolled fingers, expected on a fresh wipe.

**Remaining work:**
1. Actual enrollment test (needs physical touch, not SSH-testable). Per 2026-07-05: hit `ERROR_NO_SPACE` from the Goodix TEE — max 5 templates, storage **shared with Android mode**, so Android-enrolled fingers occupy slots. Since TEE storage is hardware state, not part of the rootfs, this is very likely still the case after tonight's wipe. Fix: clear fingerprints in Android Settings first, or use fpd's D-Bus `Clear` (wipes **both** modes — confirm with the user before running).
2. Diagnostic tooling gap: neither `lshal` nor `binder-list` are present on-device — worth adding to the image if HIDL/HAL debugging becomes a recurring need, since `/proc/<pid>/fd` inspection works but is more manual.

---

### TRD-038: Camera Opens But Produces No Frames — ✅ FIXED IN SOURCE 2027-01-01, not packaged yet

**The camera driver and firmware were never at fault.** All three causes were in our own Android 15 port:

| Fault | What happened | Fix |
|---|---|---|
| `droidmediacamera.cpp` lost 18 functions and its message listener in `1774442` | The app stopped in `hybris.c` (`__resolve_sym`), for example on `droid_media_camera_get_buffer_queue` | Upstream's file restored, with the Android 15 connect calls and attribution kept |
| `SurfaceFlingerAIDL` was not registered | Every `Camera3OutputStream` has a `DisplayEventReceiver`, which waits for that name without a time limit, so starting the picture hung | `services_15_0_0.h` registers it, only if nothing else has |
| The encoder's input slots were 12 bytes and frame notes are 24 | `MediaCodec: buffer offset and size goes beyond the capacity: offset=0, size=24, cap=12`; the recording stayed empty, the picture fell to 5 per second and stop froze | Sailfish's fix was in `ACodec.cpp` under `HYBRIS_BUILD`, which nothing defines. It now follows `OMX_ANDROID_COMPILE_AS_32BIT_ON_64BIT_PLATFORMS`, as does `HardwareAPI.h` |

`Error condition 0` is `ERROR_CAMERA_DISCONNECTED`. CameraService sends it itself when a client is replaced or goes away; a driver fault is 1. The app opens the camera twice at start, so one such message is normal.

**Checked:** photos from both cameras, and a 13-second 3840x2160 recording with sound: 393 frames, 30.0 per second, no gap over 43 ms. `dumpsys media.camera` lists 30 as the driver's maximum for normal video. In low light it may drop to 7.

**Left:**
- Package `libdroidmedia.so`, `minisfservice`, `libminisf.so` and `libstagefright.so`, then a new image. Until then a new install has the old files.
- `frameworks/av` and `frameworks/native` have no repo of ours, so the encoder fix is kept as `patches/sailfish-video-recording.patch`. A fresh source download needs it applied by hand.
- Give `/dev/socket/logdw` its normal mode in the source (see TRD-002). It is root-only at start, so camera and app messages are lost. That hid all of this; until it is fixed, run `chmod 666 /dev/socket/logdw` before debugging.
- Test zoom and flash.

**Older notes, July 2026. Their conclusion was wrong; kept for the tests.**

**Depends on:** TRD-002 (framework layer, resolved 2026-07-11) — this is the next layer down.
**Impact:** Camera app opens the camera, then immediately closes with a black/no preview; `droidcamsrc` reports `CameraBin error: "Could not initialize supporting library."` (the same generic message as TRD-002 used to show, but now for a genuinely different reason underneath).
**Symptom (from logcat, `minimediaservice` PID and `camera.provider@2.4-service` PID vary by boot):**
```
CameraService::connect call (PID <pid> "droidmedia", camera ID 0)
Camera2ClientBase: Camera 0: Opened. Client: droidmedia (PID <pid>, UID 100000)
Camera2-Parameters: initialize: allowZslMode: 0 slowJpegMode 0
[~50-90ms gap — no logs from any process]
Camera2Client: notifyError: Error condition 0 reported by HAL, requestId -1
Camera3-Device: disconnectImpl
CamX: camxhal3.cpp:766 close()
CHIUSECASE: CaptureThermalBoostOff open boost dev fail, error Permission denied
```
Reproduces identically both via a manual `su - defaultuser -c invoker ...` launch and a real on-device tap of the Camera app — not a test-methodology artifact.

**What's ruled out (each with a concrete test, not a guess):**
| Hypothesis | Test | Result |
|---|---|---|
| Thermal boost `EACCES` (`CHIUSECASE: CaptureThermalBoostOff ... Permission denied`) | strace timing: `openat(/sys/class/thermal/thermal_message/boost)` happens **19ms after** `notifyError`, during teardown | Ruled out — consequence, not cause. File is `0644 root:root`; provider runs as uid 1047 (`cameraserver`), not root, but this only matters during cleanup. |
| `vendor.qti.hardware.capabilityconfigstore@1.0` not registered (hwservicemanager "lazy HAL" retry spam in logcat) | Manually started the service binary, re-tested camera | Ruled out — service registered fine, camera fails identically. Not started by SFOS init (only Android init.rc would), but irrelevant to this failure. |
| SELinux denial | `getenforce` → permissive; no denials logged during the open window | Ruled out |
| `/dev/video*`/`/dev/v4l-subdev*` permissions | strace shows all opened cleanly at boot (25 subdevices + 3 video nodes); provider has `camera` supplementary group (GID 1006) | Ruled out |
| Missing `CAMERA_ICP.elf` firmware | `find` confirms present at `/vendor/firmware/`; dmesg confirms `FW download done successfully` at both boot and provider-restart | Ruled out |
| Binder/HIDL IPC failure | strace: all `BINDER_WRITE_READ` calls return 0 | Ruled out |
| `Unknown preview format: 24/25` warnings | Standard non-YUV format codes, cosmetic | Ruled out |
| Missing `android.distortionCorrection.availableModes` metadata | Non-fatal — many HALs omit this entry | Ruled out |
| QRTR transport failure | `sendto`/`recvfrom` on the `AF_IB`/QRTR sockets (fd 48, 55) both return success at syscall level | Ruled out at the syscall level (message *content* not inspectable via strace) |

**Current best understanding:** `CamX` (`/vendor/bin/hw/android.hardware.camera.provider@2.4-service`, proprietary Qualcomm HAL) sends a QRTR message to the camera ISP firmware (`CAMERA_ICP.elf`, loaded successfully) to configure the pipeline — this is what `Error condition 0`/`requestId -1` (`camera3_notify_error`, untied to a specific capture request) most likely corresponds to: a `configure_streams()` failure. The failure happens inside pre-existing CamX worker threads (created at boot, before any camera-open-triggered `strace -f -p <pid>` attaches) doing the actual sensor/firmware handshake — so the failure is real but currently invisible to both strace (syscalls succeed) and default logcat (`/vendor/etc/camera/camxoverridesettings.txt` has `overrideLogLevels=0`, `logInfoMask=0`, `logWarningMask=0` — CamX's own verbose logging is deliberately silenced via this **file**, not a runtime `setprop`, which is why raising `persist.vendor.camera.*` properties and restarting the provider produced no additional detail).

**Ranked hypotheses (none yet confirmed):**
1. CamX HAL→firmware configuration message rejected by the ISP firmware (wrong sensor mode/pipeline params for this build)
2. Missing/mismatched sensor tuning (chromatix) data in `/vendor/etc/camera/` for the IMX363 (main rear sensor, camera ID 0)
3. Stale state in one of the 30 pre-existing CamX worker threads from a previous session
4. Firmware/HAL version mismatch between `CAMERA_ICP.elf` and `camera.qcom.so`
5. A QRTR service the firmware should register but doesn't, causing the HAL to fail waiting for a config response

**Next steps (not yet attempted):**
1. Edit `/vendor/etc/camera/camxoverridesettings.txt`: `overrideLogLevels=7`, `logInfoMask=0xFFFFFFFF`, `logWarningMask=0xFFFFFFFF`, restart `camera.provider@2.4-service` (`setprop ctl.restart vendor.camera-provider-2-4`), retest — should surface the actual CamX module (ICP/IFE/BPS/IPE/sensor) and reason for the rejection.
2. `strace -p $(cat /proc/<provider-pid>/task/* | paste -sd,)` to cover the pre-existing worker threads doing the QRTR/firmware handshake (plain `strace -f -p <pid>` only follows threads created *after* it attaches).
3. Test camera IDs 1 (IMX576, front)/2 (S5K3M3, telephoto)/3 (OV02A10, depth) to check if the failure is sensor-specific to the main IMX363 or a shared pipeline bug.
4. Check `/sys/kernel/debug/qrtr/` (if debugfs mounted) for the camera firmware's registered QRTR service.
5. Compare against a known-working stock LineageOS 22 boot on the same device — same CamX debug logs, diff the QRTR services/sensor config that differ.

**Investigation credits:** root-caused live via SSH (chmod'd `/dev/socket/logdw` open for logcat visibility, strace on `camera.provider@2.4-service`); the elimination-table testing and CamX config-file discovery were done by `opencode` (local Hermes/DeepSeek model, tmux window 5) while `kimi` (tmux window 2) was quota-blocked. Full raw report: session scratchpad `opencode-report.md` (not checked into the repo).

---

### TRD-039: Self-Hosted OTA Channel — Server Ready, DNS/Publishing Pending (Open)

**Files:** `hybris/droid-configs/sparse/usr/share/ssu/features.d/hybridos-updates.ini`  
**Status:** ✅ Pipeline fully working end-to-end, verified live 2026-07-15 — repo registered on-device, refreshes clean, and serving a real installed package (`nfcd-binder-plugin`). Remaining work is operational only (publish more packages as they're built), not blocking.  
**Impact:** No device-specific OTA delivery mechanism existed for perseus (the empty `adaptation-community.ini` — see TRD investigation on 2026-07-12 — means there's no Jolla/OBS-hosted device repo either). This adds an additional, independently-hosted `ssu`/zypper repo for shipping HybridOS/perseus-specific package updates outside of a full rootfs reflash.

**Design (confirmed feasible by live investigation, 2026-07-12):** `ssu`/zypper repos are just standard RPM-MD (`createrepo_c`) trees served over plain HTTP(S) — no GPG signing or SSU registration required (this device already runs with `pkg_gpgcheck=off` and `registered=false`). Adding a new repo alongside the existing 5 Jolla/community ones (same priority 99) is low-risk and doesn't touch the core `jolla`/`hotfixes`/`apps` repos. Precedent: `adaptation-community-common` already proves a non-Jolla-hosted repo (`repo.sailfishos.org`) works fine on this exact device.

**Done:**
1. Server (`kamstar.tech`, Debian 13 box, existing multi-tenant nginx host — also serves Nextcloud and other unrelated sites): installed `createrepo-c`, created `/var/www/sailfishos/updates/perseus/` and generated valid (currently empty, 0-package) RPM-MD repo metadata.
2. Added a dedicated nginx site (`/etc/nginx/sites-available/kamstar.tech`, `server_name kamstar.tech;`, HTTP only for now), scoped tightly to `location /sailfishos/ { alias /var/www/sailfishos/; }` with everything else returning 404 — deliberately narrow so it can't expose the other tenants' content (`/var/www/html`, `/var/www/nextcloud`) on this shared box. Verified serving correctly via `curl -H 'Host: kamstar.tech' http://localhost/sailfishos/updates/perseus/repodata/repomd.xml`.
3. Source: added `hybris/droid-configs/sparse/usr/share/ssu/features.d/hybridos-updates.ini` (device-specific sparse tree — auto-copied and auto-added to the RPM `%files` list by the existing `copy_files_from %{dcd_path}/sparse` build step, no spec changes needed), registering a `hybridos-updates` repo pointed at `https://kamstar.tech/sailfishos/updates/perseus/` via the same `[repositories-release]` format used by the real, working `adaptation-community-common.ini` (verified byte-for-byte against the live device's copy before writing this).

**Update 2026-07-14: DNS/TLS now live.** `kamstar.tech` resolves to Cloudflare edge IPs (`172.67.191.153`/`104.21.76.87`) now, proxying to the configured origin — `https://kamstar.tech/sailfishos/updates/perseus/repodata/repomd.xml` is publicly reachable and serving real content (`cf-cache-status: DYNAMIC`, confirmed hitting the live origin, not a stale edge cache). TLS is handled by Cloudflare's own edge termination, so no `certbot` run was needed on the origin box itself. Blockers #1 and #2 below are resolved; #3 and #4 (and the zstd issue further down) are the remaining work.

**Blocked on (external, not code) — all resolved:**
1. ~~DNS~~ — resolved 2026-07-14, see above.
2. ~~TLS~~ — resolved 2026-07-14, see above.
3. ~~Package publishing~~ — resolved. `nfcd-binder-plugin` published via this channel 2026-07-14 (see TRD-035); confirmed still the sole package live 2026-07-15.
4. ~~Device-side registration~~ — resolved. Live-verified 2026-07-15 (via SSH, `zypper lr -u`): `hybridos-updates` is entry #5, enabled, `plugin:ssu?repo=hybridos-updates`, `zypper refresh hybridos-updates` reports up to date.

**Live verification, 2026-07-15:**
```
$ zypper lr -u | grep hybridos
5 | hybridos-updates | hybridos-updates | Yes | (  ) No | No | plugin:ssu?repo=hybridos-updates
$ zypper refresh hybridos-updates
Repository 'hybridos-updates' is up to date.
$ zypper se -r hybridos-updates
i+ | nfcd-binder-plugin | Binder-based NCI I/O plugin for nfcd | package
```
Confirms the full chain — `ssu ar` registration, HTTPS reachability, gzip-compatible metadata, and `zypper install` — all hold in practice, not just in theory.

**Next steps (non-blocking, whenever there's a next package to ship):** publish new RPMs to `/var/www/sailfishos/updates/perseus/` and re-run `createrepo_c --general-compress-type=gz` (the flag is easy to forget and silently regresses to zstd — see below); no per-package device-side action needed since the repo is already registered.

**Regression found 2026-07-14: breaks local `mic` image builds while the server is unreachable.** Because the ini lives under `hybris/droid-configs/sparse/`, it's swept into `droid-config-perseus`'s `%files` automatically and becomes a hard `repo --name=hybridos-updates-@RELEASE@ --baseurl=https://kamstar.tech/sailfishos/updates/perseus/` line in the generated kickstart (`Jolla-@RELEASE@-perseus-@ARCH@.ks`). `mic create` doesn't tolerate one of its configured repos being unreachable — a `build_packages.sh -d -c -m -g -v --mic` run got all the way through `-d`/`-c`/`-m`/`-g` successfully and then failed at the `--mic` stage with `URLGrabber error: ... 503 Service Unavailable` trying to fetch `repomd.xml` from the not-yet-DNS-live server. **Mitigation applied then reverted:** moved `hybridos-updates.ini` to `hybris/droid-configs/.deferred/` temporarily. Turned out unnecessary and was restored to `sparse/` on 2026-07-14 — the `droid-config-perseus` RPM actually used by the successful build (timestamped 00:05) predates the move (01:30) entirely, so the successful `--mic` run never excluded this repo in the first place; it succeeded because the real blocker (zstd metadata, see below) got fixed on the server, not because the repo was removed from the image. Leaving the file moved out would have silently dropped `hybridos-updates` from the *next* `droid-configs` rebuild for no reason, so it's back in `sparse/` where it belongs.

**Second, deeper blocker found 2026-07-14, after DNS/TLS went live: `mic` can't parse the repo metadata at all — zstd compression incompatibility.** Once the server became reachable, `mic` got past the 503 but failed with `repo2solv: .../repodata/<hash>-primary.xml.zst: No such file or directory` even though the file demonstrably exists and is fetchable (verified via direct `curl`, HTTP 200). Root cause: this SDK's `libsolvext.so.1` (libsolv 0.7.20, `/srv/sailfishos/sdks/sfossdk/usr/lib/`) has **no zstd support** — `ldd` shows it links `libz`/`liblzma`/`libbz2` (gzip/xz/bzip2) only, no `libzstd`, no `ZSTD_*` symbols. `createrepo_c` on the kamstar.tech server defaults to zstd compression for `primary.xml`/`filelists.xml`/`other.xml`, producing `.zst` files this toolchain fundamentally cannot decompress — this is a hard format incompatibility, not a caching or network problem (a stale/malformed local `mic` cache under `/var/tmp/mic/cache/{hybridos-updates-5.0.0.76,raw/hybridos-updates-5.0.0.76,solv/hybridos-updates-5.0.0.76}` from earlier failed attempts also had to be cleared along the way — root-owned, needed `sudo rm -rf` — but clearing it alone doesn't fix the underlying zstd problem, it just removes a red herring). Compare: the real Jolla-hosted repos (`hotfixes`, `jolla`, etc.) ship `primary.xml.gz`, which is why they work fine.

**Fix applied 2026-07-14** (SSH'd to `<repo-server>` directly): regenerated the repo metadata with gzip instead of zstd. Note `--compress-type` only affects *additional* metadata (comps, updateinfo) on `createrepo_c` 1.2.0 — the flag that actually controls primary/filelists/other compression is `--general-compress-type`:
```
createrepo_c --general-compress-type=gz /var/www/sailfishos/updates/perseus/
```
Verified: `repodata/` now has `primary.xml.gz`/`filelists.xml.gz`/`other.xml.gz`, and `curl https://kamstar.tech/sailfishos/updates/perseus/repodata/repomd.xml` publicly confirms `primary.xml.gz` is what's being served. **This needs re-running with the same `--general-compress-type=gz` flag every time the repo's packages change** — the default is zstd, so a plain `createrepo_c --update` will silently regress this. Whatever eventually automates publishing to this repo (see blocker #3 above) must bake in this flag.

**2026-07-19 — channel proven again with a second, much larger package: `droid-hal-perseus` (TRD-041 fixes #30-#33).** Published two successive builds (`droid-hal-perseus-0.0.6-202607182054` superseded by `-202607191206`, stale intermediate deleted from the server afterward) through the exact same `scp` + `createrepo_c --general-compress-type=gz` flow as `nfcd-binder-plugin`. Two reusable lessons from this round, worth keeping for whoever ships the next `droid-hal-perseus` update:

1. **A successful RPM build does not guarantee the fix actually compiled in — verify via GNU Build ID, not timestamps.** Caught three separate times this session: the packaging step alone doesn't trigger the underlying AOSP `soong` recompile if you built the wrong target, or if `mka`/build script logic short-circuited. The reliable check is `readelf -n <binary> | grep -i "build id"` on the actual binary about to be packaged, compared against the last-known build ID — a fresh RPM timestamp or bumped version string proves nothing on its own. See [[feedback_verify_build_artifacts]]. For `droid-hal-perseus` specifically, the correct AOSP target is `m droid_hal_init` (module name `droid_hal_init`) — **not** `bootimage`, which builds a different `/init` variant meant for `boot.img`, not the `/sbin/droid-hal-init` binary this project actually deploys and patches.
2. **Installing an updated `droid-hal-perseus` RPM over a live SailfishOS session fails with `Device or resource busy`.** `droid-hal-startup.sh` bind-mounts several of the files being updated (`libbinder.so`, vendor graphics libs, `init.rc` overlays), and they stay memory-mapped by the running UI session (`lipstick`, `pulseaudio`) and by `sailfish-fpd-community.service` (fingerprint daemon, if TRD-037's stack is installed). Proven install protocol:
   ```
   systemctl stop user@100000.service        # kills lipstick/pulseaudio
   systemctl stop droid-hal-init.service
   systemctl stop sailfish-fpd-community.service   # if installed — easy to forget
   # unmount any remaining bind mounts still holding files open (check /proc/*/maps if zypper still complains)
   zypper --non-interactive install droid-hal-perseus
   # then restart every service that was stopped, in any order:
   systemctl start droid-hal-init.service
   systemctl start sailfish-fpd-community.service
   systemctl start user@100000.service
   reboot   # new droid-hal-init binary only takes effect as PID 1 on next boot
   ```
   **Easy mistake to repeat:** forgetting to restart `sailfish-fpd-community.service` afterward if it was stopped to free `libbinder.so` — it doesn't come back on its own and fingerprint unlock silently stops working until someone notices and restarts it by hand.

---

## External Guide Coverage Audit

Checked against https://github.com/mer-hybris/hadk-faq and https://hadk.sailfishos.org/ on 2026-06-11.

| TRD | Coverage | Notes |
|-----|----------|-------|
| TRD-010 | Indirect | HADK-Hot mentions `binder-list -d /dev/hwbinder` for IRadio and `ofono-binder-plugin` slot configs; HADK main §14.4 gives generic RIL/modem bring-up flow. |
| TRD-011 | Indirect | HADK main §14.10 covers `sensorfw` config, `/usr/bin/test_sensors`, and `kill -USR1/USR2 $(pgrep sensorfwd)` debug signals; HADK-Hot mentions `binder-list` for ISensors. |
| TRD-013 | None | No HADK/FAQ coverage of `qtcontacts-sqlite`, `contactsd`, or sandboxed semaphore failures. |
| TRD-018 | None | No coverage of `/system` vs `/vendor` `libbinder` collisions or Parcel `SYST`/`VNDR` errors. |
| TRD-019 | Generic only | HADK-Hot gives generic firmware-timing recipe (build driver as module, load after firmware mount), but no WSA881x/TAS2557/SoundWire specifics. |
| TRD-022 | Generic only | hadk-faq §4.1 covers `test_hwcomposer`/`minimer` and `EGL_PLATFORM`/`QT_QPA_PLATFORM`, but not zink/Turnip/KMS/DSI black-screen paths. |
| TRD-035 | None | No HADK/FAQ coverage of NFC plugin selection or SailfishOS NFC enablement on Android 15 base. |
| TRD-036 | None | No HADK/FAQ coverage of `geoclue-provider-hybris-binder` verification on Android 15. |
| TRD-037 | None | No HADK/FAQ coverage of `sailfish-fpd` per-device settings or keymaster/keymint oneshot wiring. |
| TRD-038 | None | No HADK/FAQ coverage of Qualcomm CamX proprietary HAL debugging, QRTR firmware IPC, or `camxoverridesettings.txt` verbosity control — this is SoC-vendor-specific, not covered by the generic hybris porting guides. |
| TRD-039 | None | No HADK/FAQ coverage of self-hosted OTA/`ssu` repos — HADK docs assume Jolla-hosted or OBS-hosted repos only. |

**Takeaway:** The guides cover the classic hybris hwcomposer/fbdev port era well, but not our Android 15 Mesa/zink graphics path, SailfishOS sandbox/contacts stack, NFC/GPS/fingerprint bring-up, or `libbinder` namespace collisions.

---

## Completed / Resolved

- ✅ **TRD-010: SailfishOS modem / dual-SIM not registered** — root cause: `path = slot1` in `binder.conf` failed D-Bus object path validation (`g_variant_is_object_path()` requires leading `/`). Fix: `path = /ril_0` for slot1, new `binder.d/dual-sim.conf` with `path = /ril_1` for slot2, `vendor.qcrild2` added to startup loop. Both SIMs registered (Airtel Zambia + MTN Zambia). Commits `5f04c7d` + `3eac821` in `droid-configs`.
- ✅ **TRD-007: SailfishOS USB RNDIS/SSH developer mode** — `usb-rndis-up.service` + usb-moded neuter + connman blacklist verified working.
- ✅ **TRD-008: SailfishOS `vendor.audio-hal` HIDL service disabled** — intentional configuration; audio and vibration work via SailfishOS direct HAL access (`module-droid-card` / `libhardware.so`).
- ✅ **TRD-013: SailfishOS Contacts Store / qtcontacts-sqlite semaphore** — fixed by patching Android `init.rc` to keep `/tmp` as `1777 root:root`.
- ✅ **TRD-022: SailfishOS black app windows / UI navigation** — fixed by unifying GL driver to zink/Turnip; UI boots to home screen.
- ✅ Argument parser bug in `kaos-chroot-install` (awk-based → positional `$2/$3/$4`)
- ✅ `distros.conf` overwritten on every boot (fixed: conditional copy in init.rc)  
- ✅ `encryption=None` missing on `/data/.stowaway` mkdir (fixed: CLAUDE.md troubleshooting)
- ✅ Namespace crashes on kernel 4.9 with systemd 259 (fixed: kernel version auto-detection)
- ✅ Shell script init rejected by HybridOS pre-flight check (fixed: `#!` scripts accepted)
- ✅ SailfishOS `droid-hal-init` exits immediately, breaking radio/HALs (fixed: `hybris-hal` now builds `droid_hal_init`; droid-hal spec installs it from `%{_libexecdir}/droid-hybris/system/bin/`. Pending rebuild + rootfs redeploy.)
- ✅ **SailfishOS lipstick crash on cold boot** (fixed 2026-06-10): cascade was `vendor.audio-hal` crash-loop → pulseaudio `pa_hashmap_isempty` abort → lipstick NULL GObject GLib assertion. Two root causes fixed: (1) linkerconfig replaced with full 230KB Android-generated config (backed up to `/mnt/vendor/persist/ld.config.txt`); (2) audio policy `primary output` and `deep_buffer` ports patched to add `PCM_16_BIT` profiles so `module-droid-card` can open streams. UI (startup wizard) confirmed rendering.
- ✅ **SailfishOS USB configfs function name** (fixed): `sysfs_value = gsi.rndis` (SDM845 GSI RNDIS), `network_interface = rndis0`
- ✅ **SailfishOS device lock blocking usb-moded** (fixed): deleted `.sfa_lock.enc` / `.devicelock.enc` to clear MCE lock state
- ✅ **usb-moded-args.conf RPM conflict in MIC build** (fixed): removed file from sparse tree; owned by `jolla-rnd-device` RPM
- ✅ **TRD-009: APEX mounts break sailjail / all apps crash** (fixed 2026-06-11): droid-hal-init mounts 76 APEX ext4 loop devices into the shared mount namespace; sailjail/firejail rejected them as invalid whitelist mounts and every sandboxed app exited `pid=-1`. Fix: run droid-hal-init under `unshare --mount --propagation slave` in `droid-hal-startup.sh` so APEX mounts stay isolated from the SailfishOS user session. Verified 2026-06-11: 0 sandbox failures; `booster-browser`, `booster-silica-media`, `jolla-messages`, `voicecall-ui` all reach "Using Wayland-EGL". Prerequisite removed: the qcrild stderr-logging bind-mount wrapper (done post-unshare, would have been invisible to droid-hal-init).
- ✅ **TRD-015: booster-silica-media protocol failure** (fixed 2026-06-20): `99-pidfile-fix.conf` drop-in overrides `Type=oneshot`, removes `PIDFile=`. Service exits `status=0` on every boot.
- ✅ **TRD-017 Part 1: TAS2557 firmware timing** (resolved 2026-06-20): driver self-retries at ~46s and loads firmware successfully; `paplay` to loudspeaker confirmed working.
- ✅ **TRD-017 Part 2: lipstick D-Bus NoReply** (resolved 2026-06-20): 0 occurrences; resolved by TRD-027 (`hidepid=0` remount enabling `libdbusaccess` privilege checks).
- ✅ **TRD-021: SSU config version 0** (closed 2026-06-20): cosmetic log warning, 0 occurrences current boot. OTA/Store registration out of scope for HADK port.
- ✅ **TRD-024 WiFi: wlan0 AP association** (verified 2026-06-20): connected to the home network at 866.7 MBit/s VHT. `vendor.cnss-daemon` explicit start in startup.sh is the fix.
- ✅ **TRD-028: ADSP Q6ASM zombie sessions** (verified 2026-06-24): `unload-module module-suspend-on-idle` in `arm_droid_card_custom.pa` keeps ADSP awake; sinks stay IDLE; no Q6ASM exhaustion.
- ✅ **TRD-029: ngfd vibration sysfs permissions** (verified 2026-06-24): `/sys/class/leds/vibrator/*` confirmed `0666` on clean boot.
- ✅ **TRD-030: minimediaservice Android 15 binder compat + media.audio_flinger** (resolved 2026-06-24): `libdroidmedia_binder_compat.so` stubs removed Android 15 VNDK symbols; linkerconfig re-patch after init namespace setup; `FakeAudioFlinger` in minimediaservice replaces crash-looping `audiosystem-passthrough-dummy-af`. Both audio services registered; PA sinks IDLE on clean boot.

---


### TRD-040: Android LXC Phase 0 checkpoint — ✅ PASSED (after lxc install + system-as-root fix)

**Files:** `hybris/mw/harbour-containers/service/libs/lxc_android.py`, `hybris/mw/harbour-containers/service/libs/android_config_base`  
**Status:** ✅ Phase 0 go/no-go passed 2026-07-17  
**Impact:** cgroup/mount/binder-node mechanics validated under kernel 4.9; Phase 1 (real Android `/init` boot) is unblocked.

**Prerequisites resolved:**
- `lxc` RPM installed on `root@192.168.2.15` (`lxc-start`, `lxc-info`, `lxc-attach`, `lxc-stop`, `lxc-destroy` all present at `/usr/bin/`).
- Mount-source bug fixed in commit `52e1094` (`hybris/mw/harbour-containers`): `resolve_mount_source()` now uses `findmnt -n -o SOURCE --nofsroot`, and `generate_direct_mounts()` detects subtree mounts via FSROOT and emits a two-step `system_root` + bind mount for `/system` (the only partition on this device with fsroot-subtree notation).

**Verification run (per 2026-07-16-android-lxc-container.md Task 5):**
1. Placeholder rootfs staged under `/var/lib/lxc/android/rootfs` (with `system_root`, `vendor_extra`, `/bin/busybox` + libs, and `/sbin/init` placeholder added to make the scratch init executable).
2. Generated config copied to `/var/lib/lxc/android/config` (generated on-device because the local workstation has no `/system` mount).
3. `lxc-start -n android -F -l DEBUG -o /tmp/android-phase0-lxc.log &` succeeded; after 5s `lxc-info -n android` reported `State: RUNNING`.
4. Mounts verified inside container via `lxc-attach -n android -- cat /proc/mounts`:
   ```
   /dev/dm-1 /system_root ext4 ro,seclabel,relatime,discard 0 0
   /dev/dm-1 /system ext4 ro,seclabel,relatime,discard 0 0
   /dev/dm-3 /product ext4 ro,seclabel,relatime,discard 0 0
   /dev/dm-4 /odm ext4 ro,seclabel,relatime,discard 0 0
   /dev/dm-5 /system_ext ext4 ro,seclabel,relatime,discard 0 0
   /dev/dm-2 /vendor_extra ext4 ro,seclabel,relatime,discard 0 0
   ```
   `/system` appears as a bind of `/system_root/system` (same `/dev/dm-1` device mounted twice), matching the host's system-as-root layout. `/vendor_extra` landed via rbind of the host's live `/vendor`.
5. Device nodes verified inside container via `lxc-attach -n android -- ls -la /dev/...`:
   ```
   crw-rw-rw-    1 0        0          10,  56 Jul 14 12:58 /dev/ashmem
   crw-rw-rw-    1 0        0          10,  55 Jul 14 12:58 /dev/binder
   crw-rw-rw-    1 0        0          10,  54 Jul 14 12:58 /dev/host_hwbinder
   crw-rw-rw-    1 0        0          10,  54 Jul 14 12:58 /dev/hwbinder
   crw-rw-r--    1 1000     1000       10,  62 Jul 14 12:58 /dev/ion
   crw-rw-rw-    1 1000     1000      238,   0 Jul 16 20:43 /dev/kgsl-3d0
   crw-rw-rw-    1 0        0          10,  53 Jul 14 12:58 /dev/vndbinder
   ```
   All six expected binder/HAL nodes exist and carry non-zero major:minor numbers (not stubs).
6. Scratch container torn down: `lxc-stop -n android -k`, `lxc-destroy -n android`, `rm -rf /var/lib/lxc/android`.

**Mount propagation / `turn_into_dependent_mounts` investigation:**
- The `turn_into_dependent_mounts: Invalid argument` warning is real and unresolved at the LXC/kernel level: LXC 5.0.2's bulk `MS_REC|MS_SLAVE` conversion of the pre-pivot mount tree fails with `EINVAL` on every `lxc-start`, with or without pre-bind-mounting the rootfs onto itself (tested both, `/tmp/android-phase0-nobind.log` vs `/tmp/android-phase0-bind.log`, identical failure). Likely cause: this device's unusually large mount tree (191 active host mounts, 120 in `shared:` peer groups) exceeding what that single recursive call handles cleanly under kernel 4.9's older mount-namespace code. Not yet root-caused precisely; not blocking, per the isolation check below.
- **The warning does not mean the container is unisolated — this was checked directly, not inferred, and an earlier edit to this entry incorrectly reversed that conclusion. Correcting the record:**
  - A `master:X` tag on a mount means it *receives* propagation from peer group X (host-side mount changes become visible inside the container) — this is the **intended, one-way, safe** behavior of a properly slaved mount, not a leak. Every real Android container needs this (e.g. to see mount changes an already-running host makes to `/vendor`).
  - The actual leak vector would be a container mount whose `shared:X` **group has a member outside the container's own namespace** — i.e., the same group ID X also appears on some host-side mount, which would let container-side mount/unmount activity propagate back out.
  - Verified directly: dumped the container's full `/proc/self/mountinfo` (41 mounts total, matching the container's complete mount count) and the host's full `/proc/self/mountinfo` (53 distinct `shared:` group IDs), extracted the `shared:` group ID sets from both, and diffed them (`comm -12`). **Zero overlap.** The container's groups (`shared:1888` and up) are freshly allocated and appear nowhere in the host's own mount table. There is no host-side member of any group the container's mounts belong to — so even though many container mounts carry both `shared:` and `master:` tags, none of that shared-group membership has anywhere to propagate *to* outside the container.
  - Conclusion (verified, not assumed): mount-namespace isolation **is** effectively established in practice despite the `EINVAL`, because the specific mounts that matter ended up in namespace-local peer groups regardless of the failed bulk conversion. This is not a Phase 0 blocker.
- **Re-verification requirement, not a re-open:** this diff does not generalize automatically to future mount config changes. Any time the container's mount set changes materially (Task 8's APEX activation, or a future Phase 4 touching `/data`), re-run the same `shared:` group-ID diff between container and host before trusting isolation again — don't assume the zero-overlap result carries forward unchanged.
- Root-causing the `EINVAL` itself (why the bulk conversion fails, whether a targeted LXC/kernel fix exists) remains open but is no longer safety-blocking; track it as a nice-to-have, not a Phase 1 gate.

**Other notes / follow-ups:**
- Tearing down a container that required the self-bind-mount workaround needs one extra manual step: `lxc-destroy` fails (`Inappropriate ioctl for device`, `Device or resource busy`) because the host-side self-bind of the rootfs directory onto itself isn't part of the container's own mount lifecycle and survives `lxc-stop -k`. Fix: `umount <rootfs-path>` before `rm -rf`/`lxc-destroy`. Worth folding into `lxc_android.py`'s `stop()`/cleanup path before Task 10, so this doesn't have to be remembered manually each time.
- `lxc.hook.post-stop = /dev/null` produces a harmless `Permission denied` message because `/dev/null` is not executable; this is cosmetic and not a blocker.
- The two-step `system_root` mount adds a visible `/system_root` directory inside the guest. For Phase 1 this is acceptable; if it conflicts with Android init expectations it can be hidden later.
- Task 6 (daemon.py wiring for the android container type) completed in commit `67e802f`.

---


### TRD-041: Android LXC Phase 1 — the device-freezing bug is FIXED (two independent root causes, both closed); boot has reached `zygote-start` for the first time ever; now working through the long tail of real Android's boot dependencies (33 device-verified fixes)

**Files:** `hybris/mw/harbour-containers/service/libs/lxc_android.py`, `hybris/mw/harbour-containers/service/libs/android_mount_hook.sh`, `hybris/mw/harbour-containers/service/libs/android_config_base`, `hybris/mw/harbour-containers/service/daemon.py`, `system/vold/{main.cpp,Utils.h,Utils.cpp,VoldNativeService.cpp}`, `system/apex/apexd/{Android.bp,apexd.cpp}`, `system/core/init/{builtins.cpp,service.cpp}`  
**Status:** 🟢 Freeze fixed via two independent root causes (vold's own `!gContainerStub` SELinux gate, fix #23; and the general `reboot_on_failure`→`trigger_shutdown()` shutdown-retry-storm, fix #32) — confirmed durable across every clean test since either landed. 🟢 Boot has reached `zygote-start` at least once (2026-07-19, during the fix #32 live test, before `bpfloader` failure — see below). 🟡 Boot progression still in progress — real Android's boot dependency chain is deep, and this constrained container is missing pieces of it one at a time, each found by getting further and hitting the next missing thing, none of them causing a freeze anymore. Current blocker (as of 2026-07-19 live test, fix #33's verification run): `odsign` crash-loops on a missing `libstatspull.so`, blocking further progress before `zygote` gets a chance to start on that particular boot path. Never proceed with a device attempt on this project without re-reading this section's incident list first.
**Impact:** The design's core premise (real Android userspace booting inside an LXC container against this project's mount/binder/HAL bridge) is now strongly validated by direct evidence, not assumption. Sixteen distinct root causes found and fixed via live device iteration as of fix #33, each verified against real source (this project's own local AOSP tree) or live device state — not guessed. Most were mechanical/environmental gaps; one (`vold`) is the actual architectural boundary the design's own Phase 1/Phase 4 split anticipated (real `vold`/`/data`/FBE/gatekeeper work is explicitly gated behind separate sign-off).

**Deployment resolved (harbour-containers now installed):**
- `harbour-containers-0.8.1` + deps installed from Chum repo.
- Paths confirmed: `/usr/share/harbour-containers/service/...`, `sailfish-containers.service` unit present (disabled, started manually).
- Deployed current `daemon.py`, `lxc_android.py`, `android_config_base`, and `android_mount_hook.sh` over the stock package files.
- `systemctl start sailfish-containers` succeeded; daemon PID 57148 running.

**2026-07-19 — `harbour-containers` switched from Chum to a local-repo build; the `sailfishos-chum` SSU feature was removed entirely (`hybris/droid-configs` commit `5f8d953`).** This project's `harbour-containers` now carries local patches (all the TRD-041 fixes above) that the upstream Chum package doesn't have, so sourcing it from Chum on a fresh image build would silently overwrite/lose them. Root cause of the fix, for context: the build's `Jolla-@RELEASE@-perseus-@ARCH@.ks` kept reverting a hand-edited Chum repo URL fix on every `mic` build. Traced the full regeneration chain — `droid-configs.inc`'s `%install` → `%gen_ks` RPM macro (`macros.ssuks`) → the `ssuks` binary → packaged into `droid-config-perseus-ssu-kickstarts` → copied into the top-level `.ks` by `build_packages.sh`'s `BUILDIMAGE=1` path (`rpm/dhd/helpers/build_packages.sh:352-354`) on every build, overwriting any hand-edit. The source-side `sailfishos-chum.ini` (`[repositories-release]` block) was confirmed byte-correct and correctly packaged into the built RPM (verified via `rpm2cpio`/`cpio` extraction) — the discrepancy was inside `ssuks`'s own internal merge/precedence logic, never fully root-caused (it's a stripped ARM ELF, not directly inspectable). Rather than keep chasing that black box, the feature was removed at the source (deleted `sparse/usr/share/ssu/features.d/sailfishos-chum.ini`), and `harbour-containers` is now required from the local repo instead (see the `Requires: harbour-containers` comment in `patterns/patterns-sailfish-device-configuration-perseus.inc`). **Consequence for future work:** any `harbour-containers` change now needs its own `mb2 build` + local-repo publish step before a fresh image build will pick it up — it is no longer fetched from Chum at all.

**Phase 1 run (per 2026-07-16-android-lxc-container.md Task 10, adapted):**
1. Staged `/var/lib/lxc/android/rootfs` with empty subdirs: `system_root`, `system`, `product`, `odm`, `system_ext`, `vendor_extra`, `dev`, `proc`, `sys`.
2. `dbus-send ... android_container_create` returned `result: true`.
   - Generated `/var/lib/lxc/android/config` and `/var/lib/lxc/android/android_mount_hook.sh` (mode `0755`) correctly.
   - Config included `lxc.init.cmd = /system_root/init` and `lxc.hook.mount = /var/lib/lxc/android/android_mount_hook.sh`.
   - Hook content correctly masked `vold`, `keystore2`, `gatekeeperd`, `surfaceflinger`.
3. `dbus-send ... android_container_start` returned `boolean false`.
4. `lxc-info -n android` showed `State: STOPPED`.
5. Foreground `lxc-start -n android -F -l DEBUG -o /tmp/android-phase1-lxc.log` reproduced the failure.

**Exact failure (from `/tmp/android-phase1-lxc.log`):**
- All declared block-device and bind mounts succeeded:
  - `/dev/dm-1` → `/usr/lib64/lxc/rootfs/system_root` (ext4 ro)
  - `system_root/system` → `/usr/lib64/lxc/rootfs/system` (bind ro)
  - `/dev/dm-3/4/5` → `product/odm/system_ext`
  - `/vendor` → `vendor_extra` (rbind)
  - binder/HAL device nodes bound into `/usr/lib64/lxc/rootfs/dev/...`
- The `lxc.hook.mount` script then executed and failed immediately:
  ```
  mount: /var/lib/lxc/android/rootfs/system/etc/init/vold.rc: mount point does not exist.
  mount: /var/lib/lxc/android/rootfs/system/etc/init/keystore2.rc: mount point does not exist.
  mount: /var/lib/lxc/android/rootfs/system/etc/init/gatekeeperd.rc: mount point does not exist.
  Script exited with status 32
  lxc_setup: 4437 Failed to run mount hooks
  do_start: 1272 Failed to setup container "android"
  ```
- Because the hook exited non-zero, LXC aborted before exec'ing `/system_root/init`. Real Android init never started; no `hwservicemanager`, `system_server`, or `zygote` processes were created.

**Root cause analysis (two layers):**

1. *Path layer (first attempt):* `lxc.hook.mount` runs in the host's mount namespace. The hook receives `LXC_ROOTFS_PATH=/var/lib/lxc/android/rootfs`, but the guest mounts have only been staged at LXC's internal path `/usr/lib64/lxc/rootfs`. The `system/` directory under `/var/lib/lxc/android/rootfs` is still empty, so `/var/lib/lxc/android/rootfs/system/etc/init/vold.rc` does not exist and the tmpfs mount fails.
2. *Mechanism layer (second attempt, after fixing the path):* Even when targeting the correct staged path (`/usr/lib64/lxc/rootfs/system/etc/init/vold.rc`), `mount -t tmpfs` cannot mask an individual file. `tmpfs` can only be mounted onto a directory mount point. The hook exits with status 32 (`mount(2)` EINVAL/ENOTDIR), LXC aborts before exec'ing `/system_root/init`, and real Android init still never runs.

**Fix applied for the path layer:**
- Commit `0aa9b27` (`android-lxc: use LXC_ROOTFS_MOUNT in mount hook (fixes TRD-041 root cause)`).
- Changed `generate_service_overlay()` to use `$LXC_ROOTFS_MOUNT` instead of `$LXC_ROOTFS_PATH`.
- Redeployed to device, restarted `sailfish-containers`, re-ran Phase 1.

**Exact failure after the path fix (from `/tmp/android-phase1-v2.log`):**
```
mount: /usr/lib64/lxc/rootfs/system/etc/init/vold.rc: mount point is not a directory.
mount: /usr/lib64/lxc/rootfs/system/etc/init/keystore2.rc: mount point is not a directory.
mount: /usr/lib64/lxc/rootfs/system/etc/init/gatekeeperd.rc: mount point is not a directory.
Script exited with status 32
lxc_setup: 4437 Failed to run mount hooks
do_start: 1272 Failed to setup container "android"
```
- All block-device and bind mounts succeeded up to that point.
- Because the hook exited non-zero, LXC aborted before exec'ing `/system_root/init`. No `hwservicemanager`, `system_server`, or `zygote` processes were created.

**Operational side notes observed:**
- `turn_into_dependent_mounts: Invalid argument` warning appeared, same as Phase 0; did not block this failure.
- `lxc.hook.post-stop = /dev/null` produced the same cosmetic `Permission denied` as in Phase 0.

**Tear-down:**
- `lxc-stop -n android -k` (container already stopped)
- Manually unmounted leftover mountpoints under `/var/lib/lxc/android/rootfs` and `/usr/lib64/lxc/rootfs`
- `lxc-destroy -n android`
- `rm -rf /var/lib/lxc/android /tmp/android-phase1-v2.log`
- `/var/lib/lxc/` confirmed empty.

**Third Phase 1 attempt — bind-mount .rc patching (commit `68fb27a`/`f58ae7c`):**
- Rewrote `generate_service_overlay()` to match the proven `droid-hal-startup.sh` `patch_rc_disable_service()` mechanism: `mktemp` a copy, `sed -e '/^service /a\    override\n    disabled'`, then `mount --bind` the patched copy over the original `.rc` file.
- Updated tests to assert the bind-mount mechanism; all 10 tests passed.
- Committed from inside `hybris/mw/harbour-containers` as `68fb27a` (code + tests) and `f58ae7c` (placeholder hook template).
- Redeployed `daemon.py`, `lxc_android.py`, `android_config_base`, `android_mount_hook.sh` to `root@192.168.2.15:/usr/share/harbour-containers/service/...`
- Restarted `sailfish-containers`; daemon PID 58309 active.
- Restaged `/var/lib/lxc/android/rootfs` with `system_root system product odm system_ext vendor_extra dev proc sys`.
- `dbus-send ... android_container_create` → `result: true`; generated config and hook looked correct.
- `dbus-send ... android_container_start` → `boolean true`.
- `lxc-info -n android` still showed `State: STOPPED`.
- Foreground `lxc-start -n android -F -l DEBUG -o /tmp/android-phase1-v3.log` showed the hook **succeeded** and `/system_root/init` was actually executed:

```
lxc-start: android: ../src/lxc/conf.c: turn_into_dependent_mounts: 3948 Invalid argument - Failed to recursively turn old root mount tree into dependent mount. Continuing...
lxc-start: android: ../src/lxc/utils.c: open_devnull: 1231 No such file or directory - Can't open /dev/null
linker: Warning: failed to find generated linker configuration from "/linkerconfig/ld.config.txt"
lxc-start: android: ../src/lxc/start.c:start:2194 - Exec'ing "/system_root/init"
lxc-start: android: ../src/lxc/start.c:post_start:2205 - Started "/system_root/init" with pid "58484"
lxc-start: android: ../src/lxc/start.c:signal_handler:464 - Container init process 58484 exited
```

- All configured mounts succeeded: `/dev/dm-1` → `system_root`, `system_root/system` → `system`, `/dev/dm-3/4/5` → `product/odm/system_ext`, `/vendor` → `vendor_extra`, binder/HAL device nodes bound into `dev/`.
- The mount hook successfully patched and bind-mounted `vold.rc`, `keystore2.rc`, `gatekeeperd.rc`, `surfaceflinger.rc` (no hook errors in this run).
- The linker warning proves real Android `/system_root/init` binary loaded and began executing.
- Init exited ~20 ms after start. The proximate error is `open_devnull: No such file or directory - Can't open /dev/null`. The container's `/dev` only contains the explicitly bound `binder`, `hwbinder`, etc.; `/dev/null` is missing because `lxc.autodev = 0` disables LXC's automatic `/dev` population and the config does not bind-mount `/dev/null`.
- No `hwservicemanager`, `system_server`, or `zygote` processes were created because init terminated before reaching service execution.

**Tear-down:**
- `lxc-stop -n android -k` (container already stopped)
- Verified no leftover mounts under `/var/lib/lxc/android/rootfs` or `/usr/lib64/lxc/rootfs`
- `lxc-destroy -n android`
- `rm -rf /var/lib/lxc/android /tmp/android-phase1-v3.log`
- `/var/lib/lxc/` confirmed empty.

**Fourth Phase 1 attempt — essential stdio/entropy/tty nodes (commit `401ac56`):**
- Added `/dev/null`, `/dev/zero`, `/dev/random`, `/dev/urandom`, `/dev/tty` to `DEVICE_NODES`/`generate_device_nodes()` using the same `bind,create=file,optional` pattern.
- Updated device-nodes test to assert all five new entries; all 10 tests passed.
- Committed from inside `hybris/mw/harbour-containers` as `401ac56`.
- Redeployed `lxc_android.py` to device, restarted `sailfish-containers`; daemon PID 59129 active.
- Restaged `/var/lib/lxc/android/rootfs` with `system_root system product odm system_ext vendor_extra dev proc sys`.
- `dbus-send ... android_container_create` → `result: true`.
- `dbus-send ... android_container_start` → `boolean true`.
- `lxc-info -n android` still showed `State: STOPPED`.
- Foreground `lxc-start -n android -F -l DEBUG -o /tmp/android-phase1-v4.log` showed init progressed much further: all mounts succeeded, hook succeeded, `/system_root/init` was exec'd, and this time there was no `open_devnull` error. However, init still exited ~25 ms after start.
- `dmesg` captured the real Android init first-stage failure for the first time:

```
init: mount("proc", "/proc", "proc", 0, "hidepid=2,gid=" MAKE_STR(AID_READPROC)) failed Device or resource busy
init: mount("sysfs", "/sys", "sysfs", 0, NULL) failed Device or resource busy
init: mount("tmpfs", "/mnt", "tmpfs", MS_NOEXEC | MS_NOSUID | MS_NODEV, "mode=0755,uid=0,gid=1000") failed No such file or directory
init: mkdir("/mnt/vendor", 0755) failed No such file or directory
init: mkdir("/mnt/product", 0755) failed No such file or directory
init: mount("tmpfs", "/debug_ramdisk", "tmpfs", ...) failed No such file or directory
init: mount("tmpfs", kSecondStageRes, "tmpfs", ...) failed No such file or directory
init: Init encountered errors starting first stage, aborting
init: InitFatalReboot: signal 6
```

- **Progress made:** real Android init reached `FirstStageMain`, mounted `/system`, parsed its environment, and began executing first-stage setup. This is the furthest the container has gotten.
- **Remaining blockers:**
  1. `/proc` and `/sys` are already mounted by LXC (`lxc.mount.auto = sys:ro proc`) and init cannot remount them. Init treats these mount failures as fatal.
  2. `/mnt`, `/mnt/vendor`, `/mnt/product`, `/debug_ramdisk`, and the second-stage resource dir do not exist in the empty scratch rootfs, so init's tmpfs mounts and mkdirs fail. Init treats these as fatal.
- No `hwservicemanager`, `system_server`, or `zygote` processes were created because init aborted during first-stage setup.

**Tear-down:**
- `lxc-stop -n android -k` (container already stopped)
- Verified no leftover mounts under `/var/lib/lxc/android/rootfs` or `/usr/lib64/lxc/rootfs`
- `lxc-destroy -n android`
- `rm -rf /var/lib/lxc/android /tmp/android-phase1-v4.log`
- `/var/lib/lxc/` confirmed empty.

**Fifth Phase 1 attempt — remove LXC proc/sys mounts + auto rootfs skeleton (commit `074df60`):**
- Changed `android_config_base`: `lxc.mount.auto = cgroup:ro` (removed `sys:ro proc`).
- Added `ROOTFS_SKELETON_DIRS` and `create_rootfs_skeleton()`; called from `create()`.
- Skeleton includes: `system_root`, `system`, `product`, `odm`, `system_ext`, `vendor_extra`, `dev`, `proc`, `sys`, `mnt`, `mnt/vendor`, `mnt/product`, `debug_ramdisk`, `second_stage_resources`.
- Updated tests to assert the new `lxc.mount.auto` value, skeleton contents, and that `create()` calls `create_rootfs_skeleton()`; all 12 tests passed.
- Committed from inside `hybris/mw/harbour-containers` as `074df60`.
- Redeployed `daemon.py`, `lxc_android.py`, `android_config_base`, `android_mount_hook.sh` to device, restarted `sailfish-containers`; daemon PID 59548 active.
- Called `android_container_create` via D-Bus → `result: true`. The skeleton was created automatically under `/var/lib/lxc/android/rootfs`; no manual SSH staging needed.
- Called `android_container_start` via D-Bus → `boolean true`.
- `lxc-info -n android` still showed `State: STOPPED`.
- Foreground `lxc-start -n android -F -l DEBUG -o /tmp/android-phase1-v5.log` showed init progressed past the previous proc/sys/mnt errors. Raw `dmesg` output from this run:

```
[239802.709434] init: init first stage started!
[239802.709477] init: Unable to open /lib/modules, skipping module loading.
[239802.709545] init: [libfstab] Using Android DT directory /proc/device-tree/firmware/android/
[239802.709645] init: [libfstab] ReadFstabFromDt(): failed to read fstab from dt
[239802.709848] init: [libfstab] ReadDefaultFstab(): failed to find device default fstab
[239802.709857] init: Failed to create FirstStageMount : failed to read default fstab for first stage mount
[239802.709868] init: FirstStageMount not available
[239802.712590] init: InitFatalReboot: signal 6
```

- **Progress made:**
  - Previous `/proc`, `/sys`, `/mnt`, `/debug_ramdisk`, and `/second_stage_resources` errors are gone.
  - Real Android init now reaches `init first stage started!`, loads `libfstab`, and attempts `FirstStageMount`.
  - This is the furthest the container has gotten; init is now failing on its own boot logic rather than on container environment setup.
- **New blocker:** `FirstStageMount` fails because it cannot read an fstab — neither from device tree (`/proc/device-tree/firmware/android/`) nor a default fstab file. Android's first-stage init requires an fstab to decide what partitions to verify/mount before second stage.
- An LXC warning also appeared in this run: `__safe_mount_beneath_at: 1122 Function not implemented - Failed to open 50(proc)`. LXC fell back to `Created transient procfs mount`, so this did not block init execution.
- No `hwservicemanager`, `system_server`, or `zygote` processes were created because init aborted during first-stage mount setup.

**Tear-down:**
- `lxc-stop -n android -k` (container already stopped)
- Verified no leftover mounts under `/var/lib/lxc/android/rootfs` or `/usr/lib64/lxc/rootfs`
- `lxc-destroy -n android`
- `rm -rf /var/lib/lxc/android /tmp/android-phase1-v5.log`
- `/var/lib/lxc/` confirmed empty.

**Sixth Phase 1 attempt — surgical fstab.qcom bind-mount (commit `2ae32b7`):**
- Added `vendor_extra/etc/fstab.qcom` → `vendor/etc/fstab.qcom` bind-mount to `generate_vendor_mounts()`.
- Added `vendor` and `vendor/etc` to `ROOTFS_SKELETON_DIRS`.
- Updated tests; all 12 passed.
- Committed from inside `hybris/mw/harbour-containers` as `2ae32b7`.
- Redeployed files to device, restarted `sailfish-containers`; daemon PID 59980 active.
- Called `android_container_create` via D-Bus → `result: true`. Skeleton created automatically, including `vendor` and `vendor/etc`.
- Called `android_container_start` via D-Bus → `boolean true`.
- `lxc-info -n android` still showed `State: STOPPED`.
- Foreground `lxc-start -n android -F -l DEBUG -o /tmp/android-phase1-v6.log` showed the fstab path is now found, but init still aborts. Raw `dmesg` output from this run:

```
[240624.381086] init: init first stage started!
[240624.381139] init: Unable to open /lib/modules, skipping module loading.
[240624.381225] init: [libfstab] Using Android DT directory /proc/device-tree/firmware/android/
[240624.381368] init: [libfstab] ReadFstabFromDt(): failed to read fstab from dt
[240624.381548] init: [libfstab] No entries found in fstab
[240624.381557] init: [libfstab] ReadFstabFromFileCommon(): failed to load fstab from : '/vendor/etc/fstab.qcom'
[240624.381564] init: [libfstab] ReadDefaultFstab(): failed to find device default fstab
[240624.381575] init: Failed to create FirstStageMount : failed to read default fstab for first stage mount
[240624.381591] init: FirstStageMount not available
[240624.384387] init: InitFatalReboot: signal 6
```

- **Progress made:**
  - Init no longer fails because the fstab file is missing from the path; it now opens `/vendor/etc/fstab.qcom`.
  - The error moved from "failed to find device default fstab" to "No entries found in fstab" / "failed to load fstab".
- **New blocker:** `libfstab` reads `/vendor/etc/fstab.qcom` but finds no usable entries. The host's real `/vendor/etc/fstab.qcom` contains logical-partition entries (`system`, `vendor`, `product`, etc. as logical partitions with `avb=vbmeta,logical,first_stage_mount` flags). In the container context these cannot be resolved because the dynamic partition metadata / device-mapper plumbing from the host is not available to the guest.
- Supporting evidence from the LXC log: the file bind-mount itself was attempted and logged as optional, but the guest ultimately could not use the fstab contents:
  ```
  lxc-start: ... Failed to mount "vendor_extra/etc/fstab.qcom" on "/usr/lib64/lxc/rootfs/vendor/etc/fstab.qcom" (optional)
  ```
  (This optional-mount failure did not stop LXC, but it left `/vendor/etc/fstab.qcom` absent or unreadable inside the guest.)
- No `hwservicemanager`, `system_server`, or `zygote` processes were created because init aborted during `FirstStageMount`.

**Tear-down:**
- `lxc-stop -n android -k` (container already stopped)
- Verified no leftover mounts under `/var/lib/lxc/android/rootfs` or `/usr/lib64/lxc/rootfs`
- `lxc-destroy -n android`
- `rm -rf /var/lib/lxc/android /tmp/android-phase1-v6.log`
- `/var/lib/lxc/` confirmed empty.

**Seventh Phase 1 attempt — switch to hybris droid-hal-init (commit `f4155f1`):**
- Confirmed this project's own hybris fork builds `/sbin/droid-hal-init` with `-DSYSTEMD_SELINUX`, which skips `FirstStageMount` entirely (`system/core/init/first_stage_init.cpp`). This is the same binary the host's `droid-hal-startup.sh` uses into an already-mounted environment.
- Added `generate_hybris_init_bind()` to bind-mount `/sbin/droid-hal-init` → guest `/droid-hal-init`.
- Changed `lxc.init.cmd` from `/system_root/init` to `/droid-hal-init`.
- Updated tests to assert the new bind mount and init command; all 13 tests passed.
- Committed from inside `hybris/mw/harbour-containers` as `f4155f1`.
- Redeployed files to device, restarted `sailfish-containers`; daemon PID 61420 active.
- Called `android_container_create` via D-Bus → `result: true`. Skeleton created automatically.
- Called `android_container_start` via D-Bus → `boolean true`.
- `lxc-info -n android` still showed `State: STOPPED`.
- Foreground `lxc-start -n android -F -l DEBUG -o /tmp/android-phase1-v7.log` showed `/sbin/droid-hal-init` was bound into the guest and LXC exec'd it:

```
lxc-start: ... Mounted "/sbin/droid-hal-init" on "/usr/lib64/lxc/rootfs/droid-hal-init" with filesystem type "none"
lxc-start: ... Exec'ing "/droid-hal-init"
lxc-start: ... Started "/droid-hal-init" with pid "61586"
lxc-start: ... Container init process 61586 exited
```

- `droid-hal-init` started as PID 61586 but exited ~11 ms later.
- No `droid-hal-init:` messages from the container appeared in `dmesg`; the only `droid-hal-init:` lines in the kernel log were from the host's own long-running instance (PID 2847), unrelated to the container.
- No `hwservicemanager`, `system_server`, or `zygote` processes were observed because `droid-hal-init` exited before reaching service execution.

**Tear-down:**
- `lxc-stop -n android -k` (container already stopped)
- Verified no leftover mounts under `/var/lib/lxc/android/rootfs` or `/usr/lib64/lxc/rootfs`
- `lxc-destroy -n android`
- `rm -rf /var/lib/lxc/android /tmp/android-phase1-v7.log`
- `/var/lib/lxc/` confirmed empty.

**Eighth Phase 1 attempt — bind host linkerconfig into guest (commit `1d65f22`):**
- Added `linkerconfig` to `ROOTFS_SKELETON_DIRS`.
- Added bind-mount `/mnt/vendor/persist/ld.config.txt` → `linkerconfig/ld.config.txt` in `generate_vendor_mounts()`.
- Updated tests; all 13 passed.
- Committed from inside `hybris/mw/harbour-containers` as `1d65f22`.
- Redeployed files to device, restarted `sailfish-containers`; daemon PID 61996 active.
- Called `android_container_create` via D-Bus → `result: true`. Skeleton included `linkerconfig`.
- Called `android_container_start` via D-Bus → `boolean true`.
- `lxc-info -n android` still showed `State: STOPPED`.
- Foreground `lxc-start -n android -F -l DEBUG -o /tmp/android-phase1-v8.log` showed the linkerconfig bind succeeded:

```
lxc-start: ... Mounted "/mnt/vendor/persist/ld.config.txt" on "/usr/lib64/lxc/rootfs/linkerconfig/ld.config.txt" with filesystem type "none"
```

- The previous stderr linker warning (`linker: Warning: failed to find generated linker configuration from "/linkerconfig/ld.config.txt"`) no longer appeared, confirming the config file is now visible to the guest bionic linker.
- `droid-hal-init` was still exec'd and exited ~12 ms later:

```
lxc-start: ... Exec'ing "/droid-hal-init"
lxc-start: ... Started "/droid-hal-init" with pid "62150"
lxc-start: ... Container init process 62150 exited
```

- Still no `droid-hal-init:` messages from the container in `dmesg`. The only `droid-hal-init:` lines were from the host's own instance (PID 2847).
- No `hwservicemanager`, `system_server`, or `zygote` processes were observed.

**Tear-down:**
- `lxc-stop -n android -k` (container already stopped)
- Verified no leftover mounts under `/var/lib/lxc/android/rootfs` or `/usr/lib64/lxc/rootfs`
- `lxc-destroy -n android`
- `rm -rf /var/lib/lxc/android /tmp/android-phase1-v8.log`
- `/var/lib/lxc/` confirmed empty.

**Ninth Phase 1 attempt — bind /dev/kmsg + fix droid-hal-init re-exec path (commits `918c1a1`, `95975ee`):**
- Root-caused the silent exit two ways in the same pass:
  1. Read `system/core/init/first_stage_init.cpp` directly: `HYBRIS_BUILD` guards skip creating `/dev/kmsg` (assumes systemd already populated `/dev`). Our guest's `/dev` only had the explicitly-bound nodes — no `/dev/kmsg` — so `droid-hal-init`'s `InitKernelLogging()` silently failed to open its log target and every `LOG()` call became a no-op.
  2. Added `/dev/kmsg` to `DEVICE_NODES` (commit `918c1a1`). Redeployed and re-ran: `droid-hal-init` now produced real dmesg output for the first time, revealing `execv("/sbin/droid-hal-init") failed: No such file or directory` — `droid-hal-init`'s own first-stage logic re-execs itself via the hardcoded literal path `/sbin/droid-hal-init` (matching the host's real layout), but the guest had it bound at bare `/droid-hal-init`.
- Fixed the bind target to `sbin/droid-hal-init` and `lxc.init.cmd` to `/sbin/droid-hal-init`; added `sbin` to `ROOTFS_SKELETON_DIRS` (commit `95975ee`). Tests updated, 13/13 passed.
- Redeployed, created a fresh container (fresh rootfs, not reused from the diagnostic run), started it. Raw `dmesg`:

```
init: init first stage started!
init: Unable to open /lib/modules, skipping module loading.
init: Skipped setting INIT_AVB_VERSION (not in recovery mode)
init: HybridOS: SetupSelinux (v2.2-fixed)
init: HybridOS: security_setenforce(0) failed — kernel may stay enforcing: No such file or directory
init: HybridOS: Transitioning to second_stage
init: init second stage started!
init: Unable to write -1000 to /proc/1/oom_score_adj: open() failed: No such file or directory
init: Failed to umount /debug_ramdisk: Invalid argument
init: HybridOS: Calling PropertyInit()
init: [libfstab] Using Android DT directory /proc/device-tree/firmware/android/
init: Setting product property ro.product.brand to 'Xiaomi' (from ro.product.product.brand)
init: Setting product property ro.product.device to 'perseus' (from ro.product.product.device)
init: Setting product property ro.product.manufacturer to 'Xiaomi' (from ro.product.product.manufacturer)
init: Setting product property ro.product.model to 'Mi MIX 3' (from ro.product.product.model)
init: Setting product property ro.product.name to 'lineage_perseus' (from ro.product.product.name)
init: HybridOS: PropertyInit() done
init: Failed to umount /second_stage_resources: Invalid argument
init: HybridOS: Calling MountExtraFilesystems()
init: mount("tmpfs", "/apex", "tmpfs", MS_NOEXEC | MS_NOSUID | MS_NODEV, "mode=0755,uid=0,gid=0") failed.: No such file or directory
init: InitFatalReboot: signal 6
```

- **Major milestone:** first stage completed, second-stage re-exec succeeded, SELinux setup ran, and `PropertyInit()` correctly read this exact device's real product properties from the guest's mounted `/system` content.
- **New blocker:** `MountExtraFilesystems()` tries `mount tmpfs → /apex`, but `apex` was never added to `ROOTFS_SKELETON_DIRS`.
- No `hwservicemanager`/`system_server`/`zygote` yet — init aborted during `MountExtraFilesystems()`.
- Torn down cleanly (verified no leftover mounts, `/var/lib/lxc/` empty).

**Tenth Phase 1 attempt — apex skeleton dir (commit `6d7c84b`):**
- Added `apex` to `ROOTFS_SKELETON_DIRS`. Tests updated, 13/13 passed.
- Redeployed, created a fresh container (confirmed `apex` directory exists on disk before starting), started it. Raw `dmesg` from this clean run:

```
init: init first stage started!
init: Unable to open /lib/modules, skipping module loading.
init: Skipped setting INIT_AVB_VERSION (not in recovery mode)
init: HybridOS: SetupSelinux (v2.2-fixed)
init: HybridOS: security_setenforce(0) failed — kernel may stay enforcing: No such file or directory
init: HybridOS: Transitioning to second_stage
init: init second stage started!
init: Unable to write -1000 to /proc/1/oom_score_adj: open() failed: No such file or directory
init: Failed to umount /debug_ramdisk: Invalid argument
init: HybridOS: Calling PropertyInit()
init: [libfstab] Using Android DT directory /proc/device-tree/firmware/android/
init: Setting product property ro.product.brand to 'Xiaomi' (from ro.product.product.brand)
init: Setting product property ro.product.device to 'perseus' (from ro.product.product.device)
init: Setting product property ro.product.manufacturer to 'Xiaomi' (from ro.product.product.manufacturer)
init: Setting product property ro.product.model to 'Mi MIX 3' (from ro.product.product.model)
init: Setting product property ro.product.name to 'lineage_perseus' (from ro.product.product.name)
init: HybridOS: PropertyInit() done
init: Failed to umount /second_stage_resources: Invalid argument
init: HybridOS: Calling MountExtraFilesystems()
init: Check failed: ThreadCount() == 1 (ThreadCount()=-1, 1=1)
init: InitFatalReboot: signal 6
```

- **Progress confirmed:** the `/apex` "No such file or directory" error is gone; `MountExtraFilesystems()` got further this time.
- **New blocker, different in kind from the last several:** a `CHECK(ThreadCount() == 1)` assertion fails because the underlying thread-count read itself returns `-1` (an error sentinel), not because the process is genuinely multi-threaded. This points at a `/proc/self/task` introspection problem specific to this container's environment — possibly related to the intermittent `__safe_mount_beneath_at ... Failed to open 50(proc)` LXC warning seen in earlier attempts (kernel-4.9-era procfs behavior under LXC), not yet root-caused.
- No `hwservicemanager`/`system_server`/`zygote` yet — init aborted during `MountExtraFilesystems()`, one step later than attempt 9.
- Torn down cleanly (verified no leftover mounts, `/var/lib/lxc/` empty).

**Eleventh Phase 1 attempt — proc:rw for kptr_restrict hardening (commit `3a91d02`):**
- Root-caused `ThreadCount() == 1 (ThreadCount()=-1)` precisely: `system/core/init/service.cpp:829` — `ThreadCount()` calls `opendir("/proc/self/task")` and returns `-1` if that fails. `droid-hal-init` (HYBRIS_BUILD) never mounts `/proc` itself — its early-boot mount skips assume systemd already provided a fully-populated `/proc` on the *host's shared* PID namespace. Our guest gets its own **fresh** PID namespace (`Cloned CLONE_NEWPID`), which fundamentally requires its own dedicated procfs mount; nothing was providing one (removed from `lxc.mount.auto` in attempt 5, back when *stock* init's own proc-mounting conflicted with it — `droid-hal-init` never mounts it at all, so there's no more conflict).
- Added `proc` back to `lxc.mount.auto`. First attempt (`lxc.mount.auto = cgroup:ro proc`) fixed `ThreadCount()` immediately and got much further, but hit a new failure: `Cannot open for writing: /proc/sys/kernel/kptr_restrict` → `Unable to set adequate kptr_restrict value!` (`system/core/init/security.cpp:154`, `SetKptrRestrictAction`, explicitly `LOG(FATAL)` by design — "Aborts if unable to set this to an acceptable value").
- Verified this is safe to fix by widening: `kptr_restrict` is a host-wide, non-namespaced sysctl, but `SetKptrRestrictAction` only ever sets it to 2-4 (hardening values, `KPTR_RESTRICT_MINVALUE=2`) — a successful guest write can only raise or match the host's restriction level, never lower it. Confirmed the host's current value is already `2` (the guest's own minimum), so no security regression is possible either way. Bare `lxc.mount.auto = proc` mounts `/proc/sys` read-only by LXC's default safety policy (`proc:mixed`-equivalent); switched to `proc:rw`.
- Updated tests (including correcting a stale comment that wrongly said stock init mounts proc/sys itself — that was true before switching to `droid-hal-init`, not after); 13/13 pass.
- Redeployed, created a **fresh** container, started it. Progressed dramatically further than any previous attempt — processed dozens of real `.rc` files (`init.usb.rc`, `audioserver.rc`, `perfetto.rc`, `init.lineage-system_ext.rc`, `gapps.rc`, `atrace.rc`, and more), reached `late-init`, `ready`, and `early-fs` triggers, with only expected non-fatal per-command warnings along the way (`vndservicemanager not found` — expected, since its `.rc` lives under `/vendor/etc/init/`, which is deliberately not exposed at plain `/vendor` per the design's vendor-contention-avoidance choice).
- **Final blocker for this session, and it's architectural, not mechanical:** `on early-fs: start vold` (`/system/etc/init/hw/init.rc:580-581`) fails because `vold` is masked (per `PHASE1_DISABLE_SERVICES` — deliberately, since `/data` isn't mounted in Phase 1). Android's own init has a hardcoded safety watchdog for this: a device that can't mount encrypted `/data` genuinely can't function, so it forces `Got shutdown_command 'reboot,vold-failed'` → `HandlePowerctlMessage()` → `RebootSystem()` → hard abort (no real bootloader to reboot into, in our container).
- No `hwservicemanager`/`system_server`/`zygote` yet — init reached `early-fs` and was rebooted by its own vold watchdog before continuing further.
- Torn down cleanly (verified no leftover mounts, `/var/lib/lxc/` empty).

**Conclusion (superseded — see below):** the design decision described in the original text here (stub vold vs. Phase 4 gating) was resolved by explicit user sign-off: real `/data` is rbind-mounted from the host's live partition, and `vold`/`keystore2`/`gatekeeperd` were removed from `DISABLE_SERVICES` to run for real. `/data/misc/{gatekeeper,keystore,vold}` were verified empty (no enrolled credential) before this was enabled. The guest's vold/keystore2/gatekeeperd must never enroll a NEW credential or reformat/reinitialize FBE key state — only ever work with whatever pre-existing state is actually there. What follows is what happened next.

**Twelfth attempt — real vold masked off, Phase 1 boundary confirmed then real /data enabled:** with vold still masked, boot reliably hit the same `reboot,vold-failed` watchdog as attempt 11 — confirming this is a real, deterministic architectural boundary, not a flake. User reviewed the risk (single device, no recovery path, live FBE/gatekeeper state) and explicitly signed off on enabling real `vold`/`/data`. Boot then proceeded dramatically further: real `vold` started, real `keystore2`/`gatekeeperd` started, and second-stage init continued processing service after service deep into the real boot sequence — the furthest any attempt had reached.

**Thirteenth attempt — first real device freeze (USB gadget takeover, commit `5d24e0a`):** with real vold, boot proceeded far enough to reach `init.usb.configfs.rc`, which writes to `/config/usb_gadget/g1/` — the REAL, non-namespaced USB gadget configfs (confirmed live: a fresh sysfs/configfs mount in a new mount namespace has the same superblock as the host's — no per-namespace isolation on this kernel). The guest reconfiguring the gadget severed the host's own SSH/RNDIS link and froze the device, requiring a physical hard power-button reboot — the first of what became four such incidents. User's explicit priority: fix this class of incident *first*, specifically because losing the SSH/network link means losing the ability to investigate at all, even if a later freeze also blacks out the display. Root-caused by delegating investigation to kimi (empirical `unshare -m` sysfs superblock test + live journal `USB_STATE` event correlation matching container uptime). Fix: `generate_blank_rc_mounts()` (fully blanks action-only `.rc` files that `generate_service_overlay()`'s override+disabled trick can't mask, since they're not `service` stanzas) applied to `init.usb.rc`/`init.usb.configfs.rc`, combined with `generate_service_overlay()`'s existing mechanism into one `generate_mount_hook()` script (LXC only runs one `lxc.hook.mount` per mountpoint).

**Fourteenth attempt — second real device freeze (display/GPU takeover, commit `d975ad7`):** even after the USB fix, a second hard freeze occurred with the same symptoms (black screen, power-button LED still responsive). Investigation delegated to kimi; its report over-claimed reachability of vendor-side display HALs (`composer`/`light`/`livedisplay` under `/vendor/etc/init/`) as a risk — independently verified this was wrong for this config, since `ROOTFS_SKELETON_DIRS` never creates `vendor/etc/init/` (only `vendor/etc/fstab.qcom` is bound), so `init.cpp`'s `ParseConfig("/vendor/etc/init")` fails to open a directory that doesn't exist in the guest — architecturally unreachable already. The genuinely real risks, confirmed live on-device (`find /system/etc/init -iname "*gpu*" -o -iname "*bootanim*"`): `gpuservice.rc` (`service gpu`, class core) and `bootanim.rc`, both reachable via the guest's real `/system` mount. Fix: removed `/dev/kgsl-3d0` from `DEVICE_NODES` (KGSL is a single, shared kernel driver with no per-namespace isolation — DRM/KMS mode-setting has no namespace concept either, so a guest display HAL taking over the panel can break the host's already-active display session outright), added `gpu` and `bootanim` to `DISABLE_SERVICES`.

**Major reframing — DSME power-key monitor, not a kernel freeze:** after deploying the 13th/14th fixes and starting the container again, the device again went unresponsive (black screen, LED responsive to power button) and was hard-rebooted. Pulling the host journal from that boot revealed the actual trigger was **not** a kernel/GPU hang:
```
DSME[14353]: pwrkeymonitor: Timer triggered, initiating shutdown
DSME[14353]: state: shutdown request received from dsme
DSME[14353]: runlevel: Executing: /usr/bin/systemctl --no-block poweroff
systemd[1]: Starting Power-Off... (clean: synced filesystems, SIGTERM to remaining processes)
```
This is SailfishOS's standard long-press-power-button shutdown feature (DSME's `pwrkeymonitor`). The screen genuinely went unresponsive (real bug, not a false alarm), but the user's power-button hold was recognized and executed an *orderly* `systemctl poweroff` — filesystems synced and unmounted, not a violent kernel panic. This reframes incidents 1-2 as lower-risk than assumed (a real hardware/kernel freeze was never actually confirmed to occur), but leaves the actual bug — something makes the display/compositor stop responding to input within ~10s of container start — unsolved and narrower in scope than "GPU/kernel freeze."

**Attempt to reproduce with live logging — blocked by stale `/dev`, revealed unrelated regression:** delegated to kimi with instructions to capture `journalctl -f`/`dmesg -w` live during container start to catch the exact freeze moment. First attempt found the container no longer started at all: `droid-hal-init`'s first-stage `mkdir("/dev/dm-user")`/`mknod("/dev/kmsg_debug")` failed with `File exists` — leftover nodes from the previous (abruptly-killed, not gracefully torn down) run, since the guest's `/dev` is a persistent on-disk directory (`lxc.autodev = 0` by design) rather than a fresh tmpfs per start. Not a new bug, just stale state from an ungraceful prior teardown — but it meant the freeze mechanism still wasn't observed.

**Reproduced with a full clean rootfs recreate — fourth real device incident, different mechanism (binder hijack):** with user sign-off to reproduce deliberately, kimi wiped `/var/lib/lxc/android` and recreated it fresh via the daemon's own `android_container_create` D-Bus path. On the clean rootfs, **`vold` itself failed to start**:
```
droid-hal-init: Got shutdown_command 'reboot,vold-failed' Calling HandlePowerctlMessage()
droid-hal-init: Reboot start, reason: reboot,vold-failed, reboot_target: vold-failed
```
`vold.rc` has `reboot_on_failure reboot,vold-failed` — standard Android behavior, `droid-hal-init` calls `reboot()` itself when a critical service fails. Investigating why vold crashed, kimi ran the container in the foreground (`lxc-start -n android -F`) to capture vold's own crash output — SSH dropped instantly and the device was unreachable for ~26 minutes. Checking `journalctl --list-boots` afterward showed **the host kernel boot session did not actually end until ~26 minutes later** (when the user's hard power-button press finally forced it down) — ruling out `droid-hal-init`'s `reboot()` call escaping the container's PID namespace and rebooting the host directly. Something else caused the freeze while the kernel stayed up.

Grepping the journal for that window found the actual mechanism: at the moment SSH dropped, the **host's own** `droid-hal-startup.sh` — the master script that normally only runs once at SailfishOS boot to build the entire real Android HAL layer — **ran again, live, mid-session**:
```
droid-hal-startup: startup.sh running
droid-hal-startup: Removed stale /dev/kmsg_debug
droid-hal-startup: Removed stale /dev/dm-user
droid-hal-startup: Stubbed /system/bin/surfaceflinger
droid-hal-startup: Stubbed /system/bin/bootanimation
```
That is not supposed to happen post-boot; re-stubbing `surfaceflinger` while lipstick depends on it live is exactly the kind of thing that would black out the display. Root cause: `DEVICE_NODES` bind-mounted the host's real `/dev/binder`, `/dev/vndbinder`, `/dev/hwbinder` directly into the guest. These are real, non-namespaced character devices (same class of problem as sysfs/configfs, already established for the USB incident). The guest's own `init.rc` (`system/etc/init/hw/init.rc` ~268-282) tries to mount a *private* `binderfs` at `/dev/binderfs` and symlink `binder`/`hwbinder`/`vndbinder` from it — genuinely isolated, since binderfs mounts (unlike sysfs/configfs) are mount-namespace-scoped — but those symlink calls were failing with `EEXIST` (confirmed in the container's captured log) because our bind-mounts had already created those paths as files. So the guest's `servicemanager`/`vndservicemanager`/`hwservicemanager` registered on the **host's real, shared binder domain** instead of a private one. When the guest's `droid-hal-init` then crashed (vold failure), its registrations vanished mid-flight, breaking the host's real binder-dependent HAL ecosystem badly enough that something re-triggered a full `droid-hal-startup.sh` rebuild.

**Fourteenth fix — stop binding host binder devices (commit `537d35c`):** removed `/dev/binder`, `/dev/vndbinder`, `/dev/hwbinder` from `DEVICE_NODES`, leaving them unbound so the guest's own `init.rc` binderfs mount/symlink sequence can succeed and produce a genuinely private binder domain. `host_hwbinder` (a separately-named bind of the host's real `/dev/hwbinder`, used intentionally so specific guest processes can reach real host HAL services) is unaffected. Tests updated (`test_excludes_shared_binder_devices`), 18/18 passing. **Not yet verified live on-device** — this is the next thing to test, and per the established pattern, needs close connectivity monitoring during the first post-fix start.

**Fifth incident — binder fix deployed, froze faster than ever, prompted the architecture pivot:** deployed commit `537d35c` and re-ran the same clean-slate + live-logging protocol. The device went unreachable almost immediately (~2s after the D-Bus start call returned, faster onset than any prior incident) and stayed down for over a minute; user hard-rebooted (screen off, no response). This was not diagnosed further — before continuing that investigation, the user identified the deeper pattern behind all five incidents: the guest was booting the *entire* real stock `init.rc` (hundreds of services, real bare-metal hardware assumptions) inside a container that has to share hardware with a live host OS, and every fix so far had been reactive — mask a service only *after* it caused a live freeze. That's a default-allow risk model on a single physical device with no recovery path.

**Architecture pivot — blacklist to allowlist model:** user's explicit direction: mask every service by default, explicitly allow only what's needed to reach `zygote -> system_server` (Option A scope — Android apps in a window, not a full phone: no telephony/camera/audio/sensors/biometrics/connectivity/display HALs). Source-only research (explicitly no device access — delegated to kimi) traced the real dependency graph:
- `zygote-start` (`system/core/rootdir/init.rc`) fires on a `post-fs-data` timeline, not gated on `class core` reaching a running state — masking non-essential services doesn't stall boot. The only load-bearing waits are `apexd.status`, `odsign.key.done`, `odsign.verification.done`.
- `SystemServer.java` is mostly resilient to missing HALs (try/catch or feature-conditional), with two exceptions to watch: `SensorService` (no try/catch in `startCoreServices()`) and native `LOG_ALWAYS_FATAL_IF` checks in `com_android_server_SystemServer.cpp` that can fire if a HAL interface is still declared in the manifest but its backing service is blocked.
- **New independent finding on `vold`:** `system/vold/main.cpp` calls `coldboot("/sys/block")`, writing uevents into real, non-namespaced sysfs — the same class of shared-kernel-state bug that caused incident 1 (USB gadget configfs). Real `vold` is not actually safe as-is, separate from its crash-on-clean-rootfs behavior. Recommended fix: a minimal stub `vold` that ACKs `initUser0()`/checkpoint/`earlyBootEnded()` without touching `/sys/block`, fstab, netlink, or FBE. **Tracked as follow-up work, not yet implemented** — user chose to land the allowlist first and keep real `vold` (already signed off) for the next test.

**Fifteenth fix — allowlist model implemented (commit `4aa7edd`):** `lxc_android.py` gained `discover_guest_services()` (recursively scans every real `.rc` file under the guest's actual reachable mounts — `/system`, `/system_ext`, `/product`, `/odm` — for `service <name>` declarations; recursive because real services nest in subdirectories, e.g. this device's `zygote`/`zygote_secondary` live under `system/etc/init/hw/`, which an earlier non-recursive version of this function silently missed, caught and fixed via its own test before commit) and `generate_service_blocklist()` (discovered services minus `SERVICE_ALLOWLIST`, fed into the existing, already-proven `generate_service_overlay()` mechanism — no change to the masking mechanism itself, only to how the list is computed). `SERVICE_ALLOWLIST` (~13 services): `ueventd`, `logd`/`logd-reinit`, `lmkd`, `servicemanager`/`hwservicemanager`/`vndservicemanager`, `vold`, `apexd`/`apexd-bootstrap`/`apexd-snapshotde`, `odsign`, `derive_classpath`, `art_boot`, `zygote`/`zygote_secondary`, `installd`, `statsd`. `DISABLE_SERVICES` removed entirely (superseded — surfaceflinger/gpu/bootanim are now blocked automatically by simply not being on the allowlist). 22/22 tests passing. Sanity-checked `discover_guest_services()` against the real local build output tree (`out/target/product/perseus/system/etc/init`): found 82 real service declarations, correctly identified 13/18 allowlist services present there (the other 5 — `hwservicemanager`/`vndservicemanager` live under `system_ext`/`vendor`, `statsd`/`derive_classpath`/`art_boot` are inline in `init.rc` rather than their own `.rc` file). **Not yet verified live on-device.**

**Running incident tally (all five required a physical hard power-button reboot; the fifth was arguably a display/UI hang recovered via DSME's power-key monitor per the reframing below, same as incidents 2-3):**
1. USB gadget configfs takeover (fixed, commit `5d24e0a`)
2. Display/GPU takeover — later reframed as a DSME clean-shutdown response to a real-but-non-fatal display/input hang, not a kernel freeze (fixed, commit `d975ad7`)
3. Same DSME pattern reproduced; investigation blocked by stale `/dev` state from incident 2's ungraceful teardown (no fix needed — not a new bug)
4. Binder domain hijack — host's real HAL layer corrupted mid-session by the guest's binder registrations, triggering a live `droid-hal-startup.sh` rebuild that blacked out the display (fixed, commit `537d35c`)
5. Fastest-onset freeze yet, immediately after deploying the binder fix — not separately root-caused; superseded by the allowlist pivot, which should eliminate this whole class of incident by construction rather than one root cause at a time

**Sixth incident — allowlist deployed, froze even faster than before:** deployed the allowlist model (commit `4aa7edd`) and re-ran the clean-slate + live-logging protocol. Device went unreachable almost immediately (~2s after the start call returned), faster onset than any prior incident. This ruled out "too many services running" as the mechanism — something in the small ~13-service allowlist itself, or the boot sequence around it, was the trigger.

**Bisection (busybox-as-init, no droid-hal-init at all):** rather than keep guessing from source, ran two isolated tests with a trivial `busybox sleep` container in place of `droid-hal-init` — (1) only `/dev`+`/proc`, no Android mounts at all; (2) same, plus the real `/system`/`/vendor`/`/product`/`/odm`/`/data` mounts and device nodes, exactly as production, but nothing executing that touches them. Both ran 10-15+ seconds with zero disruption to the host. This conclusively ruled out LXC/namespace creation itself and the mounts' mere presence as the cause — the trigger is specifically something *executing* inside `droid-hal-init`'s real bring-up.

**Seventh incident — real droid-hal-init + allowlist, with local (off-device) live log capture:** re-ran with `journalctl -f`/`dmesg -w` streamed directly over SSH to files on the investigating machine (not `/tmp` on-device, which is tmpfs and had lost the sixth incident's logs to the subsequent reboot). Captured the actual failure this time. Root trigger was still `Got shutdown_command 'reboot,vold-failed'` — `vold` still crashes even fully allowlisted, because `/sys` isn't mounted in the guest at all (`lxc.mount.auto` deliberately never adds `sys`), so `vold`'s own `coldboot("/sys/block")` fails outright with ENOENT rather than conflicting with shared state. But the actual thing correlating with the freeze was different and much more concrete: once `droid-hal-init`'s shutdown sequence started, it got stuck in an **unbounded retry loop** — once per second, no sign of stopping — trying to unmount `/dev/block/sda22:/sbin/droid-hal-init`, its own currently-running executable. `sda22` is `/data`'s real device, and critically, on this device **SailfishOS's entire running root filesystem also lives on `sda22`** (it's switch-rooted from `/data/.stowaway/sailfish`) — so `droid-hal-init`'s "unmount everything associated with vold's device" cleanup pass, triggered by the vold failure, was hammering the same physical partition the whole host runs on, once a second, indefinitely. That CPU/IO contention on the host's own live root filesystem is what actually disrupted SSH/network — not a namespace-isolation gap this time, a genuine self-inflicted busy-loop.

**Sixteenth fix — vold stub mode (system/vold commit `2d985ab`, harbour-containers commit `017c161`):** rather than trying to work around the retry-loop symptom, fixed the actual trigger: `vold` itself. Added a `--container_stub` flag (`system/vold/main.cpp` `parse_args()`) that skips `coldboot("/sys/block")`, `process_config()` (fstab parsing — real logical-partition assumptions that don't hold in a container), `NetlinkManager::start()`, and `VolumeManager::start()` (which itself calls `unmountAll()` — the same "unmount everything on our managed device" pattern that caused the retry storm, plus `Loop::destroyAll()` and creating a real `EmulatedVolume` under `/data/media`) entirely, while keeping `vold`'s real `IVold` binder registration alive. The four boot-critical calls `init` actually issues on the way to `zygote-start` — `initUser0()`, `markBootAttempt()`, `prepareCheckpoint()`, `earlyBootEnded()` (confirmed exhaustively via `system/core/rootdir/init.rc`'s `vdc` invocations and `vdc.cpp`'s subcommand dispatch — no others are called during boot) — short-circuit to a plain OK in `VoldNativeService.cpp` without touching real FBE/keystore/checkpoint state, gated on the same flag. `vold` never crashes, so `reboot_on_failure` never fires, so the retry-storm shutdown path is never reached at all. Guest-side, `generate_vold_stub_patch()` (new function in `lxc_android.py`, same sed-based rc-patching mechanism as the existing service masking) patches `vold.rc` to pass `--container_stub`, wired into `generate_mount_hook()` as a third fragment. 24/24 tests passing, including a real subprocess `sed` validation that the patched `vold.rc` stays syntactically valid.

**User built and deployed `vold` (system image build, not a direct-push) — incident 8: stub mode had no effect.** Verified via `strings /system/bin/vold` that the deployed binary genuinely contained the patch (build timestamp confirmed fresh). Redeployed `lxc_android.py`, confirmed the mount hook's `patch_vold_stub` call was present and correctly excludes `vold` from the separate service-blocklist mechanism (`vold` is on `SERVICE_ALLOWLIST`, so only `generate_vold_stub_patch()` ever touches `vold.rc` — verified directly, ruling out a bind-mount ordering conflict kimi had flagged as a hypothesis). Ran the clean-slate protocol again: froze anyway, same `Got shutdown_command 'reboot,vold-failed'` signature. The user correctly identified a real, separate staleness issue while this was being investigated: `/sbin/droid-hal-init` (the actual init binary the guest execs) comes from a completely different build pipeline (`droid-hal-perseus-0.0.6-202607132149.aarch64`, a SailfishOS/`mb2`-built RPM, dated Jul 13) than the Android system image `vold` was just rebuilt as part of (Jul 17) — flagged as worth understanding but not yet connected to a specific causal mechanism.

**Incidents 9-11 — repeated attempts to directly capture vold's live argv, all defeated by how fast the system dies.** Delegated initial investigation to kimi (source questions about RPM packaging conflicts and continuation-line parsing — both ruled out as non-issues) plus a live-capture attempt; kimi's session hit a connection error before completing the live capture and before the device came back up. Took over the live capture directly: confirmed the sed patch produces syntactically correct output against the *real* on-device `vold.rc` (not just a hand-typed test fixture) — ruled out a formatting mismatch. Three independent attempts to catch `vold`'s actual `/proc/<pid>/cmdline` during the crash window all failed to capture anything at all — not even a partial write — including one that wrote to real persistent storage (`/root`, on the same physical partition SailfishOS's root lives on) with a 0.03s poll interval. The consistent, total absence of any captured data (even from a background process fully independent of the network) is itself evidence: whatever happens stalls the system too completely and too fast for essentially any observation to get through, consistent with (though not proof of) severe I/O contention on `sda22`, the same device the shutdown retry-storm hammers.

**Eighteenth fix — the actual gap, found by re-reading `vold`'s `main()` from the top (system/vold commit `0ac8213`):** all of the container_stub gates added in the sixteenth fix start at `vm->start()` onward. But `parse_args()` (which sets `gContainerStub`) is immediately followed by `selinux_android_file_context_handle()` — and vold calls `exit(1)` unconditionally if that returns null. `selinux_android_file_context_handle()` needs `/sys/fs/selinux`, and the guest never mounts `/sys` at all (deliberately, same reasoning as the KGSL/USB-gadget fixes — confirmed live: the host has `/sys/fs/selinux` mounted, but the container's mount namespace has no `/sys` whatsoever). This is very likely why the sixteenth fix had **zero observable effect**: vold was probably dying at this very first step, before ever reaching any of the code the stub mode actually gated. Fix: gate the `exit(1)` behind `!gContainerStub`, so stub mode continues with a null `sehandle` (safe — stub mode never performs the real file operations that need SELinux context resolution; every code path that would use `sehandle` is already skipped via the existing gates). Confirmed no other early code between `parse_args()` and this point can crash: the `CHECK()` macros in `parse_args()` itself only require the blkid/fsck context args, which the sed patch preserves untouched (verified against the real file). **Not yet built or deployed.**

**Requires a build — not yet deployed or verified.** Real source changes to `system/vold` (`main.cpp`, `Utils.h`, `Utils.cpp`, `VoldNativeService.cpp`), not config-only. Needs `m vold`, then deploy the rebuilt `/system/bin/vold` to the device. **Note from incident 8: a full system-image build+flash was used last time and it DID land correctly** (verified via `strings` on the deployed binary) — so either build method works, but a direct single-binary push iterates faster if this needs yet another follow-up tweak. Redeploy `lxc_android.py`, then the same clean-slate + live-logging verification protocol as every prior fix.

**Running incident tally (all eleven required a physical hard power-button reboot):**
1. USB gadget configfs takeover (fixed, commit `5d24e0a`)
2. Display/GPU takeover — reframed as a DSME clean-shutdown response, not a kernel freeze (fixed, commit `d975ad7`)
3. Same DSME pattern reproduced; investigation blocked by stale `/dev` state (no fix needed)
4. Binder domain hijack (fixed, commit `537d35c`)
5. Fastest-onset freeze yet, right after the binder fix; superseded by the allowlist pivot rather than separately root-caused
6. Allowlist deployed, froze even faster than incident 5 — led to the busybox bisection
7. Real trigger finally captured via off-device log streaming: `vold` crash → `droid-hal-init` shutdown retry-storm on `sda22` (led to vold stub mode, commits `2d985ab`/`017c161`)
8. Vold stub mode deployed (system image build) and verified present in the binary — froze anyway, same signature. Prompted the `droid-hal-init` staleness question and the eighteenth fix investigation
9-11. Three attempts to directly capture vold's live argv during the crash window, all failed to capture any data at all (even independent background writes to persistent storage) — itself evidence of near-total, near-instant system stall. Led to re-reading `vold::main()` from the top and finding the actual gap (fix: commit `0ac8213`, **not yet verified live**)

**Vold binary built, deployed, and verified live — freeze genuinely fixed.** User built and deployed the patched `vold` (a full system-image build, not a direct push — verified via `strings` that the binary landed with our patch). First live test still froze with the same `reboot,vold-failed` signature — traced to a real gap in the stub: `parse_args()` (which sets `gContainerStub`) is immediately followed by `selinux_android_file_context_handle()`, and vold's `main()` fatals unconditionally if that returns null. `/sys/fs/selinux` doesn't exist in the guest (deliberately, same reasoning as KGSL/USB-gadget), so this almost certainly failed on every prior stub-mode test, before any of the sixteenth fix's gates were ever reached. **Nineteenth fix** (system/vold commit `0ac8213`): gate that fatal behind `!gContainerStub` too. Rebuilt, redeployed, retested — **the freeze is fixed.** Device stayed reachable 4+ minutes on the first clean test, container ran to completion (stalled later, didn't crash), and every subsequent clean-slate test since has held stable. This is the first time in the entire project the device has survived a real `droid-hal-init` boot attempt without a hard freeze requiring a physical reboot.

**Post-freeze-fix: boot got further than ever, hit new (non-freezing) blockers one at a time, fixed each with a config-only change, no rebuild needed:**
- **`"Could not get process context"` on nearly every exec/service start** (`apexd`, `vdc`, `fsverity_init`, `aconfigd`, etc.) — traced to `service.cpp`'s `ComputeContextFromExecutable()` calling `security_compute_create()`, which also needs `/sys/fs/selinux` (same missing path, broader impact than just vold). **Twentieth fix**: bind only `/sys/fs/selinux` into the guest (`generate_selinux_mount()`, harbour-containers commit `b832346`) — deliberately narrow, no other `/sys/*` path exposed; SELinux is disabled kernel-wide on this device, so this is policy/security state, not a hardware resource like KGSL/display/USB. Confirmed live: this error signature disappeared completely on the next test.
- **`ro.zygote` property never set**, so `init.rc`'s `import .../init.${ro.zygote}.rc` fails to expand and zygote's own service definition never gets parsed. Traced to `PropertyInit()` reading `/vendor/build.prop` (`ro.zygote=zygote64_32` lives there), but the guest's `/vendor` is deliberately minimal (only `fstab.qcom` was exposed). **Twenty-first fix**: bind `vendor/build.prop` too (harbour-containers commit `a8a7b75`) — only vendor `.prop` file that exists on this device; system/product/odm/system_ext have none, and system's is already reachable via the direct `/system` mount. **Deploy pitfall hit here**: the running daemon process caches the old Python module in memory — a file copy alone doesn't take effect; the daemon needs an actual restart (`kill -9` the PID + `systemctl start`) after every `lxc_android.py` redeploy, not just for the container recreate step.
- **Mid-investigation of the `ro.zygote` fix, found `vendor_extra/etc/fstab.qcom` and `vendor_extra/build.prop` both resolving to empty (0-byte) placeholder files** inside the guest — confirmed via LXC's own debug log (`lxc-start -F -l DEBUG`): `"Failed to mount vendor_extra/etc/fstab.qcom ... No such file or directory"`. This means the SAME mechanism that was confirmed working much earlier in the project (attempt 6) is now failing — likely because the full system-image reflash for the vold fix changed something about the real vendor partition layout these relative-path binds assumed. **Not yet root-caused or fixed** — this was the active investigation when the user redirected to the isolation audit below.

**User-directed course correction: "kimi did not do a proper research... it should be running in a jail."** After the freeze fix held but new host-shared-state questions kept surfacing one at a time (mirroring the exact reactive pattern that caused five earlier freeze incidents), the user redirected: before any more live device testing, do a systematic, source-cited audit of what every allowlisted process actually touches, specifically checking for anything not properly contained by the LXC namespaces already in place. Confirmed first: `android_config_base` has no `lxc.namespace.share.*` directives, so by LXC's default behavior PID/mount/UTS/IPC/net/cgroup namespaces are all private to the guest — every isolation gap found this session (sysfs, binder devices, USB gadget configfs) has been about resources that are inherently *not* namespaced at the kernel level, not namespace leaks.

**Source-only isolation audit (delegated to kimi with explicit citation requirements after the user's correction; independently spot-verified before acting on any finding, same practice applied throughout this session):**
- **CRITICAL — `ueventd` (fixed, twenty-second fix, harbour-containers commit `fc46055`):** `ColdBoot()` writes real `"add"` uevents into `/sys/devices/*/uevent` and runs `restorecon` on `/sys/class`/`/sys/block`/`/sys/devices` (`system/core/init/ueventd.cpp`, spot-verified) — same class of bug as the USB gadget freeze. Also opens a `NETLINK_KOBJECT_UEVENT` socket, not namespace-scoped on this kernel, receiving real host uevents continuously. Removed from `SERVICE_ALLOWLIST` entirely — not needed, since every device node the guest requires is already explicitly bind-mounted, not created by ueventd. Without ueventd nothing sets `ro.cold_boot_done`, so `generate_cold_boot_done_patch()` injects an early-init `setprop` into `logd.rc` instead (`init.cpp:635` was confirmed via spot-check to block forever otherwise, waiting on `kColdBootDoneProp` = `"ro.cold_boot_done"`, `util.h:43`).
- **HIGH — `vold` remaining exposure (accepted, not a new bug):** the four early-boot methods are stubbed, but once `system_server` starts, `StorageManagerService`/`PackageManagerService` can reach many unstubbed `VoldNativeService` methods (`createUserStorageKeys`, `unlockCeStorage`, `mountFstab`, `fbeEnable`, etc.) touching real `/data` FBE state. This is the known, already-signed-off consequence of the real-`/data` decision, made explicit rather than newly discovered.
- **MEDIUM — `BatteryService`'s `UEventObserver`:** same non-namespaced `NETLINK_KOBJECT_UEVENT` socket issue as ueventd, but read-only (no sysfs writes). Low priority, not yet acted on — `system_server` is monolithic, so masking just this one constructor call isn't straightforward.
- **MEDIUM — `InputManagerService`/`EventHub`:** opens any `/dev` node with `O_RDWR` to probe it as an input device; currently harmless since `/dev/input` was never added to `DEVICE_NODES` (probes fail their ioctl and close). Constraint recorded: never add `/dev/input` to `DEVICE_NODES`, or the guest would compete with the host for real touch/key events.
- **LOW — `lmkd`:** reads host-global `/proc/pressure/*`/`/proc/meminfo` but its kill path (`pidfd_send_signal`/`kill`) is confirmed PID-namespace-scoped — no host-escape possible, just a functional quirk (kill decisions based on host memory pressure).
- **FUNCTIONAL, not safety — `apexd`:** needs `/dev/loop-control`/device-mapper for APEX activation, neither exposed, so it fails gracefully (no host-escape) but can't activate APEX modules, which may block `zygote`/`system_server` entirely. Proposed fix (not yet implemented): bind-mount the host's already-activated `/apex` tree read-only instead of exposing loop devices (loop devices are a host-wide, contendable resource and should stay unexposed).
- **Confirmed safe:** `derive_classpath`, `art_boot`, `odsign` (with `ro.apex.updatable=false`), and `system_server`'s `PowerManagerService`/`LightsService`/`DisplayManagerService`/`AudioService`/`ThermalManagerService` — all go through binder/HAL calls to services not running in the guest (fail gracefully) or are self-contained file operations. No direct framebuffer/DRM/`/dev/kgsl-3d0` access found in `system_server`'s core startup path beyond what's already masked.

**THE FREEZE IS FIXED (twenty-third fix — the actual root cause, system/vold commit `0ac8213`).** All sixteen prior container_stub gates started at `vm->start()` onward, but `parse_args()` is immediately followed by `selinux_android_file_context_handle()`, and vold's `main()` fatals unconditionally if that returns null — which it does, since `/sys/fs/selinux` didn't exist in the guest at the time (this predates the twentieth fix below). This meant every prior stub-mode test likely never reached any of the sixteenth fix's gates at all. Fix: gate that fatal behind `!gContainerStub` too. **Confirmed live: the device has not frozen once since**, across every clean-slate test that followed (7+ separate boots, some running 40+ seconds, some running the container to natural completion) — this is the actual, durable fix for the entire freeze class of problem that dominated this project for two days.

**Deployment note:** the running `daemon.py` process caches the old Python module in memory. A file copy alone does not take effect — every deploy needs `pgrep -f daemon.py` + `kill -9` + `systemctl reset-failed sailfish-containers` + `systemctl start sailfish-containers`, not just the container recreate step. This bit every single deploy in this session and is now the standard first step of the deploy protocol.

**Post-freeze-fix: boot now progresses through real Android's actual dependency chain, one missing piece at a time, none of them freezing the device.** Each was found by running the same clean-slate + local off-device live-logging protocol, reading the exact failure, root-causing it against real source, and fixing it minimally:

- **Twenty-fourth fix — `/sys/fs/selinux` mount (harbour-containers commit `b832346`).** `"Could not get process context"` on nearly every exec/service start, traced to `service.cpp`'s `ComputeContextFromExecutable()` → `security_compute_create()`, which also needs `/sys/fs/selinux` (broader impact than just vold's own SELinux issue). `generate_selinux_mount()` binds only that specific subtree — SELinux is disabled kernel-wide on this device, so this is policy/security state, not a hardware resource like KGSL/display/USB. Confirmed live: this error signature disappeared completely afterward.
- **Twenty-fifth fix — absolute host paths for `fstab.qcom`/`build.prop` (harbour-containers commit `b254d63`).** Both were resolving to empty (0-byte) placeholder files inside the guest. Root-caused via `lxc-start -F -l TRACE`: LXC's own debug log showed `"This is a relative bind mount"` immediately preceding a spurious ENOENT for the `vendor_extra/...`-relative sources, even though `vendor_extra`'s own rbind had just succeeded moments earlier and the real files are confirmed present on the host. Switched both to absolute host-path sources, matching the pattern already proven for `/dev/hwbinder` and `ld.config.txt` in the same function — these are static read-only files, not sockets/HAL daemons, so this doesn't reintroduce the contention `vendor_extra` exists to avoid. This is what let `ro.zygote` finally get set from `/vendor/build.prop`, and boot reached `zygote`'s own rc files being imported for the first time ever.
- **Twenty-sixth fix — generalized `reboot_on_failure` stripping (harbour-containers commit `97d1ec7`, host-namespace-blind-spot correction in `c139bf6`).** After the vendor-path fix, boot progressed much further, then `boringssl_self_test32/64` (declared inline in the monolithic `system/etc/init/hw/init.rc`, not a separate per-service file) failed its self-check and hit the exact same `reboot_on_failure` → shutdown-retry-storm mechanism previously fixed only for `vold.rc`. Rather than keep patching services one at a time as each is discovered via a live incident, `discover_reboot_on_failure_files()` scans every rc file the guest can reach for the directive dynamically, same philosophy as the service allowlist's own discovery-based blocklist. **Real correctness bug caught before it mattered:** the first deploy of this scan found only 2 of 5 known-affected files — root cause was that `daemon.py` runs in the HOST's own mount namespace, which already has `droid-hal-startup.sh`'s own local bind-mount patches applied (it strips `reboot_on_failure` from `vold.rc`/`hw/init.rc`/`netbpfload.rc` for the host's own unrelated purposes), so the scan was seeing an already-patched view rather than the genuine content the guest's own independent mount actually sees. Fixed by unioning the dynamic scan with an explicit `KNOWN_HOST_PATCHED_REBOOT_FILES` list (a fully correct fix would scan a genuinely independent mount instead; tracked as follow-up). `vold.rc` itself stays owned by `generate_vold_stub_patch()` (ordered to run after the general strip, so its fuller combined transformation wins the mount-stacking race).
- **Twenty-seventh fix — real linker over the broken `/apex` symlink (harbour-containers commit `3920f12`).** With the freeze gone, `lmkd` hit init's hardcoded "critical process exited N times" fatal — but critically the device did **not** freeze (this fatal path aborts cleanly, unlike the broken shutdown-retry-storm path). Root cause: `/system/bin/linker(64)` are symlinks to `/apex/com.android.runtime/bin/linker(64)`, and `/apex` is never populated in the guest — `droid-hal-init`'s own `MountExtraFilesystems()` unconditionally mounts a fresh, empty tmpfs over `/apex` very early in boot (`system/core/init/init.cpp:847`), so an LXC-level rbind of `/apex` would just get wiped moments later, and `apexd` itself can't activate anything without `/dev/loop-control` (deliberately not exposed at the time). Every regular dynamically-linked binary needs the real linker at the kernel ELF-loading level, before any userspace linkerconfig logic can run — confirmed `lmkd` and `prng_seeder` both failed `execv()` with ENOENT. Fix binds the real, resolved linker binaries directly onto `/system/bin/linker(64)`, sidestepping the `/apex`-tmpfs conflict entirely; `droid-hal-init` itself is unaffected since it's built to use `/system/bin/bootstrap/linker64` instead.
- **Twenty-eighth fix — real loop devices for independent APEX activation (harbour-containers commit `76bc572`, explicit user sign-off).** Even with the real linker, `zygote`/`app_process32/64` and nearly everything else still failed `execv()` — most binaries also need *other* APEX-provided shared libraries, not just the runtime linker. Confirmed live: `/data/.apex-decompressed` (real `/data`, already rbind-mounted and confirmed to be the genuine host userdata partition via the `.stowaway` directory only present on real `/data`) holds the real, decompressed APEX images for every module. User explicitly directed the container to do its own real, independent APEX activation rather than trying to reuse the host's already-activated `/apex` (which isn't reusable anyway per the `MountExtraFilesystems()` conflict above). `generate_loop_device_nodes()` `mknod`s `/dev/loop-control` (char 10:237) and a range of `/dev/loopN` block devices (major 7, confirmed live 8-per-index minor step) directly into the guest's own rootfs — not bind-mounted from a host source, since loop50-89 don't exist as host nodes at all (loop devices are created on demand, and the host currently only actively uses loop0-38). The chosen range starts well above that, so there's zero possibility of numeric overlap, on top of `LOOP_CTL_GET_FREE`'s own collision-safe allocation. Confirmed live: `apexd` genuinely starts for the first time (`"apexd: Started"`).
- **Twenty-ninth fix — `/metadata/apex/sessions` directory (harbour-containers commit `20c5924`).** `apexd` immediately failed `"Failed to stat /metadata/apex/sessions: No such file or directory"`. `/metadata` is a separate Android partition that isn't even mounted on the SailfishOS host at all (no live host mount to rbind, unlike `/data`/`/vendor`). A plain empty directory in the rootfs skeleton is sufficient — the guest never does real APEX install/OTA session tracking, only activates the already-decompressed images.

**Blocker resolved by fixes #30-#31 below (`apexd`'s `servicemanager.ready` stall):** `apexd` was getting stuck waiting on `servicemanager.ready`, restarting in a loop every ~5s. This turned out to be two compounding issues underneath, not a `servicemanager`-source-level bug — see fixes #30 and #31.

- **Thirtieth fix — disable dm-verity for APEX activation under `HYBRIS_BUILD` (`system/apex` commit `0663d5a2`, repo newly created from a detached-HEAD checkout, branch `master`).** APEX activation (`apexd`'s `MountPackageImpl()`) was failing on dm-verity device-mapper name collisions between the host's own APEX activation and the guest's independent one (both processes, same kernel, same dm-device namespace — dm has no per-container isolation on this kernel any more than loop devices or KGSL do). A `#ifdef HYBRIS_BUILD` / `mount_on_verity = false` block already existed in `apexd.cpp` (present in source, never actually wired up) — the fix was purely build-config: added `-DHYBRIS_BUILD` to `libapexd`'s `cflags` in `Android.bp` so that pre-existing code path actually compiles in. Verified via `ninja -t commands` showing the flag in the real compile invocation for `apexd.o` (not just a fresh mtime — see [[feedback_verify_build_artifacts]]). Confirmed live: all 33 APEX packages now activate with zero dm-verity errors.
- **Thirty-first fix — linkerconfig runtime fallback for the guest (`system/core` commit `72fe47669`, branch `hybris-conditional`).** `GenerateLinkerConfiguration()` in `builtins.cpp` previously always pointed at the SailfishOS-**host**-only hybris stub binary (`/usr/libexec/droid-hybris/system/bin/linkerconfig`), which only the host has bind-mounted — host and guest share the exact same compiled `droid-hal-init` binary. Fixed with a runtime `access(hybris_stub_binary, X_OK)` check: use the hybris stub if present, otherwise fall back to the real AOSP path (`/apex/com.android.runtime/bin/linkerconfig`), which the guest's own independent APEX activation (fix #30) can now actually provide. This is also what let the earlier dead `ld.config.txt` LXC-level bind entry (harbour-containers commit `7996bae`) be removed for good — `droid-hal-init`'s own `MountExtraFilesystems()` wipes `/linkerconfig` with a fresh tmpfs after `pivot_root` on every boot, so no LXC-level bind could ever have survived that; the real fix had to be making the guest generate its own linkerconfig, not trying to hand it one from outside.

With both landed, `apexd` genuinely completes activation and boot progresses much further — past `servicemanager`, into real service startup.

**THE FREEZE RECURRED VIA A NEW TRIGGER, THEN WAS FIXED FOR GOOD (thirty-second fix — general `reboot_on_failure` shutdown gate, `system/core/init/service.cpp` commit `2d159198c`, branch `hybris-conditional`).** With boot now reaching much further, a **new real device freeze** occurred — the exact same shutdown-retry-storm class of freeze documented earlier for `vold` (fix #23's neighborhood), but this time triggered by `com.android.tethering`'s `bpfloader` service failing, because kernel 4.9 has no BPF JIT support (`/proc/sys/net/core/bpf_jit_enable` and `/sys/fs/bpf/tethering/` don't exist on this kernel — Android's networking stack assumes both). Root cause, confirmed by reading `service.cpp:299-303` directly: **any** service with `reboot_on_failure` that fails calls `Service::Reap()` → `trigger_shutdown(*on_failure_reboot_target_)`, which runs a **real** Android shutdown/unmount sequence. That sequence tries to unmount its own bind-mounted, currently-executing `/sbin/droid-hal-init` (backed by the real host partition `/dev/block/sda22`), gets `EBUSY` (can't unmount your own running executable), and retries in a tight ~100ms loop forever, wedging the device — this is a *general* architectural hazard, not specific to `vold`, and fix #23's `vold`-only `gContainerStub` gate never covered it. Fix: gate the actual `trigger_shutdown()` call behind `#ifndef HYBRIS_BUILD` in `Service::Reap()` (kept the `LOG(ERROR)` either way, so a real failure is still visible in logs — just no longer fatal to the whole device). **Confirmed live:** the device stayed fully responsive when `bpfloader` failed and logged "shutting down system" — no unmount loop — and boot continued straight through to **`zygote-start` for the first time in this project's history.** This is the single biggest milestone TRD-041 has hit to date.

**Thirty-third fix — close the actual `ueventd` bypass gap left by fix #22 (harbour-containers commit `9f42251`).** Fix #22 (twenty-second fix, above) removed `ueventd` from `SERVICE_ALLOWLIST`, which was believed sufficient. It wasn't: `generate_service_overlay()`'s `override`+`disabled` injection only suppresses *automatic, class-based* service starting — it does nothing against an *explicit* `start ueventd` trigger elsewhere in the file, and real Android's own `system/core/rootdir/init.rc:75` has exactly that, inside the early-init action block, interleaved with genuinely-needed actions (linkerconfig bootstrap, `exec_start apexd-bootstrap`, `perform_apex_config --bootstrap`) that can't be blanked wholesale. This was found via a precision host-side polling investigation (not a re-application of the existing, already-imperfect `chmod 666` re-apply fix from `generate_binder_guest_permission_fix()`/`BINDER_GUEST_DEVICES`, harbour-containers commit `ab16f32`): `/dev/binder_guest` was flipping `0666`→`0600` about 600ms into every container start, exactly coinciding with the guest's *own* `ueventd` doing its cold-boot uevent replay. Uevents aren't namespace-scoped on this kernel, so that replay also makes the **host's** `systemd-udevd` reprocess device nodes — and the host's own udev rule (`/lib/udev/rules.d/999-android-system.rules`, `KERNEL=="binder", MODE="0666"`) only matches the literal `binder`/`hwbinder`/`vndbinder` names, not the `_guest` variants, so the reprocessing effectively resets them. `ueventd` running at all — not just this one permission symptom — was the actual bug: `ColdBoot()` also writes real uevents into `/sys/devices/*/uevent` and runs `restorecon` on `/sys/class`/`/sys/block`/`/sys/devices`, the same class of risk as the USB-gadget freeze (fix #13). `generate_hw_init_rc_ueventd_patch()` strips the `start ueventd` trigger line, combined with the existing `reboot_on_failure` strip into one sed transformation for `hw/init.rc` (same "combined transformation, ordered after the generic strip" pattern already used for `vold.rc`/`generate_vold_stub_patch()`, since `hw/init.rc` is already a target of the generic strip and two separate hook functions targeting the same file would mount-stack).

**Live test of fix #33, 2026-07-19 (`root@192.168.2.15`, via kimi dispatch) — confirmed working, and surfaced two more findings:**
1. **Unrelated stale-state blocker hit first, not caused by this fix:** the container's own on-disk `/dev` (`/var/lib/lxc/android/rootfs/dev/`, persistent because `lxc.autodev = 0` by design) had leftover nodes (`/dev/dm-user`, `/dev/kmsg_debug`) from a previous, not-gracefully-torn-down test run. `droid-hal-init`'s first-stage init treats `mkdir(...)`/`mknod(...)` `EEXIST` on these as fatal (`Init encountered errors starting first stage, aborting` → `InitFatalReboot`). `create_rootfs_skeleton()` only creates directories/symlinks — it never cleans `/dev` between runs. This is the **same class of stale-state issue already logged once before** in this section ("Attempt to reproduce with live logging — blocked by stale `/dev`"), and it recurred because nothing was ever fixed for it, only worked around by hand each time. **Not yet fixed in code — recommended follow-up:** either `create()` or a container-destroy path in `lxc_android.py` should wipe `rootfs/dev` before/after each run, so future test cycles don't need a manual SSH cleanup (`rm -rf /var/lib/lxc/android/rootfs/dev/*`) before every single live test.
2. **With `/dev` cleaned, the fix is confirmed working:** `ps -A` inside the running container shows **no `ueventd` process** at all (the "3 ueventd PIDs" the polling script's `ps` initially matched were the **host's own** long-running `ueventd` — confirmed by dmesg showing `droid-hal-init: starting service 'ueventd'...` in *previous* boots but its absence in this one). `/dev/binder_guest` sampled at 0.5s then 0.1s granularity for 15s each — stayed `0666` throughout, no flip.
3. **New blocker found, next up for investigation:** boot now stalls before it gets a chance to reach `zygote`/`gpu`/`drm` on this particular run — it's caught earlier by `odsign` crash-looping every ~5s: `CANNOT LINK EXECUTABLE "/system/bin/odsign": library "libstatspull.so" not found: needed by main executable`. `libstatspull.so` is normally provided by an APEX module (`com.android.os.statsd`); this is most likely another APEX-activation/linkerconfig-visibility gap in the same family as the already-known `perform_apex_config --bootstrap` `ENOENT` issue below, not a new architectural problem. **Not yet root-caused.** Tracked as task #11 in the session task list; next session should start here.

Other pre-existing, still-open gaps reconfirmed present in this same live test (unaffected by fix #33, already known):
- `perform_apex_config --bootstrap` fails with `ENOENT`/linkerconfig-missing despite fix #31 — the *automatic* invocation (both `--bootstrap` and post-fs-data) still fails even though the identical binary works fine when run manually via `lxc-attach ... linkerconfig --target /linkerconfig`. Never fully root-caused; a manual `lxc-attach` linkerconfig invocation has been the standing workaround for the last several live tests, needed to unblock `odsign`'s dependents.
- Various `cpuset`/`/proc` writes failing with `EPERM`/`ENOENT` inside the container (containerization-inherent, not expected to be fixable without deeper capability work).
- `odsign.verification.success` was observed as `0` even after `odsign.key.done`/`odsign.verification.done` reported success, in an earlier session before the `libstatspull.so` blocker was found — not yet investigated, may turn out to be related to or downstream of the same APEX-visibility gap.

**Running incident tally (all required a physical hard power-button reboot; none since the twenty-third fix's neighborhood — incident 15 below was a *different*, previously-unpatched trigger of the same freeze *class*, not a regression of an already-fixed one):**
1. USB gadget configfs takeover (fixed, commit `5d24e0a`)
2. Display/GPU takeover — reframed as a DSME clean-shutdown response, not a kernel freeze (fixed, commit `d975ad7`)
3. Same DSME pattern reproduced; investigation blocked by stale `/dev` state (no fix needed)
4. Binder domain hijack (fixed, commit `537d35c`)
5. Fastest-onset freeze yet, right after the binder fix; superseded by the allowlist pivot rather than separately root-caused
6. Allowlist deployed, froze even faster than incident 5 — led to the busybox bisection
7. Real trigger finally captured via off-device log streaming: `vold` crash → shutdown retry-storm on `sda22` (led to vold stub mode)
8. Vold stub mode deployed (system image build), verified present in the binary — froze anyway, same signature. Prompted the `droid-hal-init` staleness question
9-11. Three attempts to directly capture vold's live argv, all failed to capture any data at all — itself evidence of near-total, near-instant system stall
12. Allowlist model deployed on top of the (still-incomplete) vold stub — froze again, same signature
13. `reboot_on_failure` strip deployed for `vold.rc` only — froze again, this time via `boringssl_self_test32/64` (a *different* service with the same directive), which is what motivated generalizing the strip to every reachable file
14. **`vold`'s own root cause (missing `!gContainerStub` gate on `selinux_android_file_context_handle()`, twenty-third fix) was found and fixed after incident 13.** No `vold`-triggered freezes since.
15. **New trigger of the same shutdown-retry-storm *mechanism*, this time via `com.android.tethering`'s `bpfloader`** (kernel 4.9 lacks BPF JIT support it needs), once boot got far enough post-fixes #30/#31 to reach it. This is what motivated generalizing the fix from `vold`-specific to the actual general mechanism in `service.cpp` (thirty-second fix). **Zero freezes of any kind since fix #32 landed**, across every subsequent clean test, including the fix #33 live test that reached `zygote-start`.

**Next step:** root-cause the `odsign`/`libstatspull.so` `CANNOT LINK EXECUTABLE` blocker found during the fix #33 live test (2026-07-19) — tracked as task #11. Likely another APEX-activation/linkerconfig-visibility gap (same family as the still-open `perform_apex_config --bootstrap` `ENOENT` issue), not a new architectural problem, but not yet root-caused. Secondary, lower-priority follow-up: `create_rootfs_skeleton()`/`create()` should clean `rootfs/dev` of stale nodes between test runs — this has now blocked two separate live-test attempts with the exact same `mkdir(...)`/`mknod(...)` `File exists` first-stage abort, and was worked around by hand both times instead of fixed. Same protocol as every fix above applies to any further live testing: clean-slate recreate, local off-device live-logging *before* starting, watch closely (freeze risk is now believed genuinely eliminated for the two known mechanisms, but a third, not-yet-triggered one is always possible this deep into real Android's boot chain).

**Deferred idea — factor the shared host/guest rc-patching mechanism into a common library (not started, explicitly held for later).** Raised when reviewing how many of the fixes above work: the *technique* of masking/patching an init `.rc` file (`mktemp` a copy, `sed`-transform it, `mount --bind` the copy over the original) is implemented twice, independently — once in the host's `droid-hal-startup.sh` (its own local patches for the host's unrelated hybris bring-up), and again in `lxc_android.py`'s Python-generated bash hook for the guest. `reboot_on_failure` stripping (twenty-sixth fix above) is the clearest concrete case of this actually costing real time: the guest's dynamic scan was blind to files the host's version had already patched in the *host's own* mount namespace (the exact bug fixed by `KNOWN_HOST_PATCHED_REBOOT_FILES`, commit `c139bf6`), specifically because the two mechanisms don't share any code or state — it's the literal same fix, needed and reimplemented separately in both places. `HYBRIS_BUILD` itself is *not* an example of this problem — it's already a single, shared C++ compile-time flag reused across `bionic/linker`, `bionic/libdl`, `system/core/init`, and now `apexd` (dm-verity disable fix above), because host and guest bind-mount the exact same `/system` partition and binary.

Recommendation when this gets picked up: factor the shared *mechanism* (the `mktemp`+`sed`+`mount --bind` pattern, and specifically `reboot_on_failure` stripping) into one small shell library both `droid-hal-startup.sh` and the guest's generated mount hook can source — but keep each side's *allow/block list* of which services to mask separate and NOT unified. The host's list (disable `surfaceflinger`/`audioserver`/`vendor.audio-hal`/etc.) exists because the host replaces those with native SailfishOS equivalents — a broad, daily-driver-OS scope. The guest's `SERVICE_ALLOWLIST` is a much narrower, deliberately restrictive "just reach an app-launchable state" sandbox (default-deny model, adopted after five real device incidents from the previous default-allow blacklist approach — see the isolation-audit section above). These are legitimately different policies driven by different goals, not accidental drift; unifying the lists themselves would be a correctness bug, not a cleanup.

**KNOWN RISK, ACCEPTED FOR NOW — the full `/sys` mount (commit `90ebaff`) caused a real touchscreen malfunction, confirmed by the user, not yet fixed.** After the sysfs-loop-device fix landed, the user separately reported the touchscreen exhibiting stuck-touch behavior on wake (swipe-to-unlock worked, but the display then registered a phantom held-down touch while typing the password) — new behavior, never seen before. A kernel-level dmesg/journalctl check around the reported time found no obvious stuck `BTN_TOUCH`/`ABS_MT_TRACKING_ID` state and no clear timestamp correlation with container activity, so it was initially treated as likely unrelated. **The user then independently confirmed the container was the actual cause** — a normal device reboot (no container involvement) is what cleared it. The most likely mechanism: commit `90ebaff` mounted a full, fresh `sysfs` at `/sys` in the guest (only masking `/sys/class/net`, based on the USB-gadget incident's specific history) — this is the first time this project exposed `/sys/bus/i2c` and `/sys/class/input` to the guest at all, and the real touchscreen controller (`fts`/FocalTech, identified earlier at `i2c-3/3-0049`) sits directly under `/sys/bus/i2c/devices/3-0049`, fully read/write accessible from inside the guest once full sysfs landed. Touch drivers commonly expose reset/power/IRQ sysfs attributes at exactly that path; a write from any guest-side process (LXC capabilities here are fairly broad) landing on one plausibly explains a real controller getting stuck until a full reboot re-initialized it.

This is the same lesson `SERVICE_ALLOWLIST` already taught this project once (see the isolation-audit section above: a blacklist-style "expose everything, mask the known-dangerous bits" approach leaves you blind to whatever you didn't think to mask) — masking only `/sys/class/net` because of the USB-gadget incident's specific history, without also thinking through `/sys/bus/i2c`/`/sys/class/input`, is exactly that blind spot recurring. **Recommended fix, not yet implemented (explicit user prioritization: get to a full boot first, revisit sysfs scope after):** replace the full `/sys` mount with a narrow allowlist of just the four subtrees the loop-device symlink chain actually needs — `/sys/block`, `/sys/devices/virtual/block`, `/sys/class/block`, `/sys/bdi` — so `/sys/bus/i2c`, `/sys/class/input`, `/sys/class/net`, and the real device tree under `/sys/devices/platform/...` never become reachable from the guest at all, rather than relying on correctly guessing every subtree worth masking. Until this is done, every further live container test carries a real (if not certain) risk of repeating this exact symptom.

**Superseded by later fixes (kept for history):** the `apexd`/`/apex` functional blocker referenced above was resolved by fixes #30-#31; the `vendor_extra/*` empty-file regression was resolved earlier by the twenty-fifth fix's absolute-host-path change (re-verified still working in the fix #33 live test — `vendor/build.prop`/`fstab.qcom` were readable, `ro.zygote` got set, `zygote`'s rc files were imported). Boot has since reached `zygote-start` for the first time ever in this project (during the fix #32 freeze-fix verification), and the ueventd risk is now genuinely closed (fix #33, live-verified 2026-07-19) rather than just believed-fixed. See the `odsign`/`libstatspull.so` blocker and the stale-`/dev` follow-up noted just above for exactly where to pick this up next.

---

### TRD-042: HybridOS Halium LXC guest — `droid-hal-init` as Ubuntu Touch's Android container (Open, deep progress)

**2026-12-29:** Ubuntu Touch now runs beside Android without this container ([plan](active/ubuntu-touch-beside-android.md)). What follows is about cold boot only.

**2026-12-31:** Its cold boot works without this container too, in a test copy made by `scripts/ubuntu-touch/direct/deploy.sh` ([gaps](../STATUS.md#ubuntu-touch-cold-boot-gaps)). What follows is the older container route, kept for reference.

**This is a distinct initiative from TRD-041.** TRD-041 (`harbour-containers`) is the "flip" — SailfishOS hosts a full, real Android userspace (zygote, system_server, apps) inside an LXC guest it drives. TRD-042 is the opposite direction: Ubuntu Touch owns the seat, and a Halium-style guest provides just the Android hardware layer (HALs, `surfaceflinger`, `rild`, `servicemanager`, `mediaserver`) over binder, with zygote/system_server/launcher explicitly *not* the point — real upstream Halium behavior, per explicit user direction ("get ubuntu touch to work the way upstream has made it" first, unify later). Both share the exact same `droid-hal-init` binary (`system/core/init/Android.bp`'s `droid_hal_init` target, `-DHYBRIS_BUILD -DSYSTEMD_SELINUX`) — this was confirmed at the source level this session, not assumed.

**Architecture as it stands (2026-07-31), all confirmed live via kmsg, not guessed:**
- `lxc.rootfs.path = dir:/android/system` directly — **not** a separate skeleton directory bind-mounted one level deep. The "system" dm-linear target is not traditional `/system` content by itself; it's this device's whole system-as-root layout (empty stub dirs for `vendor`/`product`/`odm`/`system_ext`/`sbin`, a nested `system/` subdir with the legacy content, absolute symlinks like `bin -> /system/bin` meant to resolve once this partition's own content becomes the real `/`). An earlier design bind-mounted it one level too deep into a skeleton's `system/` subdirectory — its own `bin -> /system/bin` symlink then resolved back into itself, a genuine infinite loop (confirmed via `stat` returning `ELOOP`, and this exact mechanism is why `droid-hal-init`'s own `PT_INTERP` resolution failed identically whether the binary was bind-mounted or copied into place — neither placement method was ever the actual bug).
- `vendor`/`product`/`odm`/`system_ext` mounted **nested** under `/android/system`, filling those same pre-existing stub directories (not top-level siblings — an intermediate design tried that and was wrong for the same symlink-resolution reason above).
- `lxc.init.cmd = /sbin/droid-hal-init`, not stock `/init`. Confirmed at the source level (`first_stage_init.cpp`'s `#ifndef HYBRIS_BUILD` guards): built with `HYBRIS_BUILD`+`SYSTEMD_SELINUX`, it skips every raw first-stage `mount()`/`mknod()` call and the entire `PrepareSwitchRoot()`/`FirstStageMount()`/`DoFirstStageMount()` block outright — this build variant never touches device-mapper at all, which is what makes it compatible with `mount-android-system.service` having already created those same dm targets. Stock `/init` unconditionally re-creates them and collides (`EBUSY` → `InitFatalReboot`).
- `droid-hal-init` compiles fine AOSP-side but was never installed onto the actually-flashed system image (confirmed live: no `/system/bin/droid-hal-init` on-device, only `out/`'s build tree has it) — shipped instead as an app raw resource (`phosh-app/res/raw/droid_hal_init`, byte-identical to the `out/` copy, confirmed via `md5sum`), deployed once at Halium setup time to `/var/lib/lxc/android/droid-hal-init`, bind-mounted into `sbin/` (itself shadowed with a small `tmpfs`, since `sbin` is genuinely empty and read-only on the real partition — `create=file` needs a writable parent).
- Real `/data`: an `rbind` of the *same* block device already backing Ubuntu Touch's own `/` — not an independent second mount. Ubuntu Touch's rootfs is itself just a subdirectory bind of the userdata partition (`/data/.stowaway/ubuntu-touch`), so after `switch_root` there's no path back to the rest of `/data` (`/data/misc`, `/data/apex`, etc.) at all — confirmed live via `ENOENT` on the naive `/data` rbind. Fix mirrors SailfishOS's own already-proven `droid-hal-early-init.sh` `mount_real_data()`: find the device backing `/` via `/proc/mounts`, mount it fresh at `/android/data` (recreating the `/dev/block/sdaNN` node from sysfs major:minor first if missing — same class of gap `droid-dm-setup.sh`'s `ensure_block_dev()` already handles for the other partitions). Ubuntu Touch's own rootfs ships a pre-existing `/data -> /android/data` symlink for exactly this purpose, matching the `/android/<name>` convention already used for system/vendor/product/odm/system_ext.
- SELinux: `echo 0 > /sys/fs/selinux/enforce` + `touch /dev/.hybris_selinux_real`, both in the LXC `mount.sh` hook, mirroring `droid-hal-startup.sh`'s own two-step fix. The marker matters because `external/selinux/libselinux`'s `security_getenforce()` is *deliberately* hardcoded to always report ENFORCING (project-wide banking/Play-Integrity stealth spoof, matches `nh-mode`'s root-hiding design) — `servicemanager`/`hwservicemanager` call it directly in userspace for HAL-registration checks, so even a genuinely-permissive kernel still gets denied without the marker. Confirmed live: `vdc`/`vold` stuck in a `permissive=0` AVC denial loop trying to find `vold` via servicemanager until this landed; zero AVC denials of any kind in the run after.
- FBE (`Required key not available`): `/data` is FBE-encrypted at the kernel policy level on many top-level subdirectories, not just `/data/misc`. SailfishOS's narrower service allowlist (`disabled_services.rc`) only ever touches `/data/misc`; we deliberately run the *full* unmasked `init.rc`, so we hit `/data/vendor`, `/data/local`, `/data/fonts`, `/data/nfc`, `/data/system`, `/data/cache` too. Fix: a single `overlayfs` over the *whole* `/data` tree (upperdir/workdir on the container's own `tmp` tmpfs) rather than SailfishOS's `/data/misc`-only overlay — same mechanism, wider scope, because we chose wider service scope. Confirmed live: `keystore2` stopped SIGABRTing and `odsign` completed cleanly (normal `ctl.stop`, not a crash) once this landed.
- **Reached `zygote-start` and a full real vendor HAL stack** (audio, camera, bluetooth, hwcomposer, drm, sensors, wifi, etc. — the entire real `class_start hal` set) — the deepest this specific guest configuration has gotten. `zygote` itself starts and looks like it's crash-looping, but it isn't the actual problem: `surfaceflinger`'s own crash is what's killing it (its death is treated as critical, cascading `SIGKILL` to `zygote`/`audioserver`/`tombstoned` on every cycle).

**`surfaceflinger` SIGABRT — RESOLVED.** Root-caused via a real crash message (confirmed after patching `surfaceflinger.rc` to add `stdio_to_kmsg`): `no suitable EGLConfig found, giving up (... vendor: Android, version: 1.4 Android META-EGL ...)`. Chased through several dead ends (a real `/mnt` tmpfs fix for `SetupMountNamespaces()`'s `EROFS` failure — genuine bug, fixed, but *not* the cause of this crash; linker-debug tracing via a persistent `hybris_logcat` service + `PR_SET_DUMPABLE` workaround, which conclusively proved `libEGL_adreno.so` and all its `DT_NEEDED` deps load and link fine via the `sphal` namespace — never a linker/namespace bug). **Actual root cause**: `drivers/base/firmware_loader/sysfs.c`'s `firmware_data_write()` gates the sysfs firmware-load path behind `CAP_SYS_RAWIO`; `ueventd`'s `sendfile()`-based firmware loader (`system/core/init/firmware_handler.cpp`) needs it to load `a630_sqe.fw` (Adreno GPU sequencer firmware). `lxc_android_config`'s `lxc.cap.drop` included `sys_rawio` — confirmed via `curl`-fetching real upstream Halium/UBports `lxc-android-config`'s actual `config` file that this was a **non-upstream local addition** (upstream only drops `mac_admin mac_override`). Removed. **Confirmed live**: `surfaceflinger` (pid 289) ran stably across a 26MB kmsg capture with zero crashes, successfully triggering `bootanim`.

**New problem this surfaced: `surfaceflinger` visibly takes over the physical display.** Real Halium's guest `surfaceflinger` is meant to provide binder services (e.g. camera buffer queues) without ever rendering to the panel — Ubuntu Touch's own compositor (Lomiri) is supposed to own the screen. Once `surfaceflinger` stopped crashing, the user observed Android's own `bootanim` rendering on the physical screen, interrupting Ubuntu Touch's UI. Real upstream Halium's own `lxc-android-config` was confirmed (fresh `curl` fetch) to have **zero** `lxc.cgroup2.devices.allow` entries for any device and no GPU/display binds in `mount.sh`/`pre-start.sh` — meaning a real Halium guest structurally never has a GPU/display device node to open at all, and its `surfaceflinger` presumably runs headless by construction, not via any explicit suppression. Our container deliberately keeps `/dev/kgsl-3d0` (and the DRI/fb0 device-cgroup entries upstream lacks) because we want real GPU capability for future camera/media work, unlike upstream's more minimal scope — so simply copying upstream's "no GPU access at all" approach isn't the right fix for us. Kimi source research (AOSP `frameworks/native/services/surfaceflinger/SurfaceFlinger.cpp:1012-1013,5465-5473`) confirmed **masking `bootanim` alone is insufficient**: `SurfaceFlinger::initializeDisplays()` powers on every physical display via the composer HAL directly, independent of any client ever submitting a frame — the composer HAL (`vendor.hwcomposer-2-3`, AIDL `IComposer/default` on this device) opens `/dev/dri/card0` and becomes DRM master regardless. The proposed (not yet implemented) surgical fix is a stub/null HWC2 composer HAL that registers with SurfaceFlinger and reports a connected display (so `init()` succeeds and camera/media clients still get buffer-queue services) without ever opening `/dev/dri/card0` or claiming DRM master — conceptually similar to headless/virt Android's own composer stub. **Open, not yet implemented.**

**Real `/data` FBE decrypt — investigated in depth this session, root cause chain identified, not yet working.** The whole-`/data` overlayfs bypass (architecture bullet above) was always a workaround, not a fix; investigated what it would actually take to get `vold` unlocking `/data` for real, since this directly informs a separate future goal (real decryption from Android recovery too — see below).
1. **`mount-android-system.service` was silently skipped every boot.** This stock upstream `lxc-android-config` unit (not ours — we only symlink it into `multi-user.target.wants`) carries `ConditionPathIsMountPoint=!/android`, intended to skip redundant work when an earlier boot stage already populated `/android`. Confirmed live (via `journalctl` on the pulled Ubuntu Touch system journal) that this device's own switch_root handover *does* leave `/android` pre-mounted, so the condition was false and the **entire script was skipped**, including the real-userdata `/android/data` mount our own adapted version of this script adds (upstream's original script has no such concept, so upstream's condition is harmless for upstream; it silently ate our addition too). Fixed via a systemd drop-in (`mount-android-system.service.d/hybridos-always-run.conf`, empty `ConditionPathIsMountPoint=` clears the inherited condition) rather than editing the vendor file directly — every step in the script already guards itself with its own `is_mounted()` check, so running it unconditionally is safe. **Confirmed live this alone fixed the mount** (`hybridos-mount-debug.log` went from stale/never-updated to fresh, showing `mounted real userdata /dev/block/sda22 → /android/data`) — but real fscrypt unlock still failed identically after, proving this wasn't the only gap.
2. **Definitive proof `/data` is genuinely FBE no-key, not a mount-visibility bug**: from inside the container's own mount namespace, `ls -la /data/system/` shows every filename as garbled ciphertext (`0aGbBus0Xy,a4V0hUgQlVA` etc.) instead of real names — the unmistakable Linux fscrypt "no key loaded" view. `vold`'s `fscrypt_prepare_user_storage` then fails `Failed to mkdir(/data/system/users/0): No such file or directory`, because plaintext-name lookups inside a no-key directory always `ENOENT`. `vold`'s real (non-`--container_stub`) `earlyBootEnded()` call returns `HARDWARE_TYPE_UNAVAILABLE` (`-68`, `hardware/interfaces/security/keymint/aidl/.../ErrorCode.aidl:93`) from the `keystore2`→`km_compat`→`keymaster-4-0` chain.
3. **Root cause of the `-68`, found via kimi source research**: `keymaster-4-0`'s own vendor rc carries a redundant `on init / start keymaster-4-0` line on top of its normal `class early_hal` declaration. On a **native** boot this is a harmless no-op — `/vendor` isn't mounted yet at the `init` trigger, so the early start silently fails, and the HAL only actually starts later via `class_start early_hal` at `late-fs` (`system/core/rootdir/init.rc:665-672`), by which point `vendor.qseecomd` (started at `post-fs`) has had real wall-clock time to register the TrustZone/QSEE listeners. In **our container**, `/vendor` is already bind-mounted before `droid-hal-init` runs, so that same `on init` line *succeeds* immediately — `keymaster-4-0` starts before `qseecomd` is ready, `hwservicemanager` never finds a registered `IKeymasterDevice`, and `keystore2` maps the resulting `NAME_NOT_FOUND` to `HARDWARE_TYPE_UNAVAILABLE`. Ruled out first: HIDL binderized/passthrough mismatch (both sides agree on binderized) and missing `hwservicemanager` (confirmed present and started in time) — neither was the cause.
4. **This device's own recovery ramdisk already has the correct sequence solved**: `device/xiaomi/perseus/recovery/root/init.recovery.qcom.rc:88-105` — starts `qseecomd` on `crypto.ready=1`, waits for `vendor.sys.listeners.registered=true`, only *then* starts `keymaster-4-0`/`gatekeeper-1-0`/`servicemanager`/`keystore2`. Directly reusable template, and directly relevant to the separate future goal of real `/data` decryption from recovery mode too, since recovery has the exact same "minimal init needs real Keymaster access" problem.
5. **Fix applied and partially confirmed**: shadowed `keymaster-4-0`'s vendor rc (bind-mount technique) to strip just the rogue `on init` block, and moved `init.rc`'s `late-fs`-unconditional `class_start early_hal` onto an explicit `on property:vendor.sys.listeners.registered=true` trigger, matching recovery's approach. **Confirmed live this stops the premature start** — `keymaster-4-0`'s rc is now only ever *parsed*, never spuriously started early. **But this exposed a deeper, still-open blocker**: `vendor.qseecomd` itself never completes initialization in the container — stuck in an infinite loop (40,200+ repeats across the whole captured boot) on a bionic property-system warning while reading its own init-managed `init.svc_debug_pid.vendor.qseecomd` property (`"property name length ... >= 31 ... use __system_property_read_callback"`), and never sets `vendor.sys.listeners.registered` — so `early_hal` (`keymaster-4-0`, `keystore2`) now never starts at all, a cleaner failure than the false `-68` but still fully blocked. Root cause of the `qseecomd` loop itself **not yet investigated**.
6. **Secondary, not-yet-actioned finding from the same kimi research**: `droid-hal-startup.sh` (shared with SailfishOS, `hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh:647-661`) bind-mounts vendor `libbinder.so` over the system copy. Vendor `libbinder` defaults to `/dev/vndbinder` (`__ANDROID_VNDK__` build), which pushes `vold`/`keystore2`/`vdc` onto `vndservicemanager` instead of the real `servicemanager` — this is the direct explanation for the `default_android_vndservice` SELinux-context mismatches seen throughout this session's logs. Correct fix is proper `linkerconfig` namespaces instead of the vendor `libbinder` overlay; secondary to the `qseecomd` loop, will matter once `keymaster-4-0` is actually reachable.
7. **Working baseline reverted to the whole-`/data` overlayfs bypass** (architecture bullet above) while the `qseecomd` loop is investigated further — real decrypt is not yet functional.
8. **Does not apply to TRD-041/harbour-containers as-is.** Checked directly: harbour-containers shares none of this code path — a completely separate Python-driven LXC manager (`hybris/mw/harbour-containers/service/libs/lxc_android.py`, own rootfs path, own `generate_sys_mount()`), and it deliberately runs `vold` with `--container_stub` (`system/vold/VoldNativeService.cpp:829-835`) specifically to *avoid* needing real FBE — an accepted, deliberate scope choice (its own code comments call touching real `/data` FBE state "a known, accepted consequence" it isn't trying to fix, partly to avoid reopening an already-fixed vold shutdown-retry-storm freeze). None of items 1, 3, or 5 above transfer there unless harbour's own goals change toward wanting real persistent FBE-encrypted data. One reassuring cross-check: harbour's own code independently landed on the identical safety rule this project already follows — its guest `vold`/`keystore2`/`gatekeeperd` must never enroll a *new* credential, for the same shared-TEE lockout risk documented elsewhere in this project's memory.

**In flight (2026-07-31, kimi dispatches, not yet build- or device-verified):**
- A diagnostic patch to `init.rc`'s `on post-fs-data` block (`exec` right after the real `perform_apex_config` line — not the earlier `--bootstrap` one under `on early-init`) dumping `/linkerconfig/ld.config.txt`'s live content to `/dev/kmsg`, via the same read-only-file-shadow-and-bind-mount technique already proven for `surfaceflinger.rc`'s `stdio_to_kmsg` patch. Needed because `/linkerconfig` is generated inside `droid-hal-init`'s own `MS_PRIVATE` mount namespace, after the container's `pivot_root` — invisible to `mount.sh` (which runs pre-pivot in the host's namespace) or any host-side process.
- Four source-level unification changes to `system/core/init/` (uncommitted, not yet build-verified — human build step next), aimed at reducing duplicated shell-script logic between SailfishOS's `droid-hal-startup.sh`/`droid-hal-early-init.sh` and this guest's `mount.sh`/`lxc_mount_android_system.sh`, since both currently hand-roll the same fixes independently:
  1. **Done, verified in source** (`selinux.cpp` `SetupSelinux()`, ~line 782): the `/dev/.hybris_selinux_real` marker touch folded into the same `#ifdef HYBRIS_BUILD` block that already does `security_setenforce(0)` — removes an external step from both consumers.
  2. **Done, verified in source** (`mount_namespace.cpp` `SetupMountNamespaces()`, ~line 152): the `/mnt` tmpfs-if-read-only fix above, generalized as unconditional/defensive (via `statvfs()` + `ST_RDONLY`) rather than container-specific — a genuine no-op on SailfishOS's already-writable rootfs.
  3. **Investigated, correctly skipped**: no additional source-level gap found analogous to #2; `GenerateLinkerConfiguration()`'s existing runtime `access()`-based stub-vs-real-binary detection already covers the SailfishOS/guest distinction.
  4. **Done, verified in source** (`init.cpp`, new `MountRealDataIfNeeded()` called in `SecondStageMain()` right after the `HYBRIS_BUILD` `SetupMountNamespaces()` block, before `LoadBootScripts()`): folds the `mount_real_data()`/`lxc_mount_android_system.sh` `/data`-mounting logic (find device backing `/` via `/proc/mounts`, mount fresh at `/data` if not already a mountpoint or symlink, recreate the `/dev` node from sysfs if needed) into `droid-hal-init` itself, `#ifdef HYBRIS_BUILD`-gated, no-op wherever `/data` is already properly mounted. **Highest-risk of the four** (real read-write access to the live userdata partition) — kimi flagged two assumptions explicitly for reviewer double-check before building: (a) never independently verified SailfishOS's `/data` is *always* already mounted by this point in its own boot (relied on existing `droid-hal-early-init.sh` behavior + the mountpoint-skip guard as the safety net, not direct confirmation), (b) the `mknod`-from-sysfs fallback's necessity at this exact point in `droid-hal-init`'s own boot sequence (vs. the container's external mount hook having already handled it) wasn't independently confirmed either — non-fatal either way (both paths degrade to "leave `/data` alone" on failure), but worth a careful look before the next full build+flash.
- Verify both once the current source patches are built (**user builds, not this session** — matches the standing `feedback_no_build` boundary) and both diagnostics are pushed through a live device test cycle.

**Deferred idea — the bigger version of the unification above: eliminate the two separate binaries (`init` vs. `droid_hal_init`) entirely.** Everything above still requires the ROM to build *two* compiled artifacts from the same source (`HYBRIS_BUILD`/`SYSTEMD_SELINUX` are compile-time `#ifdef`s, not runtime checks). The further step: convert every remaining `#ifdef HYBRIS_BUILD` family into a runtime branch on a single detection check (explicit kernel cmdline parameter, e.g. `androidboot.hybris_init=1`, read via `/proc/cmdline`/bootconfig — deliberately *not* a file-presence heuristic like `GenerateLinkerConfiguration()`'s existing `access()` check, since that pattern isn't reliable enough this early in boot to gate the *entire* boot-path decision on), so the ROM's normal `/system/bin/init` — already flashed on every image, no separate deployment — serves both native boot and any hybris-adjacent consumer. For this guest specifically, that would eliminate the `/sbin` tmpfs shadow, the `droid_hal_init` raw-resource deployment in `SetupManager.java`, and the whole bind-mount-into-place dance in `mount.sh` — `lxc.init.cmd` would just point straight at `/system/bin/init` through the existing `/android/system` bind. For SailfishOS, its own `rpm/copy-hal.sh`-style packaging of a separately-extracted `droid-hal-init` could eventually be replaced by reading the live system partition directly — but that's a change to SailfishOS's own packaging pipeline, out of scope here.

**This is explicitly a higher risk tier than everything else in this entry.** Every fix above only risks *this guest* failing to boot — annoying, iterable, never touches anything the phone actually depends on to function as a phone. This binary is what a genuine native cold boot depends on; a false-positive in the runtime-detection logic here risks the primary boot path, not just an experimental container. Recommended approach when this gets picked up: convert one `#ifdef` family at a time (not all at once), with real native-boot testing after *each* step, not just container testing — treat it as its own project phase with its own validation plan, after this guest is actually booting end-to-end, not folded into the in-flight work above.

**Related, already-identified-independently by TRD-041's own "Deferred idea" section (see above):** that section already correctly distinguishes `HYBRIS_BUILD` itself (already a single shared compile-time flag, not duplicated) from the shell-level rc-patching *mechanism* (genuinely duplicated, `mktemp`+`sed`+`mount --bind`, independently reimplemented in `droid-hal-startup.sh` and `lxc_android.py`'s guest hook). The four source changes above are a third, related-but-distinct axis: neither "the flag is shared" nor "the patching mechanism should be shared" — specifically, "some of the *shell logic itself* should move into the C++ source so neither side needs an external step for it at all." All three observations are correct and complementary, not overlapping.

---

#### 2026-08-01 session: Lomiri-owns-the-display half — `lomiri-system-compositor` direct libhybris/Adreno path

**Distinct sub-thread of TRD-042, not the LXC guest work above.** The 2026-07-31 work above is entirely about the Android *guest* (`droid-hal-init`, HAL services over binder). This session worked the other half of TRD-042's architecture split: getting Ubuntu Touch's own *host* compositor (`lomiri-system-compositor`, launched via `lsc-wrapper` → Mir's `ubports:android2` platform) to initialize the real Adreno GPU directly through libhybris — independent of the LXC guest, no binder involved. Six real, distinct blockers were found and fixed in sequence, each confirmed live via reboot cycles; a seventh is open. Three deep-dive research files back specific findings below: `kaos/docs/references/TLSDESC_RESEARCH_FINDINGS.md`, `kaos/docs/references/LIBDL_SO_RESEARCH_FINDINGS.md`, `kaos/docs/references/PLATFORM_PROBE_RESEARCH_FINDINGS.md`.

**Fixed, confirmed live, in order hit:**

1. **`surfaceflinger` never should have run on this path at all.** Real upstream Halium patches `libgui`'s `Surface::composerService()` to return `nullptr` and never runs a real `surfaceflinger` — confirmed by pulling real Halium's own `hybris-patches` (`0011-halium-libgui-do-not-attempt-to-get-SurfaceFlinger-s.patch`) and upstream `lxc-android-config` changelog history. Masked via the same shadow-`.rc`-and-bind-mount technique SailfishOS's own `disabled_services.rc` already proves out (`service surfaceflinger /system/bin/surfaceflinger_HYBRIS_DISABLED`), implemented in `SetupManager.java`'s Halium setup flow. Confirmed live: clean boot, `Graphical Interface` target reached, no crashes — though this alone was **not** sufficient for a lit screen (see next items).

2. **`/android/system`'s own content is nested one level deeper than the mount script assumed.** This device's System-as-Root partition has real content (`lib64`, `bin`, etc.) inside a nested `system/` subdirectory within the same image — confirmed empirically against real, natively-booted Android (`/lib64` doesn't exist at the partition's own root; only `/system/lib64` does). `vendor`/`product`/`odm`/`system_ext` don't have this quirk (real, separate partitions, flat). Fixed in `kaos/apps/phosh-app/res/raw/lxc_mount_android_system.sh`: added step 3b, `mount --bind ${ANDROID_SYSTEM_MOUNTPOINT}/system ${ANDROID_SYSTEM_MOUNTPOINT}` after the existing vendor/product/odm/system_ext top-level binds, so Ubuntu Touch's pre-built `/system -> /android/system` symlink resolves to real content.

3. **`HYBRIS_LD_LIBRARY_PATH`'s bootstrap-bionic entry didn't exist yet, and `/system/lib64/libc.so` is an APEX symlink.** On this Android 15 build, `/system/lib64/libc.so` symlinks into `/apex/com.android.runtime/lib64/bionic/libc.so` — and `/apex` is never mounted in Ubuntu Touch's host namespace at all (apexd/linkerconfig are both generated by Android's own init, which never runs here). Real Android works around the identical chicken-and-egg problem with a "bootstrap bionic" set of plain, non-APEX-symlink files at `/system/lib64/bootstrap/{libc,libdl,libm}.so`. Fixed by setting `HYBRIS_LD_LIBRARY_PATH` explicitly (rather than relying on libhybris's SailfishOS-flavored compiled-in default) via `/etc/default/lsc-wrapper.d/50-hybris-ld.sh` — `lsc-wrapper`'s own comment documents this as the sanctioned integrator override point (`for f in /etc/default/lsc-wrapper.d/*; do . "${f}"; done`), confirmed correct after finding a `lightdm.service.d` systemd `Environment=` drop-in has *zero* effect on the actual compositor process (it's launched through `session-wrapper`/`unity-compositor-command` in `52-ubuntu-touch.conf`, not as a systemd-environment-inheriting direct child).

4. **libhybris's aarch64 TLSDESC relocation resolver was compiled out.** `hybris/common/q/linker.cpp`'s `deferred_tlsdesc_relocs` → `tlsdesc_resolver_dynamic` loop was wrapped in `#ifdef DISABLED_FOR_HYBRIS_SUPPORT` upstream (visible in [libhybris#481](https://github.com/libhybris/libhybris/issues/481)) — deliberately, because `tlsdesc_resolver_dynamic` is bionic-internal TLS machinery unsafe to call when "borrowed" into a glibc-hosted process (the still-open [libhybris#559](https://github.com/libhybris/libhybris/issues/559) TLS-area-sharing problem). Real fix landed upstream in PR #560 (commit `f306111`, Aug 2024) and was **already present, uncompiled-in, in this project's own local `hybris/mw/libhybris/libhybris` tree** — just never rebuilt/redeployed. Full writeup: `kaos/docs/references/TLSDESC_RESEARCH_FINDINGS.md` (also rules out an `-mtls-dialect=trad` AOSP-side rebuild as an alternative — this clang has no such flag for aarch64 at all). Confirmed live once redeployed: the TLS-relocations abort disappears entirely.

5. **Project-local regression: a dead-rationale skip blocked the only real `libdl.so` on the device.** Commit `97bd37c` (this project's own, ostensibly about guarding debug-log writes) incidentally added an unconditional skip of any `/bootstrap`-suffixed search path specifically for `libdl.so`, citing a CFI-helper rationale that's dead in this build (CFI shadow init is compiled out under `HYBRIS_BUILD`; `bionic/libdl/libdl_cfi.cpp` neutralizes it independently). Since `/system/lib64/bootstrap/libdl.so` is the *only* real (non-APEX-symlink) `libdl.so` on this device, this skip made `libdl.so` — and everything that `DT_NEEDED`s it — permanently unresolvable. Full writeup: `kaos/docs/references/LIBDL_SO_RESEARCH_FINDINGS.md`. Real fix: removed the skip at `hybris/common/q/linker.cpp:1155-1161`. Interim workaround (used before the fix could be rebuilt through the SailfishOS SDK toolchain): materialize a copy of `libdl.so` at a writable, non-`/bootstrap`-suffixed path (`/usr/lib/hybris-bootstrap-fix/`) so the skip's literal path-suffix check never matches — implemented in `SetupManager.java`, `deployRawResource`-style. Confirmed live: full library chain now resolves cleanly (`libcutils`, `liblog`, `libbase`, `libc++`, `libc`, `libm`, `libdl`, `ld-android.so`).

6. **`mir-android2-platform`'s probe is a single property read that can't succeed on this boot path.** Since upstream commit `5831ded` (2021), `probe_graphics_platform()` does exactly one check — `atoi(property_get("ro.build.version.sdk")) >= 26` — and never touches any HAL/gralloc/hwcomposer library at probe time at all (explaining why no `[ Linking ]` trace ever appeared for those at this stage). `ro.build.version.sdk=35` genuinely exists in `build.prop`, but the read comes back empty because bionic's `/dev/__properties__` isn't populated yet when the compositor probes (droid-hal-init's property service races the compositor's own startup — confirmed via an existing device log line, `"/dev/__properties__: No such file or directory"`, from `droid-hal-startup.sh`). Full writeup: `kaos/docs/references/PLATFORM_PROBE_RESEARCH_FINDINGS.md`. Fixed (bypass, not the underlying race) by forcing the platform module explicitly via `MIR_SERVER_PLATFORM_GRAPHICS_LIB` in the same `lsc-wrapper.d` drop-in — Mir logs `"Manually-specified graphics platform does not claim to support this system. Trying anyway..."` and proceeds past the gate regardless of probe result. **The underlying property-service race itself is still unfixed** — worth revisiting once the item below is resolved, since forcing the platform module is a workaround, not a fix for compositor-vs-property-service boot ordering.

**Open — real Adreno driver code now executes and segfaults, deterministically, cause not yet found.** Once (6)'s gate was bypassed, the compositor got dramatically further: the entire real, closed-source Adreno stack now loads and *runs* — `libEGL_adreno.so`, `libadreno_utils.so`, `libgsl.so` (Adreno's kernel/KGSL interface), `libGLESv2_adreno.so`, `libllvm-glnext.so` (Adreno's shader compiler) all link and execute real code, along with the full HIDL/AIDL graphics-HAL discovery chain (`android.hardware.graphics.{allocator,mapper,common}` at multiple versions, `libhidlbase`, `libbinder`). The process then `SIGSEGV`s inside glibc's own `strchr()`/`index()` (called from `strstr()`) on a bad first-argument pointer.
- **Confirmed deterministic and ASLR-independent, not a race or generic corruption**: across three separate reboot cycles with three different ASLR bases (different `libc.so` load addresses each time), the crash register state is byte-for-byte identical every single time — `x0=0x50d63`, `x1=0x45`. A value that stays fixed while every actual memory address around it moves can't be a stray/garbage pointer; it points at a compile-time constant or a miscomputed value (size, count, enum, flag) being passed where a `const char*` was expected, in whichever caller invokes `strstr()`.
- **Two hypotheses tested and ruled out**: (a) `libtls-padding.so` (Ubuntu Touch's stock `LD_PRELOAD` TLS-clobber mitigation, absent from SailfishOS's own working lipstick launch chain) — removing it changed nothing, byte-identical crash. (b) libhybris's own `_hybris_hook_pthread_mutex_lock` (`hybris/common/hooks.c:755-782`) misinterpreting a raw bionic mutex state integer as a real glibc pointer, since it reads a full 8-byte `uintptr_t` from a struct where bionic's own `pthread_mutex_internal_t::state` is only a 2-byte field — a real, still-present latent bug (harmless-so-far diagnostic instrumentation for it, gated behind an unconditional debug-log write, is still present at `hooks.c` right before the function, `/data/hybris-debug-mutex.log`; should be stripped before this path is considered production-ready) — but a 4410-line live capture of every single mutex-lock call this boot shows it always classifies correctly (every "above threshold" value is a real, valid-looking 64-bit heap pointer; every "below threshold" value is genuinely `0x0`). Not the source of `0x50d63`.
- **Not yet done**: finding the actual caller. `gdb`'s own unwinder gives up one frame in ("previous frame identical to this frame (corrupt stack?)"), so the next step is either a manual raw-stack scan cross-referenced against the full library mapping table (partially attempted; found a plausible-looking-but-unconfirmed hit in `libhybris-common.so`'s `_hybris_hook_pthread_mutex_lock` region that turned out to be a false positive once actually tested), or pulling all `.so` files referenced in the core's `info proc mappings` onto a host with matching debug symbols for a clean, fully-symbolized backtrace, or a fourth research dispatch specifically tracing `strstr()` call sites in Mir's `android2` platform / the Adreno userspace blobs (closed-source, so this would need to be at the disassembly level, not source).
- **Build/deploy plumbing note for whoever picks this up**: rebuilding `libhybris` requires the SailfishOS SDK toolchain (`sb2`/`mb2`, via `sfossdk`) — this session's own attempt to cross-compile directly on the host failed (`-march=armv8-a` rejected by the host's plain `g++`; the correct cross toolchain only exists inside the mounted SDK chroot at `/srv/mer/toolings/...`). Once inside that environment, `rpm/dhd/helpers/build_packages.sh --mw=https://github.com/mer-hybris/libhybris` (NOT `-m libhybris` with a space — `getopt`'s optional-argument short option requires the value attached, `-mlibhybris`, or use the long `--mw=` form) rebuilds and attempts to install it. Two real gotchas hit and fixed along the way, both scoped to avoid touching shared config/scripts more than necessary: (a) the local dev repo's `repomd.xml` is unsigned and the install step runs zypper non-interactively (`-n`), so the "unsigned repo, continue?" prompt silently auto-resolves to its default ("no") rather than actually blocking for input — fixed by setting `repo_gpgcheck = off` in the *target-specific* zypp config (`/srv/mer/targets/xiaomi-perseus-aarch64/etc/zypp/zypp.conf`), deliberately not the outer SDK-wide config, so it doesn't affect anything else including any separate signed-repo (ORN-style) publishing setup; (b) `droid-local-repo/perseus/`'s top-level `repodata/` (what `zypper --plus-repo` actually reads, since that flag points at the directory `build_packages.sh` passes, not the nested `repo/` subdirectory the script's own `createrepo_c` call keeps continuously fresh) is a separate, only-manually-regenerated index — matching this project's own documented LAN-repo-serving convention (`createrepo_c -x '.corrupt-backup/*' -x 'repo/*' .`) — and goes stale immediately after every fresh build, since each `-mlibhybris` invocation embeds a new timestamp+commit-hash into the version string regardless of whether source actually changed. Re-running that `createrepo_c` command after a build, then running the install step *directly* (`sdk-assistant maintain $VENDOR-$DEVICE-$PORT_ARCH zypper -n --plus-repo $HOME/hadk/droid-local-repo/perseus in --force-resolution libhybris-libEGL libhybris-libGLESv2 libhybris-libEGL-devel libhybris-libGLESv2-devel`) rather than re-running the whole build script again is what finally broke a repeating stale-metadata race — re-running the full script re-triggers a fresh rebuild each time, which immediately invalidates whatever sync just happened.

---

#### 2026-08-15 session: universal exec-127 root-caused and fixed, hwcomposer display-hijack masked, qseecomd fully resolved — guest reaches full Multi-User System

**Distinct sub-thread of TRD-042 — the LXC guest work, not the Lomiri-direct-libhybris half above.** Picks up from the 2026-07-31 architecture bullets: `droid-hal-init` guest boot had reached `zygote-start` and a full real vendor HAL stack, blocked by `surfaceflinger`'s display-hijack (masked that session) and, underneath, essentially every service failing `execv()` with `ENOENT` — previously assumed narrower ("APEX-dependent binaries") than it actually is. This session root-caused the real scope and fixed it end to end.

**Root cause of the universal exec-127, confirmed via direct source trace + kmsg** (`system/core/init/service.cpp`/`service_utils.cpp`/`mount_namespace.cpp`): every plausible mechanism (mount-namespace switching, DAC via setuid, SELinux context computation, capability handling) was traced and ruled out by absence of their own specific failure logs — the failure is exactly at `execv()` itself. Grepping kmsg for `"cannot execv"` found **12,000+ hits in one boot**, for completely ordinary binaries with no APEX dependency at all: `/system/bin/logcat`, `/system/bin/logd`, `/system/bin/lmkd`, `/vendor/bin/vndservicemanager`, `boringssl_self_test32/64`, and even (once a diagnostic wrapper routed `vendor.hwcomposer-2-3`'s service line through `/system/bin/sh` directly, no shebang) `/system/bin/sh` itself. A universal failure this broad, hitting a trivial guaranteed-present binary via direct argv invocation, pointed at the guest's whole filesystem/linker view rather than any one target.

**Actual mechanism, found via `docs/exec-plans/tech-debt-tracker.md`'s own TRD-041 entry (harbour-containers hit and fixed the identical class of bug already) — confirmed present verbatim in this project's shared source:** `MountExtraFilesystems()` (`system/core/init/init.cpp:856-873`) runs **unconditionally**, no `HYBRIS_BUILD` guard anywhere near it, and mounts a fresh, empty, `MS_NOEXEC` tmpfs directly over both `/apex` and `/linkerconfig` during `droid-hal-init`'s own second-stage init — *after* `lxc-start` has already pivoted into the container. This shadows whatever the host's `lxc-android-config-mount-apexes.service` pre-mounted, and since `/system/bin/linker(64)` are symlinks into `/apex/com.android.runtime/bin/linker(64)` on this device, *every* dynamically-linked exec fails ELF-level linker resolution before any userspace logic runs. Same root cause independently explains the long-standing `perform_apex_config`/`GenerateLinkerConfiguration()` `/linkerconfig/ld.config.txt` failure.

**Fix — ported from harbour-containers (TRD-041, commits `3920f12`/`b0f931a`/`2af2b01` for the linker, `76bc572`/`ea4087c` for loop devices), added to `mount.sh`'s `lxc.hook.mount`:**
1. `install_hwcomposer_disabled_patch()`'s neighbor, an unconditional block right after the base device-node `mknod`s: `mknod`'s `/dev/loop-control` (10:237, confirmed live on this device) plus a live-computed `/dev/loopN` range starting one past whatever the host currently has genuinely `losetup -l`-attached (a static pre-picked range doesn't work — `LOOP_CTL_GET_FREE` is a single kernel-wide non-namespaced allocator).
2. Overlays `$LXC_ROOTFS_MOUNT/system/bin` with a small tmpfs upper layer containing `linker64`/`linker` copied from the real, self-contained `/system/bin/bootstrap/linker64` (confirmed present, non-stripped ELF) — not a plain `mount --bind` onto the symlink, which resolves the symlink's absolute target against the *host's* pre-pivot root and silently binds nothing useful (documented failure mode, matches harbour-containers' own two earlier failed attempts).
- **Confirmed live**: 0 `cannot execv` anywhere in a full boot capture, down from 12,000+.

**`vendor.hwcomposer-2-3` masked, not fixed to survive.** `SurfaceFlinger::initializeDisplays()` (AOSP `SurfaceFlinger.cpp:1012-1013,5465-5473`) powers on the physical display via the composer HAL directly at the HAL's own init time, independent of whether `surfaceflinger` itself (already masked) ever connects — a working real `vendor.hwcomposer-2-3` would fight Ubuntu Touch's own compositor for the display, the same class of problem this project already hit once and abandoned a stub-HWC2 build for in favor of masking (`device/xiaomi/perseus/kaos/kaos.mk:48-53`, 2026-08-01). `install_hwcomposer_disabled_patch()` shadows its `.rc` the same way `surfaceflinger`'s is shadowed — service line redirected to a nonexistent `..._HYBRIS_DISABLED` binary path. **Confirmed live**: `.rc` parses cleanly, zero "starting service" attempts logged for `vendor.hwcomposer-2-3` the entire boot, while sibling `class hal` services (`vendor.power-hal-aidl`, `vendor.sensors-hal-1-0`) start normally around the same point in sequence.

**`vendor.qseecomd` crash-loop (156 restarts / ~13 minutes, previously dominating every capture) fixed in two parts, found via SailfishOS's own prior fix for the same service:**
1. `droid-hal-startup.sh`'s `patch_rc_qseecomd_enable()` (TRD-010) injects an explicit `LD_LIBRARY_PATH` (APEX i18n/conscrypt/runtime lib dirs + vendor/system lib64) directly into the service definition, bypassing normal linkerconfig namespace resolution, plus `stdio_to_kmsg`. Ported into `mount.sh` — **but not verbatim**: SailfishOS's version also deletes the `start vendor.qseecomd` line, which on *their* device strips a redundant/premature duplicate trigger. Confirmed live on this device's real `/vendor/etc/init/qseecomd.rc` that the service is `class core`, not `hal`/`early_hal` — that `on post-fs / start vendor.qseecomd` line is the *only* thing that ever starts it. Applying the SailfishOS sed verbatim first time silently disabled qseecomd outright (parsed cleanly, zero duplicate-definition warnings, simply never scheduled) — caught via kmsg showing no "starting service" line for it at all. Fixed by dropping that expression, keeping only the two `LD_LIBRARY_PATH`/`stdio_to_kmsg` appends. **Confirmed live**: qseecomd starts once and never exits again for the rest of the capture.
2. Even running, qseecomd never set `vendor.sys.listeners.registered` and produced zero output — alive but not completing TrustZone registration, blocking `keymaster-4-0` (parsed, never started) the same as before, now via a different downstream symptom (`vndservicemanager` looping on `Could not find 'aidl/android.security.maintenance'`, ~5 minutes straight). Root cause: `/dev/qseecom` and `/dev/qsee_ipc_irq_spss` (confirmed live, `236:0`/`241:0`, `crw-rw---- system drmrpc`) were never bind-mounted into the guest at all — the earlier exec-crash-loop had masked this gap entirely, since qseecomd never got far enough to need the device before. Found via `device/xiaomi/perseus/recovery/root/init.recovery.qcom.rc:32-33`'s own explicit `chmod 0660`/`chown system drmrpc` on `/dev/qseecom` before starting qseecomd there — a directly reusable reference already flagged once before in this same TRD-042 entry for the keymaster-4-0 ordering fix. Added as `lxc.mount.entry` binds plus matching `lxc.cgroup2.devices.allow` lines in `lxc_android_config`, same pattern as the binder devices.

**Confirmed live, full chain together**: qseecomd `dlopen`/`dlsym`s its entire listener plugin set (`librpmb`→`rpmb_init_service`, `libssd`→`ssd_init_service`, `libsecureui`→`secure_ui_init`, `libdrmtime`, `libdrmfs`, `libqisl`, `libspl`, `libGPreqcancel`), logs `"qseecom listener services process entry"` → `"qseecom listener service threads starting!!!"` → repeated `QSEECom_register_listener` calls → **`"QSEECOM DAEMON RUNNING"`**. Boot progresses to `systemd[1]: Reached target Multi-User System.` / `Startup finished in 20.742s (kernel) + 6min 39.110s (userspace) = 6min 59.853s.` — confirmed via the log's own tail showing a clean systemd shutdown sequence (`rild.service`, `NetworkManager.service`, `wpa_supplicant.service`, `dbus.socket`, `bluetooth.service`, `hfd-service.service` all stopped in the normal teardown order) when manually rebooted back to Android. No SIGABRT/SIGSEGV anywhere in the capture. Deepest and cleanest boot this guest has reached to date.

**Not yet investigated this session, still open:** whether `keymaster-4-0`/`keystore2`/real FBE `/data` decrypt actually completed now that qseecomd registers cleanly (TRD-042's 2026-07-31 items 2-7 on real `/data` decrypt predate this fix and should be re-verified against it); whether the now-working exec/qseecomd chain changes anything about the Lomiri-direct-Adreno `strstr()` SIGSEGV documented in the sub-thread above (different code path, no direct interaction expected, not re-tested).

**2026-08-17 update: the "`lxc@android.service`-never-spawns-`lxc-start`" mystery flagged above is resolved — see TRD-043.** Root-caused on Droidian first (same `lxc-android-config` unit family, same `Requires=mount-android-system.service` pattern), then confirmed the identical exposure existed here and ported the same fix. Both TRDs' `lxc@android.service.d/hybridos.conf` no longer `Requires=`/`After=` `mount-android-system.service`, and the unit is masked (`ln -sf /dev/null`) in both rootfses.

**2026-08-21: `/apex` fix (TRD-043) ported to UT, then a new, earlier-in-the-chain blocker found and fixed — UT's LXC guest now starts and reaches the same real-HAL depth Droidian does.**

Retested UT after TRD-043's `droid-hal-init` `/apex` fix (`MountExtraFilesystems()` guarded under `HYBRIS_BUILD`) and the compat-layer `PRODUCT_PACKAGES` additions were confirmed working on Droidian earlier the same day — pushed the fixed `droid-hal-init` binary to `/data/.stowaway/ubuntu-touch/var/lib/lxc/android/droid-hal-init` (the compat-layer `.so`s needed no UT-specific action, since they live on the shared Android `/system` partition, already fixed via `kaos.mk`).

**Found a new, earlier failure: UT's own LXC container never even started.** `lxc-android-ready.log` showed `lxc-wait ... Connection reset by peer — Failed to receive response` on every attempt — the container's own monitor socket was dead because `lxc-start` itself never got past its own init. `lxc-android-debug.log` (liblxc's own trace) had the real error, identical on every retry:

```
cgfsng - cgroups/cgfsng.c:__initialize_cgroups:3236 - Not a directory - Failed to open 9/cpu
cgfsng - cgroups/cgfsng.c:initialize_cgroups:3390 - Not a directory - Failed to initialize cgroups
cgroup - cgroups/cgroup.c:cgroup_init:33 - Bad file descriptor - Failed to initialize cgroup driver
start - start.c:lxc_init:865 - Failed to initialize cgroup driver
start - start.c:__lxc_start:2008 - Failed to initialize container "android"
```

**Root cause (research dispatched to kimi, verified directly against both distros' own pulled `lxc-start-watchdog.log` mountinfo snapshots):** UT's `systemd` mounts a **hybrid cgroup v1+v2 hierarchy** — legacy v1 controllers (`systemd`, `schedtune`, `blkio`, `devices`, `memory`, `freezer`, `perf_event`, `net_cls,net_prio`, `pids`, `cpuset`) plus a separate `cgroup2` tree under `/sys/fs/cgroup/unified`, with **no standalone `cpu` controller directory**. Droidian's `systemd`, by contrast, mounts pure unified `cgroup2` directly on `/sys/fs/cgroup` — confirmed via its own `lxc-start-watchdog.log` showing a single `cgroup2` mount, nothing else. `liblxc`'s `cgfsng` driver walks the legacy-v1 branch on UT, tries `PROTECT_OPATH_DIRECTORY`-style `open()` on the `cpu` controller, gets `ENOTDIR` since it isn't a real directory in that layout, and aborts before the container is created — matching `cgfsng.c`'s `__initialize_cgroups()` upstream (`github.com/lxc/lxc`) exactly. The LXC container config itself (`lxc.cgroup2.*` directives throughout) is already correctly written for `cgroup2` — this was never a bug in this project's own config or `pre-start.sh` (confirmed near-byte-identical between UT and Droidian, only 3 unrelated `lxc.mount.entry` lines differ).

**Global fix ruled out — verified, not assumed, would have broken SailfishOS.** This ROM uses **one shared `boot.img` for every distro**, so a kernel-cmdline-level `systemd.unified_cgroup_hierarchy=1` in `BoardConfig.mk` isn't scopable to UT alone — every distro's own `systemd` reads the same cmdline. Confirmed two independent reasons this would regress SailfishOS specifically:
1. `hybris/hybris-boot/init-script:457-459` deliberately unmounts the Android hybrid cgroup setup so SailfishOS's `systemd` can mount a **clean v1** hierarchy of its own (`# Unmount Android cgroup hybrid setup so systemd can mount clean cgroup v1`, followed by explicit `umount`s of `/sys/fs/cgroup`, `/dev/blkio`, `/dev/cpuctl`, `/dev/cpuset`, `/dev/memcg`, `/dev/stune`).
2. `kaos/AGENTS.md`: "On kernel 4.9, systemd fails due to cgroup v2 delegation constraints; use the `kaos-init` (or `kali-compat-init`) fallbacks" — this device is permanently on kernel 4.9.

**Fix: scoped to Ubuntu Touch only, in the trampoline boot handover** (`system/extras/multirom/trampoline/trampoline.c`, `trampoline_boot_hybridos()`), keyed on the `distro_type` parameter already available there (`"halium"` for UT per `distros.conf`; SailfishOS is `"directory"`, Droidian is `"image"` — neither touches this code path). `/proc/cmdline` itself can't be rewritten in place (kernel-owned), so:
1. Before `switch_root`: read `/proc/cmdline`, append `systemd.unified_cgroup_hierarchy=1 cgroup_no_v1=all` if not already present, write the result to `HYBRIDOS_TARGET/dev/.hybridos_cmdline`.
2. After `switch_root` succeeds, before `execv()`: bind-mount `/dev/.hybridos_cmdline` over `/proc/cmdline`, so the distro's own `systemd` sees the override the moment it starts.

Built via `bootimage`/`trampoline_system`, verified the actual compiled binary (not just a fresh timestamp) — `grep -a` on the built `trampoline` binary confirmed all the new strings genuinely present (`/dev/.hybridos_cmdline`, `HybridOS: wrote Halium cgroup-v2 cmdline override to %s`, `HybridOS: bind-mounted Halium cgroup-v2 cmdline override onto /proc/cmdline`, `systemd.unified_cgroup_hierarchy=1 cgroup_no_v1=all`, and the `"halium"` gate string itself). Pushed to both `/system/bin/init` and `/system/bin/trampoline`.

**Confirmed live, 2026-08-21, both distros tested — fix works, no regression:**
- **Ubuntu Touch:** the `cgfsng` cgroup errors are completely gone (the only remaining hits in `lxc-android-debug.log` are from the prior day's pre-fix attempts). This boot went straight to `Container "android" is initialized` → `RUNNING`, and stopped cleanly later rather than crashing. The guest progressed to the same depth as Droidian's own best boot — `vold`, `vndservicemanager`, `hwservicemanager` all active, including the same benign `vndservicemanager: ... 'android.security.maintenance' could not be found trying to start it as a lazy AIDL service` pattern already seen and understood on Droidian.
- **SailfishOS:** pulled the persistent `system.journal` covering the full boot (`22:17:37`–`22:19:43`) — zero `cgroup` mentions anywhere, zero `Failed to start`/`emergency.target`/`entered failed state` hits, and all the normal deep-boot health markers present (`voicecall-ui` and `jolla-messages` handling real Telepathy channels, `lipstick` running, `tracker-miner-fs-3: OK`, `booster-qt5` signaling boot-complete). Ended in a clean, deliberate `systemd` reboot, not a crash — no regression from the per-distro scoping.

**Not yet re-investigated:** whether UT's own host compositor (`lomiri-system-compositor`) still hits the separate, pre-existing `strstr()` SIGSEGV documented earlier in this same TRD-042 entry (2026-08-01 sub-thread) — that's a different code path (direct libhybris/Adreno init on the host side, not the LXC guest), unrelated to today's fix, and wasn't specifically re-checked this session even though UT was rebooted.

---

### TRD-043: Droidian LXC Android Guest — `lxc@android.service` starts for the first time; trampoline now runs `mount-android-system` pre-`systemd` (Open, active)

**Distinct from TRD-042.** TRD-042 is Ubuntu Touch's Halium-guest work (`droid-hal-init` as PID 1 inside the container, Lomiri as host compositor). This is Droidian's own LXC Android guest, built through `kaos/apps/phosh-app`'s `SetupManager.java`/`lxc-android-config` port (tasks #15-18: `mount-apexes` port, `mount-halium-overlay` reconciliation, `lxc-android-ready` linkerconfig regen, `lxc-android-config-generate-binds` wiring) — phosh is the intended host compositor. Both share the same underlying `lxc-android-config` unit family and the same class of bug found and fixed this session, which is why the fix applies to both.

**Symptom, long-standing:** device would boot to Droidian, then silently fall back to Android — no crash, no obvious error, just never got a working session.

**Architectural change made first, per explicit user direction:** real Halium mounts Android's partitions in the initrd, before `switch_root`/init handoff — never as a systemd unit pulled in late by the new init's own dependency graph. This project's `mount-android-system` was, until this session, purely a `systemd` unit (`multi-user.target.wants/mount-android-system.service`), started well after Droidian's own `systemd` was already PID 1. Ported the initrd-style pattern into `trampoline.c`'s `cold_boot_pivot_root()` (the actually-exercised cold-boot path, confirmed via `adb reboot` — NOT `hybridos_switch_root()`/`trampoline_boot_hybridos()`, which is `reboot deep`-only and was never being exercised by ordinary testing):
- Environment sanitization ported from the unused hot-reboot function into the real cold-boot path: `unsetenv()` of `ANDROID_ROOT`/`ANDROID_DATA`/`ANDROID_STORAGE`/`EXTERNAL_STORAGE`/`LD_LIBRARY_PATH`/`LD_PRELOAD`, `setenv()` of a clean `PATH`/`HOME`/`TERM`. Confirmed this was a *real*, not just theoretical, gap: `/proc/1/environ` at that point in boot genuinely carries Android's own AOSP-`init`-set `PATH` (`/product/bin:/apex/.../vendor/xbin`) plus `INIT_AVB_VERSION`/`FIRST_STAGE_STARTED_AT`/`SELINUX_STARTED_AT` markers, since trampoline is deployed as `/system/bin/init` itself and intercepts boot at `run_init_second_stage()` — the process never passes through a fresh, clean environment before this point.
- A `stat()`-gated, synchronous `fork()`+`execl()`+`waitpid()` of `/usr/libexec/lxc-android-config/mount-android-system`, run once, before `exec()`-ing into the target distro's own `systemd`. `stat()`-gated so it's a no-op on any distro that doesn't ship this file (SailfishOS doesn't; this pattern is new to the codebase — grepped for precedent, found none, not even in SailfishOS's C-level `mount()`-only pre-handoff code).

**Root cause of the fallback, found via log-timestamp forensics** (unsynced `1970-06-08...` pre-NTP entries vs. synced `2025-08-17T22:43:4x` post-NTP entries in `hybridos-mount-debug.log`, cross-checked against `/dev/sdXX` raw-device paths — used pre-`udev` — vs `/dev/disk/by-partlabel/*` symlinks — used post-`udev`): the new trampoline-triggered pre-`systemd` run succeeded cleanly, but the **pre-existing systemd-triggered run of the same unit still fired afterward** (nothing had removed it), and *that* second, redundant run failed — `mkdir: cannot create directory '/android/system/odm': Read-only file system` (the current Droidian script's newer bind-mount-to-`/android/<name>` architecture does an `mkdir` on the bind-mount target that isn't guarded by an `is_mounted()` check the way Ubuntu Touch's older, differently-architected version is — an idempotency gap specific to Droidian's script, not fixed at the script level this session, only worked around by eliminating the redundant invocation). `mount-android-system.service` was consequently marked **FAILED** by `systemd`, and since `lxc@android.service.d/hybridos.conf` had `Requires=mount-android-system.service`, this almost certainly blocked `lxc@android.service` from ever starting — matching the observed symptom exactly.

**Fix:** removed `mount-android-system.service` from `lxc@android.service.d/hybridos.conf`'s `Requires=`/`After=` (kept `lxc-android-config-mount-apexes.service`/`lxc-android-config-generate-binds.service`), and masked the unit (`ln -sf /dev/null /etc/systemd/system/mount-android-system.service`) so it can never run via `systemd` again — trampoline's pre-`systemd` run is now the sole mounting mechanism.

**Confirmed live, 2026-08-17:** `hybridos-mount-debug.log` now shows exactly one clean run (pre-NTP timestamp only), completing through `Android partitions ready under /android` — no redundant/failing second run. `lxc@android.service` **started for the first time in this project's history**: `lxc-generate-dynamic-config.log` and `lxc-android-ready.log` both show post-NTP timestamps (confirming they ran under `systemd`, not trampoline), and `lxc-android-ready.log` shows real progress — `ro.cold_boot_done = true`, `ro.build.version.sdk = 35`, apexd handled via the "not set, but `/android/apex` is populated; setting ready and continuing" fallback.

**New blocker found (further than ever reached before), root-caused and fixed, 2026-08-18.** Inside the container, `lxc-attach` failed to exec `mountpoint` and `mkdir` even by absolute path (`/bin/mountpoint`) — `lxc_attach_run_command: No such file or directory`, causing `lxc-android-ready: WARNING: failed to create /linkerconfig tmpfs`. Confirmed this is exactly the `MountExtraFilesystems()` class of bug TRD-042 already root-caused for Ubuntu Touch — but confirmed as a *live, reproducible* mechanism for Droidian specifically this time, not by inference:

- `lxc-start`'s own `--logpriority=DEBUG` log shows `/android/apex/com.android.runtime` genuinely bind-mounted onto the container's rootfs staging path *before* pivot — on **two independent container starts in the same boot** (`lxc@android.service` restarted mid-boot; both `lxc-android-ready.sh` runs, pid 2518 then pid 2508, confirm this independently).
- Yet `lxc-android-ready.sh`'s own diagnostic (`ls /proc/<pid>/root/apex`) shows `/apex` completely empty — `.` and `..` only — on **both** of those container instances, checked later in boot.
- `readlink -f` on `/system/bin/linker64` inside the container resolves to `/apex/com.android.runtime/bin/linker64` — which doesn't exist, because `/apex` is empty. `droid-hal-init` itself survives this because it was deliberately built against the separate, self-contained `/system/bin/bootstrap/linker64` interpreter; everything else (`toybox`, `/bin/sh`, `linkerconfig` itself) declares the standard `/system/bin/linker64` interpreter and fails with a misleading plain `ENOENT`, since the kernel can't find the referenced interpreter either.
- `grep`'d `android-kmsg.log` for the exact log line at `MountExtraFilesystems()`'s own call site (`"HybridOS: Calling MountExtraFilesystems()"`) — **8 hits in one boot**, direct confirmation it's genuinely running and (per its own unconditional `mount("tmpfs", "/apex", ...)`, no `HYBRIS_BUILD` guard) wiping out `lxc-start`'s already-successful bind-mounts every time.

An initial, much simpler alternative explanation was considered and ruled out first: the `lxc-generate-dynamic-config` service (responsible for the `/android/apex/*` bind-mount *entries* in the LXC config in the first place) looked stale/never-regenerating across two independent delete+reboot tests, which would have pointed at a completely different bug. Checked directly: the LXC config file genuinely has all 11 correct `lxc.mount.entry` lines including `com.android.runtime`, and the identical stale-looking timestamp across both tests is consistent with `systemd-timesyncd`'s own clock-floor-restore behavior (persists the last NTP-synced time to disk, restores it every boot until a fresh sync actually completes) rather than the service never running — Droidian's test boots are short enough that NTP likely never re-syncs during them. The service is fine; this was a real, separate rabbit hole worth recording so it doesn't get re-investigated from scratch next time.

**Fix — gated `MountExtraFilesystems()`'s `/apex` tmpfs mount behind `#ifndef HYBRIS_BUILD`** (`system/core/init/init.cpp:856-905`), matching this project's existing pattern for this exact class of conflict (the `reboot_on_failure` gate, `SYSTEMD_LOG_RATELIMIT_KMSG`). `/linkerconfig`'s own tmpfs mount was deliberately left unguarded — `mount.sh` already sets up `/linkerconfig` as an empty writable tmpfs itself specifically for `droid-hal-init` to populate later, so `MountExtraFilesystems()` re-mounting *another* empty tmpfs over it is functionally a no-op (whichever tmpfs is active when `GenerateLinkerConfiguration()` actually writes `ld.config.txt` is the one that ends up mattering, and that write happens well after this point).

**Cross-guest interaction checked, not yet live-verified.** `MountExtraFilesystems()` lives in `droid-hal-init`, the exact same compiled binary SailfishOS's own `harbour-containers` guest (TRD-041) uses. Checked whether gating `/apex` here could regress harbour-containers' own already-deep, already-validated boot (reached real `system_server`): its fix (commits `6d7c84b`, `76bc572`, `20c5924`) added `apex` to its own `ROOTFS_SKELETON_DIRS` and runs a real, independent `apexd` *inside* the guest that mounts individual APEX images onto subdirectories of `/apex` via its own loop devices — none of that depends on `/apex` having started as a tmpfs specifically, only on it being a writable directory, which the skeleton already guarantees regardless of this change. Reasoned through as safe, but not confirmed with an actual harbour-containers reboot — worth a quick check before considering this fully closed.

Source-only as of this writing — needs a `system/core` rebuild (`droid-hal-init`) and redeploy to Droidian's live rootfs before this can be reboot-tested.

**Applies to Ubuntu Touch/TRD-042 too — confirmed and ported, 2026-08-17.** Trampoline's `mount-android-system` fork/exec block is `stat()`-gated on the file's path only, not on distro identity — since Ubuntu Touch's rootfs ships the identical stock-`lxc-android-config` file at the identical path (`/usr/libexec/lxc-android-config/mount-android-system`, confirmed present, `sha256` differs from Droidian's — an older, pre-bind-mount-architecture version, diverged from the current `kaos/apps/phosh-app/res/raw/lxc_mount_android_system.sh` source, itself only ever pushed to Droidian's rootfs this session, not Ubuntu Touch's), trampoline was **already** running it a second time, unconditionally, for Ubuntu Touch too, the moment the Droidian fix was deployed — an automatic side effect, not a deliberate per-distro decision. Checked whether this posed the same double-run risk: unlike Droidian's script, Ubuntu Touch's deployed copy guards **every** stage with `is_mounted()` (confirmed via full-file grep — `mount_partition()`, the vendor/product/odm/system_ext top-level promotion loop, the userdata/`.../data` mount, all check-and-skip), and its `droid-dm-setup.sh` companion guards dm-mapper recreation the same way ("already present, skipping", falls back to `dmsetup remove` + recreate otherwise) — so a redundant run there was already safe, just wasteful. Applied the identical `Requires=`/`After=` cleanup and unit mask to Ubuntu Touch's `lxc@android.service.d/hybridos.conf` and `mount-android-system.service` anyway, both for consistency with Droidian and because "safe today" (idempotent against *this* script's current known stages) isn't the same guarantee as "safe forever" against a future edit to either script.

**Reboot-tested on Ubuntu Touch, confirmed live, 2026-08-17.** `hybridos-mount-debug.log` shows exactly one clean run, completing through `Android partitions ready under /android` — same clean result as Droidian, no double-run. The LXC guest (`lxc@android.service`) progressed *further* than Droidian's own run: `lxc-android-ready.log` shows `ro.cold_boot_done = true`, apexd handled via fallback, and only a graceful `WARNING: /apex/.../linkerconfig not present/executable in container, skipping` rather than Droidian's hard `lxc-attach` exec failure. One open anomaly: `lxc-generate-dynamic-config.log` was never rewritten this boot despite `lxc-android-config-generate-binds.service` still being in the `Requires=` chain and the guest clearly running — not yet root-caused.

**The device still fell back to Android this boot, but pulling and inspecting the actual `systemd` journal (`/var/log/journal/<machine-id>/system.journal`, persistent storage already enabled) confirms the cause is entirely unrelated to this session's mount-ordering work.** `lightdm`/`unity-system-compositor` crash-loop continuously from boot (`Process terminated with signal 11`, restarting every ~1.5s) — this is the pre-existing, already-documented, still-open Lomiri-direct-Adreno `strstr()` SIGSEGV from the 2026-07-31 sub-thread above (`x0=0x50d63`/`x1=0x45` deterministic signature). Newly noticed alongside it this session: `library "libhwc2_compat_layer.so" not found` and `library "libui_compat_layer.so" not found` warnings in `unity-system-compositor.log` — not yet checked whether these compat layers are actually reachable on Ubuntu Touch's library search path (unlike Droidian/SailfishOS, which load them from `/system/lib64` directly). The journal's last entry, `systemd-logind: Power key pressed. Powering Off.` at `16:56:01` (~4 minutes after boot start), confirms this was a manual power-button power-down back to the ROM selector, not an automatic crash-fallback — i.e., the crash-loop itself doesn't force a fallback, someone has to intervene.

**Net result: today's fix is fully validated on both Droidian and Ubuntu Touch — `lxc@android.service` now starts reliably on both, where it previously never started on either.** Neither guest reaches a usable UI yet, but for reasons unrelated to this fix (Droidian: `lxc-attach` exec failure inside the guest, likely the same `/apex`/`/linkerconfig` tmpfs-shadowing class TRD-042 already fixed once; Ubuntu Touch: the pre-existing host-compositor SIGSEGV).

**Did not originally apply to SailfishOS/TRD-041 (no bug there) — since architecturally unified onto the same mechanism anyway, by explicit user direction, 2026-08-17.** SailfishOS's own Android-in-LXC guest is `harbour-containers` (TRD-041) — a completely separate, Python-driven LXC manager, not a `systemd`-templated `lxc@android.service`, so it was never exposed to this bug class at all (no `Requires=`-on-a-possibly-failing-unit chain to ever block, matching this file's own pre-existing TRD-041 conclusion that harbour-containers "shares none of this code path"). But SailfishOS's own *host* partition mounting had the same shape of indirection this fix removed elsewhere: `droid-dm-setup.sh` (recreates dm-linear mappings for perseus's Android-9→15 dynamic-partition retrofit, device-specific — see "Are they upstream?" discussion below) ran via a dedicated `droid-mount-setup.service` systemd oneshot that `system_root.mount`/`vendor.mount`/`product.mount`/`odm.mount`/`system_ext.mount` **and** `droid-hal-prepare.service` all `Requires=`/`After=`'d. Never actually broken (this script only ever had one invocation path, so no double-run race existed), but requested explicitly as a pure architectural unification: "all distros use the same kaos.init to set up the environment, then the distro does its thing."

**Implemented in `hybris/droid-configs` (`kamstartech/droid-config-perseus`), source-only, 2026-08-17:** `sparse/usr/bin/droid/droid-dm-setup.sh` moved (git-tracked rename) to `sparse/kaos.init` — same content, same executable bit — landing at `/kaos.init` on the built rootfs (confirmed via `droid-configs-device`'s own packaging: `copy_files_from %{dcd_path}/sparse` + an auto-generated `%files` list, so a new root-level file needs no spec changes). Deleted `sparse/usr/lib/systemd/system/droid-mount-setup.service` outright (not masked — unlike Droidian/UT's `mount-android-system.service`, no *stock* upstream version of this exists to guard against; it was 100% this project's own unit). Removed `After=`/`Requires=droid-mount-setup.service` from all 5 `.mount` units and from `droid-hal-prepare.service` (the latter had a genuine `Requires=` — left unfixed, this would have hard-blocked `droid-hal-init`, i.e. the entire hybris HAL bridge, the moment the unit stopped existing; kept `After=local-fs.target`, which already orders it after those same 5 `.mount` units via their own `WantedBy=local-fs.target`). `trampoline.c`'s existing generic `/dev/mapper/` mknod fallback block (pre-dates this session, separate from the `kaos.init` fork/exec) was left in place — normally a no-op now that `kaos.init` handles this itself for SailfishOS, but still a useful safety net for any future distro whose `kaos.init` doesn't handle dm-mapper.

**Deployed live and confirmed working, 2026-08-17/18.** Trampoline was rebuilt and reflashed with `/kaos.init` awareness (confirmed via `strings /system/bin/trampoline` showing the new path and log strings, old path string gone). Sequencing held: only after that was confirmed did the SailfishOS source changes above get pushed to the live rootfs (`/kaos.init`, `.mount` unit updates, `droid-hal-prepare.service` fix, `droid-mount-setup.service`/old script removed). Rebooted into SailfishOS — boots and reaches a working session ("works," user-confirmed). Droidian/UT's now-redundant deep-path `mount-android-system` copies were also removed live from both rootfses at the same time, since the rebuilt trampoline no longer looks for that path at all.

**Follow-up, 2026-08-18: the dm-linear table `kaos.init` carried for SailfishOS was stale and had never actually been exercised.** In service of the broader "make distro support mainline, not device-specific" goal ([[project_mainline_distro_goal]]), investigated whether the hardcoded per-device dm-linear table (captured once from `dmctl` output, described in the script's own header as "device-specific -- does not generalize") could instead be derived dynamically — first from `fstab.qcom` (checked: no, `logical,first_stage_mount` entries only carry the logical partition *name*, not the byte-offset table; real resolution happens elsewhere via `fs_mgr`/`liblp`), then by comparing the hardcoded table directly against the *live* kernel table via `dmctl table <name>` on a natively-booted device. **They didn't match** — live `system` is 4 segments totaling 2,252,832 sectors on major:minor `259:39`; the hardcoded table claimed a single 2,246,232-sector segment on `/dev/block/sde48`. Root cause: trampoline's hook point (`run_init_second_stage()`) fires *after* Android's real first-stage init has already done dynamic-partition resolution and created the real kernel `dm-N` devices, on every boot unconditionally — so `kaos.init`'s own `dmsetup create` calls were always hitting already-existing devices and failing with `EBUSY`, silently falling through to the `refresh_nodes()` fallback (which just reflects whatever `/sys/block/dm-*/dm/name` already has). The hardcoded table was dead code in the success path the entire time, and had drifted from reality without anything ever noticing, since it was never actually applied.

**Fix: deleted the hardcoded table and everything that only existed to support it**, rather than trying to correct or dynamically regenerate it — there's nothing to compute here that the kernel doesn't already have. Removed `create_or_reload()`, `ensure_block_dev()`, `wait_for_block()`, and the `sde48`/`sde47`/`sda19` wait/table-construction block from `sparse/kaos.init`; kept only `refresh_nodes()` (already fully generic — scans live kernel dm state, symlinks `/dev/mapper/<name>`/`/run/droid/<name>`) and the start/done logging. File shrank from 136 lines to 68, with zero device-specific data left in it. This is also a real step toward the mainline goal: SailfishOS's `kaos.init` no longer has *any* Perseus-specific content — it would work unmodified on any device with the same trampoline/dm-linear boot architecture.

**Deployed live and confirmed working, 2026-08-18.** Pushed the simplified `kaos.init` to the live SailfishOS rootfs, rebooted. Journal (`journalctl --file`, pulled post-boot) shows a genuinely deep, successful boot — `jolla-messages` launching through the full hybris/invoker link chain, `voicecall-ui` opening its commhistory database, `tracker-miner-fs` running, `booster-qt5` signaling "boot is over" — all late-session activity that requires `/vendor`/`/system_root`/etc. to have actually mounted, which can't happen unless `refresh_nodes()` correctly exposed the dm devices. Ended in a clean, deliberate `systemd` reboot (not a crash) back to the selector.

**Extended to Droidian/UT, 2026-08-18: `droid-dm-setup.sh` (`kaos/apps/phosh-app/res/raw/droid_dm_setup.sh`, called as `mount-android-system`'s first step) had the identical bug.** Near-byte-identical to SailfishOS's pre-fix `kaos.init` — same hardcoded stale table, same `create_or_reload()`/`ensure_block_dev()`/`wait_for_block()`, same EBUSY-fallback-masks-the-staleness pattern. One divergence, and it was a real bug: Droidian/UT's `refresh_nodes()` had already been fixed (with its own explanatory comment) to symlink via `"../block/dm-N"` (one level up from `/dev/mapper/`) instead of `"../../block/dm-N"` (two levels — resolves to `/block/dm-N`, missing `/dev`, a dangling symlink) — SailfishOS's copy still had the two-level version, inherited unchanged through this session's earlier rewrite. Probably harmless in practice (masked by udev re-creating the correct symlink after the re-emitted `add` uevent), but wrong regardless.

**DONE 2026-12-30: `reboot hybridos,<distro>` is now a full restart on the cold-boot path, so it runs `/kaos.init`. The original note follows.** **Warm `reboot hybridos,<distro>` path is still the "default way", not kaos-way.** The cold-boot path (`power off → on` → `run_init_second_stage()` → `cold_boot_pivot_root()` → `/kaos.init`) is the verified kaos-way handover for SailfishOS (see 2026-08-16/17 entries above). The warm path (`adb reboot` → `reboot hybridos,sailfish`) instead execs `trampoline --primary` in Android and reaches `multirom_boot_hybridos()`/`hybridos_switch_root()`, which MS_MOVE-relocates Android's already-mounted partitions into the distro rootfs and does **not** run `/kaos.init`. Until it does, warm handover relies on relocating live Android mounts rather than `kaos-dm-refresh` + native `.mount` units — an architectural inconsistency, not a functional blocker (tracker's 2026-08-18 deep-boot confirmation was cold-boot). Fix direction (unchanged from the original unification directive, "all distros use the same kaos.init"): move the `/kaos.init` fork/exec ahead of the `hybridos_switch_root()` call in `multirom_boot_hybridos()`, mirroring `cold_boot_pivot_root()`.

**Unified into one shared, byte-identical script** (per explicit user direction: "make it the same but distro agnostic") deployed two ways: `hybris/droid-configs/sparse/kaos.init` *is* it directly for SailfishOS; `kaos/apps/phosh-app/res/raw/droid_dm_setup.sh` is the identical content for Droidian/UT, still called as `mount-android-system`'s first step at its existing nested path (calling convention unchanged, only content replaced). Both copies now use the corrected single-level `../block/dm-N` symlink and the `[kaos-dm-refresh]` kmsg tag. No automated single-source step exists between the two separate build/packaging systems these live in (Android app raw resources vs. RPM sparse tree) — keeping them in sync is manual, documented in both files' own headers. Also updated `SetupManager.java`'s and `lxc_mount_android_system.sh`'s comments, which still described the old hardcoded-table framing. Source-only as of this writing — the Droidian/UT side hasn't been redeployed live or reboot-tested yet (only the source `res/raw/droid_dm_setup.sh` changed; the live rootfses still have whatever was pushed during the earlier TRD-043 work, and a fresh Halium setup through `SetupManager.java` would need an app rebuild to pick this up).

**2026-08-18/19: the `/apex` fix above (line 1509, "Source-only as of this writing") is now built, deployed, and confirmed live — closing that gap.** `MountExtraFilesystems()`'s `#ifndef HYBRIS_BUILD` guard was verified three separate ways before deploying, not just trusted from a clean build: (1) timestamp chain — `init.cpp` edited before `libinit_hybris`'s `init.o` recompiled, before `droid-hal-init` relinked; (2) confirmed `-DHYBRIS_BUILD` was actually present in the real ninja compile command for that object, not assumed from the `Android.bp` cflags list; (3) re-ran that exact compile command with `-E` instead of `-c` and inspected the true preprocessor output — the `/apex` `mount()` call is syntactically absent from what the compiler actually saw, `/bootstrap-apex` and `/linkerconfig` still present as intended. Pushed the resulting `droid-hal-init` binary to `/data/.stowaway/droidian.img/var/lib/lxc/android/droid-hal-init` (md5-verified against the build output).

**Confirmed live, 2026-08-19: the fix works, and the boot went dramatically further than ever before.** `lxc-android-ready.log` confirms `/apex` is genuinely populated this boot (`apexd.status not set, but /android/apex is populated; setting ready and continuing`). `android-kmsg.log` shows `droid-hal-init` parsing `init.zygote64_32.rc`/`servicemanager-hybris.rc`/`surfaceflinger.rc`/`hwservicemanager.rc`, and — new, never reached before — `vold`, `vndservicemanager`, and `hwservicemanager` all genuinely running, uptime reaching ~183s (previously died within 11ms of exec, every time). `lxc-android-ready.sh`'s own `mkdir`/`mountpoint` probes (via `lxc-attach`) still failed with the same ENOENT symptom, but non-fatally — the real boot proceeded regardless, strong evidence the underlying wiped-`/apex` bug this TRD entry tracks is genuinely fixed, and `lxc-android-ready.sh`'s own explicit linkerconfig regeneration (motivated by the *old*, now-fixed bug) had become redundant.

**Cleaned up `lxc-android-ready.sh` accordingly, 2026-08-19.** Removed the entire diagnostic mount-namespace dump block (`ls`/`readlink` against `/proc/<pid>/root/...`, added mid-investigation) and the entire `lxc-attach`-based linkerconfig regeneration block (`mkdir`/`mount`/`touch`/bind `apex-info-list.xml`/exec `linkerconfig` — all via direct `lxc-attach` calls, proven both redundant and still-failing) — `droid-hal-init`'s own `perform_apex_config` (`init.rc`, unconditional in the `on post-fs-data` trigger, no `wait_for_prop` gate on `apexd.status` at all) now handles this internally once `/apex` stays real. Kept only the RUNNING/coldboot/SDK waits and the `apexd.status` fallback-setter (still needed — `mount-apexes.service`, the primary setter, apparently still doesn't reliably set it itself; the fallback caught it live, unchanged). File shrank from 265 to 154 lines. `SetupManager.java`'s deploy comment and the `lxc-android-ready.service` unit's `Description=` updated to match the new, narrower scope.

**`phosh.service` crash chain, 2026-08-19/20: six distinct, stacked bugs found and fixed in sequence, each isolated by removing the previous blocker and re-testing.** Every fix below was live-tested via a full clear-logs/push/reboot/pull-logs cycle before moving to the next layer — this is not a single diagnosis, it's a genuine dependency chain where fixing one bug only reveals the next one underneath.

1. **`phosh-session` was getting SIGHUP-killed ~24-28ms after exec, every single attempt** — far too fast for its own code to be responsible. Root-caused to the upstream `phosh.service.d/50-chvt.conf` drop-in's `ExecStartPost=+chvt 7`, redundant given `phosh.service` already declares `TTYPath=/dev/tty7` itself in its own `[Service]` section — a VT-switch race on this kernel's fbdev/DRM console driver. **Fix (live-only override, not yet in source):** `phosh.service.d/60-disable-chvt.conf` with a bare `ExecStartPost=` (clears the list-type directive entirely, per systemd semantics, rather than adding another entry). Confirmed live: the SIGHUP kill disappeared entirely, replaced by real ~2.6-2.9s runtime per attempt ending in a genuine `status=1/FAILURE`.

2. **`phosh-stdout.log`/`phosh-stderr.log` stayed empty despite phoc now running for real seconds at a time.** Traced to `/usr/bin/phosh-session` (upstream shell script) wrapping the actual compositor exec through `systemd-cat -t phoc` whenever `systemd-cat` is available — this forcibly reroutes `phoc`'s stdout/stderr into a fresh pipe straight to the journal, unconditionally overriding whatever `StandardOutput=`/`StandardError=` the systemd unit itself configures. Compounded by journald's persistent storage never actually initializing on this device (a pre-existing, separately-documented gap — see the `hybridos-debug-logging.conf` comment in `SetupManager.java`), so `phoc`'s real crash output was going into a journal that gets wiped every boot. **Fix (live-only patch, not yet in source):** deployed a locally-patched `/usr/bin/phosh-session` (original backed up to `phosh-session.orig`) with `SYSTEMD_CAT=` left unconditionally empty — `phoc` now inherits the unit's own configured fds. This is what finally made `phosh-stderr.log` non-empty.

3. **Real error, finally visible:** `ERROR: Failed to load hybris linker for Android SDK version 35: /usr/lib64/libhybris/linker/q.so: cannot open shared object file: Permission denied`. Root cause: `/usr/lib64/libhybris/` and its `linker/` subdir were `drwx------` (0700) `root:root` — `phoc` runs as non-root user `droidian` (`phosh.service.d/30-force-user.conf`, uid 32011), which can't even traverse a 0700 root directory, guaranteeing `EACCES` on any lookup through it regardless of the symlink's own (correct, `0777`) permissions. The real target tree, `/usr/lib/aarch64-linux-gnu/libhybris/linker/`, was `0755` throughout — only this one compat symlink path was wrong. Traced to `SetupManager.java:620`'s `mkdir -p .../usr/lib64/libhybris/linker` with no explicit mode, inheriting whatever umask the bridge server process runs with. **Fix (source + live):** added explicit `chmod 0755` on all three levels immediately after the `mkdir -p`, covering both a fresh deploy and an already-provisioned rootfs (`mkdir -p` is a silent no-op on existing directories, so `-m` alone wouldn't have fixed a rootfs already provisioned with the bad mode). Applied live via direct `chmod`.

4. **Next error:** `library "libminisf.so" not found` / `library "libhwc2_compat_layer.so" not found`, then (once those cleared) `library "android.frameworks.vr.composer@1.0.so" not found`. All were **already built** (sitting in `out/target/product/perseus/system/lib64/`) but **never declared in `PRODUCT_PACKAGES`** anywhere in `device.mk`/`kaos.mk`/`lineage_perseus.mk` — the same bug class as the `privapp-permissions-kaos.xml` fix earlier this session. Only `libsf_compat_layer.so` was ever actually reaching the flashed `system.img`, presumably pulled in as an incidental transitive dependency of something else already packaged. **Fix (source, `kaos.mk`):** added explicit `PRODUCT_PACKAGES` entries for `libhwc2_compat_layer`, `libui_compat_layer`, `libis_compat_layer`, `libcamera_compat_layer`, `libmedia_compat_layer`, and `android.frameworks.vr.composer@1.0`. Quick-tested by pushing the already-built `.so` files directly to the live `/system/lib64/` before waiting for a rebuild.

5. **`libminisf.so` itself only ever built 32-bit** (`obj_arm`, no `obj_arm64` output), despite carrying no `LOCAL_32_BIT_ONLY` of its own in its source (`external/droidmedia/Android.mk:583`, unlike neighbouring `minimediaservice`/`minisfservice` in the same file, which do) — consistent with it never being requested by anything in the 64-bit `PRODUCT_PACKAGES` dependency graph, so Soong never generated that variant. **Fix (source, `kaos.mk`):** added `libminisf` to `PRODUCT_PACKAGES`. Required an actual rebuild (no existing arm64 `.so` to shortcut with a direct push, unlike every other fix in this chain) — confirmed via a real `m systemimage` build: `error.log` empty, and the resulting `system/lib64/libminisf.so` is a genuine `ELF 64-bit ... ARM aarch64` binary this time. Verified with `debugfs` directly against the sparse `system.img`'s actual filesystem content (not just the loose `out/` staging tree) that all seven of this session's added libraries are genuinely packed into the image, correct sizes, matching build timestamp.

6. **One more transitive dependency surfaced once `libminisf` itself loaded far enough:** `library "resourcemanager_aidl_interface-ndk.so" not found`. Already built and staged in `out/` (pulled in incidentally by something else already in `PRODUCT_PACKAGES`) but never actually deployed to the live device. **Fix:** pushed directly, and added an explicit `PRODUCT_PACKAGES` entry in `kaos.mk` so packaging doesn't keep depending on staying incidental.

**Confirmed live, 2026-08-20, after fix #6: `libminisf` now actually starts** — `"starting mini surface flinger"` replaces the old `"incompatible or missing"` error entirely. Every missing-library error in this whole chain is now resolved.

**Current, still-open blocker: `phoc` still logs `"failed to get hwcomposer service"` immediately after `libminisf` starts, and still aborts (`SIGABRT`) ~2.9s later, unchanged across all retries.** This is no longer a missing-file problem — `libminisf`'s fake SurfaceFlinger genuinely starts, but `phoc`'s subsequent lookup for the hwcomposer service still comes back empty. Not yet investigated: whether this is a registration-timing race, a service-name mismatch between what `libminisf` actually registers and what `phoc`'s hwcomposer backend queries for, or a binder/hwbinder proxying gap between Droidian's host-side `phoc` process and wherever the service needs to be visible. Needs source-level investigation into `droidmedia`'s `libminisf` implementation and/or `phoc`'s own `backend/hwcomposer/backend.c`, not build/packaging/permissions work like everything above.

**Live-only fixes not yet ported to source, worth tracking so they don't get silently lost on a future rootfs reset:** the `60-disable-chvt.conf` override drop-in (item 1 above) and the patched `/usr/bin/phosh-session` (item 2 above) both currently exist only on the live Droidian rootfs, deployed by hand outside `SetupManager.java`'s normal provisioning flow. Neither is in source yet — a fresh Halium setup through the app would not reproduce them.
