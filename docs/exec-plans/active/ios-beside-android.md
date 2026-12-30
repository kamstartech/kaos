# Plan: iOS beside Android

**Status:** gates 1 to 3 passed and gate 4 partly passed on 2026-12-29. Gate 5's card is installed: Start, Stop, Connect and the AI key pass.
**Target:** iOS 27.2.1 as a card in the Kaos app, run by [iDroid](https://github.com/tiann/iDroid)'s engine (`ikernel`).

## Finding

It looks possible, and nothing needs a Mac: iDroid's released app already contains the parts that only a Mac can build. The first start can draw with the processor alone, so the graphics chip can wait. Memory is tight, and a few iOS libraries hold processor instructions this phone lacks. Both are tested before any Kaos code is written.

Facts below are from iDroid's source at `cbbd031`, release v0.13.0, and checks on the phone.

## How it fits Kaos

| | Linux distros | iOS |
|---|---|---|
| Kernel | Ours, used directly | `ikernel` answers iOS's system calls, on top of ours |
| First process | systemd | `launchd` |
| Isolation | Namespaces and an overlay | None needed: every iOS process runs under `ikernel` with its own root folder |
| Files | `/data/.stowaway/<distro>/` | Same place, but iOS writes to its own `private/var` |
| Screen, touch, sound | Our bridges | iDroid's sockets, translated to our bridges |

It is not a chroot, so `kaos-service` needs a separate start and stop path for it.

## Downloads

Both were downloaded to the phone on 2026-12-29, and their checksums match.

| What | From | Size |
|---|---|---|
| `iPhone14,7_27.2.1_24B156_Restore.ipsw` (iPhone 14), four files out of it | `updates.cdn-apple.com` | 10.8 GB of the 11.4 GB file |
| `iDroid-v0.13.0.apk` | iDroid's GitHub releases | 52 MB |

The four files are the system (8.39 GB), the shared libraries (2.42 GB), the app image (9 MB) and the device tree (52 KB). Apple's server allows downloading parts of a file, so the rest can be skipped.

**Space.** Unpacked, iOS takes about 21 GB before its first start; iDroid's guide says about 28 GB. With the download still there the peak is about 32 GB, before what the first start adds. iDroid asks for 50 GB and the phone has 60 GB free. The PC had only 18 GB free, so download and unpack on the phone.

The two large files are encrypted. `fwprep` fetches their keys from an Apple address named in the files, so unpacking needs internet.

**Rules.** The files are Apple's, under Apple's license. Never put them on our package server or in a repo; each phone downloads its own.

## What comes from the released app

The app itself refuses kernels older than 4.19 by version number, so it will not run here. The parts inside it can still be used; that check is not in `ikernel`.

| Part | Needed for the first start? |
|---|---|
| `libikernel.so` (engine), `libfwprep.so` (unpacks and prepares the files) | Yes |
| Speaker driver, DNS helper, app installer | No. iDroid's own scripts carry on without them: no sound, no DNS for some apps, no app installs |
| `libgpuhost.so`, Metal bundle, Turnip | Only for the graphics chip |

Use the set from one release together. Our own `ikernel` build is for debugging.

## Risks

1. **Missing processor instructions.** The Snapdragon 845 lacks several groups that iOS's shared libraries contain. `ikernel` tells iOS so, but does not imitate these if iOS uses them anyway; that program would crash with `SIGILL`. They sit in a few libraries ([table](#instruction-count)), none of which looks needed to draw the Home Screen. Programs outside the shared libraries were not scanned. `ikernel` does imitate pointer authentication, `fjcvtzs`, SHA-3 and SHA-512.
2. **Memory.** iDroid asks for 6 GB in total and recommends 8. The phone has 7.6 GB, with about 3 GB free and no swap active. zram is in the kernel, so compressed swap can be turned on for iOS. Run no distro beside it.
3. **Graphics chip.** Qualcomm's driver here is too old (Vulkan 1.1). iDroid's Turnip covers Adreno 6xx and has fixes for limits seen on the 619, 640 and 650. The 630 is not mentioned. In our favour: Debian already draws through Turnip on this phone and kernel.
4. **Kernel.** iDroid supports 4.19 and later. We added what its app checks for and what its tests need; 132 of its 134 on-phone tests pass. A real start may find more.
5. **Upstream moves fast.** Pin v0.13.0 until the card works.

## Gates

Each gate can end the project. Stop and report if one fails.

- [x] **1. Kernel.** Build 75 is flashed and tested.
- [x] **2. Get iOS onto the phone.** Download both items, unpack into `/data/local/tmp/idroid` with `fwprep install`, and count `sdot`/`udot` in the shared libraries with `fw/isa_census.py`.
  *Pass:* unpacking ends without errors. It took 7 minutes. Its last step ran iOS's own `newfs_apfs` under `ikernel`, which formatted the disk correctly.
- [x] **3. First picture.** Start `ikernel --root root /sbin/launchd` as adb's `shell` user, with no graphics chip. Look at the screen from the PC with `tools/panel.py`.
  *Pass:* the Home Screen appears and answers a tap. Slow is fine. If programs crash with `SIGILL`, find the instruction before going on.
  - Done 2026-12-29: the Home Screen appeared about 5 minutes after the first start. Settings, scrolling, going home and Safari's start page work.
  - Settings and Calendar were each closed once by iOS's own time limit (15 s and 10 s) while the first start had the load at about 30. Settings opened on the second try.
  - Lowest memory left for Android was 613 MB, with up to 181 iOS processes. Battery reached 44 °C.
  - No crash from a missing processor instruction seen. Web pages were not tried, and Weather had no data.

- [ ] **4. Graphics chip.** Start `gpu-host` with Turnip.
  *Pass:* the Home Screen draws correctly and scrolling is usable. If this fails, decide whether a slow iOS is worth a card.
  - 2026-12-29, partly passed: iDroid's Turnip accepts the Adreno 630 (Qualcomm's driver is refused, Vulkan 1.1.128). The Home Screen appeared after about 6 minutes, with no graphics faults in the kernel log.
  - Specks on icons, fixed 2026-12-29: start `gpu-host` with `--env TU_DEBUG=sysmem`. Turnip's tiled drawing (GMEM) on the Adreno 630 skipped small blocks, so the wallpaper showed through. 0 speck pixels in 8 pictures over 2 starts, against 187 to 572 in most starts without it. Swiping is no slower (about 30 command buffers a second, 27 before).
  - Ruled out for the specks: shared surfaces, UBWC (`noubwc`), LRZ (`nolrz`), and missing IO-coherent mappings. `--no-pool` only made them rarer.
  - Memory was the bottleneck: with no swap the phone re-read about 6 GB of dropped file pages in 20 s, the load passed 45 and Android had 405 MB left.
  - Fixed for the test with `am kill-all` (free memory 2.4 to 5.3 GB) and 4 GB of zram (1.1 GB stored in 0.3 GB). Home Screen in about 70 s instead of 6 minutes, with wallpaper; Settings within 3 s, Safari within 5 s; at least 1.7 GB left. Neither setting survives a restart, so Start does both. Stop leaves zram on: turning it off ran at about 1 MB a second.
  - Slow because of the graphics chip: at 1170x2532 it needs about 23 ms a step at its top speed (710 MHz), and 16 ms is the limit for 60 a second. `--phone-display 780x1688@2` keeps the layout with 44% of the pixels: 12.7 ms a step, 33 steps a second and 42% load over 51 Home Screen swipes, against 24 a second at full size in the user's own use. Default since 2026-12-29; `KAOS_IOS_DISPLAY` and `KAOS_IOS_REFRESH` override it. Heavy use took the battery to 47 °C.
  - Swiping at 780x1688, measured on the screen's own layer (2026-12-29). The graphics chip rests at 257 MHz and speeds up too late, so Start sets its lowest speed to 520 MHz (`KAOS_IOS_GPU_MIN`) and Stop puts it back. Home Screen, 3 runs each: 30.0 pictures a second against 26.4; app switcher: 23 against 19. No clear heat difference (chip 51.3 against 50.5 °C).
  - Still open: the start before this one was faster at both speeds (40 against 32, same drawing work), so something besides the graphics chip limits it too. The App Library is much heavier: 24 passes a step against 7, 18 ms.
  - When comparing swipes, check the passes per step: a lost swipe moves the test to another page.
  - Battery: without `--battery-socket` iOS shows an empty battery. `kaos-ios-bridge` now sends the phone's level, charger, temperature and current.
  - Clock: iOS starts in UTC. Start now points `/private/var/db/timezone/localtime` at Android's zone; a change of zone needs a restart of iOS.
  - iOS shut itself down in the normal way (`reboot(0x8)`) at 10:39 on 2026-12-29, about 8 minutes after a start. Cause unknown: Shut Down chosen in iOS, or the empty battery reading.
  - Swiping between pages: backboardd sent 21 to 35 command buffers a second, some taking the graphics chip over 50 ms. Not smooth yet, and only measured, not seen on the phone.
  - Internet, fixed 2026-12-29. iDroid's app normally does two steps that a start without it skips:
    1. Copy `assets/daemons/*` to `root/usr/libexec/` (mode 755), then run `fwprep job -root root`, which adds `dev.idroid.daemon` to launchd. It answers iOS's name lookups.
    2. Write `network-v4` (16 bytes per address: address, mask, gateway, flags; big-endian; flags = Android interface index << 8, plus 0x27 for unmetered Wi-Fi) and `network-dns` (one server per line) beside `root/`. Without `network-v4`, `en0` has no address.
  - Bing, apple.com and the App Store's first page load. Web pages did not hit a missing processor instruction. A Safari tab restored from an offline run stayed stuck; a new tab worked.
  - Gate 5 must rewrite both network files whenever Android's connection changes; the test script only writes them once.
  - Open: the Weather widget still says "Weather Unavailable".
  - iOS's device-pairing service listens on port 62078 on every interface. Blocked with an `iptables`/`ip6tables` INPUT rule for everything but `lo`; checked from the PC over IPv4. The rule is lost on restart, so gate 5 must add it before each start.
  - Open: one start out of about ten stalled at the Apple logo with nothing crashed; the next start was fine.

