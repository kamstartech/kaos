# Kaos Performance Audit — Static Findings & Roadmap

> Date: 2026-08-16  
> Phase: Static audit complete. Runtime validation pending (device not connected).  
> Scope: Android 15 ROM, trampoline/switch_root, warm reboot, Linux distro boot, LXC container, kernel 4.9, build system.

## Executive Summary

The static audit found **19 concrete tuning opportunities**. The three highest-value, lowest-effort wins are:

1. **Tune LMKD to use PSI instead of legacy minfree levels** — improves app-kill decisions and reduces jank under memory pressure.
2. **Reduce warm-reboot service shutdown timeout** — the 4-second SIGTERM wait is the biggest likely contributor to slow `reboot hybridos`.
3. **Add basic Android runtime tuning** (ZRAM config, dex2oat filters, animation scales, background process limit) — currently missing entirely from the device tree.

## Findings Table

| # | Domain | Finding | Current value | Proposed change | Impact | Effort | Confidence |
|---|--------|---------|---------------|-----------------|--------|--------|------------|
| 1 | Android boot | LMKD uses legacy minfree levels | `ro.lmk.use_minfree_levels=true` | Switch to PSI-based lmkd (`use_minfree_levels=false`, tune thresholds) | High | Small | Static-only |
| 2 | Warm reboot | Service shutdown waits 4s for SIGTERM | `StopServicesAndLogViolations(stop_first, 4s, true)` in `reboot.cpp` | Reduce to ~1–1.5s; SIGKILL anything still alive | High | Small | Likely |
| 3 | Android boot | No runtime performance properties set | `system.prop` and `vendor.prop` lack ZRAM/dex2oat/animation/bg-process settings | Add ZRAM size, `pm.dexopt.*`, animation scales, `ro.sys.fw.bg_apps_limit` | High | Small | Static-only |
| 4 | Android boot | `enable-low-power` triggered only at `sys.boot_completed=1` | Scheduler/devfreq/cpuset writes delayed until boot completes | Move critical tunables earlier; keep late-only items at boot_completed | Medium | Small | Likely |
| 5 | Android boot | Swappiness 100 + watermark_scale_factor 1 | Set in `init.qcom.power.rc` after boot_completed | Tune to 60–80 and larger watermark factor; measure | Medium | Small | Static-only |
| 6 | Trampoline | Duplicate `/proc/mounts` scans | `is_mounted()` and universal mount guards call `setmntent` repeatedly | Cache mount table or use `stat()`-based checks where safe | Medium | Medium | Likely |
| 7 | Trampoline | `hybridos_switch_root()` enumerates all mounts | Up to 256 mounts, reverse lazy-unmount | Use `pivot_root`-style clean slate where mount count is low | Medium | Medium | Likely |
| 8 | Trampoline | `klog_periodic` wakes every 2s | Copies full klog to `/data/last_kmsg` during boot | Increase interval to 30s or disable after boot | Medium | Small | Likely |
| 9 | Warm reboot | `reboot hybridos` execs cold-boot `--primary` path | `reboot.cpp:986` launches `/system/bin/trampoline --primary` | Add a warm-reboot entry point that expects mounted `/data` | High | Medium | Static-only |
| 10 | Warm reboot | Persist mount/unmount churn | `run_init_second_stage()` mounts persist just to check flag | Keep persist mounted or use a cheaper flag channel | Low | Small | Likely |
| 11 | Linux distro boot | `kaos-init` DRM master wait up to 30s | Polls DRM availability with 1s sleeps in direct mode | Use `inotify`/`poll` on DRM device or shorter timeout | High | Small | Likely |
| 12 | Linux distro boot | Serial `sleep 1` delays starting seatd/touch-input | `sleep 1` after seatd and after touch-input | Replace with readiness probes or parallel start | Medium | Small | Likely |
| 13 | Linux distro boot | Phosh crash-loop backoff grows 5s per failure | `DELAY=$((PHOSH_FAILS * 5))`, capped at 30s | Cap at 5–10s or use exponential backoff with jitter | Medium | Small | Likely |
| 14 | Linux distro boot | SSH host keys regenerated on every `kali-compat-init` fallback | `ssh-keygen` in fallback init | Generate once and persist | Low | Small | Likely |
| 15 | Linux distro boot | `dconf update` runs every namespace start | Called in `kaos-init` | Cache/update only when db changes | Low | Small | Likely |
| 16 | LXC container | APEX tmpfs shadowing risk | `droid-hal-init` may mount tmpfs over `/apex` | Verify/fix bind-mount order or remount APEX after init | High | Medium | Needs runtime |
| 17 | LXC container | `logd` disabled in hybris context | `logd-hybris.rc` disables logd | Restore logd once cgroup setup is fixed; until then accept no logs | Medium | Medium | Needs runtime |
| 18 | Build system | No explicit compiler optimization flags | `BoardConfig*.mk` has no `-O3`/LTO/ThinLTO | Add `TARGET_USES_THINLTO`, tune `TARGET_CPU_VARIANT` | Medium | Medium | Static-only |
| 19 | Build system | `TARGET_CPU_VARIANT := generic` | Runtime variant is `kryo385`, compile-time is `generic` | Set compile-time variant to `kryo385` or `cortex-a75` | Medium | Small | Static-only |

