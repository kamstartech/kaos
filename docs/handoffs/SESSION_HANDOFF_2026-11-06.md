# Session handoff — 2026-11-06

Scope: Debian GNOME + mesa-kgsl, rebuilding all three apt rootfs images, and deploying/testing them on the phone.

## Rules carried over
- User owns builds (AOSP `mka`/`soong_ui.bash`, kernel `make`, and `build-rootfs.sh`). Edit scripts; do not run the builds.
- Do not use `kaos-chroot-install` to restore distros (unstable). Swap rootfs by hand (see "Deploying a rootfs").
- Use SSH for in-distro checks: `adb forward tcp:2222 tcp:22`, then `ssh -p 2222 defaultuser@localhost`. Never guess sudo passwords.
- No git commits unless asked.

## Done
1. **mesa-kgsl for Debian** in `hybris/kaos-configs/build-rootfs.sh`: bookworm-backports `meson` (>=1.3.0) and `glslang-tools` added; mesa-kgsl source is mounted for any `WITH_UI=1` build. Verified by an isolated Docker build and the real build.
2. **Comma-separated distros**: `build-rootfs.sh --distro ubuntu,debian,kali,sailfish` re-invokes itself per distro and stops at the first failure. Trailing flags are not forwarded to sailfish. Syntax-checked only, never run end to end (the sailfish leg in particular).
3. **`kaos/scripts/distro-profiles/debian.sh`** (new): `PROFILE_UI="gnome"`. `generic.sh` doc updated.
4. **`kaos/scripts/kaos-service`**:
   - `PROFILE_UI=gnome` branch skips phosh/phoc/ui-stream setup and writes `/etc/environment.d/90-kaos-mesa-kgsl.conf` (Zink + mesa-kgsl vars), chmod 644.
   - Docker-generated `/etc/resolv.conf` is replaced with `8.8.8.8` / `1.1.1.1` at start (affects debian and kali; ubuntu's is a systemd-resolved symlink).
   - ns-entry now writes seat-tagged udev db entries for every `/sys/class/drm/card*` and `renderD*` node. There is no udevd in the namespace, so without these mutter logs "surfaceless renderer without GPU".
5. **On-device rootfs swap**: ubuntu, debian, kali in `/data/.stowaway/` replaced with the new tarballs. All `.bak*` dirs (including sailfish's) deleted; `/data` had about 65 GB free afterwards.
6. Updated `kaos-service`, `debian.sh`, `generic.sh` pushed to `/system` (needs `adb root && adb remount` first; the phone reverts to read-only after reboots). **Source only otherwise: not in a ROM build yet.**
7. My `~/.ssh/id_ed25519.pub` was added to `defaultuser`'s `authorized_keys` in all three new rootfs images (they shipped without it).

## Test results (on device, 2026-11-02)
| Distro | Result |
|---|---|
| ubuntu | Pass. phosh, polkit, kaos-ui-stream active; capture streaming; DNS OK. Only `snapd`/`tpm-udev` failed (benign). |
| debian | Boots clean (`running`, no failed units, polkit OK, DNS OK after fix). `gnome-shell --headless` now uses the GPU: mutter selects `/dev/dri/card0`, loads `libvulkan_freedreno`, opens `/dev/kgsl-3d0`. Remaining log line "Missing OpenGL ES extensions: GL_OES_EGL_image_external" only affects iGPU/dGPU framebuffer sharing. Rendered output never visually checked. |
| kali | **Fails.** Rootfs ships systemd 262. journald, sysusers, tmpfiles, logind and sockets fail with `status=243/CREDENTIALS`; phosh and ui-stream never start. ssh and DNS work. |

## Open work (priority order)
1. **Kali systemd 262 / kernel 4.9.** `243/CREDENTIALS` is the credential setup (`ImportCredential=`/`LoadCredential=`) failing, similar to the polkit sandboxing failure fixed earlier. CLAUDE.md says ns-entry should skip systemd on 4.9 and use `kaos-init`, but the log shows `Selected init: /sbin/init`; check why that fallback isn't triggering. Alternatives: pin an older systemd in the Kali build, or blank the credential directives via drop-ins.
2. **Debian GNOME screen capture.** `kaos-ui-capture` only speaks `wlr-screencopy-unstable-v1`, which mutter doesn't implement. Needs PipeWire / `org.gnome.Mutter.ScreenCast` capture code. Nothing is wired from gnome-shell to the display bridge yet. Also unverified: how gdm3 starts the real session versus the manual `--headless` test.
3. Re-test debian from a clean boot after any further change; check actual frames.
4. Sailfish: not rebuilt. Newest RPMs in `droid-local-repo/perseus/` are from 2026-10-04. The comma-chain's sailfish leg was never run.
5. Make the `kaos-service` fixes permanent: they are only in source plus the live `/system` copy. They need the next ROM build (user runs it).
6. Optional: bake the `resolv.conf` fix into `build-rootfs.sh` too, and add `defaultuser` ssh key setup to the build so images don't need it injected.

## Deploying a rootfs (manual method used)
1. Namespace stopped: `echo '/system/bin/kaos-service --distro X status' | nc 127.0.0.1 30000` should say Inactive.
2. Decompress on host (`xz -dc kaos-X-rootfs.tar.xz > X.tar`; the device's toybox tar has no xz), `adb push X.tar /data/local/tmp/`.
3. Through the bridge (port 30000, root): `cd /data/.stowaway; mv X X.bak-DATE; mkdir X; cd X; tar xpf /data/local/tmp/X.tar; rm /data/local/tmp/X.tar`.
4. Delete the `.bak` once verified.

Root bridge notes: `nc 127.0.0.1 30000` gives a root shell. For a shell inside a running namespace, find the namespace PID 1 (the `init` child of `unshare_kaos` in `ps -A -o PID,PPID,NAME`) and run `nsenter -t PID -m -p -u /bin/sh /root/script.sh` (toybox nsenter: no `-i`, and no `sh -c`, so put commands in a script under the rootfs's `/root`). The namespace `/tmp` is a separate tmpfs.

## Gotchas
- `adb push` to `/system` fails with "Read-only file system" after the phone reboots; run `adb root && adb remount` first. The phone dropped off adb/rebooted once during the Kali tests.
- Namespace `start` via the bridge can hang the `nc` call; check status/log (`/data/adb/kaos-service.log`) instead of waiting.
- After a namespace restart, wait for sshd before running ssh tests (poll with a short ssh loop).
- Leaked test processes: `pkill -u defaultuser gnome-shell` before relaunching, or the next run fails with "org.gnome.Shell already exists on bus".

## State left on the phone
- Debian namespace running; ubuntu and kali stopped.
- Scratch tarballs removed from host and device.

## Later additions
- **Seat check (source only, not compiled):** in `SetupManager.java`, `checkDisplayHealth()` accepts `usr/bin/gnome-shell` as the seat component, and `runDisplaySetup()` skips installing phoc/seatd/elogind on GNOME images.
- **Ubuntu re-checked 2026-11-06:** phosh, polkit, resolved and kaos-ui-stream active, 300 frames captured, DNS OK. Systemd stayed in `starting` while waiting on `snapd.seeded`. The phone's screen was not looked at.
- **Correction (2026-12-27):** item 1 under "Open work" is wrong about a kernel 4.9 fallback. `kaos-service` has no such check, so `Selected init: /sbin/init` is expected.