- [ ] **5. Kaos card.** Write the translator, the `kaos-service` path and the card.
  *Pass:* Start, Connect and Stop work from the app, ten start/stop cycles leave nothing behind, and Android's processes keep their IDs.
  - Written 2026-12-29: `scripts/kaos-ios` (start, stop, status), `scripts/kaos-ios-bridge.c` (translator) and the card in `phosh-app`. `kaos-service --distro ios` hands over to `kaos-ios`.
  - Tested on the phone from a temporary folder, without the app: 9 starts through the root bridge. 8 were stopped with `kaos-service` in 3 to 4 s each, and one ended by itself and was cleaned up. No processes, sockets, rules or wake locks were left, and Android's processes kept their IDs.
  - A swipe through the translator turned the Home Screen page. Waking the screen with the side button is only tested against a stand-in on the PC.
  - Not tested yet: anything in the app, and scaling to the phone's screen in `kaos-display-bridge`.
  - Never use toybox `pkill -f` for this: it also killed an unrelated shell. `kaos-ios` finds processes by the file they run from.
  - The root bridge ignores `SIGCHLD`, and what it starts inherits that. `launchd` then aborts with "failed to reap boot-task (fsck)", so `kaos-ios-bridge --run` resets signals first.
  - iOS is not in `distros.conf`, because the ROM selector reads that file and would offer to boot it.
  - Installing from the app, written 2026-12-29 and run with the real files the same day: `scripts/kaos-ios-install` does the steps of gate 2 on the phone and removes the download afterwards. `kaos-service --distro ios` got `install`, `remove` and `tidy`. The app shows Apple's terms first.
  - Tested on the phone with made-up files from a PC: too little space, stopping and continuing, a damaged piece, a failed unpack, two installs at once, and deleting. `fwprep` was a stand-in.
  - Real run on the phone: deleting took about 2 minutes, the download 67 minutes at about 2.5 MB/s, checking 1 minute, unpacking 10 minutes. The Home Screen came 4 minutes after the first start, with no crashes or graphics faults. 33 GB free afterwards.
  - `df` as root counts about 6 GB that Android keeps for itself, so the script reads the free space with `stat -f`.
  - The addresses, byte positions and checksums are fixed in that script. A newer iOS or iDroid needs new ones, tested together.