## Prioritized Task List

### P0 — Do first (high impact, small effort)

1. **LMKD PSI tuning** — switch `ro.lmk.use_minfree_levels` to `false` and set PSI-based thresholds.
2. **Reduce warm-reboot SIGTERM timeout** — change `4s` to `1.5s` in `system/core/init/reboot.cpp`.
3. **Add Android runtime performance properties** — ZRAM, dex2oat filters, animation scales, background process limit.

### P1 — Quick wins

4. **Tune swappiness and watermark_scale_factor**.
5. **Move critical scheduler/cpuset tunables earlier** in boot.
6. **Throttle `klog_periodic`** — reduce frequency or gate on boot state.
7. **Optimize compile flags** — `TARGET_CPU_VARIANT` and optional ThinLTO.

### P2 — Medium effort, good payoff

8. **Refactor trampoline mount-table scans** — cache `/proc/mounts` or simplify checks.
9. **Add warm-reboot-aware trampoline entry point**.
10. **Reduce `kaos-init` DRM wait and serial sleeps**.
11. **Tune Phosh crash-loop backoff**.

### P3 — Validate before acting

12. **LXC APEX shadowing** — confirm on device and fix bind-mount ordering.
13. **`hybridos_switch_root()` mount enumeration** — measure whether pivot_root is faster in practice.

## Domain Notes

### Android cold boot

- `system.prop` and `vendor.prop` are minimal (camera, display, SELinux stealth). No performance tuning properties are present.
- `product.prop` configures LMKD with legacy minfree levels, which is suboptimal on Android 15 with PSI available.
- `init.qcom.power.rc` sets reasonable `schedutil` tunables but delays full power tuning until `sys.boot_completed=1`.
- `fstab.qcom` uses `discard` on system partitions; consider `nodiscard` for performance.
- No source-visible ZRAM configuration; `swapon_all /vendor/etc/fstab.qcom` references vendor partition.

### Trampoline / switch_root

- `trampoline.c` has multiple `/proc/mounts` readers (`is_mounted()`, universal mount guards) that re-parse the table repeatedly.
- `hybridos_switch_root()` walks the full mount table and lazy-unmounts in reverse order.
- `klog_periodic` copies the full kernel log every 2 seconds.
- `find_multirom()` stat()s several paths even though the stowaway layout is now primary.

### Warm reboot

- `reboot hybridos,<distro>` writes a one-shot distro flag and execs `/system/bin/trampoline --primary`, which is the cold-boot path.
- Service shutdown waits 4s for SIGTERM before SIGKILL.
- On failure or no selection, `run_primary_boot()` execs `/system/bin/init selinux_setup`, which is incorrect mid-life.

### Linux distro boot

- `kaos-init` waits up to 30s for DRM master in direct mode.
- `sleep 1` delays after starting `seatd` and `kaos-touch-input`.
- Phosh restart backoff grows linearly to 30s.
- `kali-compat-init` regenerates SSH host keys on every invocation.

### LXC Android container

- Local source has hybris RC overrides but the actual LXC config is on the device under `/data/.stowaway/ubuntu-touch/var/lib/lxc/android/`.
- The earlier UT debugging strongly suggests `droid-hal-init` mounts a fresh tmpfs over `/apex`, shadowing LXC-bound APEX content.
- `logd` is disabled in hybris context due to missing `/etc/cgroups.json`.

### Kernel 4.9

- Config fragment enables PSI, SWAP, ZSWAP, ZSMALLOC, and cgroup v1.
- Low memory killer is disabled (correct for lmkd).
- `schedutil` governor is configured in init scripts.
- I/O scheduler and detailed VM tunables require runtime inspection of `/proc/config.gz` and `/proc/sys`.

### Build system

- `TARGET_CPU_VARIANT := generic` at build time, `kryo385` at runtime.
- No explicit `-O3`, LTO, or ThinLTO flags in device tree.
- Dexpreopt/dex2oat tuning not present.

## Next Steps

1. Connect the device and run runtime validation on the P0/P1 items.
2. Confirm LXC APEX shadowing hypothesis for Ubuntu Touch.
3. Convert P0/P1 items into an implementation plan.
