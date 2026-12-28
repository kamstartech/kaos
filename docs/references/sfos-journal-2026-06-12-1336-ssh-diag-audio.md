# SailfishOS 5.0.0.76 Live Audio Diagnostics — Xiaomi Mi Mix 3 (perseus)

**Date:** 2026-06-12 (device wall-clock wrong: 2026-03-12)  
**Host:** `defaultuser@192.168.2.15` via tmux pane `0:4.1`  
**Kernel:** `Linux localhost 4.9.337-perf-g6d3a382ef236-dirty #30 SMP PREEMPT aarch64 GNU/Linux`  
**Scope:** TRD-017 / TRD-019 — TAS2557 + WSA881x speaker amplifier bring-up  
**Constraint:** Read-only diagnostics; no config or service changes made.

---

## 1. Commands Run

All commands executed through `/home/jimmy/hadk/.tmp/tmux_ssh_run.sh` against the existing SSH session.

### Batch 1 — firmware, scripts, PulseAudio, sysfs, props
```bash
{ echo "=== FIRMWARE TAS2557 ==="; find / -name "tas2557*" 2>/dev/null;
  echo "=== FIRMWARE WSA881X ==="; find / -name "wsa881x*" 2>/dev/null;
  echo "=== FIRMWARE DIRS ==="; ls -la /lib/firmware/ /vendor/firmware/ /system/etc/firmware/ /vendor/etc/ 2>/dev/null | head -100;
  echo "=== DROID-LOAD-FIRMWARE ==="; for f in /usr/bin/droid/droid-load-firmware.sh ...; do [ -f "$f" ] && cat "$f"; done;
  echo "=== SYSCTL FIRMWARE ==="; find /etc/sysctl.d /usr/lib/sysctl.d -type f 2>/dev/null | xargs grep -l firmware 2>/dev/null | xargs cat;
  echo "=== PULSEAUDIO STATUS ==="; systemctl status pulseaudio --no-pager 2>&1;
  echo "=== PACTL INFO/SINKS/CARDS ==="; pactl info; pactl list sinks; pactl list cards;
  echo "=== AUDIO PROCESSES ==="; ps -A | grep -i audio;
  echo "=== LSHAL AUDIO ==="; lshal | grep -i audio 2>&1;
  echo "=== DMESG AUDIO ==="; dmesg | grep -iE "tas2557|wsa881x|soundwire|firmware|audio" | tail -100;
  echo "=== SYSFS TAS2557/WSA881X ==="; find /sys -name "*tas2557*" 2>/dev/null; find /sys -name "*wsa881x*" 2>/dev/null;
  echo "=== I2C/SWR DEVICES/DRIVERS ==="; ls /sys/bus/i2c/devices/ /sys/bus/swr/devices/ /sys/bus/i2c/drivers/ /sys/bus/swr/drivers/ 2>/dev/null;
  echo "=== GETPROP AUDIO ==="; getprop | grep -iE "audio|tas2557|wsa" 2>/dev/null;
} > /tmp/audio_diag.txt 2>&1
```

### Batch 2 — deeper kernel / ALSA / systemd user state
```bash
{ echo "=== DMESG HEAD/TAS/SWR/FIRMWARE/AUDIO ==="; dmesg | head -20; dmesg | grep -i tas | tail -40; dmesg | grep -iE "soundwire|swr" | tail -40; dmesg | grep -i firmware | tail -40; dmesg | grep -i audio | tail -40;
  echo "=== FIRMWARE TIMEOUT ==="; cat /sys/class/firmware/timeout 2>&1;
  echo "=== ASOUND CARDS/DEVICES ==="; cat /proc/asound/cards; cat /proc/asound/devices;
  echo "=== I2C 2-004C DETAILS ==="; ls -la /sys/bus/i2c/devices/2-004c/ 2>&1;
  echo "=== TAS2557 DEBUG/REGMAP ==="; ls -la /sys/kernel/debug/asoc/sdm845-tavil-snd-card/ 2>&1; ls /sys/kernel/debug/regmap/ 2>&1 | head;
  echo "=== SYSTEMD PULSEAUDIO USER ==="; systemctl --user status pulseaudio --no-pager 2>&1;
  echo "=== PACTL SOURCES/MODULES ==="; pactl list sources; pactl list modules short;
  echo "=== FIRMWARE DEVTREE TAS2557 ==="; ls -la /sys/firmware/devicetree/base/soc/i2c@894000/tas2557@4c/ 2>&1;
  echo "=== VENDOR AUDIO FEATURES ==="; getprop | grep -E "vendor\.audio\.feature\.(wsa|spkr_prot|fluence|snd_mon)";
} > /tmp/audio_diag2.txt 2>&1
```

Raw captured outputs are retained alongside this report:
- `audio_diag_raw.txt` — full Batch 1 output
- `audio_diag2_raw.txt` — full Batch 2 output
- `audio_diag.b64` / `audio_diag2.b64` — base64 transport artifacts

Temp files on the device (`/tmp/audio_diag.txt`, `/tmp/audio_diag2.txt`) were removed after capture.

---

