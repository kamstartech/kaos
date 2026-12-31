# Session handoff — 2026-12-30

Scope: every system installable from the app, a cleaner recovery, and Kali starting without Android. Current state is in [STATUS](../STATUS.md).

## Done
- **Installing without a PC.** Debian, Kali, SailfishOS, Ubuntu Touch and iOS are all in the app's signed list. Kali and SailfishOS were installed from the app and tested: picture, touch, keyboard, sound, internet.
- **Beside Android.** Debian and Kali play sound through Android, and all systems follow Android's time zone.
- **iOS** moved from the test folder to `/data/.stowaway/ios`, next to the other systems.
- **Recovery** cleaned up: old menus and the built-in adb key are gone, "Start Android next time" was added, and the reset page says it deletes the installed systems too. It is in its own private repo now, `kaos-recovery`.
- **`reboot hybridos,<system>`** is a full restart now. `reboot deep` was removed, because every choice in it failed.
- **Kali starts directly**, with Phosh on libhybris. It hung on the boot logo until two kernel fixes: `utimensat()` with `AT_EMPTY_PATH` (`86cb6627d1c6`) and UUIDs in uevent files (`c5f348571757`). Three more fixes gave it touch, the power button and WiFi.

## Lessons
- Read a cold boot's saved logs from Android afterwards: `var/log/kaos-boot-kmsg.log` and `var/log/journal` inside the system. `dmesg` only shows the current Android start.
- When systemd is newer than the kernel expects, look for one refused system call that fails hundreds of times. Kali's udev had 592 of them.
- A cold boot runs Android's own init first, and that changes `/tmp` and `/proc` for everyone. Check those before blaming the distro.

## Left open
The gaps are listed in STATUS under [Kali cold boot](../STATUS.md#kali-cold-boot-gaps): it never sleeps, the camera service keeps crashing, and `kaos-procfs.conf` is untested in Kali.

## Commits
`kaos` `82ed3c6` to `0446bf4`, `phosh-app` `e2325c3`, `kaos-configs` `591f6ba` to `405a4fd`, `droid-config-perseus` `4cbf8fe` to `088c5c6`, `android_system_core` `5752cd953` to `ccb3da13c`, recovery `e860f33d`, device tree `3ace9da`. The start menu's change is `6eeed0da` here and `dc85aa33` in the private `kaos-rom-selector`. All pushed.
