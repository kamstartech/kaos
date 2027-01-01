# Plan: update SailfishOS from 5.1.0.11 to 5.2

**Status:** researched 2027-01-01, nothing built. Starts after the 5.1.0.11 image with the working camera is made and tested ([TRD-038](../tech-debt-tracker.md)).
**Target:** 5.2.0.23 "Finlayson", released to all devices on 2026-12-18. Packages and aarch64 build tools for it are online.

## What it brings

- Bluetooth: BlueZ 5.88, fixes for low-energy keyboards and for headsets that reconnect
- Camera app starts faster; high-resolution mode and QR reading in its settings
- Browser engine ESR 115.47, saving pages as PDF works again
- Renewed security certificates (5.2.0.22)

## Our changes against upstream

Trial merges in a temporary folder, 2027-01-01. Only the merge was tried, no build.

| Part | Upstream tried | Result | What to do |
|---|---|---|---|
| `droid-configs-device` | `bec4b2f` | No conflicts, 4 own commits | Merge |
| `pulseaudio-modules-droid` | 14.2.116 (5.2.0.17 lists 14.2.110) | Conflicts in the spec and `module-droid-card.c` | Redo the `voice_vsid` change for SDM845 calls by hand |
| `droidmedia` | `05f1439` | Conflicts in `droidmediacamera.cpp`, `services.h`, `services_15_0_0.h` | Upstream supports Android 15 itself since September 2026, including `SurfaceFlingerAIDL`. Try theirs first and keep only what is still missing, such as `libdroidmedia_binder_compat` |
| `libgbinder` | 5.2.0.16 lists 1.1.52 | Ours is 1.1.53 plus one commit | Rebuild |
| All other own packages | Not tried | Unknown | Rebuild and test |

The `ACodec` fix in `patches/sailfish-video-recording.patch` is in Android's code, so it is needed with any version of `droidmedia`.

## Risks

1. **Sound.** 5.2 changed how sound is routed, and older devices had faults until 5.2.0.18, such as calls stuck on the speaker. The fix is in the shared device settings ("Update submodule to fix audio routing", JB#64559), so update `droid-configs-device` and the sound module together.
2. **Start of Android's services.** `droid-hal-init` now starts after `systemd-modules-load` and is no longer stopped twice. Our start in both modes depends on that order.
3. **Beside Android** SailfishOS uses our own sound, screen and start scripts. They need a full retest.

## Build tools

- `hybris/hadk-sdk/Dockerfile` takes the version from `SAILFISH_RELEASE`, 5.1.0.11 by default.
- The tools in use are in the Docker volume `kaos-sailfish-sdk-mer`. Docker fills a volume only when it is empty, so a new image does **not** change it. 5.2 needs its own image tag and its own volume, and 5.1 stays as it is.
- The targets are still named `SailfishOS-latest`; the name says nothing about the version.
- The image step needs the version too: `RELEASE=<version>` before the build command.

## Steps

1. Finish and test the 5.1.0.11 image.
2. Give `build-sailfish-sdk.sh` a version setting that picks the image tag, the volume and `RELEASE` together.
3. Merge the parts above on separate branches.
4. Build all packages and the image for 5.2.0.23, into a separate package folder so that 5.1 packages are not mixed in.
5. Install it as a separate copy on the phone. Never update the working system in place.
6. Test, both beside Android and directly: start, screen, touch, **sound and calls first** (needs a SIM), then Wi-Fi, Bluetooth, camera, video, fingerprint, sleep, notifications.
7. Publish only when everything that works on 5.1.0.11 works on 5.2.

## Sources

Release notes: [5.2.0.23](https://forum.sailfishos.org/t/release-notes-finlayson-5-2-0-23/37971), [5.2.0.22](https://forum.sailfishos.org/t/release-notes-finlayson-5-2-0-22/35632), [5.2.0.18](https://forum.sailfishos.org/t/34279), [5.2.0.15](https://forum.sailfishos.org/t/30793). Each has a full changelog attached.
