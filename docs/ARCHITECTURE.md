# Architecture — Kaos (Hybrid OS ROM)

> LineageOS 22.2 (Android 15) + Linux multi-distro environment for Xiaomi Mi Mix 3

---

## Domain Map

```
┌─────────────────────────────────────────────────────────────────┐
│                    Hardware (Snapdragon 845)                     │
│              Kernel 4.9 (SDM845, custom config)                │
└────────────────────────┬────────────────────────────────────────┘
                         │
┌────────────────────────▼────────────────────────────────────────┐
│                  Android Base (LineageOS 22.2)                   │
│   device/xiaomi/perseus/  ·  build/  ·  system/  ·  vendor/    │
│   SELinux Permissive  ·  BoardConfig.mk  ·  device.mk           │
└──────┬──────────────────────┬──────────────────────┬────────────┘
       │                      │                       │
┌──────▼──────┐  ┌────────────▼──────────┐  ┌────────▼───────────┐
│  LibHybris  │  │  Distro Boot          │  │  Trampoline/       │
│  compat/    │  │  Subsystem            │  │  MultiROM          │
│  layers     │  │  kaos/scripts/        │  │  system/extras/    │
│             │  │  kaos-rootd (root)    │  │  multirom/         │
└──────┬──────┘  └────────────┬──────────┘  └────────┬───────────┘
       │                      │                       │
┌──────▼──────────────────────▼───────────────────────▼───────────┐
│                 Linux Distro Namespace Layer                      │
│   /data/.stowaway/{kali,sailfish,ubuntu-touch,...}               │
│   distros.conf  ·  PID namespaces  ·  bind-mounts               │
└─────────────────────────────────────────────────────────────────┘
       │
┌──────▼──────────────────────────────────────────────────────────┐
│                SailfishOS Middleware (hybris/mw/)                │
│   pulseaudio-droid  ·  mce-plugin  ·  qt5-qpa-hwcomposer        │
│   community-adaptation  ·  droid-configs                        │
└─────────────────────────────────────────────────────────────────┘
```

---

## Boot Flow

### Standard Android Boot
```
bootloader → kernel → first_stage_init (trampoline binary as /init)
  → second_stage init (AOSP init) → Android userspace → Kaos bridge
```

### ROM Selector
```
Android → reboot → trampoline (PID 1, DRM text UI)
  → user selects distro via VOL UP/DOWN + POWER
  → multirom.c loads distro → hybridos_switch_root():
    Phase 1-4: mount/unmount proc/sys/devtmpfs, lazy-unmount
    Phase 5: MS_REC|MS_PRIVATE (disable shared propagation)
    Phase 6: chdir → MS_MOVE → chroot → execv(distro init)
```

### Kaos (Namespace, not switch_root)
```
Android boot → kaos-rootd starts (/dev/kaos/root.sock, init context)
  → kaos-initializer → kaos-starter auto-boot
  → kaos-service starts namespace for active distro
  → bind-mounts: /dev/dri, /dev/input, /proc, /sys
  → PID 1 in namespace: the rootfs's systemd, else kaos-init
```

---

## Domain Boundaries

### 1. Android Base
**Owns:** Device tree, kernel config, SELinux policy, AOSP framework patches  
**Path:** `device/xiaomi/perseus/`, `system/`, `vendor/`, `kernel/`  
**Rule:** All Android-side changes require rebuilding relevant partition (system/vendor/boot)

### 2. LibHybris (`external/libhybris/`)
**Owns:** Hardware compatibility layers allowing Linux to use Android drivers  
**Layers, all built for Android 15:** `hwc2/`, `input/`, `surface_flinger/`, `ui/`, `camera/`, `media/`  
**Known gap:** the camera opens but gives no frames (TRD-038)  
**Rule:** New layers require Android.mk entry + a `PRODUCT_PACKAGES` entry in `kaos/kaos.mk`

### 3. Distro Boot Subsystem (`kaos/`)
**Owns:** Root bridge, namespace lifecycle, distro registry, Android apps  
**Rule:** Root access ALWAYS through `kaos-rootd` — never `su` binary  
**Rule:** `distros.conf` at `/data/.stowaway/` is seeded once (first boot only)  
**See:** `kaos/AGENTS.md`

### 4. Trampoline/MultiROM (`system/extras/multirom/`)
**Owns:** PID 1 ROM selector, `switch_root` handover to Linux distros  
**Rule:** Trampoline binary must be pushed to BOTH `/system/bin/init` AND `/system/bin/trampoline`  
**Rule:** The cold-boot menu needs `/mnt/vendor/persist/trampoline_primary`; the `first_stage_init.cpp` hook was removed  
**See:** `system/extras/multirom/AGENTS.md`

### 5. SailfishOS Middleware (`hybris/mw/`)
**Owns:** Middleware packages bridging Android HALs to SailfishOS userspace  
**Depends on:** LibHybris (hardware access), Android vendor partition (HAL binaries)

---

## Data Flow: Root Command Execution

```
Android App / Script
    │ /dev/kaos/root.sock
    ▼
kaos-rootd (checks the caller, UID 0)
    │ fork + exec
    ▼
Command runs as root in Android init context
```

## Data Flow: Distro Installation

```
Phosh App (Android)
    │ /dev/kaos/root.sock
    ▼
kaos-rootd → kaos-chroot-install
    │ extracts archive to /data/.stowaway/{distro}/
    ▼
kaos-service --distro X start
    │ creates namespace, bind-mounts hardware, starts init
    ▼
distro running in isolated PID namespace
```

---

## Key Integration Points

| Integration | Technology | Notes |
|-------------|-----------|-------|
| Android → Linux root | `/dev/kaos/root.sock` | `kaos-rootd` runs as u:r:init:s0 |
| Linux → Android hardware | LibHybris `.so` wrappers | dlopen Android HAL drivers |
| Display passthrough (Method 1) | `phosh-display-bridge` (C++) → SurfaceFlinger | Via libhybris |
| Display passthrough (Method 2) | Headless Phoc → ffmpeg → PhoshDisplayActivity | App-based |
| Distro persistence | `/data/.stowaway/` (`encryption=None`) | Cold-boot accessible |
| Distro registry | `distros.conf` (INI format) | Parsed by `distros-lib.sh` |
| ROM selection | Trampoline DRM text UI (VOL/POWER keys) | Any restart, when `trampoline_primary` exists |

---

## Kernel Constraints (4.9, SDM845)

- ✅ PID/NET/USER/UTS/IPC/CGROUP namespaces available
- ✅ Cgroup v1 devices, pids, memory, cpuacct, blkio
- ❌ Cgroup v2 delegation. systemd still runs, through a private v1 `name=systemd` hierarchy
- ❌ `CONFIG_BRIDGE_NETFILTER` not set — Docker/LXC networking not functional
- ✅ VT support (`CONFIG_VT=y`) for native console
- ✅ OverlayFS, SquashFS, FUSE, Loop (16 devices)
