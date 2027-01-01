# Plan: start iOS without Android's home screen

**Status:** the first test passed on 2026-12-31. Steps 1 and 2 worked on the phone the same day, from the start menu. Step 5: the phone joins by itself, before iOS's first picture. iOS had no internet because name lookups failed; since the fix it is online by itself after a restart (48 open connections).
**Target:** choose iOS in the ROM selector and get iOS full screen, with only Android's lower layer underneath. iOS beside Android stays as it is ([plan](ios-beside-android.md)).

## Finding

iOS runs when Android's Java side (`zygote`, `system_server` and all apps) is stopped. The kernel, hardware services, `surfaceflinger` and `adbd` stay. iOS without any Android is not planned: its graphics helper and our screen program need those parts.

Test on 2026-12-31: `stop zygote` on the running phone, `kaos-ios start`, about three minutes of use, then `start zygote`. It was not a cold start.

| | Result |
|---|---|
| Picture | Home Screen within about 60 s, drawn by the graphics chip |
| Touch, vibration | Work (the user's test). Sound and smoothness were not reported |
| Free memory before iOS starts | 6.6 GB, against 2.7 GB with Android |
| Free memory with iOS running | About 3.0 GB, steady. No matching figure with Android from that day |
| Internet | None. `wpa_supplicant` stops together with the Java side, so `wlan0` goes down |
| Back to Android | Its services answered after 5 s, without a phone restart |

First start from the menu, 2026-12-31: first picture 13 s after iOS was started, Home Screen seen 71 s after the phone began starting (menu included), 3.8 GB free, 105 Android services running, `adb` works.

`surfaceflinger` starts Android's boot animation when the Java side goes away, and the animation covers iOS until `stop bootanim`.

## Steps

Test each step before the next one.

1. **Start only the lower layer.** *Written.* The selector shows iOS when `/data/.stowaway/ios` is complete (`multirom_load_ios()`; it is not in `distros.conf`). The trampoline puts `KAOS_START=ios` in the environment of Android's init, `init.kaos.rc` turns that into the property `kaos.start` (through `runcon u:r:su:s0`; SELinux refuses it from the `toolbox` domain), and `init.rc` starts `zygote` only when it is `android`. The environment is gone at the next start, so a restart is always a normal one. `reboot hybridos,ios` works the same way (tried).
2. **Start iOS.** *Written.* The service `kaos-ios-direct` runs `kaos-ios direct`. The boot animation stays until iOS sends its first picture.
3. **A way back.** *Written.* The phone restarts if there is no picture in three minutes, if iOS ends, or if the power button is held for 3 seconds. It turns off at a battery temperature of 55 °C or a battery level of 1%.
4. **Power.** *Screen off works* (the user's test, 2026-12-31; auto-lock did not work: iOS's idle timer never ends in iDroid, even its lock screen stays lit. `kaos-ios-bridge` now presses the side button after the time set in iOS; sound counts as use. Seen working on the phone, 2026-12-31). iDroid sets iOS never to lock (`SBDontLockEver`), so iOS ignored the button and auto-lock. `kaos-ios` now turns that off for a direct start (`fwprep job -lockscreen yes`) and on again beside Android. A short press goes to iOS as its side button; when iOS says its screen is off, `kaos-display-bridge` turns the panel off through `surfaceflinger` (only when `kaos.start` is `ios`). Touch can't wake the phone, only the button.  *Brightness and the volume keys work* (the user's test, 2026-12-31). *Sound:* Android's sound service waits forever for the Java service `activity`, and leaves its volumes at zero. `kaos-ios-services` answers for `activity`, `permission`, `appops`, `sensor_privacy` and `package_native`, and sets the media volume to full; the user then heard iOS with a test copy (2026-12-31). The built one starts by itself, confirmed with YouTube the same day. The last word of `IDPW` is iOS's slider; it is squared and written to the panel's backlight. The volume keys go to iOS, which reports its volume on `root/volume.sock`; `kaos-ios-bridge` makes the sound quieter to match. The socket is in `root/`. Still open: sleep (a wake lock keeps the processor on), charging. Android's Java side did all of these.
5. **Wi-Fi.** *Works.* `scripts/kaos-ios-wifi.c` starts the phone's `wpa_supplicant`, gives it the networks saved in Android over its socket, gets an address (DHCP, IPv4 only) and puts the routes in table 1099. `kaos-ios` then writes iOS's two network files. iOS's name lookups go through Android's `dnsresolver` service, which gets its DNS servers from the Java side. `kaos-ios name-servers` gives them instead, as the user `system` (service `kaos-ios-dns`): for any other user the call waits forever for the Java side's permission check, and each such call blocks one of `netd`'s threads. The phone's `wpa_supplicant` was not seen searching again after its first search, so the helper asks every 15 s until it has joined. Passwords are not logged or written to a file. Not supported: work and school networks, WEP, fixed addresses, and choosing a network in iOS. The card uses its real address, not Android's random one.

## Open questions

- **`sys.boot_completed`** is never set without the Java side. Services that wait for it do not start by themselves; `kaos-ios direct` starts `kaos-rootd`.
- **No lock.** `/data/.stowaway` is not encrypted, so iOS opens without Android's PIN. iDroid says iOS has no passcode in this setup, so nothing protects it.
- **Heat.** Which limits come from the hardware services and which from Android's Java side is not checked.

It will not have calls or mobile data: iDroid has no modem support.

**Shared screen program.** `kaos-display-bridge` also serves the Linux systems. Debian beside Android still has its picture, touch, sound and Android's brightness with the changed one (2026-12-31). iOS beside Android still starts, shows its picture and opens the speaker, and does not lock itself; the helper leaves buttons and brightness to Android there.

**Sleep, measured 2026-12-31.** With the screen off and the wake lock held, 13 minutes on battery used 22 mAh (about 100 mA) with the processor 1.6 % busy and no deep sleep. The test phone's battery is worn and holds about 680 mAh, so its percentage falls 4 to 5 times faster than on a healthy one; compare the charge counter. One sleep of 20 s by hand (`echo mem > /sys/power/state`, an alarm in `rtc0`) worked: the chip reached its deepest state, iOS kept running and Wi-Fi was back within 10 s. The USB cable stops the phone from sleeping (`msm-dwc3 ... USB is outside LPM`). *Works, installed 2027-01-01:* `kaos-ios-bridge` lets the phone sleep after 60 s with the screen off, no sound and no cable, and wakes it every 5 minutes for 30 s. **Why it failed on 31 December:** without a WoWLAN setting the kernel leaves the Wi-Fi network before each sleep, and the goodbye message takes the wake lock `mgmt_txrx tx_cmp`, which cancels the sleep. Android sets `wowlan_triggers=magic_pkt` through its overlay file; `kaos-ios-wifi` did not. With the setting switched on by hand (`iw phy phy0 wowlan enable magic-packet`, 2027-01-01) all 21 tries in 20 minutes slept, 622 s in total, and power fell from 138 mA (failing tries) to 66 mA. The power button woke the phone and Safari loaded a page. 18 of the 21 wake-ups came from Wi-Fi traffic, so the helper now stays awake 10 s instead of 30 s after those. After the restart with the new files the setting was on by itself. **Not measured yet:** what the 10 s saves, and a whole night. iOS stands still while the phone sleeps, so its alarms can ring up to 5 minutes late.
