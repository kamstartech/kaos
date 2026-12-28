# Plan: Mainline Kernel Port to qcom-linux 6.12 for perseus

**Status:** active  
**Started:** 2026-06-18  
**Target:** Migrate the Xiaomi Mi Mix 3 (perseus) kernel directly to upstream `qcom-linux` 6.12, then bring up Android, Kaos multi-distro Linux environment, and SailfishOS on the mainline kernel.

---

## Background

- Current kernel: vendor 4.9 (`kernel/xiaomi/sdm845`), lineage-22.2 / Android 15.
- LineageOS 23 / Android 16 officially requires Linux 5.4+ and explicitly supports mainline Linux kernels.
- SDM845 devices on 4.9 are temporarily dropped from official LineageOS 23 support.
- Kali NetHunter Pro’s SDM845 stack already uses Mobian `qcom-linux` (Linux 6.12).
- The perseus device tree exists in older mainline ports (Linux 5.12 / 6.0) and can be forward-ported to 6.12.
- Research confirmed that `qcom-linux` 6.12 already contains complete SDM845 drivers for clk, pinctrl, regulator, PMIC, UART, USB, display, GPU, audio, and modem.

This plan uses a **direct port** strategy: start from upstream `qcom-linux` 6.12, add the perseus device tree, configure it for Android, and bring up subsystems in dependency order.

---

## References

- Kali NetHunter Pro SDM845 mainline base: Mobian `qcom-linux` (Linux 6.12)
- Perseus mainline DT references:
  - `YaCodesDevelopment/linux` (Linux 5.12, perseus DTB + board files)
  - `YaCodesDevelopment/pmaports-xiaomi-perseus` (postmarketOS packaging)
  - `edk2-porting/linux-snapdragon` (Linux 6.0, `sdm845-xiaomi-perseus.dtb`)
- Boot offsets: base `0x0`, kernel `0x8000`, ramdisk `0x01000000`, pagesize `4096`
- Detailed diff analysis: [`mainline-kernel-port-qcom-linux-dt-analysis.md`](../../references/mainline-kernel-port-qcom-linux-dt-analysis.md)

---

## Phases

### Phase 0: qcom-linux tree and build harness
- [ ] Clone or add `qcom-linux` 6.12 as a new kernel source (e.g., `kernel/xiaomi/perseus-mainline`).
- [ ] Set up cross-compile toolchain (AOSP clang or mainline aarch64-linux-gnu).
- [ ] Create a perseus defconfig based on `defconfig` from the 5.12/6.0 reference plus Android options.
- [ ] Create a standalone `boot.img` packager using existing perseus ramdisk and boot parameters.
- [ ] Save a golden vendor 4.9 `boot.img` and document the fastboot flash/rollback procedure.
- [ ] Ensure `ramoops` / `pstore` / `last_kmsg` capture is configured for debugging early panics.

**Acceptance:** Can build `Image.gz` + DTB for `qcom-linux` 6.12 and produce a flashable `boot.img`; can rollback to golden image quickly.

---

### Phase 1: Perseus device tree on qcom-linux 6.12
See [`mainline-kernel-port-qcom-linux-dt-analysis.md`](../../references/mainline-kernel-port-qcom-linux-dt-analysis.md) for the full diff/checklist.

- [ ] Create a perseus board DTS that includes `sdm845.dtsi`, `pm8998.dtsi`, and `pmi8998.dtsi` from `qcom-linux`.
- [ ] Forward-port perseus-specific nodes from the 5.12/6.0 reference trees:
  - regulator voltages and enables
  - pinctrl states for UART, I2C, SPI, buttons, panel
  - GPIO keys (power/volume)
  - UART9 as console
- [ ] Update driver-compatible strings where needed (e.g., `qcom,sdm845-pinctrl`, `qcom,geni-uart`).
- [ ] Validate DTB compiles and matches the bootloader’s `qcom,board-id`.

**Acceptance:** Kernel reaches `start_kernel`, serial console is visible, and basic platform devices probe without `-EPROBE_DEFER` loops.

---

### Phase 2: Android kernel configuration
- [ ] Enable Android-specific subsystems:
  - `CONFIG_ANDROID_BINDERFS`, `CONFIG_ANDROID_BINDER_IPC`
  - `CONFIG_DMABUF_HEAPS` + system/CMA heaps
  - `CONFIG_ANDROID_LOGGER`
  - `CONFIG_PM_WAKELOCKS`
  - SELinux, cgroups, PSI
  - Low Memory Killer / LMKD support
- [ ] Enable GKI-compatible module loading if required by Android 16 vendor blobs.
- [ ] Verify the config boots a minimal Android ramdisk to shell/ADB.

**Acceptance:** `init` starts, ADB is reachable, and `dmesg` shows binder/logger/dmabuf initialized.

