# Session handoff — 2026-12-28

Scope: Kali on libhybris beside Android, Debian's GNOME on the GPU, a Mesa leak fix, app fixes, getting every repo onto GitHub, and a first SailfishOS session beside Android. Current state is in [STATUS](../STATUS.md); this page records what was done and why.

## Rules carried over
- The user runs all builds. Mesa inside Debian and Ubuntu on the phone was built by hand with explicit approval, once per distro.
- `adb root` plus plain `adb shell` is allowed, and is simpler than the port 30000 bridge. Never `su`.
- Ask before rebooting, flashing, or stopping a distro that is in use.
- Don't use `kaos-chroot-install` for restores.

## Done

### Kernel and Kali
- `openat2()` added and the new mount API backport fixed (`a223ab9c2067`). Built, flashed and tested.
- Mount propagation in `mount_setattr()` (`fe8a418395aa`) is **source only, not compiled**.
- Kali runs systemd 262 and Phosh on libhybris beside Android. Mesa stays the default for the other distros.

### Debian GNOME on the GPU
- **Black picture:** our Mesa was built without libglvnd. mutter calls the glvnd `libGL`, whose calls went nowhere with our own `libEGL`. `build-mesa-kgsl-chroot.sh` now takes `MESA_GLVND=enabled`.
- **Incomplete picture:** `ZINK_DEBUG=sync` fixes blank frames and missing shadows; `TU_DEBUG=sysmem` fixes missing cells in Firefox. Neither had a measurable speed cost.
- **Display:** mutter has no `wlr-screencopy`, so `kaos/scripts/kaos-gnome-capture.c` records it through `org.gnome.Mutter.ScreenCast` and sends touch through `org.gnome.Mutter.RemoteDesktop`. It is installed as `kaos-ui-capture`, so the app needed no change.
- **Session:** `kaos-service` runs `gnome-shell --headless` from `kaos-gnome.service` and masks `gdm3` beside Android only. `XDG_SEAT=seat0` needs `XDG_VTNR=1` with it, or login fails.

### Mesa leak
`zink_screen_export_dmabuf_semaphore()` returned without closing its handle when the kernel has no `DMA_BUF_IOCTL_EXPORT_SYNC_FILE`, which is always the case on 4.9. That leaked one handle per shared frame.

| Compositor | Before | After |
|---|---|---|
| Debian `gnome-shell`, 16 s of scrolling | 232 → 772 | 101 → 99 |
| Ubuntu `phoc`, 20 s on screen | 11,551 → 12,306 | 86 → 86 |

### App and services
- Connect, running status and distro switching fixed (`ea96572` in `phosh-app`).
- Terminal and console enter a running distro with `busybox_kaos nsenter`. Already in the installed app.
- `droid_dm_setup.sh` matches `kaos.init` again. **Needs an app build.** It only affects setting up Droidian and Ubuntu Touch.

### Repos
- New private repos: `mesa-kgsl` (Actions off, because Mesa ships a macOS workflow) and `phosh-app`.
- `mesa-kgsl` added to `kaos-rootfs-manifest`, so `repo sync` fetches it.
- `libgbinder` `master` was replaced with the 1.1.53-based version. The previous one is the branch `master-old`.
- All documentation moved into `kaos/docs/`.

### SailfishOS beside Android (experiment)
SailfishOS's own Lipstick runs beside Android, on the GPU and with touch, inside the Kaos app. The home screen, wallpaper and launcher work, and all visible apps start. Kali was only a temporary host for the screen.

- **Scripts:** `kaos/experiments/sailfish-overlay/`. With Kali running: `run.sh build`, `live [seconds]`, `log`, `stop`, `clean`.
- **Safe by design:** it uses a read-only copy of the install and a temporary home, and never starts Sailfish's systemd or hardware services. No SailfishOS file changed and no Android service restarted.
- **Limits:** nothing is saved, apps run without Sailfish's isolation, the lock state is always "unlocked", the battery level is made up, and calls, Wi-Fi control, sound and camera have no services behind them.

### SailfishOS beside Android, without Kali (evening)
The experiment above was replaced by the real thing: `kaos-service --distro sailfish start`. Design and step status are in the [plan](../exec-plans/active/sailfish-beside-android.md).

- **Deploy:** `kaos/scripts/sailfish/deploy.sh`, with SailfishOS stopped.
- **Tested:** ten starts and stops, DNS and HTTPS, speaker twice in a row, microphone.
- **Top menu:** SailfishOS reads the lock state from `/run/nemo-devicelock/socket`. Without it the state is "undefined" and the top menu never opens, so `kaos-mce` answers there. The real lock service stays blocked because it can also reset the device.
- **Brightness:** `kaos-mce` writes to `/dev/socket/kaos_brightness`, and `kaos-service` passes it to `cmd display set-brightness`.
- **Notifications:** the app writes to `/dev/socket/kaos_notify` when forwarding is on, and `kaos-notify` shows them. Only the app can write to the pipe and only SailfishOS's user can read it. To test, use `busybox_kaos setuidgid 2000:2000 cmd notification post ...`; as root, Android drops it silently.
- **Back:** closing the app's socket did nothing while another thread was reading it, so the picture stayed. The app now shuts it down first.
- **Volume:** SailfishOS plays at full level and Android's volume sets the loudness.

