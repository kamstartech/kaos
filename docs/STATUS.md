# Status

Last updated: 2026-12-28. Results are from the dates shown; the Ubuntu, Debian and Kali overlays were re-tested on 2026-12-28.
This is the only place that tracks current state. Details live in the linked pages.

## Distros

**Overlay** runs the distro beside Android in a namespace. **Cold boot** replaces Android through the ROM selector.

| Distro | UI | Overlay | Cold boot |
|---|---|---|---|
| Ubuntu | Phosh | ✅ Phosh, browser, wake on touch, DNS and SSH work (2026-12-28). Gaps [below](#ubuntu-overlay-gaps) | ❌ Reached Android HAL start, then rebooted ([2026-09-23](handoffs/SESSION_HANDOFF_2026-09-23.md)) |
| Debian | GNOME | ✅ GNOME on the GPU, with picture, touch, keyboard, DNS and SSH (2026-12-28). Gaps [below](#debian-overlay-gaps) | Not tested |
| Kali | Phosh | ✅ systemd 262 and Phosh on libhybris work, with keyboard, apps and wake on touch (2026-12-28). Gaps [below](#kali-overlay-gaps) | ❌ Kernel crash in the mount API backport ([2026-09-27](handoffs/SESSION_HANDOFF_2026-09-27.md)). Not retried since the backport was reworked |
| SailfishOS 5.1.0.11 | Lipstick | Not used | ✅ Screen and touch work (2026-09-26). Per-feature table in the [tracker](exec-plans/tech-debt-tracker.md) |
| Droidian, Ubuntu Touch | | | In progress, TRD-042 and TRD-043 in the [tracker](exec-plans/tech-debt-tracker.md) |

### Kali overlay gaps

Kali draws through libhybris (`gfx=hwcomposer` in `distros.conf`); Mesa stays the default for the other distros.

- GTK4 apps draw on the CPU, because Android's EGL lacks `eglQueryDisplayAttribEXT`.
- Screen sharing doesn't work. `xdg-desktop-portal-wlr` crashes, so `kaos-service` masks it.
- `systemd-hostnamed`, `systemd-localed`, `accounts-daemon`, `power-profiles-daemon` and `tpm-udev` fail to start. The `mount_setattr()` kernel change below should fix the first three.
- phoc crashes in `wl_display_destroy` when the session ends.

### Ubuntu overlay gaps

Ubuntu draws through Mesa (zink on KGSL).

- phoc leaks one dmabuf file descriptor per captured frame, 21 to 34 a second. It reaches the limit after roughly 8 to 14 hours with the screen on; restarting the distro clears it. Probably the zink leak fixed on Debian, not yet tested here.
- `snapd` and `tpm-udev` fail to start, as they did on 2026-11-06.
- The updated `wlroots` and `phoc` have not been built or run on Ubuntu with Mesa.

### Debian overlay gaps

GNOME draws through Mesa (zink on KGSL), about 32 frames per second while scrolling. `kaos-gnome.service` runs it headless without `gdm3`, and `kaos-gnome-capture.c` (installed as `kaos-ui-capture`) relays its picture and touch.

- Firefox sometimes crashes with GPU drawing: 1 of 24 starts, against 0 of 24 with `gfx.webrender.software`. One crash showed corrupted memory. Cause unknown.
- The screen can't be locked, because GNOME's lock needs `gdm3`.
- GNOME shows an orange "screen sharing" badge. Tapping its X stops the picture until the relay restarts, 2 to 3 seconds later.

## Next steps

1. **Kali.** Build and flash the `mount_setattr()` kernel change, then try a cold boot with libhybris graphics.
2. **Ubuntu Mesa.** Build the zink leak fix below for Ubuntu and check that the phoc leak stops.
3. **Ubuntu cold boot.** Crash after HAL start, WLAN and graphics.
4. **`kaos.init` drift.** `hybris/droid-configs/sparse/kaos.init` and `kaos/apps/phosh-app/res/raw/droid_dm_setup.sh` must be identical but are not. `kaos/scripts/kaos-init-drift-check.sh` fails.

## Waiting on a build

| Change | State | As of |
|---|---|---|
| Kernel: mount propagation in `mount_setattr()` | Source only, not compiled | 2026-12-28 |
| `kaos-ui-capture`: wake on touch, no hang when the screen turns off mid-copy | On the phone's Kali and Ubuntu, not in any rootfs image | 2026-12-28 |
| `build-rootfs.sh`: fill `defaultuser`'s empty `.profile` and missing `.bashrc` | Source only, needs a rootfs build. The phone's Kali was fixed by hand | 2026-12-28 |
| `kaos-service`: libhybris graphics; `kaos-display-bridge`: wake Phosh when shown | Pushed to the phone's `/system`, not in a ROM build | 2026-12-28 |
| `kaos-service`: Vulkan driver file copied to `/usr/local/share/kaos`, so sandboxed browsers can see it; status ignores reused PIDs | Pushed to the phone's `/system`, not in a ROM build | 2026-12-28 |
| `PhoshApp`: Connect checks for a working capture program, one running-distro check for all cards, Stop & Switch stops the old distro, setup never adds `elogind` to systemd distros | Built and pushed to the phone's `/system`, not in a ROM build. The Boot button after a deployment is untested | 2026-12-28 |
| Mesa: zink closes the buffer handle when the kernel has no `DMA_BUF_IOCTL_EXPORT_SYNC_FILE` | Built and installed in the phone's Debian only. Ubuntu needs a build. The `mesa-kgsl` repo has no remote | 2026-12-28 |
| `kaos-service`: headless GNOME session, its driver settings, 2x scale and keyboard defaults | Pushed to the phone's `/system`, not in a ROM build. Ubuntu, Kali and cold boot not tested with it | 2026-12-28 |
| `build-rootfs.sh`: Debian gets glvnd Mesa and the GNOME capture program | Source only, needs a rootfs build. Both were built by hand on the phone | 2026-12-28 |
| `kaos-service`: GNOME branch, DNS fix, DRM udev entries | Pushed to the phone's `/system`, not in a ROM build | 2026-11-06 |
| `distro-profiles/debian.sh` | Pushed to the phone's `/system`, not in a ROM build | 2026-11-06 |

## Platform

| Area | State |
|---|---|
| Base | LineageOS 22.2 (Android 15), kernel 4.9.337 |
| SELinux | Permissive, forced in `system/core/init/selinux.cpp` ([notes](references/SELINUX_NOTES.md)) |
| LibHybris | All 6 layers are built and packaged by `kaos/kaos.mk`. Camera opens but gives no frames (TRD-038) |
| systemd on 4.9 | Works as namespace PID 1 since the kernel fixes of [2026-09-18](handoffs/SESSION_HANDOFF_2026-09-18.md) |
| `kaos-chroot-install` | Not trusted for restores; use the [manual method](handoffs/SESSION_HANDOFF_2026-11-06.md) |