## 2. Key Findings

### 2.1 TAS2557 (mono speaker / smart amp)

| Item | Observation |
|------|-------------|
| Firmware files | `/lib/firmware/tas2557_uCDSP.bin` (42550 bytes) and `/vendor/firmware/tas2557_uCDSP.bin` both present. Config: `/vendor/etc/tas2557.ftcfg`. |
| Device Tree | `/sys/firmware/devicetree/base/soc/i2c@894000/tas2557@4c` exists with properties: `compatible`, `reg=0x4c`, `ti,bypass-tmax`, `ti,cdc-reset-gpio`, `ti,i2s-bits`, `ti,irq-gpio`. |
| I2C probe | Driver `tas2557` bound to I2C device `2-004c` (`/sys/bus/i2c/devices/2-004c/driver -> .../tas2557`). |
| Userspace node | `/dev/tas2557`, `/sys/class/misc/tas2557`, `/sys/devices/virtual/misc/tas2557` exist. |
| ASoC registration | `/sys/kernel/debug/asoc/sdm845-tavil-snd-card/codec:tas2557.2-004c` present. |
| Kernel log | **No TAS2557 messages in current dmesg ring.** Boot/probe messages have rolled out; the ring buffer starts at ~2892 s uptime. |

**Interpretation:** The TAS2557 is probed, bound, and registered with the ASoC card. Firmware is present in both `/lib/firmware` and `/vendor/firmware`. The previous journal errors (`firmware_loading_store: unexpected value (0)`, `droid-load-firmware.sh` exit 1, `I2C COMM error, restart SmartAmp`) are **not visible in the current dmesg ring**, so we cannot tell from this session whether they occurred at this boot or whether the amp recovered. The fact that the ASoC codec debug node exists suggests the driver reached at least the codec registration stage.

### 2.2 WSA881x (SoundWire stereo speaker amps)

| Item | Observation |
|------|-------------|
| Firmware files | **No `wsa881x*` firmware files found anywhere on the filesystem.** |
| Device Tree | Four WSA881x slaves declared under `slim@171c0000/tavil_codec/swr_master/`: `wsa881x@20170211`, `@20170212`, `@21170213`, `@21170214`. |
| SoundWire bus | `/sys/bus/soundwire/devices/wsa881x.{20170211,20170212,21170213,21170214}` all exist. Driver `wsa881x` loaded (`/sys/bus/soundwire/drivers/wsa881x`). |
| Debug | `/sys/kernel/debug/wsa881x_swr_slave` present. |
| Vendor property | `[vendor.audio.feature.wsa.enable]: [false]` |
| Kernel log | **No WSA/SoundWire messages in current dmesg.** |

**Interpretation:** The WSA881x devices are enumerated on the SoundWire bus and bound to the driver, but the firmware files are absent. On Qualcomm SDM845/Tavil platforms, WSA881x typically requires `wsa881x.*.bin` firmware plus sometimes a `wsa881x-temp-*` calibration blob. The missing firmware is the most likely root cause of the earlier `-22` (`swr_get_logical_dev_num`) probe failures. The `vendor.audio.feature.wsa.enable=false` property also tells the HAL to ignore WSA paths; this may be intentional until the firmware is available.

### 2.3 PulseAudio / HAL state

| Item | Observation |
|------|-------------|
| System-wide service | `pulseaudio.service` is `inactive (dead)` (expected on SailfishOS). |
| User service | `pulseaudio.service` for UID 100000 is `active (running)` since boot, PID 3012. |
| Server | `pulseaudio 14.2+git9`, default sink/source both `null`. |
| Droid card | `droid_card.primary` loaded with `module-droid-card.c`. Default profile active. |
| Sinks | `sink.primary_output` (port `output-speaker` active), `sink.deep_buffer` (`x-maemo.mode = ihf`), `sink.null`. All currently `SUSPENDED`. |
| Sources | `source.primary_input` with active port `input-builtin_mic`. |
| Modules | `module-droid-card`, `module-droid-hidl`, `module-meego-*`, `module-null-sink/source` loaded. |
| `lshal` | Not installed in this SailfishOS rootfs. |

**Interpretation:** PulseAudio has initialized the Droid HAL primary module and exposed the expected speaker / mic / headset ports. The null sink being the *default* is normal when no stream is active. The important point is that the HAL did not fail to load; the card profile is available and the speaker port is selectable.

### 2.4 `droid-load-firmware.sh`

```sh
FIRMWARE_FOLDERS="/system/etc/firmware/ /odm/firmware/ /vendor/firmware/ /firmware/image/ /vendor/firmware_mnt/image/"
```

The helper script **does not include `/lib/firmware/`** in its search path. For TAS2557 this is not currently a problem because the same file also lives in `/vendor/firmware/`. However:

- If future firmware is only installed to `/lib/firmware/` (the standard Linux path), `droid-load-firmware.sh` will fail to find it.
- The script writes `echo "\-1" > /sys$DEVPATH/loading` on failure. The backslash-escaped `-1` may be interpreted as literal `-1` or as `\-1` depending on the shell; this should be verified but was not changed.

