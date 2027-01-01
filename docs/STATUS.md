# Status

Last updated: 2027-01-01. Results are from the dates shown; the Ubuntu, Debian and Kali overlays were re-tested on 2026-12-28.
This is the only place that tracks current state. Details live in the linked pages.

## Distros

**Overlay** runs the distro beside Android in a namespace. **Cold boot** replaces Android through the ROM selector.

| Distro | UI | Overlay | Cold boot |
|---|---|---|---|
| Ubuntu (removed from the phone 2026-12-29; image and build script kept) | Phosh | ✅ Phosh, browser, wake on touch, DNS and SSH work (2026-12-28). Gaps [below](#ubuntu-overlay-gaps) | ❌ Reached Android HAL start, then rebooted ([2026-09-23](handoffs/SESSION_HANDOFF_2026-09-23.md)) |
| Debian | GNOME | ✅ GNOME on the GPU, with picture, touch, keyboard, DNS and SSH (2026-12-28). Installed from the app on 2026-12-29: picture, touch, sound, GPU and internet work, also after updating it from its Software app; keyboard and SSH not rechecked there. Gaps [below](#debian-overlay-gaps) | Not tested. No picture expected: GNOME is set up to run headless, and the image has no hwcomposer libraries (checked 2026-12-30) |
| Kali | Phosh | ✅ systemd 262 and Phosh on libhybris work, with keyboard, apps and wake on touch (2026-12-28). Installed from the app on 2026-12-30: picture, touch, keyboard, password, internet, time zone and sound work. Gaps [below](#kali-overlay-gaps) | ✅ Phosh on libhybris, ready in 37 to 60 s, with a smooth picture, touch, keyboard and power button. WiFi connects from Kali's own settings, with internet (2026-12-30). An earlier start ran 4.5 hours until the battery was empty. Gaps [below](#kali-cold-boot-gaps) |
| SailfishOS 5.1.0.11 | Lipstick | ✅ Its own systemd and Lipstick, with touch, keyboard, browser, internet, speaker and microphone (2026-12-28). Installed from the app on 2026-12-30: start, picture, touch, keyboard, sound, internet and time zone work, and the microphone recorded 5 seconds of real sound (2027-01-01). Gaps [below](#sailfishos-overlay-gaps) | ✅ Boots and works (2026-12-30, checked by the user with `reboot hybridos,sailfish`). The date is wrong without internet. `droid-bootctl` fails to start. `nfcd` makes `vndservicemanager` crash at every start, which restarts all hardware services: `bluebinder` can then hold up the desktop for a minute before Bluetooth works, and three modem services keep restarting (found 2026-12-31; the fix, a vendor-stability callback in `libgbinder`, is written but not added or tested). Per-feature table in the [tracker](exec-plans/tech-debt-tracker.md) |
| Ubuntu Touch 24.04-1.7 | Lomiri | ✅ Its own systemd and Lomiri, with touch, keyboard, apps, browser, internet, sound, brightness, notifications and SSH (2026-12-29). Start, Connect and Stop work from the Kaos app. Gaps [below](#ubuntu-touch-overlay-gaps) | ✅ In a separate test copy, `ubuntu-touch-direct` (2026-12-31): Lomiri on libhybris in 46 s, touch, WiFi with internet, sound, vibration, power button, restart, and apps open. Bluetooth sees devices; the modem starts and reads the SIM, calls not tested. Gaps [below](#ubuntu-touch-cold-boot-gaps). The copy installed from the app can't do this yet |
| iOS 27.2.1 | SpringBoard | ✅ Runs on Android through iDroid's engine, with picture, touch, internet, sound, vibration and microphone. See [Next steps](#next-steps) | ⚠️ Starts from the start menu to its Home Screen, without Android's Java side (2026-12-31). The power button turns the screen off and on; auto-lock works; sleep works (installed 2027-01-01, longest good run 20 minutes); brightness and the volume keys work; sound works through `kaos-ios-services` (starts by itself, confirmed by the user). Internet works by itself over the networks saved in Android (`kaos-ios-wifi`). Touch and vibration work. It still needs Android's lower layer. [Plan](exec-plans/active/ios-direct-start.md) |
| Arch | Plasma Mobile | ✅ In a test copy, `arch` (2027-01-01): touch, gestures, terminal, sound, internet and microphone. It can't be installed from the app yet. See [Next steps](#next-steps) | ❌ No direct start yet ([plan](exec-plans/active/arch-linux.md)) |
| Droidian | | | In progress, TRD-043 in the [tracker](exec-plans/tech-debt-tracker.md) |

### Comparison: beside Android

Android keeps running, and keeps calls, messages, mobile data and Bluetooth for itself. Put together 2027-01-01 from the notes on this page and that day's tests, not from a new test round.

| | SailfishOS | Ubuntu Touch | Kali | Debian | Arch | iOS |
|---|---|---|---|---|---|---|
| Picture, touch | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| Internet, sound | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| Microphone | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| Keyboard | ✅ | ✅ | ✅ | ✅ | ❓ | ❓ |
| Camera | ❌ | ❌ | ❌ | ❌ | ❌ | ❓ |
| Install from the app | ✅ | ✅ | ✅ | ✅ | ❌ | ✅ |
| Backup in the app | ❓ | ❓ | ❓ failed once, cause fixed | ✅ | ❓ | ❌ |
| Main problem left | Video untested | Apps aren't isolated from each other | GTK4 apps draw on the CPU | Firefox sometimes crashes | No image to install yet | Swiping isn't smooth |

Only loudness was measured for the microphone, except in iOS, where the user heard a clear recording. Restoring a backup is not tested with a whole system.

### Comparison: directly, without Android

What each system can do as the whole phone, next to Android. Put together 2027-01-01 from the notes linked on this page, not from a new test round.

| | Android | SailfishOS | Ubuntu Touch | Kali | iOS | Debian | Arch |
|---|---|---|---|---|---|---|---|
| Starts directly | ✅ | ✅ | ✅ test copy only | ✅ | ✅ | ❌ | ❌ |
| Touch | ✅ | ✅ | ✅ | ✅ | ✅ | – | – |
| WiFi, internet | ✅ | ✅ | ✅ | ✅ | ✅ | – | – |
| Sound | ✅ | ✅ | ✅ | ❓ | ✅ | – | – |
| Microphone | ✅ | ✅ | ❓ | ❓ | ❌ | – | – |
| Vibration | ✅ | ✅ | ✅ | ❓ | ✅ | – | – |
| Calls | ✅ | 🟡 on an older version | ❓ | ❌ | ❌ | – | – |
| SMS | ✅ | ❓ | ❓ | ❌ | ❌ | – | – |
| Mobile data | ✅ | 🟡 on an older version | ❓ | ❌ | ❌ | – | – |
| Bluetooth | ✅ | 🟡 slow start | 🟡 sees devices | ❓ | ❓ | – | – |
| Camera | ✅ | ✅ photos and 4K video | ❌ | ❌ | ❓ | – | – |
| Video playback | ✅ | 🟡 YouTube works | ❓ | ❓ | 🟡 YouTube opened, with sound | – | – |
| Auto-rotate | ✅ | ✅ | ❌ | ❓ | ❓ | – | – |
| GPS | ✅ | ❓ | ❓ | ❓ | ❓ | – | – |
| Fingerprint | ✅ | ❌ | ❓ | ❓ | ❓ | – | – |
| Sleep | ✅ | ❓ | ❓ | ❌ | 🟡 up to 20 minutes | – | – |
| Daily driver | yes | almost | not yet | no | no | no | no |

Both tables: ✅ works, 🟡 partly, ❌ doesn't work or isn't set up, ❓ not tested or not noted, – doesn't start directly, so nothing to compare.

- The SailfishOS camera works since 2027-01-01 on the test phone: photos back and front, and a 4K recording at 30 frames per second. Zoom and flash are not confirmed. The fixes are not in the package yet, so an image downloaded from the app still has the broken camera (TRD-038).
- Most other SailfishOS results are from June and July 2026, on an older version ([feature table](exec-plans/tech-debt-tracker.md#sailfishos-feature-status-at-a-glance)). Calls and mobile data are not retested on 5.1, where three modem services keep restarting.
- Debian needs Debian 13 first ([plan](exec-plans/active/debian-direct-start.md)); Arch needs its own screen driver for direct starts ([plan](exec-plans/active/arch-linux.md)).

### Kali overlay gaps

Kali draws through libhybris, set in its profile (`distro-profiles/kali.sh`), so a new phone needs no `gfx=` line in `distros.conf`. ROMs older than 2026-12-29 have the old profile and use Mesa, which is untested with this image.

- GTK4 apps draw on the CPU, because Android's EGL lacks `eglQueryDisplayAttribEXT`.
- Screen sharing doesn't work. `xdg-desktop-portal-wlr` crashes, so `kaos-service` masks it.
- `tpm-udev` fails to start, harmlessly: the phone has no TPM chip. `build-rootfs.sh` switches it off in new images (source only, 2026-12-29). `systemd-hostnamed`, `systemd-localed` and `accounts-daemon` start since the 2026-12-29 kernel. `power-profiles-daemon` was not rechecked.
- phoc crashes in `wl_display_destroy` when the session ends.

### Kali cold-boot gaps

Needs the kernel fixes for `utimensat()` and uevent UUIDs, plus these, all on the phone but not in a published image:

- `kaos-droid-hal-init.sh` opens `/tmp`, and `kaos-droid-hal-prepare.sh` remounts `/proc` without `hidepid`, which made polkit refuse every request.
- `build-rootfs.sh` runs NetworkManager in a cold boot only, allows WiFi changes for the `sudo` group, keeps the system D-Bus away from SELinux, and leaves the power button to Phosh.

Open:

- `systemd-hostnamed`, `localed`, `timesyncd`, `userdbd` and `power-profiles-daemon` failed with `226/NAMESPACE`, because kernel 4.9 rejects `ProtectProc=invisible`. `service.d/kaos-procfs.conf` turns it off, as `kaos-service` does beside Android. Installed in Kali, not tested there; Ubuntu Touch's cold boot uses the same file and had none of these errors (2026-12-31). `power-profiles-daemon` also uses `PrivateUsers=yes` and may still fail.
- It never sleeps, and the logs show no attempt to. The battery went from 90% at 18 minutes to empty at 4.5 hours (the test phone's battery is worn, about 680 mAh left).
- `vendor.camera-provider-2-4` keeps crashing with signal 11, 89 times in eight minutes. Cause not confirmed: a crash report points at `libssc`, the motion-sensor library, when the sensor service isn't up. The older guess, a missing `ISensorManager`, is doubtful, because nothing in the camera driver uses it. Plan: don't start it in Kali and Debian, but leave SailfishOS alone, which shares the script.
- Shutting down took five minutes in the long run; not measured since.
- Phoc crashed once while starting the graphics, in one of the last two starts, and recovered by itself.

### Ubuntu overlay gaps

Ubuntu draws through Mesa (zink on KGSL).

- `snapd` and `tpm-udev` fail to start, as they did on 2026-11-06.
- The updated `wlroots` and `phoc` have not been built or run on Ubuntu with Mesa.

### Debian overlay gaps

GNOME draws through Mesa (zink on KGSL), about 32 frames per second while scrolling. `kaos-gnome.service` runs it headless without `gdm3`, and `kaos-gnome-capture.c` (installed as `kaos-ui-capture`) relays its picture and touch.

- Firefox sometimes crashes with GPU drawing: 1 of 24 starts, against 0 of 24 with `gfx.webrender.software`. One crash showed corrupted memory. Cause unknown.
- The screen can't be locked, because GNOME's lock needs `gdm3`.
- The microphone works since 2027-01-01 (see [Waiting on a build](#waiting-on-a-build)); how clear it sounds was not judged by ear.

### SailfishOS overlay gaps

It runs as a layer over the installed copy, which is never written ([plan](exec-plans/active/sailfish-beside-android.md)).

- No camera, calls, messages, Bluetooth or Wi-Fi control. Android keeps all of those.
- Android's notifications arrive in SailfishOS when forwarding is on in the Kaos app (confirmed by the user on the copy installed from the app, 2026-12-30); removing it from the Android side is untested.
- The lock screen is always unlocked; Android's lock protects it. SSH is off.
- The top menu opens and its brightness slider sets Android's brightness. Its Wi-Fi, Bluetooth, airplane mode and location tiles can't change anything, because Android owns those.
- The picture stays upright when Android rotates.
- At the first start of a new install, GStreamer's plugin scanner crashes once on a hardware plugin and leaves a 2.6 MB `core` file in the home folder. Sound works; video is untested.
- After a two-second sleep the picture and touch link came back by themselves (from the logs, 2026-12-28). A long sleep is not tested.
- Files changed beside Android are separate from the cold-boot ones, and hide later updates to the same files.

### Ubuntu Touch overlay gaps

It runs as a layer over the installed copy, like SailfishOS ([plan](exec-plans/active/ubuntu-touch-beside-android.md)).

- **Apps are not isolated.** AppArmor is off in this kernel, so an app can read all of the user's files.
- The Camera app crashes when opened, because `/dev/binder` is left out beside Android on purpose (2027-01-01). Opening it would give apps a way into Android's services; the idea is a helper that passes camera pictures on, as `kaos-audio-bridge` does for sound. No calls, messages, Bluetooth, Wi-Fi control, location or vibration.
- The microphone recorded 5 seconds of real sound (2027-01-01); only loudness was measured.
- Not tested: how sound sounds, video, a long sleep, and forwarding of a real Android notification (a test one arrived).
- The user `phablet` has uid 5500 instead of 32011, because Android's firewall blocks internet for app uids of 10000 and up.
- The time zone is read from Android at start only.
- Terminals and SSH sessions print a harmless "linker cannot have DT_NEEDED" warning.
- System updates find nothing, because UBports has no `perseus` image. OpenStore opens and lists apps; installing one is untested.
- SSH needs a key: `ssh -p 2222 phablet@localhost` after `adb forward tcp:2222 tcp:22`.
- With Android's files shared, its Gallery doesn't list the photos: its media scanner only reads its own Pictures, Music and Videos folders and drives known to udisks2. Accepted by the user (2026-12-31); the photos are in the file app.

### Ubuntu Touch cold-boot gaps

`scripts/ubuntu-touch/direct/deploy.sh` makes the test copy and leaves the installed one alone. It skips Ubuntu Touch's Android container and starts Android's hardware services the way Kali does. Don't start the copy beside Android.

- Works since 2026-12-31: sound (heard by the user), vibration, Restart with apps open, and the power button (short press for the screen, 2-second hold for the menu).
- Restart and Power off crashed Lomiri when apps were open: its `closeAllWindows()` breaks when a window goes away inside its loop. `setup.sh` changes `Dialogs.qml` to close the windows itself first. The bug is in Ubuntu Touch's Lomiri, so the installed copy beside Android most likely has it too.
- Android's AIDL services, such as vibration and power, are found only with `ApiLevel = 35` in `/etc/gbinder.d`. `repowerd` still logs `No PowerHAL interface found`.
- Bluetooth starts and sees nearby devices since its firmware partition is mounted. Pairing and Bluetooth sound are not tested. Its address differs from the one Android uses; whether it stays the same between starts is not checked.
- The Camera app opens, but Android's camera service doesn't run and `vendor.camera-provider-2-4` crashes, as in Kali.
- HTTPS fails until the clock is set over the internet, about 35 s after WiFi connects.
- Modem: since 2026-12-31 `ofono` talks straight to Android's radio service. It found both slots and read the SIM in slot 1. The network refused to register that SIM (`denied`); there was no active SIM to try, so signal, calls, texts and mobile data are **not tested**.
- Call sound will probably be missing: `audiosystem-passthrough-qti` stops with status 2 at every start, cause not investigated. Calls over 4G (VoLTE) are not set up.
- Sensors are switched off. Sleep is not tested.

## Next steps

1. **Ubuntu Touch.** Cold boot is set aside in the test copy (2026-12-31). Left: calls with an active SIM, Bluetooth pairing, the camera and sleep, then put it in the copy that the app installs. Beside Android: test sound by ear, the microphone and a long sleep. Try it without the `CLONE_PIDFD` workaround.
2. **SailfishOS.** Put the camera fixes in the package and image (TRD-038). Test zoom, flash, a long sleep and how sound sounds. Then move to 5.2 ([plan](exec-plans/active/sailfish-5.2-update.md)).
3. **Kali.** Cold boot: the failing services, sleep and the camera service.
4. **iOS.** Runs beside Android at about 70 s to the Home Screen, drawn by the graphics chip (2026-12-29). The Kaos card is installed: Start, Connect, full-screen picture, sound, vibration and the AI key work. Next: test the side-button wake. Open: swiping isn't smooth yet, and one early start stalled ([plan](exec-plans/active/ios-beside-android.md)).
5. **Debian.** Cold boot isn't possible yet: Debian 12 is too old for our `phoc`. Plan: move to Debian 13, then add Phosh for cold boots and keep GNOME beside Android ([plan](exec-plans/active/debian-direct-start.md)).
6. **Arch Linux**, the next new system ([plan](exec-plans/active/arch-linux.md)). A test copy, `arch` (called `arch-bare` until 2027-01-01), starts Plasma Mobile beside Android on its own, in about 12 seconds (2027-01-01), only from Arch's packages plus our Mesa build and `kaos-plasma-session`. Confirmed on the screen: touch, swipe gestures, terminal, sound. About 30 pictures a second while swiping, about 50 with the graphics chip at 520 MHz or more (not switched on). Connect in the app needs Arch's `seatd` until the next app build. Once, the kernel could no longer create network namespaces until the phone restarted; cause unknown (see the plan). Not done: an image for the app, starting without Android.

## Waiting on a build

| Change | State | As of |
|---|---|---|
| `PhoshApp` backups redone: new Backups page, a question before anything starts, Cancel, a system can't start while it is backed up or restored and can't be backed up while it runs, and leftover sockets no longer make a backup fail | In the installed app, except the plain + icon; not in a ROM build. A Debian backup (1.3 GB, under 4 minutes) holds as many files as Debian itself. Not tested: restoring, and Kali, whose backup failed before the fix | 2027-01-01 |
| `kaos-service`: asking for the status no longer deletes the record of a system that is just starting. It then showed as not running, so a backup or a second system was no longer blocked | Pushed to the phone's `/system`, not in a ROM build. Debian started correctly 4 of 4 times under constant status checks | 2027-01-01 |
| Microphone beside Android in Debian, Kali and Arch: `kaos-service` adds a second PipeWire pipe, read from `kaos-audio-bridge` | Pushed to the phone's `/system`, not in a ROM build. Each system recorded 5 seconds of real sound, and Android closed the microphone afterwards. Only loudness was measured | 2027-01-01 |
| Microphone in iOS beside Android: `kaos-ios` makes iDroid's two microphone pipes, `kaos-ios-bridge` fills them from `kaos-audio-bridge` while iOS listens | Pushed to the phone's `/system`, not in a ROM build. Works: a Voice Memos recording sounded clear to the user, and Android closed the microphone afterwards. Left off without Android's Java side | 2027-01-01 |
| Sharing Android's files with a system beside Android: `kaos-files`, `kaos-service`, `PhoshApp`. Off by default; each Linux system has a switch in the app, `share_sdcard=true` in `distros.conf`. The system can also change and delete the files; other apps' private data stays hidden, and Android's apps are told about changes. They appear in `/run/media/defaultuser/Android`, in `/media/phablet/Android` on Ubuntu Touch, and in `~/android_storage` on SailfishOS, where its Gallery looks. Wiping SailfishOS's home folder from inside would delete Android's files too | `kaos-files` and `kaos-service` pushed to the phone's `/system`, not in a ROM build. Saving, reading and deleting tested in Kali, SailfishOS, Ubuntu Touch and Debian; the user saw the photos in SailfishOS's Gallery. The switch is in the installed app but not tried: sharing was turned on in `distros.conf`. iOS not tested | 2026-12-31 |
| Another copy of Kali or Debian from the app: `PhoshApp`, `distros-lib.sh`. A copy is `kali-2`, `kali-3`, `debian-2` and so on, with a name the user picks, and uses the profile of the system it was made from. Needs both files: with the old `distros-lib.sh` a copy gets the generic profile. Not for SailfishOS, Ubuntu Touch (their add-on layer) or iOS | Installed on the phone 2026-12-31. No copy has been installed yet | 2026-12-31 |
| Rename a system in the app (not iOS): `PhoshApp`. Changes only `name=` in `distros.conf`, which the app and the ROM selector show; scripts and starting use the ID and folder. The app now rereads the file before each change, so screens don't undo each other's | Installed on the phone 2026-12-31, not tried there | 2026-12-31 |
| ROM selector drawn like the app's switcher: a coloured card with logo per system, and tapping as well as the volume and power keys (`multirom/system_menu.c`, `multirom/menu_logos/`). Starting works as before: Android after 10 s. Logos go to `/system/etc/multirom/logos`; without them the cards show no logo | Installed on the phone 2026-12-31; choosing Android by tap works. Choosing another system and the keys are not tested there | 2026-12-31 |
| The ROM selector and the boot animation share a transition: after choosing Android the systems gather into a turquoise glow (1.2 s), and the boot animation opens from the same glow: KAOS is written over it, then the systems come out from behind it, the reverse of the selector. A Linux system shows its logo and "Starting ...". The screen was dark for 6.3 s in between; sharing the labelling of `/sys` between processor cores (`parallel_restorecon` in `ueventd.rc`) made it 4.5 s. `multirom/screen_hold.c` keeps the glow on for most of the rest. Place, colour and size of the glow must stay equal in `multirom/system_menu.c` and `art/kaos-boot-logo/scripts/render.py` | Selector, animation and the `ueventd.rc` change are on the phone; the labels of 82,714 files stayed the same. `screen_hold.c` is source only, tested on the PC. The next ROM build takes the new animation | 2026-12-31 |
| No flash of the app's list when opening a system, pressing the AI key or going back from the switcher: the loading screen waits until `kaos-display-bridge` says the first picture is drawn, and a system's picture stays until the switcher is there. Install the app and the bridge together, an older app drops the link at the new message | On the phone and confirmed by the user with Kali, not in a ROM build | 2027-01-01 |
| The Android robot on Android's card in the start menu and the AI key's switcher, the same one as in the boot animation; the card had no logo before | On the phone since 2027-01-01, not in a ROM build | 2027-01-01 |
| New app icon (the boot animation's ring and K), and Arch's name, logo and colour in the app and the start menu. App version is now 2, because home screens keep an old icon until the version changes | On the phone and confirmed on the screen, not in a ROM build. Don't choose Arch in the start menu yet: it has no direct start | 2027-01-01 |
| Boot animation with our own KAOS letters instead of a personal-use font, and without the ring flicker (10 of 240 pictures had no ring) | On the phone since 2027-01-01, not in a ROM build. Shows seven systems, Arch included, though Arch can't be installed from the app yet | 2027-01-01 |
| `PhoshApp`: a system set to replace Android says "Restart into" instead of "Open" | In the installed app, not yet looked at | 2026-12-31 |
| `PhoshApp`: "restart into" asks Android's power service instead of the root shell, whose label may not restart the phone, so the button did nothing. The permission list `privapp-permissions-kaos.xml` must be installed with it, or Android may not start | App and permission list installed on the phone, not in a ROM build. The same request sent with `svc power reboot hybridos,sailfish` started SailfishOS | 2026-12-31 |
| `build-rootfs.sh`: Debian 13; repairs an ARM emulator that fails in containers and names the image's platform; on an ARM machine it skips the emulator | The Kali build of 2026-12-31 ran with the first repairs. Debian 13 and ARM machines: not tried | 2026-12-31 |
| Ubuntu Touch cold boot: `scripts/ubuntu-touch/direct/` | In a test copy on the phone. Not in the app or a published image | 2026-12-31 |
| Settings every system needs live once, in `hybris/droid-configs/sparse`, listed in `hybris/droid-configs/shared-files`; `build-rootfs.sh` and `ubuntu-touch/direct/` read the list. Kali and Debian gain the Bluetooth firmware mount, `ApiLevel = 35` and the SIM slots | Ubuntu Touch's test copy started with them. Kali and Debian: dry run only, needs an image build | 2026-12-31 |
| Kali cold-boot fixes in `build-rootfs.sh`, `kaos-droid-hal-init.sh` and `kaos-droid-hal-prepare.sh` (see [gaps](#kali-cold-boot-gaps)) | In Kali on the phone and working, except `kaos-procfs.conf`, which is not tested. Not in a published image | 2026-12-30 |
| Kernel `fs/utimes.c`: `utimensat()` accepts `AT_EMPTY_PATH`, for Kali's cold boot | Flashed 2026-12-30. `kaos/scripts/kaos-utimes-test.c` passes and Kali's udev errors went from 592 to 0 | 2026-12-30 |
| Kernel `lib/kobject_uevent.c`: uevent files accept a UUID after the action, as kernels since 4.13 do | Flashed 2026-12-30. `kaos/scripts/kaos-uevent-test.c` passes, Android works, and Kali's 90 s wait is gone | 2026-12-30 |
| Recovery clean-up: the old NetHunter and Kaos Tools menus and the built-in debugging key are gone; the reset page says that all installed systems are deleted too; "Start Android next time" skips the start menu once (`init.kaos.rc` turns it back on) | Flashed 2026-12-30 and tested by the user: screen, buttons, warning and the skip work. The first pick of "Start Android next time" changed nothing and the second worked; cause unknown. A real factory reset is not tested. USB debugging can't be used in recovery, because it has no way to approve a computer | 2026-12-30 |
| `system/core`: recovery has its `ueventd` link again. It was lost in June (`e679821ea`), and recovery starts `ueventd` first, so every recovery built since then lacked it | In the flashed recovery; other builds need it too | 2026-12-30 |
| `reboot hybridos,<system>` as a full restart, and `reboot deep` removed: `android_init`, `trampoline`, `init.kaos.rc` | Pushed to the phone's `/system`, not in a ROM build. See the ROM selector row under [Platform](#platform) | 2026-12-30 |
| iOS lives in `/data/.stowaway/ios`, beside the other systems: `kaos-ios`, `kaos-ios-install`, `PhoshApp`. It was in the test folder `/data/local/tmp/idroid`. The new folder is not encrypted | Pushed to the phone's `/system`, not in a ROM build. The installed iOS was copied over, every file compared, and it starts and runs from there. A new install into this folder is not tested | 2026-12-30 |
| `PhoshApp`: the file name shown while unpacking stays on one line, so the screen no longer jumps | In the app installed on 2026-12-30; not yet seen in a real install | 2026-12-30 |
| `kaos-rootd` replaces the port 30000 root bridge, which gave root to any app with internet access. It lets in only the Kaos app, `adb` and Android's root programs ([design](design-docs/root-bridge-design.md)). `PhoshApp`, `kaos`, `kaos-starter` and the start scripts use it. `kaos` no longer hangs after a command | Built and pushed to the phone's `/system`, not in a ROM build; app and service must be installed together. It starts at boot and port 30000 is closed. Other apps, a distro's root and a website-style request are refused. The app's Start, Connect, Back, terminal, console and Stop work with Kali. Not tested: installing or deleting a distro. Found: closing the terminal leaves its root shell in the distro until Stop, and Kali's clock shows UTC | 2026-12-29 |
| `init.kaos.rc`: a new phone gets its `distros.conf`, and auto-start works. Both lines failed at every boot because they had no `seclabel`; the first also used single quotes, which init doesn't understand. `kaos-starter auto-boot` now starts only the first distro with `auto_boot=true`, not the last active one | Pushed to the phone's `/system`, not in a ROM build. Both tested at a real boot: Kali started by itself, and a missing test list was created while the real one stayed as it was | 2026-12-29 |
| `scripts/package-beside.sh`: packs the beside-Android files of SailfishOS and Ubuntu Touch (1.2 MB each), so a phone needs no Kali. On the phone they give the same layers as `deploy.sh`, byte for byte | Not uploaded. `distros.json` needs entries with `beside_url` and `beside_sha256` | 2026-12-29 |
| `PhoshApp`: installs those files with the system, clears the old beside-Android changes on reinstall and removal, and takes Ubuntu Touch from the 24.04-1.x stable channel (was 20.04) | Source only, needs an app build. Type check and download tests pass; no full install tried | 2026-12-29 |
| `PhoshApp`: installs Ubuntu Touch from its own list, with a new `plain` type that leaves the image unchanged | Tested on the phone 2026-12-29: delete, install (4 minutes with the download), first start, touch, internet, Back and Stop. Every file matches the published image. The first-time setup wasn't finished, and a phone that never had Ubuntu Touch is untested. Reinstalled with a newer build: the old Ubuntu entry is gone, the official logo shows, and extraction shows live progress. Built and pushed to the phone's `/system`, not in a ROM build. The interface faults found are fixed in the next row | 2026-12-29 |
| `PhoshApp` redesign, "several phones in one": Home with a round Add button (hidden when every system is installed) and a gear for Settings (tested on the phone 2026-12-29; the button coming back is only unit-tested); a coloured card per system with the last screen of the running one; what works on this phone before installing; a password step for Kali and Debian; a "ready" notification; a page per system; storage per system; a failure message with Restart and the log. Backups are kept in `Kaos/backups` | Installed on the phone 2026-12-29, not in a ROM build. Tested: Home, Add, Settings, system pages, logs, opening, switching and stopping with Ubuntu Touch and Kali. Not tested: installing, the password step, backups, deleting, the failure message, the empty Home. Last screens work since the 18:13 build. Kali, Debian, SailfishOS and iOS are listed as not installable, because their images aren't published | 2026-12-29 |
| AI key switcher: over a system the key opens a list to go to Android or another system; over Android `PhoneWindowManager` opens the same list instead of the assistant, while a system is installed and the setting is on. Holding the key starts the assistant chosen in Android, in both places | Over a system: installed and tested 2026-12-29 (press, Back, switching, and hold, which opens Kaos agent), with key events sent from the PC. Over Android: source only, needs a ROM build | 2026-12-29 |
| Signed list of systems: the app takes a newer `systems.json` from the package server if it is signed with the key it was built with (`scripts/systems-list.sh`) | In the installed app since 2026-12-29. Signing and refusing a changed list tested on the PC. Version 4 is published (2026-12-30): all five systems can be installed, and each was installed from the app on the phone. Version 2, which added Debian, was published first; the phone fetched and accepted it by itself, without an app build | 2026-12-29 |
| `PhoshApp`: a failed install removes everything it unpacked and keeps only the download, so the next try can use it; an unfinished download is deleted when the app opens after a day | In the installed app since 2026-12-29. The delete commands were tested on the phone with made-up folders; no install was made to fail | 2026-12-29 |
| Logs: only what helps find a fault is kept. The app's debug log (10 MB, with every touch) is gone and its old file is deleted; the start log is trimmed to its newest part; each system's own log is limited to 30 MB, two weeks and no debug lines (Debian's had reached 946 MB). The app shows a system's last start, or only the problems of all systems | Installed and tested 2026-12-29: the start log was trimmed, Kali's own log went from 221 to 35 MB and Ubuntu Touch's from 49 to 34 MB; the others follow at their next start. The ROM selector's part is installed, but its menu has not been opened since | 2026-12-29 |
| `PhoshApp` backups: include what was changed beside Android (it was left out), refuse a running system, and check the whole backup before a restore deletes anything | In the installed app since 2026-12-29. The commands were tested on the phone with a small made-up system, not with a real one | 2026-12-29 |
| `PhoshApp`: saving `distros.conf` keeps keys the app doesn't use (`gfx` was dropped), never overwrites it when it couldn't be read, installs only with a matching SHA-256, and refuses to replace or delete a running distro | Source only, needs an app build. Type check, unit test and a round trip of the phone's `distros.conf` pass | 2026-12-29 |
| `kaos.mk`: `debian.sh` profile added, it was missing from every ROM build; `kali.sh` now defaults to `hwcomposer`, with Mesa as fallback | Source only, needs a ROM build | 2026-12-29 |
| `build-rootfs.sh`: images have no WiFi networks or SSH host keys, each phone makes its own keys; the build stops if private files remain; the previous image is kept under its date. `--with-wifi` adds the networks from the untracked `wifi.local.conf` and names the image `-private` | Debian and Kali images built 2026-12-29 and checked: no private data. Debian's is published and was installed from the app. No image built before this may be published | 2026-12-29 |
| `build-phoc-chroot.sh`: phoc fixed at the commit the working Kali uses | Source only, needs a rootfs build | 2026-12-29 |
| `PhoshApp`: Connect recognises Ubuntu Touch | Built and pushed to the phone's `/system`, not in a ROM build. Start, Connect and Stop tested with Ubuntu Touch; Start and Connect with SailfishOS | 2026-12-29 |
| Kernel: `MAP_FIXED_NOREPLACE`, `MADV_WIPEONFORK` and `pidfd_getfd()`, which [iDroid](https://github.com/tiann/iDroid) uses | Flashed 2026-12-29. The 20 checks for these in `scripts/kaos-process-test.c` pass; the old kernel failed 13 | 2026-12-29 |
| Kernel: `MADV_FREE` refuses shared memory without swap too; iDroid relies on it. The other failures in its 134 on-phone tests don't affect iOS | Flashed 2026-12-29 (build 75). All 23 checks of `scripts/kaos-process-test.c` pass, and so does iDroid's memory test | 2026-12-29 |
| Kernel: ext4 hole punching (`FALLOC_FL_PUNCH_HOLE`), which Google switched off for CVE-2015-8839, is back behind `/sys/fs/ext4/<disk>/punch_hole`, off by default | Flashed 2026-12-29 (build 75). `scripts/kaos-punch-hole-test.c` passes on a disk image and `e2fsck` finds no damage. Not tested on encrypted files; still off for `/data` (`sda22`) | 2026-12-29 |
| Kernel: `clone(CLONE_PIDFD)` accepts any value in the pidfd slot, as mainline does | Flashed 2026-12-29 and tested. Ubuntu Touch still loads the workaround in `kaos-fixes.so`, which can now be tried without | 2026-12-29 |
| `PhoshApp`, `kaos-display-bridge`: the AI key closes the picture after the phone was locked and woken | Installed and tested 2026-12-29: normal press, after a lock, and after three quick locks | 2026-12-29 |
| iOS sound and vibration: `kaos-ios`, `kaos-ios-bridge` | Pushed to the phone's `/system` 2026-12-29, not in a ROM build. Sound works by ear and taps by touch, in the user's test | 2026-12-29 |
| iOS card: `kaos-ios`, `kaos-ios-bridge`, `kaos-service`, `distros-lib.sh`, `kaos-display-bridge` (scales any picture to the screen), `PhoshApp` | Installed 2026-12-29. Start, Stop, Connect and the details page work, with the real battery level and Android's time zone. If iOS ends by itself the picture closes and the AI key goes back to Android | 2026-12-29 |
| Installing and deleting iOS from the app: `kaos-ios-install`, `kaos-ios`, `kaos.mk`, `PhoshApp` | Installed 2026-12-29. A real delete, download (10.8 GB), unpack and first start worked from the app, without a PC. Needs 36 GB free while installing. Speed and time left during the download are in the app installed on 2026-12-30, not yet seen in a real download. Apple's terms allow iOS only on Apple devices, and the app says so before it downloads. The Add screen also checks memory (iOS: 8 GB), storage and whether the ROM has the script a system needs (`Fit.java`; `min_memory_gb`, `needs_script` in `distros.json`) |
| Kaos version: `ro.kaos.version` (2026.12.1) and `ro.kaos.build`, set in `kaos.mk`; `ro.kaos.device` moved to `/system` too. Shown in the app's Settings; a system can ask for one with `min_kaos` | Written 2026-12-29. Needs a full ROM build; until then the app says "Older than 2026.12.1". Raise `KAOS_VERSION` for every ROM given to others |
| Ubuntu Touch beside Android: `kaos-service`, `distros-lib.sh`, distro profile | Pushed to the phone's `/system`, not in a ROM build. The layer is installed by `scripts/ubuntu-touch/deploy.sh`, which no ROM build runs | 2026-12-29 |
| `kaos-hwc2.c`: keeps frame buffers mapped instead of mapping each frame | In the phone's SailfishOS and Ubuntu Touch layers | 2026-12-29 |
| `kaos-service`: process ID limit locked at 65535 for every distro | Pushed to the phone's `/system`, not in a ROM build. Checked with Kali and SailfishOS | 2026-12-28 |
| SailfishOS beside Android: `kaos-service`, `kaos-audio-bridge`, distro profile, `PhoshApp` (which also hides the picture when you press Back, for every distro) | Built and pushed to the phone's `/system`, not in a ROM build. The layer is installed by `scripts/sailfish/deploy.sh`, which no ROM build runs | 2026-12-28 |
| Kernel: mount propagation in `mount_setattr()` | Flashed 2026-12-29. `kaos-mount-api-test.c` passes | 2026-12-29 |
| `kaos-ui-capture`: wake on touch, no hang when the screen turns off mid-copy | On the phone's Kali, not in any rootfs image | 2026-12-28 |
| `build-rootfs.sh`: fill `defaultuser`'s empty `.profile` and missing `.bashrc` | In the Debian and Kali images of 2026-12-29. The phone's Kali was fixed by hand | 2026-12-28 |
| `kaos-service`: libhybris graphics; `kaos-display-bridge`: wake Phosh when shown | Pushed to the phone's `/system`, not in a ROM build | 2026-12-28 |
| `kaos-service`: Vulkan driver file copied to `/usr/local/share/kaos`, so sandboxed browsers can see it; status ignores reused PIDs | Pushed to the phone's `/system`, not in a ROM build | 2026-12-28 |
| `PhoshApp`: Connect checks for a working capture program, one running-distro check for all cards, Stop & Switch stops the old distro, setup never adds `elogind` to systemd distros | Built and pushed to the phone's `/system`, not in a ROM build. The Boot button after a deployment is untested | 2026-12-28 |
| Mesa: zink closes the buffer handle when the kernel has no `DMA_BUF_IOCTL_EXPORT_SYNC_FILE` | Installed in the phone's Debian (and in Ubuntu until its removal), where it stopped the leak of one handle per frame. Not in any rootfs image | 2026-12-28 |
| `PhoshApp`: `droid_dm_setup.sh` synced with `kaos.init` | Source only, needs an app build. Used when setting up Droidian and cold-boot Ubuntu Touch; not tested there | 2026-12-28 |
| `kaos-service`: files it writes into a system can be read by that system's own user. `kaos-rootd` starts it with umask 077, so after a fresh install GNOME couldn't read its headless setting and crashed every 9 seconds | Pushed to the phone's `/system`, not in a ROM build. Fixed the Debian installed from the app; a fresh Kali install not tested | 2026-12-29 |
| `kaos-service`: sound for systems with PipeWire (Debian, Kali). A PipeWire speaker named Android writes to `kaos-audio-bridge`. It runs on PipeWire's own clock, because GNOME's picture stream stopped it | Pushed to the phone's `/system`, not in a ROM build. Works in Debian, also after a restart; Kali not tested | 2026-12-30 |
| `kaos-service`: Debian's top bar has no screen sharing button (GNOME mode `kaos`), because its X cut off the picture for 2 to 3 seconds. Sharing the screen from an app inside Debian shows no button either | Pushed to the phone's `/system`, not in a ROM build. Tested with Debian | 2026-12-30 |
| `kaos-service`: Debian and Kali get Android's time zone at every start (they used UTC). A zone chosen inside them is replaced | Pushed to the phone's `/system`, not in a ROM build. Works at a real start of Debian and Kali | 2026-12-29 |
| SailfishOS `beside-setup`: takes Android's time zone at every start beside Android (a new install used Helsinki). A zone chosen inside it is replaced; its other clock settings stay | In `kaos-beside-sailfish.tar.gz` and on the phone. Works at a first start, a restart and an install from the app | 2026-12-30 |
| `kaos-service`: stops leftover helpers before each start, and only if the PID still belongs to that helper. A system restarted from the inside and opened again within 5 seconds kept the old touch helper, so touch did nothing | Pushed to the phone's `/system`, not in a ROM build. Tested with a quick restart of Debian; SailfishOS and Ubuntu Touch, which have more helpers, not retested | 2026-12-29 |
| `kaos-service`: headless GNOME session, its driver settings, 2x scale and keyboard defaults | Pushed to the phone's `/system`, not in a ROM build. Ubuntu and Kali still start and show their screens with it; cold boot not tested | 2026-12-28 |
| `build-rootfs.sh`: Debian gets glvnd Mesa and the GNOME capture program | In the Debian image of 2026-12-29, which draws on the GPU after an install from the app | 2026-12-28 |
| `kaos-service`: GNOME branch, DNS fix, DRM udev entries | Pushed to the phone's `/system`, not in a ROM build | 2026-11-06 |
| `distro-profiles/debian.sh` | Pushed to the phone's `/system`, not in a ROM build | 2026-11-06 |

## Platform

| Area | State |
|---|---|
| Base | LineageOS 22.2 (Android 15), kernel 4.9.337 |
| SELinux | `getenforce` on the running phone says Enforcing (2026-12-29), although `system/core/init/selinux.cpp` and the boot arguments ask for permissive; not looked into yet ([notes](references/SELINUX_NOTES.md)) |
| LibHybris | All 6 layers are built and packaged by `kaos/kaos.mk`. The SailfishOS camera uses `external/droidmedia` instead (TRD-038) |
| systemd on 4.9 | Works as namespace PID 1 since the kernel fixes of [2026-09-18](handoffs/SESSION_HANDOFF_2026-09-18.md) |
| ROM selector | Works on the phone (2026-12-29): Android is first and starts after 10 s, a volume key stops the countdown, Restart phone restarts. `reboot deep` was removed on 2026-12-30 because every choice in it failed. `reboot hybridos,<system>` is now a full restart that goes straight into the system once; tested with Sailfish on 2026-12-30, other systems not yet. Without internet, Sailfish started this way shows the year 2013 (the phone's hardware clock can't be set) |
| Bluetooth | Works again since the 2026-12-29 kernel: stays on, searches and receives nearby devices, no crashes. Pairing not tested. It had crashed on every boot since about 2026-09-27: `TIOCGPTPEER`, added for systemd in `c2f556fc4904`, has the same number (`0x5441`) as Qualcomm's `TIOCPMGET`, so the serial port's clock was never switched on. Only ptys take `TIOCGPTPEER` now |
| `kaos-chroot-install` | Not trusted for restores; use the [manual method](handoffs/SESSION_HANDOFF_2026-11-06.md) |