- [ ] **6. Extras.** Brightness, notifications, app installs, microphone. Sound and vibration are done:
  - 2026-12-29, tested on the phone by ear and by touch. `kaos-ios` copies iDroid's driver (`app/assets/audio/iDroidAudio.driver`) into iOS at start, so older installs get it too.
  - Sound: `kaos-ios-bridge` reads `--audio-socket` (48 kHz stereo, 32-bit float), makes it 16-bit and writes it to `kaos-audio-bridge`. It keeps playing while Android is on the screen. iOS's volume and Android's media volume are separate.
  - Vibration: iOS sends the motor's waveform (48 kHz mono, 16-bit) to `haptic.sock` beside its root folder. Bursts of up to 50 ms become a 10, 15 or 20 ms tap by strength, longer ones a buzz, through `duration` and `activate` in `/sys/class/leds/vibrator`. Android's `vibrate_on` setting switches it off at the next start.

## Instruction count

Code in the 4766 shared libraries, counted on the phone on 2026-12-29:

| Library | Purpose | Missing instructions |
|---|---|---|
| `libBLAS`, `libSparseBLAS` | Maths on complex numbers | 19,623 `fcadd`/`fcmla` |
| `AV1SW.videoencoder` | Encoding AV1 video | 985 `sdot`/`udot`, 303 `i8mm` |
| `WebCore` | Web pages | 174 `sdot`/`udot` |
| `libBNNS` | Machine learning | 76 `fmlal`/`fmlsl` |
| `HybridDatabase`, `libusd_ms`, `ShazamKit` | Search data, 3D models, music recognition | 32 mixed |

