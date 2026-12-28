> **Archived 2026-12-27, may be wrong.** Current: [tech-debt-tracker.md](../exec-plans/tech-debt-tracker.md)

# SailfishOS Integration Research for Perseus NetHunter ROM

## 📊 Executive Summary (Updated 2026-06-11)

SailfishOS 4.6 boots and runs on the Perseus NetHunter ROM (LineageOS 22.2 / Android 15) via the HybridOS switch_root cold-boot mechanism. UI renders and sandboxed apps now launch; radio and sensors are currently broken (see tracker).

**Current Status:** ⚠️ **OPERATIONAL WITH GAPS** — lipstick UI renders, pulseaudio stable, apps launch; modem (qcrild) and sensors down.

### What Works
| Component | Status | Notes |
|-----------|--------|-------|
| **lipstick UI** | ✅ Working | Startup wizard renders, touch input functional |
| **App sandboxing (sailjail)** | ✅ Working | Fixed 2026-06-11 — APEX mounts isolated via `unshare`; apps reach Wayland-EGL (TRD-009 resolved) |
| **Audio** | ✅ Working | pulseaudio + module-droid-card + audio.primary.sdm845.so |
| **Display (Mesa KMS)** | ✅ Working | DRM/KMS via Mesa Turnip (Adreno 630) — no HWC2 |
| **Touch input** | ✅ Working | /dev/input events passed through |
| **WiFi** | ✅ Working | wpa_supplicant + connman |
| **USB developer mode** | ⚠️ Partial | configfs structure correct; cable detection unreliable (TRD-007) |
| **Bluetooth audio** | ✅ Working | Fixed 2026-06-11 — module-bluez5-discover bare-load; a2dp offload linked, OBEX agent registered (TRD-012 resolved) |
| **Radio/modem** | ❌ Not working | qcrild crash-loops (exit 1); IRadio not registered. Regression (TRD-010) |
| **Sensors** | ❌ Not working | sensorfwd loads no plugins — no auto-rotate/proximity/auto-brightness (TRD-011) |
| **Contacts** | ❌ Not working | qtcontacts-sqlite semaphore lock fails in sandbox (TRD-013) |
| **Camera** | ⚠️ Partial (updated 2026-07-11) | Framework layer fixed — `CameraService::connect()` succeeds (TRD-002 resolved); no preview frames yet, CamX HAL/firmware layer still failing (TRD-038, open). See `docs/exec-plans/tech-debt-tracker.md` for current status — this table is a dated 2026-06-11 snapshot. |
| **vendor.audio-hal HIDL** | ❌ Disabled | Crashes in hybris; pulseaudio uses libhardware directly (TRD-008) |

### Implementation Architecture
SailfishOS runs as a **native cold-boot OS**, not a chroot:
```
reboot hybridos,sailfish
  → trampoline (PID 1)
  → switch_root into /data/.stowaway/sailfish
  → systemd (SailfishOS PID 1)
  → droid-hal-startup.sh
  → droid-hal-init (Android HAL services)
  → lipstick (compositor + UI)
```

This is not a VM, not a chroot, not a namespace — it is a full OS handover. Android kernel 4.9 runs the hardware; SailfishOS userspace runs on top via libhybris.

