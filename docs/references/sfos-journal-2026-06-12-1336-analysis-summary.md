# SailfishOS Journal Analysis Summary

**Session folder:** `/home/jimmy/hadk/device-logs/sfos-journal-2026-06-12-1336/`  
**Device:** Xiaomi Mi Mix 3 (perseus), ae712b83  
**Source:** `/data/.stowaway/sailfish/var/log/journal/` + `/var/log/*` pulled via `adb root`  
**Boot covered:** single SailfishOS boot, journal Boot ID `cc2f5d0a911541f7af2c628d27b88aa2`  
**Log time span:** Thu 2026-03-12 08:58:49 EET → Thu 2026-03-12 09:26:25 EET (device clock unset; ignore absolute date)  

---

## How the rootfs/journals were accessed

1. Confirmed SailfishOS is a tarball-based distro registered in `/data/.stowaway/distros.conf` → `path=sailfish`.
2. Used `adb root` (parent-requested approach) to read `/data/.stowaway/sailfish/` read-only.
3. Persistent journald is enabled (`/var/log/journal/dfb024213fac47cc9297b2956acdd5ac/`).
4. Pulled the full journal directory plus diagnostic captures:
   - `droid-hal-kmsg.log`, `qcril-logcat.log`, `sfos-diag*.log`, `usb-rndis.log`, `boot.log`, `systemboot.log`.
5. Analyzed locally with host `journalctl` (systemd 260) and text search.

---

## Key findings by severity

### HIGH — Modem/Radio still not functional (TRD-010)

- **qcrild is running** (pid 5288, `u:r:rild:s0`) and the Qualcomm modem PIL **did boot** this time:
  - `pil-q6v5-mss: modem: loading from ...`
  - `pil-q6v5-mss: MBA boot done`
  - `pil-q6v5-mss: modem: Brought out of reset`
  - `pil-q6v5-mss: modem: Power/Clock ready interrupt received`
- **qseecomd was enabled** in this boot and started cleanly (pid 3619) — no crash loop visible in kmsg.
- **BUT:** `ofono` still failed to register `IRadio`:
  - `registerForNotifications(android.hardware.radio.config@1.0::IRadioConfig) failed`
  - `registerForNotifications(android.hardware.radio@1.2::IRadio) failed`
  - `registerForNotifications(android.hardware.radio@1.4::IRadio) failed`
- **qcril-logcat.log is empty of qcril messages** (file is mostly `libperfmgr`/`powerhal` chatter). `sfos-diag-radio.log` is 0 bytes. We lack qcrild stderr, so the exact reason IRadio is not published is unknown.
- **Cross-reference:** TRD-010 Part 2 (IRadio not registered) remains open.

### HIGH — Sensors dead (TRD-011)

- `sensorfwd` started and stayed running, but reports:
  - `Plugin not available: "proximitysensor"`
  - `Plugin not available: "alssensor"`
  - `Plugin not available: "orientationsensor"`
  - `Plugin not available: "wakeupsensor"`
- Drop-in `ExecStartPre` waits for `android.hardware.sensors` process, but plugins still fail to load.
- `/usr/bin/test_sensors` is missing from the rootfs.
- **Cross-reference:** TRD-011 status is BROKEN; timing fix did not resolve plugin loading.

### MEDIUM — Loudspeaker amplifier bring-up fails (TRD-017 / TRD-019)

- `tas2557` I2C probe succeeds, but early firmware request fails:
  - `firmware tas2557_uCDSP.bin: firmware_loading_store: unexpected value (0)`
  - `tas2557_fw_ready: firmware is not loaded`
  - `droid-load-firmware.sh` exits 1 (13+ occurrences in journal, 25+ total).
- Later `tas2557_enable` retries and reports `firmware is loaded`, but then:
  - `ERROR safe guard failure!`
  - `I2C COMM error, restart SmartAmp`
- SoundWire speaker amps (`wsa881x.20170211` etc.) all fail probe with `-22` (`swr_get_logical_dev_num: Error -22`).
- **Cross-reference:** TRD-017 Part 1 and TRD-019 still open.