A count does not show whether iOS checks for support before using them.

## The translator (gate 5)

`kaos-ios-bridge` joins iDroid's sockets to ours. It must run as the same user as `ikernel`, which refuses others.

| | iDroid side | Kaos side |
|---|---|---|
| Picture | `--panel-socket`: 16-byte `IDFB` header, then RGBA | `/dev/socket/kaos_ui.sock`: `KFR1` header and a shared-memory descriptor |
| Touch | `IDTC`, 20 bytes, position from 0 to 1 | Touch packets from `kaos-display-bridge` |
| Buttons, screen on/off | `IDKY`, `IDPW` | Existing wake handling |
| Sound | `--audio-socket`: `IDAU` header, then samples | `/dev/socket/kaos_audio_out`: 48 kHz stereo, 16-bit |

iOS draws at 1170x2532 and the phone is 1080x2340, almost the same shape, so scaling is enough. With the graphics chip on, iDroid can pass finished pictures as buffer handles (`idroid-display`), which avoids copying about 12 MB per picture. Start with the simple path.

**Storage.** `/data/.stowaway` is not encrypted, so neither is what is saved in iOS. All systems share this; encryption comes later.

**User and safety.** `ikernel` should not run as root: iOS apps would then be one bug away from full control of the phone. It runs as Android's `shell` user (2000) for now. An ID of its own would be safer; keep it below 10000, because Android's firewall blocks higher ones (see [Ubuntu Touch](ubuntu-touch-beside-android.md)). The screen link is a private socket file, because any app on the phone could use the TCP port to watch and control iOS.

## License

- iDroid is GPL-3.0. Kaos can start its programs and talk to them over sockets. Copying its code into `phosh-app` would mean sharing that app's source with anyone who gets the app.
- A changed version may not use iDroid's name or picture. Call the card "iOS", and say it is based on iDroid.

## Undo

iOS lives in `/data/.stowaway/ios` from 2026-12-30 (before that in `/data/local/tmp/idroid`, a test folder). Deleting that folder removes iOS completely. Its `firmware` folder (10.8 GB) is only needed to unpack again. Android, the distros and the boot image are not touched.