### Key Fixes Applied
1. **linkerconfig** — Static 869-byte stub replaced with 230KB Android-generated config backed up to `/mnt/vendor/persist/ld.config.txt`. Critical for 32-bit vendor HAL binaries.
2. **audio policy** — `/vendor/etc/audio_policy_configuration.xml` bind-mounted with patched version adding `AUDIO_FORMAT_PCM_16_BIT` to `primary output` and `deep_buffer` mix ports. Fixes `module-droid-card` stream-open failure.
3. **vendor.audio-hal disabled** — HIDL audio service crashes immediately in hybris (SIGABRT, cause unknown). Added to `disabled_services.rc`. Not needed by pulseaudio.
4. **APEX mount isolation (2026-06-11)** — droid-hal-init now runs under `unshare --mount --propagation slave` in `droid-hal-startup.sh`, so its 76 APEX ext4 loop mounts no longer pollute the SailfishOS user session. Fixes sailjail rejecting them and every sandboxed app exiting `pid=-1` (TRD-009).
5. **Modem block nodes (2026-06-11, partial)** — `setup_modem_block_nodes()` in `droid-hal-startup.sh` mknods `modem`/`modemst1`/`modemst2`/`fsg`/`fsc` and creates the `/dev/block/.../by-name` dir (ueventd can't populate it in the namespace). Nodes verified present/readable, but qcrild still exits 1 — see TRD-010.

> **Open issues are tracked in `docs/exec-plans/tech-debt-tracker.md` (TRD-010 … TRD-017).** Highest priority: TRD-010 (modem/qcrild) and TRD-011 (sensors).

### Key Files
| File | Purpose |
|------|---------|
| `hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh` | Pre-init: patches RC files, restores linkerconfig, bind-mounts audio policy |
| `hybris/droid-configs/sparse/usr/share/perseus-audio-policy/audio_policy_configuration.xml` | Patched audio policy with PCM_16_BIT profiles |
| `hybris/droid-configs/sparse/usr/libexec/droid-hybris/system/etc/init/disabled_services.rc` | Disables surfaceflinger, audioserver, vendor.audio-hal, etc. |
| `/mnt/vendor/persist/ld.config.txt` (on-device) | 230KB linkerconfig backup, survives Android→SailfishOS reboots |

---

> The sections below are the original feasibility research from before implementation (early 2026). Preserved as historical context. The "NOT POSSIBLE on Android 15" statements are incorrect — we proved it works.

---

## Original Feasibility Research (Historical)

This research explored the feasibility of integrating **SailfishOS 5.0** with the Perseus NetHunter ROM, either as:
- Dual-boot system
- Chroot/container environment
- Full replacement OS

**Original Status (at time of writing):** ⚠️ **COMPLEX** but **MORE FEASIBLE than Ubuntu Touch**

---

## 🔍 What is SailfishOS?

### **Overview:**

**SailfishOS** is a Linux-based mobile operating system developed by Jolla Ltd (Finland)
- Based on Mer Linux (fork of MeeGo)
- Uses gesture-based UI (no hardware buttons needed)
- Emphasizes privacy and security
- Commercial product with open-source components
- European alternative to Android/iOS

### **Latest Version: SailfishOS 5.0 "Tampella"**

**Released:** Early 2025
**Key Features:**
- Android 13 app support (via AppSupport)
- Gecko ESR91 browser engine
- WireGuard VPN support
- Improved UI (notch/rounded corner support)
- Sailjail sandboxing
- microG integration (optional)
- Qt 5.15 framework

---

## 🎯 Current Situation Analysis

### **Our Perseus Device:**

| Component | Status | SailfishOS Requirement | Compatibility |
|-----------|--------|------------------------|---------------|
| **Device** | Xiaomi Mi MIX 3 (perseus) | ARM64 | ✅ Compatible |
| **SoC** | Snapdragon 845 (SDM845) | Supported SoC | ✅ Community ports exist |
| **Android Base** | 15 (LineageOS 22.2) | Android 9-14 typical | ⚠️ Too new |
| **Kernel** | 4.9/5.x (SDM845) | 4.9/5.x+ | ✅ Compatible |
| **RAM** | 6GB/8GB | 2GB+ | ✅ Exceeds requirement |
| **Storage** | 128GB/256GB | 16GB+ | ✅ Exceeds requirement |
| **Bootloader** | Unlocked | Must be unlocked | ✅ Already unlocked |
| **libhybris** | Required | For hardware access | ✅ Available |

---

## 🔧 Technical Architecture

### **How SailfishOS Works on Android Devices:**

```
┌─────────────────────────────────────────┐
│     SailfishOS Applications             │
│  (Native Mer/Sailfish apps)             │
└─────────────────────────────────────────┘
              ↓
┌─────────────────────────────────────────┐
│    Sailfish OS (Mer Core + Lipstick)   │
│    glibc, systemd, Qt 5.15              │
└─────────────────────────────────────────┘
              ↓
┌─────────────────────────────────────────┐
│         LIBHYBRIS LAYER                 │
│   Translates glibc ↔ bionic            │
│   Allows use of Android drivers         │
└─────────────────────────────────────────┘
              ↓
┌─────────────────────────────────────────┐
│    Android HAL (Hardware Abstraction)   │
│    Camera, GPU, Sensors, Audio, etc.    │
└─────────────────────────────────────────┘
              ↓
┌─────────────────────────────────────────┐
│   Android Drivers (Vendor Blobs)        │
│   Qualcomm SDM845 proprietary drivers   │
└─────────────────────────────────────────┘
              ↓
┌─────────────────────────────────────────┐
│        Linux Kernel                     │
│   (Adapted from Android kernel)         │
└─────────────────────────────────────────┘
              ↓
         HARDWARE
```

### **Key Components:**

**1. libhybris:**
- Compatibility layer between Linux and Android
- Allows glibc programs to use bionic libraries
- Critical for hardware access
- Similar to what Ubuntu Touch uses

**2. Android Base:**
- Uses Android's HAL and drivers
- Typically based on LineageOS/AOSP
- Requires vendor blobs
- Must match device's Android version

**3. Kernel Requirements:**
- Enable systemd features
- Disable SELinux enforcement
- Configure cgroups, namespaces
- Keep Android driver support

---

## 🚧 Compatibility Status

### **SailfishOS on SDM845 Devices:**

**Good News:** ✅ SDM845 has community support
- Multiple Xiaomi devices ported (Mi 8, MIX 2S)
- PostmarketOS has Perseus support (related)
- Kernel sources available
- UEFI firmware projects exist

**Challenge:** ⚠️ Perseus-specific port doesn't exist yet

**Similar Devices with SailfishOS:**
- Xiaomi Mi 8 (dipper) - Active port
- Xiaomi MIX 2S - Community port
- OnePlus 6/6T - Community port
- Sony Xperia XZ2/XZ3 - Official support

---

## 📋 Technical Requirements

### **For Full SailfishOS Port:**

**1. Android Base:**
- ✅ LineageOS 15.1-17.1 (Android 8-10) - **Recommended**
- ⚠️ LineageOS 18-19 (Android 11-12) - Experimental
- ❌ LineageOS 20+ (Android 13+) - Limited support
- ❌ LineageOS 22 (Android 15) - **Our current ROM** - Too new

**2. Kernel:**
- Base: Android kernel for device
- Patches: Systemd compatibility
- Config: Enable cgroups, namespaces, etc.
- Disable: Android-specific SELinux policies

**3. Vendor Blobs:**
- Qualcomm SDM845 blobs
- Camera HAL
- Graphics (Adreno 630)
- Audio HAL
- Sensor HAL
- Radio/modem firmware

**4. Hardware Adaptation:**
- Display driver configuration
- Touch input calibration
- WiFi/Bluetooth setup
- Camera integration
- Audio routing
- Sensor calibration

---

## 💡 Possible Solutions

### **Solution 1: Downgrade to Android 10/11** ⭐⭐⭐⭐⭐

**Best option for full SailfishOS**

**Timeline:** 3-4 weeks
**Difficulty:** High
**Success Rate:** High
**Functionality:** 95-100%

**Process:**
1. Build LineageOS 17.1 or 18.1 for Perseus
2. Follow SailfishOS HADK guide
3. Adapt kernel with systemd patches
4. Build hardware adaptation packages
5. Create SailfishOS image
6. Flash and test

**Pros:**
- ✅ Well-documented process
- ✅ HADK guide covers this Android version
- ✅ Similar devices have working ports
- ✅ Full hardware support possible
- ✅ Active community

**Cons:**
- ❌ Lose Android 15 features
- ❌ Older security patches
- ❌ Complex porting process
- ❌ Time-intensive

**Android Version Matrix:**

| LineageOS | Android | SailfishOS Support | Recommendation |
|-----------|---------|-------------------|----------------|
| 15.1 | 8.1 | ✅ Well supported | ⭐⭐⭐⭐ |
| 16.0 | 9.0 | ✅ Well supported | ⭐⭐⭐⭐⭐ Best |
| 17.1 | 10.0 | ✅ Supported | ⭐⭐⭐⭐⭐ Best |
| 18.1 | 11.0 | ⚠️ Experimental | ⭐⭐⭐ |
| 19.1 | 12.0 | ⚠️ Limited | ⭐⭐ |
| 20+ | 13+ | ❌ Not ready | ⭐ |
| 22 | 15 | ❌ Not supported | ❌ |

---

### **Solution 2: SailfishOS Chroot** ⭐⭐⭐⭐

**Container approach - similar to Kali/Ubuntu Touch**

**Timeline:** 1-2 weeks
**Difficulty:** Medium
**Success Rate:** High
**Functionality:** 70-80%

**Process:**
1. Download SailfishOS rootfs
2. Create chroot environment
3. Mount Android hardware access
4. Use VNC for Sailfish UI
5. Integrate with Quick Settings

**Pros:**
- ✅ Keep Android 15 as primary OS
- ✅ Quick implementation
- ✅ No hardware compatibility issues
- ✅ Can test SailfishOS features
- ✅ Add to triple-OS setup

**Cons:**
- ❌ Not "true" SailfishOS
- ❌ Limited hardware access
- ❌ VNC overhead for GUI
- ❌ Battery drain
- ❌ No native gestures

**Quadruple-OS Platform:**
```
Perseus Device
├── Android 15 (Primary)
├── Kali NetHunter (Security)
├── Ubuntu Touch (Linux Mobile)
└── SailfishOS (Privacy/Gestures)
```

---

### **Solution 3: Wait for Android 13+ Support** ⭐⭐

**Future possibility**

**Timeline:** 12-24+ months
**Difficulty:** None (wait)
**Success Rate:** Unknown

**Status:**
- Android 13 support is experimental
- Android 14/15 not on roadmap
- Community-driven development
- Uncertain timeline

**Pros:**
- ✅ Keep current ROM
- ✅ No work required
- ✅ Might get better support

**Cons:**
- ❌ Very long wait
- ❌ No guarantee
- ❌ May never happen

---

### **Solution 4: Dual Boot Configuration** ⭐⭐⭐⭐

**Advanced: Best of both worlds**

**Timeline:** 4-6 weeks
**Difficulty:** Expert
**Success Rate:** Medium-High

**Setup:**
- Partition 1: LineageOS 17.1 + SailfishOS
- Partition 2: LineageOS 22.2 + NetHunter
- TWRP: Switch between systems

**Process:**
1. Repartition device (careful!)
2. Install LineageOS 17.1 to partition A
3. Port SailfishOS to partition A
4. Keep LineageOS 22.2 in partition B
5. Configure bootloader for dual boot

**Pros:**
- ✅ Full SailfishOS experience
- ✅ Keep Android 15 available
- ✅ Best of both worlds
- ✅ True dual-boot

**Cons:**
- ❌ Complex partitioning
- ❌ Risk of bricking
- ❌ Storage split
- ❌ Requires expertise

---

## 🔬 Perseus-Specific Considerations

### **Hardware Status on Similar Devices:**

**PostmarketOS on Perseus (Reference):**

| Feature | Status | Notes |
|---------|--------|-------|
| Display | ✅ Working | Framebuffer works |
| Touchscreen | ✅ Working | Multitouch functional |
| WiFi | ⚠️ Partial | Requires firmware |
| Bluetooth | ⚠️ Partial | Requires firmware |
| USB | ✅ Working | Networking works |
| Camera | ❌ Not working | Needs HAL adaptation |
| Audio | ⚠️ Partial | Basic playback |
| Cellular | ❌ Not working | Modem needs work |
| GPS | ❌ Not working | Needs testing |
| Sensors | ⚠️ Partial | Some work |
| Fingerprint | ❌ Not working | Complex |
| NFC | ❌ Not working | Needs HAL |

**SailfishOS would have similar initial status**

---

## 📊 Feasibility Matrix

| Approach | Feasibility | Timeframe | Hardware Support | Recommendation |
|----------|-------------|-----------|------------------|----------------|
| **Downgrade to Android 10** | Very High | 3-4 weeks | Full (95-100%) | ⭐⭐⭐⭐⭐ Best for full port |
| **SailfishOS Chroot** | Very High | 1-2 weeks | Limited (70%) | ⭐⭐⭐⭐ Quick test |
| **Dual Boot** | High | 4-6 weeks | Full on one side | ⭐⭐⭐⭐ Advanced users |
| **Wait for Android 15** | Low | 24+ months | Unknown | ⭐ Not recommended |
| **Keep Android 15 only** | N/A | N/A | N/A | ⭐⭐⭐ If no SailfishOS needed |

---

## 🎓 Porting Guide Overview

### **Official HADK Process:**

**1. Prerequisites:**
- Linux PC (Ubuntu LTS recommended)
- 100GB+ free disk space
- Good internet connection
- Basic Linux knowledge
- Android build experience helpful

**2. Setup Environment:**
```bash
# Install Platform SDK
curl -O https://releases.sailfishos.org/sdk/installers/latest/PlatformSDK-...
bash PlatformSDK-... --install

# Install Mer Build Engine
# Setup Android build environment
```

**3. Get Sources:**
```bash
# Clone AOSP/LineageOS base
repo init -u git://github.com/mer-hybris/android.git -b hybris-17.1
repo sync

# Add device tree
# Add vendor blobs
```

**4. Build Android HAL:**
```bash
source build/envsetup.sh
lunch lineage_perseus-userdebug
make hybris-hal
```

**5. Build Kernel:**
```bash
# Apply systemd patches
# Configure for Sailfish
# Build with hybris patches
```

**6. Build Adaptation:**
```bash
# Build droid-hal packages
# Build droid-config packages  
# Build other hardware packages
```

**7. Build Image:**
```bash
# Create Sailfish rootfs
# Add adaptation packages
# Create flashable image
```

**8. Flash:**
```bash
fastboot flash boot hybris-boot.img
fastboot flash system sailfishos-rootfs.img
# Other partitions
```

---

## 💻 SailfishOS Chroot Implementation

### **Quick Start (Recommended to Test):**

**Similar to Kali/Ubuntu Touch chroots:**

**1. Directory Structure:**
```bash
/data/sailfishos/
├── rootfs/           # SailfishOS root
├── scripts/          # Management scripts
└── vnc/             # VNC config
```

**2. Management Scripts:**
```bash
sf-chroot          # Main manager
sf-start           # Mount & start
sf-stop            # Stop & unmount
sf-vnc             # VNC server
```

**3. Features:**
- Gesture-based UI (via VNC)
- Native Sailfish apps
- Terminal access
- File sharing
- Test before full port

**4. Integration:**
- Quick Settings tile
- Launcher shortcuts
- Android file access

---

## 🌟 Unique SailfishOS Features

### **What Makes SailfishOS Special:**

**1. Gesture-Based UI:**
- Swipe from edges for navigation
- No need for nav buttons
- Multitasking cards
- Smooth animations

**2. Privacy & Security:**
- No Google services by default
- European data protection
- Open source core
- Control over data

**3. Android App Support:**
- Run Android apps in container
- Android 13 compatibility (5.0)
- microG for Google services
- Isolate from main system

**4. True Multitasking:**
- Multiple apps active
- Background processes
- Not just app switching
- Desktop-like experience

**5. Business Ready:**
- Used by European companies
- Government contracts
- Enterprise features
- Commercial support available

---

## 🎯 Recommended Approach

### **Phase 1: Research & Planning (1 week)**

**Tasks:**
1. ✅ Complete research (DONE)
2. Join SailfishOS community
3. Study HADK documentation
4. Check Perseus device tree for LOS 17.1
5. Verify kernel sources

**Resources:**
- Forum: https://forum.sailfishos.org/
- IRC: #sailfishos-porters (OFTC)
- HADK: https://hadk.sailfishos.org/
- GitHub: https://github.com/mer-hybris

---

### **Phase 2: Proof of Concept (2 weeks)**

**Option A: Chroot Approach** ⭐⭐⭐⭐⭐
1. Download SailfishOS rootfs
2. Create chroot environment
3. Test basic functionality
4. Document findings
5. Add to multi-OS setup

**Option B: Study Similar Ports**
1. Review Mi 8 (dipper) port
2. Study MIX 2S port
3. Analyze differences with Perseus
4. Plan adaptation strategy

---

### **Phase 3: Full Port (3-4 weeks)**

**If proceeding with full port:**

1. **Build LineageOS 17.1:**
```bash
# Check if device tree exists
# Build Android 10 base
# Test boot
```

2. **Kernel Adaptation:**
```bash
# Apply hybris patches
# Configure for systemd
# Test boot with SailfishOS
```

3. **Hardware Adaptation:**
```bash
# Build droid-hal
# Test each component
# Fix issues iteratively
```

4. **Create Image:**
```bash
# Build SailfishOS image
# Flash to device
# Test & debug
```

---

## 🔗 Resources & Community

### **Official Resources:**
- **Main Site:** https://sailfishos.org/
- **Documentation:** https://docs.sailfishos.org/
- **HADK Guide:** https://hadk.sailfishos.org/
- **Forum:** https://forum.sailfishos.org/
- **Wiki:** https://sailfishos.wiki/

### **Development:**
- **mer-hybris:** https://github.com/mer-hybris
- **Sony Adaptations:** https://github.com/sailfishos-sony-nagara
- **libhybris:** https://github.com/libhybris/libhybris
- **Device Ports:** https://forum.sailfishos.org/c/devices/24

### **Community:**
- IRC: #sailfishos-porters on OFTC
- Telegram: SailfishOS groups
- XDA: Device-specific threads
- Reddit: r/SailfishOS

---

## ⚖️ SailfishOS vs Ubuntu Touch

### **Comparison for Perseus:**

| Feature | SailfishOS | Ubuntu Touch |
|---------|------------|--------------|
| **Base System** | Mer Linux (MeeGo) | Ubuntu/Debian |
| **Android Compatibility** | Android 13 apps | No native Android |
| **UI Style** | Gestures | Touch + Convergence |
| **Licensing** | Commercial + OSS | Fully Open Source |
| **Corporate Backing** | Jolla Ltd | UBports Community |
| **Porting Difficulty** | High | High |
| **Documentation** | Excellent (HADK) | Good |
| **Android Version** | 9-13 supported | Needs Halium (12 max) |
| **Our Android 15** | ❌ Too new | ❌ Too new |
| **Community Size** | Medium | Small |
| **Privacy Focus** | ✅✅ Excellent | ✅✅ Excellent |
| **App Ecosystem** | Android + Native | Click packages |

**For Perseus:**
- **SailfishOS:** Better Android app compatibility
- **Ubuntu Touch:** Better convergence features
- **Both:** Need downgrade from Android 15

---

## ✅ Conclusions (Updated 2026-06-10)

### **SailfishOS on Perseus: Actual Status**

**Full Native SailfishOS (HybridOS switch_root):**
- ✅ WORKING on Android 15 ROM (LineageOS 22.2)
- Uses HybridOS cold-boot mechanism (`reboot hybridos,sailfish`)
- No downgrade needed — the original "NOT POSSIBLE" prediction was wrong

**Key insight:** The HADK documentation assumes you build a standalone SailfishOS boot image. Our approach is different — Android 15 boots normally, and SailfishOS is an alternate PID 1 reached via `switch_root` into the rootfs stored at `/data/.stowaway/sailfish`. The Android kernel provides all hardware support; libhybris bridges the ABI gap. This sidesteps the "Android 15 not supported" issue entirely.

### **Comparison: Ubuntu Touch vs SailfishOS (as implemented)**

| | SailfishOS | Ubuntu Touch |
|--|--|--|
| **Boot mechanism** | HybridOS switch_root (PID 1 handover) | kaos-service namespace |
| **UI** | lipstick (native Wayland) | Mir compositor |
| **Audio** | pulseaudio-modules-droid + libhardware | PipeWire / pulseaudio |
| **Android apps** | Not tested (AppSupport not installed) | Not available |
| **Status** | ✅ UI rendering, hardware stable | Depends on namespace config |

---

## 📊 Updated Platform Status (2026-06-10)

| OS | Method | Status |
|----|--------|--------|
| **Android 15 + NetHunter** | Native boot | ✅ Working |
| **Kali Linux** | kaos-service namespace | ✅ Working |
| **SailfishOS 4.6** | HybridOS switch_root (PID 1) | ✅ Working — UI rendering |
| **Ubuntu Touch** | kaos-service namespace | Configured, not validated this session |

---

## 🚀 Recommended Action Plan

**Step 1:** Implement chroots (both Ubuntu Touch & SailfishOS)
- Test features
- Compare experiences
- Choose favorite

**Step 2:** Build LineageOS 17.1 for full SailfishOS
- Better app compatibility
- Stable platform
- Proven approach

**Step 3:** Monitor long-term developments
- Halium 15 for Ubuntu Touch
- SailfishOS Android 15 support
- Community progress

**Step 4:** Achieve ultimate flexibility
- Multi-OS phone
- Choose OS per task
- Best privacy + functionality

---

## 📝 Summary Table (Updated 2026-06-10)

| OS | Status | Boot Method | Notes |
|----|--------|-------------|-------|
| **Android 15 + NetHunter** | ✅ Working | Normal boot | Daily driver |
| **Kali Linux** | ✅ Working | kaos-service namespace | Full toolset |
| **SailfishOS 4.6** | ✅ Working | HybridOS switch_root (PID 1) | UI rendering, audio stable |
| **Ubuntu Touch** | Configured | kaos-service namespace | Not validated this session |

Perseus is running as a quad-OS device: Android 15, Kali, and SailfishOS are all operational.

