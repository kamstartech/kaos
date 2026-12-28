# Kaos Performance Audit — Design Spec

> Date: 2026-08-16  
> Scope: Entire Kaos stack (Android 15 ROM, trampoline/switch_root, multi-distro boot, LXC container, kernel 4.9)  
> Goal: Produce a prioritized, evidence-backed performance roadmap.

## 1. Background

Kaos is a LineageOS 22.2 (Android 15) based custom ROM for the Xiaomi Mi Mix 3 (`perseus`). It can cold-boot into Android or one of several Linux distros (Kali, SailfishOS, Ubuntu Touch, Droidian) via a trampoline init-wrapper and `switch_root`/`pivot_root` handover. The system also supports warm reboot into a distro via `reboot hybridos,<distro>`. The NetHunter subsystem remains one of the distro boot mechanisms, but the ROM's scope is no longer NetHunter-specific.

Performance has not been systematically audited. This work will catalog concrete tuning opportunities across the whole stack, rank them by impact/effort/confidence, and validate the highest-value candidates with runtime measurements.

## 2. Objectives

1. Identify configuration and code-level inefficiencies in Android boot, warm reboot, distro boot, and runtime.
2. Validate the top suspected bottlenecks with real measurements from the device.
3. Deliver a prioritized roadmap ready to be turned into implementation tasks.

## 3. Out of Scope

- No code changes during the audit phase (measurements-only probes are OK).
- No new features (e.g. a GUI profiler).
- No kernel source modifications until the roadmap is approved.

## 4. Domains and Audit Checklist

### 4.1 Android Cold Boot

Files/paths to inspect:
- `device/xiaomi/perseus/init/*.rc`
- `device/xiaomi/perseus/rootdir/etc/fstab.*`
- `device/xiaomi/perseus/BoardConfig.mk`
- `device/xiaomi/perseus/device.mk`
- `system/core/init/` (service startup ordering)

Checklist:
- [ ] ZRAM size, backing device, and swappiness
- [ ] dex2oat compiler filter (`pm.dexopt.*` properties)
- [ ] Background process limit (`ro.sys.fw.bg_apps_limit`)
- [ ] Animation scales (window/transition/animator)
- [ ] LMKD / PSI thresholds and kill strategy
- [ ] SurfaceFlinger vsync and buffer queue settings
- [ ] Services started in `on boot` / `on fs` / `on post-fs-data` that could be deferred
- [ ] fstab `noatime`, `discard`/`nodiscard`, `fsync_mode`
- [ ] Boot animation early-exit property
- [ ] APEX pre-loading and `apexd` startup time

### 4.2 Trampoline and switch_root

Files/paths to inspect:
- `system/extras/multirom/trampoline/trampoline.c`
- `system/extras/multirom/multirom.c`
- `system/extras/multirom/rom_quirks.c`

Checklist:
- [ ] `run_primary_boot()` redundant mount work when called warm
- [ ] `hybridos_switch_root()` mount enumeration loop (256-entry cap, reverse unmount)
- [ ] `cold_boot_pivot_root()` essential filesystem remount cost
- [ ] Universal mount guards — are they adding `setmntent` scans?
- [ ] `find_multirom()` search order and stat overhead
- [ ] ADB init overhead in cold path
- [ ] klog periodic copy thread waking every 2s

### 4.3 Warm Reboot (`reboot hybridos,<distro>`)

Files/paths to inspect:
- `system/core/init/reboot.cpp`
- `system/extras/multirom/trampoline/trampoline.c`

Checklist:
- [ ] Service shutdown order and timeout (4s SIGTERM)
- [ ] Whether `/data` is unmounted/re-mounted unnecessarily
- [ ] Why `reboot hybridos` is reported broken
- [ ] Fallback to `selinux_setup` after warm handover
- [ ] Persist partition mount/unmount churn

### 4.4 Linux Distro Boot

Files/paths to inspect:
- `device/xiaomi/perseus/kaos/scripts/kali-preinit`
- `device/xiaomi/perseus/kaos/scripts/kali-compat-init`
- `device/xiaomi/perseus/kaos/scripts/kaos-service`
- `device/xiaomi/perseus/kaos/scripts/distros.conf`
- SailfishOS/UT/Droidian rootfs systemd units

Checklist:
- [ ] systemd critical-chain (`systemd-analyze blame` / `critical-chain`)
- [ ] `kaos-service` blocking operations
- [ ] `kali-compat-init` busy-loop fallback
- [ ] Distro fstab and partition mount parallelism
- [ ] Network/udev wait-online blocking

### 4.5 LXC Android Container (Halium / Ubuntu Touch)

Files/paths to inspect:
- `/data/.stowaway/ubuntu-touch/var/lib/lxc/android/config` (on device)
- `/data/.stowaway/ubuntu-touch/var/lib/lxc/android/mount.sh`
- `/data/.stowaway/ubuntu-touch/var/lib/lxc/android/pre-start.sh`
- `device/xiaomi/perseus/kaos/apexd-hybris.rc`
- `device/xiaomi/perseus/kaos/logd-hybris.rc`

