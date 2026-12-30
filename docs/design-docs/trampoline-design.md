---
name: trampoline-design
description: Architectural decision record for the Trampoline ROM selector replacing standard init
metadata:
  type: reference
---

# Design Doc: Trampoline ROM Selector

**Status:** Verified  
**Decision Date:** ~February 2026

## Context

HybridOS needs to select a Linux distro at cold boot (before Android userspace starts) and hand PID 1 over to the distro's init. Standard AOSP init cannot do this — it's not a ROM selector.

## Decision

The `trampoline` binary replaces `/system/bin/init`. At boot:
1. Kernel execs `/system/bin/init` (which is the trampoline binary)
2. Trampoline shows a DRM-based text UI (VOL UP/DOWN = navigate, POWER = select)
3. If Android selected: exec AOSP second-stage init normally
4. If distro selected: `multirom.c` → `hybridos_switch_root()` → exec distro init as PID 1

The binary is pushed to **both** `/system/bin/init` AND `/system/bin/trampoline` because the boot chain executes `init` while some services call `trampoline` directly.

## Cold-Boot Menu

The old `first_stage_init.cpp` hook was removed; it ran before framebuffer and input nodes existed. The menu now runs from `run_init_second_stage()` in `trampoline.c`, and only if `/mnt/vendor/persist/trampoline_primary` exists. Distros are listed only with `status=installed` in `distros.conf`.

## Trigger Methods

| Method | When | How |
|--------|------|-----|
| Start menu | Every start | Needs the `trampoline_primary` flag file |
| `reboot hybridos,{distro}` | Straight into one distro | Saves the name in `hybridos_boot_distro`, does a full restart, skips the menu; used once |

`reboot deep` was removed on 2026-12-30: it switched systems on top of a half-closed Android, and every choice failed.

## `switch_root` Phase Sequence

The 6-phase handover in `hybridos_switch_root()`:
1. Mount `proc`, `sys`, `devtmpfs` inside target rootfs
2. Collect all current mounts that need unmounting
3. Lazy-unmount in reverse order
4. Apply `MS_REC|MS_PRIVATE` to disable shared mount propagation
5. Verify remaining mounts won't cause conflicts
6. `chdir` → `MS_MOVE` → `chroot` → `execv(distro_init)`
