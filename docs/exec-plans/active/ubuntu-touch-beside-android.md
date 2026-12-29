# Plan: Ubuntu Touch beside Android

**Status:** works on the phone since 2026-12-29, including Start, Connect and Stop in the Kaos app. Current gaps are in [STATUS](../../STATUS.md#ubuntu-touch-overlay-gaps).
**Target:** real Ubuntu Touch as an extra distro, started like SailfishOS. Ubuntu (Phosh) stays.

## Finding

The SailfishOS design carries over. Ubuntu Touch's screen module (`ubports:android2`) uses the same `hwc2_compat_*` calls that `kaos-hwc2.c` replaces, and we already export every one it calls. Confirmed on the phone.

## What the images use

Read from UBports' package index and source on 2026-12-29.

| Part | Ubuntu Touch 24.04 |
|---|---|
| Channel | `24.04-1.x/arm64/android9plus/stable`. It includes `enchilada` (OnePlus 6, also SDM845). The generic root file is about 525 MB compressed. `24.04-2.x` stable has no `enchilada`. |
| Screen program | `lomiri-system-compositor` on Mir 1.8, started by LightDM through `lsc-wrapper` |
| Home screen | `lomiri` with `qtmir-qt5-mir1`: a second Mir that is a client of the first |
| Android side | An LXC container running Android's hardware services (`lxc-android-config`) |
| App isolation | AppArmor; the launcher runs confined apps through `/usr/bin/aa-exec` |

## Mapping

This is the plan as first written. [What changed](#what-changed-from-the-plan) lists where the result differs.

| Need | SailfishOS answer | Ubuntu Touch |
|---|---|---|
| Untouched install | Overlay in `/data/.stowaway/.beside/` | Same. `make-layer.sh` and `beside_layer_ready` need to stop assuming SailfishOS. |
| Screen | `kaos-hwc2.c` | Reuse. Load it with `LD_PRELOAD`, so its `hybris_gralloc_allocate` is found before the real one. Set `MIR_ANDROID_FORCE_HWC2=1`. |
| GPU | Our `libhybris` with `HYBRIS_GRALLOC_DIRECT` | Same. Their Mir modules must accept our build in place of theirs. |
| Thread storage clash | `kaos-tls-padding.so` | They ship `libtls-padding.so`, but the August crash happened with it. Test ours. |
| Touch | `kaos-touch` device | Mir reads `/dev/input` through udev. Kaos already writes the udev entry by hand; check Mir accepts it. |
| Android container | Not needed | Mask `lxc-android-config` and its mount units; use the running Android. |
| Screen on/off | `kaos-mce` | New stand-in for `repowerd`. |
| Terminals and login | Own autologin | LightDM and `--console-provider=vt` need a terminal we do not give. Start both programs from our own units; the compositor has an option to run without a display manager. |
| Internet | `kaos-net` as `net.connman` | Reuse its DNS half. The network indicator needs a stand-in for NetworkManager. |
| Sound, brightness, notifications | Pipes to Android | Reuse the pipes. Needs a PulseAudio config, and a listener on the user's session. |
| App isolation | `sailjaild` runs | AppArmor is built into the kernel but off, because SELinux is active and this kernel runs only one. Confined apps need a replacement `aa-exec` that skips confinement. |

## Risks

1. **The August crash (TRD-042).** Lomiri's compositor crashed in `strstr()` inside the GPU driver. Never solved. Our current `libhybris` and padding came later and draw in Kali and SailfishOS, so it may be gone. This decides the project.
2. **Apps would run without isolation.** They could read all of the Ubuntu Touch user's files.
3. **Two Mirs.** Both must share GPU buffers through our `libhybris`. SailfishOS has only one compositor.
4. **Memory.** The phone has 7.6 GB and little was free with SailfishOS running. Run one distro at a time.
5. Upstream is moving to Mir 2, so parts of this may need redoing for later releases.

Calls, camera, Bluetooth and Wi-Fi control stay with Android.

## Steps

- [x] **1. Get the image.** `enchilada` stable, 24.04-1.7, unpacked to `/data/.stowaway/ubuntu-touch`.
- [x] **2. GPU test.** The compositor draws. The August crash did not come back.
- [x] **3. Home screen.** Lomiri draws and takes touch.
- [x] **4. Services.** Screen state, internet, `aa-exec`, sound, brightness, notifications, SSH.
- [x] **5. App and safety.** Ten start/stop cycles were clean and the install is unchanged. Start, Connect and Stop work in the app.

## What changed from the plan

| Topic | Result |
|---|---|
| Login | LightDM runs as shipped; no units of our own were needed to start the compositor or Lomiri |
| NetworkManager, repowerd, UPower | One Python stand-in, `kaos-standins` |
| Internet | `phablet` became uid 5500: Android's BPF firewall blocks uids whose app ID is 10000 or more |
| Session killed 13 s after start | Qt sends `kill(-1)` when `clone(CLONE_PIDFD)` fails. Our kernel backport refused it unless the slot held 0. Fixed in `kernel/fork.c`; `kaos-fixes.c` works around it |
| Setup froze on the language page | The call that saves the language sometimes gets no answer. `kaos-fixes.c` no longer waits. Cause unknown |
| Brightness | Each program first sends its saved level; the stand-in ignores that and returns the phone's level |
| SSH refused the key | The overlay's upper folder was writable by everyone. Both `make-layer.sh` scripts now set 755 |

## Install or update

Kali must be installed, because it has the compiler. With Ubuntu Touch stopped, run `scripts/ubuntu-touch/deploy.sh`.

A standalone boot is not part of this plan; TRD-042 covers it.

## Alternative: Lomiri on normal Ubuntu

Ubuntu 24.04 has `lomiri` 0.2.1 and Mir's Wayland output in its own packages, so it could run inside the current `phoc`. It avoids the Android screen module, the container and probably the AppArmor problem, but gives only the look: an older Lomiri and no Ubuntu Touch system or updates. Use it if step 2 fails.