### MEDIUM — libbinder system/vendor mismatch (TRD-018)

- 51 `Parcel: Expecting header 0x564e4452 but found 0x53595354. Mixing copies of libbinder?` warnings.
- `sfos-diag` confirms `qcrild [5288]` maps BOTH `/system/lib64/libbinder.so` AND `/vendor/lib64/libbinder.so` (REAL-MIX).
- **Cross-reference:** TRD-018 mitigation disabled camera.provider/display.color, but qcrild itself is still mixing copies.

### MEDIUM — tracker-miner-fs-3 exits status 1

- `tracker-miner-fs-3.service: Failed with result 'exit-code'` at 09:00:22.
- Likely the recurring FTS5 `TrackerTokenizer` corruption noted in TRD-014.
- **Cross-reference:** TRD-014 workaround (delete `~/.cache/tracker3`) may need re-application.

### LOW — Booster-silica-media protocol failure (TRD-015)

- Repeated `booster-silica-media.service: Failed with result 'protocol'`.
- Hits `Start request repeated too quickly` and gives up.
- `booster-silica-media@jolla-camera.service` also failed with `exit-code`.
- **Cross-reference:** TRD-015 deferred; low functional impact.

### LOW — Various early mount/udev noise

- First-attempt dynamic partition mounts (`system_root`, `vendor`, `odm`, `system_ext`, `product`) fail with `exit-code` until `droid-mount-setup.service` creates `/run/droid/*` symlinks; they recover on retry.
- Many `systemd-udevd` `/dev/block/platform/.../by-num/pN` symlink failures (exit 1) — non-fatal.
- `dev-binderfs.mount` failed once (`exit-code`).
- `droid-late-start.service` failed with `exit-code`.
- `policies-setup.service` failed with `exit-code`.

### OBSERVATION — Areas that are working

- **GPU/graphics (TRD-022):** lipstick and apps use `/dev/kgsl-3d0` with Mesa zink/Turnip; UI reached home screen/startup wizard.
- **USB RNDIS/SSH (TRD-007):** `rndis0` up at `192.168.2.15/24`, UDC `a600000.dwc3` bound, sshd socket listening.
- **Contacts semaphore (TRD-013):** `/tmp` is `1777 root:root`, `qtcontacts-sqlite-semaphore` exists; no semaphore errors in journal.
- **BlueZ5 PulseAudio (TRD-012):** no module argument errors noted.

---

## Recommended next investigative steps

1. **Modem/IRadio (TRD-010):**
   - Capture qcrild stderr directly (wrapper service, `strace -f -e trace=write`, or redirect `/proc/PID/fd/2`) — this is the biggest data gap.
   - Check `binder-list -d /dev/hwbinder` output for `IRadio`/`IRadioConfig` inside SailfishOS.
   - Verify qseecomd actually stayed alive and TEE path is established; compare with a known-good Android boot.

2. **Sensors (TRD-011):**
   - Determine why hybris-adaptor plugins fail despite `android.hardware.sensors@1.0-service` running.
   - Run `ldd` / `strace -f sensorfwd` to see plugin load failures.
   - Check `primaryuse.conf` paths and whether `/usr/lib/sensord-qt5/` plugins are present and linked correctly.

3. **Audio amps (TRD-017 / TRD-019):**
   - Fix TAS2557 early firmware path (symlink in early-init or set `firmware_class.path`) so first probe succeeds.
   - Investigate WSA881x SoundWire logical-address failure — may need device-tree or bus-init ordering fix.

4. **libbinder mix (TRD-018):**
   - Fix qcrild's namespace so it only loads `/vendor/lib64/libbinder.so` + `/system/lib64/libbinder_ndk.so`; current `LD_LIBRARY_PATH` from `patch_rc_qcrild` may be forcing `/system/lib64/libbinder.so`.

5. **tracker-miner-fs-3 (TRD-014):**
   - Confirm `tracker3 reset` resolves; implement durable boot-time recovery or WAL checkpoint strategy.

---

*Analysis generated: 2026-06-12 from logs captured on device ae712b83.*
