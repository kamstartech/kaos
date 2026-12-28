# Status

Last updated: 2026-12-27. Results are from the dates shown; nothing was re-tested on 2026-12-27.
This is the only place that tracks current state. Details live in the linked pages.

## Distros

**Overlay** runs the distro beside Android in a namespace. **Cold boot** replaces Android through the ROM selector.

| Distro | UI | Overlay | Cold boot |
|---|---|---|---|
| Ubuntu | Phosh | ✅ Phosh, capture, DNS and SSH work (2026-11-06) | ❌ Reached Android HAL start, then rebooted ([2026-09-23](handoffs/SESSION_HANDOFF_2026-09-23.md)) |
| Debian | GNOME | ⚠️ Boots cleanly and GNOME uses the GPU headless, but nothing reaches the display (2026-11-02) | Not tested |
| Kali | Phosh | ❌ systemd 262 units fail with `243/CREDENTIALS` (2026-11-02) | ❌ Kernel crash in the mount API backport ([2026-09-27](handoffs/SESSION_HANDOFF_2026-09-27.md)) |
| SailfishOS 5.1.0.11 | Lipstick | Not used | ✅ Screen and touch work (2026-09-26). Per-feature table in the [tracker](exec-plans/tech-debt-tracker.md) |
| Droidian, Ubuntu Touch | | | In progress, TRD-042 and TRD-043 in the [tracker](exec-plans/tech-debt-tracker.md) |

## Next steps

1. **Kali overlay.** Find why credential setup fails. The kernel's mount API backport was written for that systemd path and has an open crash on Kali cold boot, so check there first. That link is a guess, not confirmed.
2. **Debian display.** `kaos-ui-capture` only speaks `wlr-screencopy`, which GNOME's compositor does not. It needs a PipeWire or `org.gnome.Mutter.ScreenCast` path.
3. **Ubuntu cold boot.** Crash after HAL start, WLAN and graphics.
4. **`kaos.init` drift.** `hybris/droid-configs/sparse/kaos.init` and `kaos/apps/phosh-app/res/raw/droid_dm_setup.sh` must be identical but are not. `kaos/scripts/kaos-init-drift-check.sh` fails.

## Waiting on a build

| Change | State on 2026-11-06 |
|---|---|
| `SetupManager.java`: seat check accepts GNOME | Source only, not compiled |
| `kaos-service`: GNOME branch, DNS fix, DRM udev entries | Pushed to the phone's `/system`, not in a ROM build |
| `distro-profiles/debian.sh` | Pushed to the phone's `/system`, not in a ROM build |

## Platform

| Area | State |
|---|---|
| Base | LineageOS 22.2 (Android 15), kernel 4.9.337 |
| SELinux | Permissive, forced in `system/core/init/selinux.cpp` ([notes](references/SELINUX_NOTES.md)) |
| LibHybris | All 6 layers are built and packaged by `kaos/kaos.mk`. Camera opens but gives no frames (TRD-038) |
| systemd on 4.9 | Works as namespace PID 1 since the kernel fixes of [2026-09-18](handoffs/SESSION_HANDOFF_2026-09-18.md) |
| `kaos-chroot-install` | Not trusted for restores; use the [manual method](handoffs/SESSION_HANDOFF_2026-11-06.md) |
