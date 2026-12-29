# Plan: SailfishOS beside Android

**Status:** active. Steps 1 to 4 and 8 are done; 5 to 7 are partly done.
**Started:** 2026-12-28
**Target:** SailfishOS starts from the Kaos app through `kaos-service --distro sailfish start`, like the other distros, with no Kali. Android keeps running normally, and the SailfishOS cold boot behaves exactly as before.

## What the experiment proved (2026-12-28)

Scripts: `kaos/experiments/sailfish-overlay/` (`run.sh` prints its commands). Kali was only a temporary host for the screen.

- Lipstick draws its home screen, launcher and Events view on the GPU, and takes touch in the Kaos app.
- All visible apps start, including Terminal. Phone and Messages open but have no modem service.
- Only a few Sailfish programs were started, from a read-only copy of the install with a temporary home. Android services did not restart, there were no new GPU faults, and no SailfishOS file changed.

What Sailfish needed:

| Need | Used in the experiment | Permanent answer |
|---|---|---|
| `libhybris` that works beside Android (`HYBRIS_GRALLOC_DIRECT`) | Kali's copy | Our newer build in its own folder, step 1 |
| A screen to draw on | Private `phoc`, plus a `wl_shell` translation library | A new output in Sailfish's own display plugin, step 2 |
| Frames sent to the app | Kali's `kaos-ui-capture` | The same new output, step 2 |
| "Display is on" and `setUpdatesEnabled(true)` from `com.nokia.mce` | `mce.py` | Stand-in service, step 3 |
| Lock state from `org.nemomobile.devicelock` | `mce.py`, always "unlocked" | Decision 2 |
| `/run/systemd/boot-status/init-done` | Empty file | Sailfish's own `init-done.service`, step 3 |
| SIM state on the lock screen | Edited `LockScreen.qml` | Stand-in SIM state, step 3 |
| Real screen size (68 x 147 mm) | Translation library | The new output reports it, step 2 |
| User 100000, a session and `/run/user/100000` | Created by hand | Sailfish's own login session, step 3 |
| `sailjaild` with the `privileged` group | Started by hand | Its own unit, step 3 |
| App isolation | Bypassed by `launch.sh` | Step 5 |

## Design

This replaced the first proposal (a new output in the display plugin and a `kaos-overlay.target`), because it changes no file that a cold boot uses.

**Layer.** `kaos-service` mounts an overlay: the installed copy at the bottom, our layer on top of it, and a writable folder above both. All three except the installed copy are in `/data/.stowaway/.beside/sailfish/`. `scripts/sailfish/deploy.sh` builds the layer on the phone.

**Display.** SailfishOS's own display plugin loads our `libhwc2` (`kaos-hwc2.c`), which sends each frame to `/dev/socket/kaos_ui.sock`. The bridge and app are unchanged.

**Startup.** SailfishOS's own systemd starts, but the layer replaces its start-up lists with short ones, so only named services run. `kaos-dropcaps` first removes the rights to change the network, clock and kernel modules, the sound devices are taken away, and `/sys` and `/proc/sys` are read-only.

**Stand-ins.** `kaos-mce` answers for display, brightness, lock, battery and power; `kaos-net` answers as `connman` and passes DNS to Android's resolver. Sound goes through PulseAudio to `kaos-audio-bridge` on the Android side.

**Block list as a second barrier.** D-Bus can still start a service that is not in the target, so the units below are also blocked.

| Never beside Android | Why |
|---|---|
| `droid-hal-init`, `droid-late-start`, `droid-bootctl`, `wait_for_keymint` | Start or drive Android hardware services that Android already runs |
| `dsme` | Can reboot or shut down the phone |
| `mce` | Controls the real display and power; the stand-in takes its name |
| `usb-moded`, `usb-rndis-up` | Would change USB and can cut `adb` |
| `systemd-udevd`, `systemd-udev-trigger` | Known to restart Android's display services |
| `connman`, `connman-vpn`, `ofono`, `bluebinder`, `bluetooth`, `nfcd` | Would fight Android for the radios |
| `sensorfwd`, fingerprint services, `perseus-update-csd-macs` | Hardware owned by Android, or not needed |

Blocked units are links to `/dev/null` in the layer's `/etc/systemd/system`.

## Steps

The user runs all builds. Each step ends with something visible, and step 4's checks run from step 3 onwards.

- [x] **Step 1: `libhybris`.** Our build is in the layer, under the system names.
- [x] **Step 2: display output.** 60 Hz, correct colours, no second compositor.
- [x] **Step 3: session.** Starts in about 7 seconds with no failed units.
- [x] **Step 4: safety test.** Ten starts and stops on 2026-12-28: Android's process ids unchanged, Wi-Fi and `adb` up, no file in the installed copy changed. Calls could not be tested (no mobile service since before the test) and neither could Bluetooth (already crashing).
- [ ] **Step 5: app isolation.** `sailjail` runs and shows its permission prompts. Not checked for every app.
- [ ] **Step 6: Kaos app.** Connect, Back, rotation and switching to Kali and back work. A two-second sleep and wake works, from the logs; a long sleep is untested.
- [ ] **Step 7: extras.** Done: internet state, DNS, speaker, microphone, on-screen keyboard, top menu, brightness, notifications from Android. Open: camera, which gives no frames through libhybris yet (TRD-038).
- [x] **Step 8: cold boot check.** On 2026-12-28 SailfishOS booted twice from the ROM selector and the user found it okay. It used its own services and none of the layer's files. `droid-bootctl` and `bluebinder` failed, as they did on 2026-12-27. Not every row of the feature table was compared.

## Decisions

The recommended option was used for each.

1. **Where settings and files are kept.** Recommended: a separate home folder at first, so a mistake cannot damage the real one, then share the real home once step 8 passes.
2. **Lock screen.** Recommended: leave SailfishOS unlocked beside Android at first and rely on Android's lock. The code check normally uses Sailfish's own lock service, which may need hardware that Android holds.
3. **Order against Kali's cold boot.** Both need the user's builds. They do not depend on each other.

## Risks

- A forgotten service starts and disturbs Android. Covered by the short start-up lists, the block list and the removed rights.
- After a SailfishOS update done in a cold boot, files already changed beside Android hide the updated ones.
- The display stays "on" for SailfishOS while it is hidden, which may use battery. Not measured.

## Decision Log

- 2026-12-28: Use Kali's compositor only for the experiment, to see quickly whether Lipstick can run beside Android.
- 2026-12-28: Run the real `sailjaild` with its own permission prompts rather than faking approval.
- 2026-12-28: Proposed an output in Sailfish's display plugin instead of a second compositor. Not tried yet.
- 2026-12-28: Proposed an allow list of services instead of only a block list.
- 2026-12-28: Used an overlay and a replacement `libhwc2` instead of changing the display plugin, so cold boot shares nothing with it.
- 2026-12-28: Locked the process ID limit at 65535 for all distros, after a higher limit froze Android's sound service.
- 2026-12-29: The user chose to leave the camera as a known gap (TRD-038).

## Blockers

- None. The camera is a known gap, see the decision log.