---

### Phase 3: Storage and core boot
- [ ] Verify SDHCI/UFS probes and rootfs mounts.
- [ ] Verify partition table and dynamic partitions are recognized.
- [ ] Boot Android far enough to start `init` stage 2 and mount `/data`, `/system`, `/vendor`.

**Acceptance:** Android boots to the boot animation or shell; `mount` output matches vendor kernel.

---

### Phase 4: USB and Type-C
- [ ] Verify DWC3 / QUSB2 PHY probe.
- [ ] Verify Type-C / VBUS detection.
- [ ] Verify ADB over USB and USB gadget modes (RNDIS, mass storage).

**Acceptance:** `adb devices` shows the device; USB gadgets enumerate correctly.

---

### Phase 5: Display
- [ ] Verify DPU DRM probe.
- [ ] Forward-port DSI panel timing and regulators for perseus.
- [ ] Verify backlight control.

**Acceptance:** Boot logo and Android UI render on the panel.

---

### Phase 6: GPU
- [ ] Verify Adreno 630 DRM/Freedreno probe.
- [ ] Confirm Mesa/turnip loads correctly.
- [ ] Verify UI compositing and basic GL/Vulkan.

**Acceptance:** `dumpsys SurfaceFlinger` shows GPU compositing; no GPU init errors in `logcat`.

---

### Phase 7: Audio
- [ ] Verify SoundWire / SLIMbus / codec drivers.
- [ ] Verify speaker, earpiece, and headset audio.

**Acceptance:** Audio playback works; PulseAudio/ALSA sees expected sound cards.

---

### Phase 8: Modem / IPA / QRTR
- [ ] Verify IPA and QRTR probe.
- [ ] Verify modem QMI/RIL comes online.

**Acceptance:** SIM registration works; data and voice calls functional.

---

### Phase 9: Camera
- [ ] Verify camera subsystem (CCI, CSID, CSIPHY, VFE).
- [ ] Forward-port perseus sensor drivers.
- [ ] Verify camera preview and capture.

**Acceptance:** Stock camera app and `droidmedia` record/preview without crash.

---

### Phase 10: Kaos + SailfishOS integration
- [ ] Re-validate `kaos-init` root bridge on port 30000.
- [ ] Re-test namespace manager and `distros.conf` parsing.
- [ ] Re-run SailfishOS deploy per `hybris/droid-configs/SAILFISHOS_DEPLOY.md`.
- [ ] Verify dual-SIM modem, sensors, Bluetooth, WiFi, USB RNDIS in SailfishOS.

**Acceptance:** Full HADK feature set works on the mainline kernel: Android + Kaos chroots + SailfishOS dual-boot.

---

## Decision Log

- **2026-06-18:** Initially chose a **vendor-to-mainline incremental** strategy. Reason: keep Android bootable at every step.
- **2026-06-18:** Switched to a **direct `qcom-linux` 6.12 port**. Reason: research showed `qcom-linux` 6.12 already has complete SDM845 drivers for the early phases; bit-by-bit replacement inside vendor 4.9 would create a harder-to-maintain Frankenstein tree and duplicate porting effort.
- **2026-06-18:** Selected `qcom-linux` 6.12 as the upstream target. Reason: Kali NetHunter Pro and Mobian SDM845 already converge on this tree.
- **2026-06-18:** Identified `YaCodesDevelopment/linux` (5.12) and `edk2-porting/linux-snapdragon` (6.0) as the best perseus device-tree references.
- **2026-06-18:** Completed diff between vendor 4.9 and `qcom-linux` 6.12 device trees. Result documented in [`mainline-kernel-port-qcom-linux-dt-analysis.md`](../../references/mainline-kernel-port-qcom-linux-dt-analysis.md).

---

## Blockers

- **Vendor blob expectations:** Xiaomi/SDM845 vendor blobs may rely on vendor-specific kernel APIs that mainline does not provide. May need shims or updated HALs.
- **No upstream LineageOS 23 SDM845 kernel:** `LineageOS/android_kernel_xiaomi_sdm845` has no `lineage-23*` branch, so any kernel work is local.
- **SailfishOS hybris assumptions:** Current SFOS port depends on vendor kernel’s Android HAL layout; mainline may require HAL/APEX/sepolicy adjustments.
- **Camera and modem:** Historically the hardest subsystems to bring up on mainline for SDM845.

---

## Exit Criteria

This plan is complete when:
1. The device boots Android 16 (LineageOS 23) on a `qcom-linux` 6.12 kernel.
2. NetHunter root bridge, namespace manager, and chroots function.
3. SailfishOS dual-boot, modem, sensors, audio, and graphics function.
4. The exec plan is moved to `docs/exec-plans/completed/`.