### 2.5 Firmware loader timeout

```
/sys/class/firmware/timeout = 60
```

The 60-second timeout is the kernel default. It is unlikely to be the cause of the fast failures seen in prior journals.

---

## 3. Interpretation of Bring-Up Issues

### TRD-017 — TAS2557
- **Current state:** Driver bound, firmware present, ASoC codec node created, PulseAudio port available.
- **Open question:** Did the earlier `I2C COMM error, restart SmartAmp` / `safe guard failure` recover, or is the amp still in a fault state? The current kernel ring buffer does not contain those messages.
- **Likely remaining risk:** The TAS2557 driver may be loaded but the DSP firmware may not have been successfully programmed if the earlier loading error occurred and the driver did not retry. Functional audio test (e.g. `paplay` to `sink.primary_output`) is needed to confirm actual sound output.

### TRD-019 — WSA881x
- **Current state:** SoundWire enumeration and driver binding look healthy (four devices present).
- **Root cause of earlier `-22` probe failures:** Missing firmware. The driver likely aborts probe when `request_firmware()` fails for the WSA881x boot/programming binaries.
- **Secondary issue:** `vendor.audio.feature.wsa.enable=false` explicitly disables WSA feature in the vendor audio HAL. Even after firmware is provided, this property may need to be `true` for the WSA path to be used.

---

## 4. Recommended Next Steps

### Immediate / low-risk
1. **Capture full kernel log at next boot** before the ring buffer rolls over:
   ```bash
   dmesg -w > /tmp/dmesg_audio.log &
   # then trigger a warm reboot and inspect after boot
   ```
   This will show the exact TAS2557 firmware-loading sequence and WSA881x SoundWire probe errors.

2. **Verify TAS2557 firmware integrity and paths:**
   ```bash
   md5sum /lib/firmware/tas2557_uCDSP.bin /vendor/firmware/tas2557_uCDSP.bin
   cmp /lib/firmware/tas2557_uCDSP.bin /vendor/firmware/tas2557_uCDSP.bin
   ```

3. **Functional audio test:**
   ```bash
   pactl set-default-sink sink.primary_output
   paplay /usr/share/sounds/jolla-ambient/stereo/jolla-clock-alert.wav
   ```
   Observe whether the TAS2557 kernel messages change and whether sound is audible.

### TRD-019 (WSA881x) medium work
4. **Identify required WSA881x firmware files** from the LineageOS / stock vendor partition for perseus (SDM845). Typical names include:
   - `wsa881x.bin` / `wsa881x_2.0.bin`
   - Region/variant-specific calibration files
   Install them under `/vendor/firmware/` (or `/lib/firmware/` and update `droid-load-firmware.sh` to search there).

5. **Enable WSA in vendor properties:**
   - Set `vendor.audio.feature.wsa.enable=true` (requires rebuilding `vendor.prop` or an overlay; do not edit read-only `/vendor` directly).
   - Confirm the HAL mixer paths reference the WSA speaker outputs.

6. **After firmware + prop changes:** re-check SoundWire probe with:
   ```bash
   dmesg | grep -iE "wsa881x|swr|soundwire"
   find /sys/bus/soundwire/devices -lname '*wsa881x*' -exec readlink {} \;
   ```

### Tooling gaps
7. **Install or locate `lshal`** to enumerate HIDL audio services (`android.hardware.audio@2.0`, `android.hardware.audio.effect`, etc.). It is not present in the current rootfs.

---

## 5. Blockers / Risks Encountered

| Risk | Impact | Mitigation used |
|------|--------|-----------------|
| **dmesg ring buffer rolled over** — boot/probe messages for TAS2557/WSA881x are gone. | Cannot confirm whether current boot recovered from earlier firmware errors. | Captured what remains; recommended `dmesg -w` at next boot. |
| **`lshal` not installed** | Cannot list HAL audio services. | Skipped HAL service enumeration; relied on `ps`, `pactl`, and `getprop`. |
| **`/proc` mounted `hidepid=2,gid=3009`** | `strace`, `/proc/<pid>/maps`, detailed `journalctl` unavailable. | Used `dmesg`, `sysfs`, `pactl`, `getprop` instead. |
| **No root access** (`sudo` missing, `devel-su` interactive) | Cannot inspect kernel debug files owned by root (e.g. regmap dumps, firmware loading nodes). | Read whatever was world-readable; identified permission gaps. |
| **Device time wrong** | Timestamps in logs unreliable. | Ignored timestamps as instructed. |

---

## 6. Summary Snapshot

```
TAS2557:   firmware present ✓ | driver bound ✓ | ASoC registered ✓ | dmesg history lost ⚠
WSA881x:   firmware missing ✗ | SoundWire enum ✓ | driver bound ✓ | feature disabled in props ⚠
PulseAudio: user service running ✓ | droid-card loaded ✓ | speaker port available ✓
```

The most actionable issue is the **missing WSA881x firmware** combined with **`vendor.audio.feature.wsa.enable=false`**. TAS2557 looks nominally up, but only a live audio playback test and a fresh boot-time dmesg can confirm it is actually producing sound.