### Process ID limit froze Android's sound
Debian and Kali ship `50-pid-max.conf`, which raises `kernel.pid_max` to 4194304 for the whole phone. Android's 32-bit services store thread ids in 16 bits, so above 65535 they can wait for a lock they already hold. The sound service did, and playback stopped until it was restarted. `kaos-service` now sets 65535 and makes the file read-only in every distro.

**Do not run `debuggerd` on a 32-bit service while the limit is high:** each dump crashes and starts another. It made about 7,000 stuck processes.

### Ubuntu's browser can hang the GPU
The kernel log shows page faults and a GPU hang from `WebKitWebProces` at 21:08, while Ubuntu ran with the fixed Mesa. An earlier short WebGL test had passed. The cause is unknown, and so is whether it predates the leak fix. Untried: `TU_DEBUG=sysmem` and `ZINK_DEBUG=sync`, as used on Debian.

## Test results

| Distro | Beside Android, with the current `kaos-service` |
|---|---|
| Debian | Picture, touch, keyboard, Firefox, DNS. About 32 frames per second while scrolling |
| Ubuntu | Phosh, browser with WebGL, wake on touch, DNS. No leak |
| SailfishOS | Its own systemd, home screen, touch, keyboard, browser, internet, speaker, microphone |
| Kali | Starts, connects and shows its lock screen, DNS. No leak. Apps not re-tested with this version |

## Not tested
- SailfishOS: a long sleep (two seconds was fine). Cold boot was checked and works.
- Cold boot of Kali, Ubuntu or Debian with the new `kaos-service`.
- `build-rootfs.sh` after today's changes; it has only had a syntax check.
- A full `repo sync` from the updated manifest, or an image built from it.
- `droid_dm_setup.sh` on Droidian or Ubuntu Touch.
- GNOME after long idle.

## Open work, in order
1. **Kali cold boot.** Build and flash the `mount_setattr()` change, then boot Kali with libhybris. Read `/var/log/kaos-boot-kmsg.log`, `kaos-coldboot.log` and `kaos-mountinfo-precommit.log` in the rootfs afterwards, not `dmesg`.
2. **Rootfs images.** Rebuild Ubuntu, Debian and Kali so they include today's fixes.
3. **ROM build**, so `kaos-service`, `kaos-display-bridge` and the app survive a reflash.
4. **Firefox crash on Debian.** 1 of 24 starts with GPU drawing, 0 of 24 with CPU drawing. Untried: a larger `RUST_MIN_STACK`, or `gfx.webrender.software=true` as the default.
5. **Ubuntu cold boot.** Unchanged since [2026-09-23](SESSION_HANDOFF_2026-09-23.md).
6. Remove the temporary phoc debugger wrapper from `kaos.init` and `droid_dm_setup.sh` once the cold-boot crash is solved.
7. **SailfishOS beside Android.** Steps 5 to 8 of the plan.
8. **Ubuntu's browser GPU hang.** Reproduce it, then try the two Debian settings.
9. Small fixes: `kaos-init-drift-check.sh` reports a false mismatch outside the top folder; the manifest README lists `libgbinder` as private, but it is public.

## Gotchas
- **`adb shell input` never reaches a distro.** `kaos-display-bridge` reads the touchscreen directly. Write to the `kaos-touch` device inside the distro instead.
- **Check that the GPU is really in use.** Debian's own Mesa silently falls back to `llvmpipe`. Look for `llvmpipe` threads and an open `/dev/kgsl-3d0`.
- **PackageKit can hold the apt lock** after GNOME starts. Set `DPkg::Lock::Timeout` for scripted installs.
- **toybox `nsenter -i` fails here.** Use `busybox_kaos nsenter`. After `-m`, `/` is already the distro, so no `chroot`.
- **Kali's systemd does not notice when a stopped service's processes are gone**, so it waits the full 90 seconds. Set a short `TimeoutStopSec`.
- **SailfishOS's `lipstick` is setgid**, so it ignores `LD_*` variables. The experiment runs a plain copy.
- **Some Sailfish D-Bus services have `Exec=/bin/false`** because systemd is meant to start them. That looks like a crash but is not.
- **Sandboxed Sailfish apps silently refuse to open** unless `sailjaild` answers. It needs user 100000 and the `privileged` group.
- **`kaos-service start` must be detached** (`setsid ... </dev/null &`), or the shell hangs.

## State left on the phone
- SailfishOS running; Kali, Ubuntu and Debian stopped.
- The SailfishOS test session stops by itself. Its files are in Kali (`/root/sfb`, `/usr/local/lib/sf-grab.so`) until `run.sh clean`.
- Old Mesa backups, safe to delete once happy: `/usr/local/mesa-kgsl.bak-2026-12-28` in Ubuntu and Debian, and `/usr/local/mesa-kgsl.bak2-2026-12-28` in Debian (the leaking build).
- Older copies of `kaos-service`, `kaos-display-bridge` and `PhoshApp` in `/data/adb/`, dated 2026-12-28.

## State left on the PC
- `system/core` and `system/extras` had uncommitted changes, and `external/libhybris` one unpushed commit, when last checked earlier in the day. None are from this work.