Checklist:
- [ ] APEX bind-mount and tmpfs shadowing behavior
- [ ] `droid-hal-init` service startup order
- [ ] Container config bind-mount count
- [ ] `mount-apexes` loop-mount overhead
- [ ] HAL service restart loops and fatal-reboot thresholds

### 4.6 Kernel 4.9

Files/paths to inspect:
- `device/xiaomi/perseus/kernel-port/perseus-mainline-android.fragment`
- `kernel/xiaomi/perseus/arch/arm64/configs/*` (if present)
- `/proc/config.gz` on device

Checklist:
- [ ] CPU governor and scheduler tunables
- [ ] I/O scheduler (`cfq`/`deadline`/`noop`/`mq-deadline`)
- [ ] VM dirty ratio / dirty background ratio
- [ ] Swappiness and page-cluster
- [ ] `sched_energy_aware`, `schedutil` up/down rate limits
- [ ] cgroup v1 memory controller settings
- [ ] Missing upstream backports that affect SDM845/perseus

### 4.7 Build System

Files/paths to inspect:
- `device/xiaomi/perseus/BoardConfig.mk`
- `build/make/core/combo/*.mk`
- ART build flags in device/product config

Checklist:
- [ ] Compiler optimization flags (`-O2`/`-O3`, LTO, ThinLTO)
- [ ] Bionic `malloc` implementation
- [ ] dexpreopt / dex2oat profiles
- [ ] Relocation packing (`LOCAL_PACK_MODULE_RELOCATIONS`)

## 5. Methodology

### 5.1 Static Audit Phase

1. For each domain above, read the relevant files and record:
   - Current value / behavior
   - Suspected inefficiency
   - Expected impact (High / Medium / Low)
   - Effort to change (Small / Medium / Large)
   - Confidence (Static-only / Likely / Needs runtime)
2. Cross-reference with project docs and AGENTS.md constraints (e.g. kernel 4.9, cgroup v1, two-path trampoline push).
3. Produce a candidate list of at least 10 findings.

### 5.2 Runtime Validation Phase

From the static candidate list, select the top 5–8 items and measure:

| Measurement | Tool | When |
|-------------|------|------|
| Android boot time | `bootchart`, `logcat -b events`, `dmesg` | 3 cold boots |
| App cold launch | `am start -W <pkg>` | 3 launches per test app |
| Distro boot time | `systemd-analyze`, `/var/log/boot.log`, wall-clock | 3 cold boots per distro |
| Warm reboot handover | `date` + kmsg markers | 3 attempts |
| Runtime memory/CPU | `dumpsys meminfo`, `vmstat 1`, `top` | During normal use and stress |
| Thermal/scheduler | `/sys/class/thermal/`, `/sys/devices/system/cpu/` | During stress |

Each measurement is repeated 3 times and averaged. Confidence ratings are updated based on results.

### 5.3 Roadmap Format

The final deliverable is a markdown file with:

1. **Executive Summary** — top 3 wins with expected user-visible impact.
2. **Findings Table** — one row per finding with columns:
   - Domain
   - Finding
   - Current value
   - Proposed change
   - Impact
   - Effort
   - Confidence (after validation)
   - Recommended priority
3. **Prioritized Task List** — top 5 items ready for implementation planning.
4. **Measurement Appendix** — raw numbers and method notes.

## 6. Success Criteria

- [ ] Spec written and reviewed by user.
- [ ] Static audit produces ≥10 concrete findings.
- [ ] Runtime validation covers ≥5 top candidates.
- [ ] Roadmap ranks findings by impact/effort/confidence.
- [ ] No unintended code changes are made during audit.

## 7. Risks and Mitigations

| Risk | Mitigation |
|------|------------|
| Device not available for runtime validation | Fall back to static-only audit and label confidence accordingly. |
| Some distros not installed | Validate only installed distros (currently SailfishOS and Ubuntu Touch). |
| Kernel 4.9 limits available tunables | Document constraints; do not propose cgroup v2 or systemd-as-PID-1 changes. |
| Trampoline behavior changes affect cold boot | Audit is read-only; any proposed changes must preserve the two-path `/system/bin/init` + `/system/bin/trampoline` install. |

## 8. Timeline

| Phase | Estimated Effort |
|-------|------------------|
| Static audit | 1–2 sessions |
| Runtime validation | 1 session (depends on device/reboots) |
| Roadmap writing and review | 1 session |

## 9. Notes

- This audit follows the project’s `AGENTS.md` constraints: kernel 4.9, cgroup v1, root access via port 30000, and the two-path trampoline deployment.
- All findings must respect the existing boot handover architecture; we tune within it, not replace it.
