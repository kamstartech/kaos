# Session handoff — 2027-01-01

Scope: iOS without Android (31 December evening and 1 January), the boot animation, a trailer, and the plan for Arch. Current state is in [STATUS](../STATUS.md).

## Done
- **iOS starts from the menu and is usable on its own**: Wi-Fi, power button, auto-lock, brightness, volume and sound. Details in the [plan](../exec-plans/active/ios-direct-start.md).
- **iOS sleeps.** It failed because the phone left Wi-Fi before each sleep; see [Troubleshooting](../TROUBLESHOOTING.md). 21 of 21 tries slept after the fix, and power fell from 138 to 66 mA.
- **Boot animation:** own KAOS letters, drawn by `scripts/make_wordmark_font.py` in `kaos-boot-animation`, and no more flicker in the ring.
- **Trailer, first draft:** 51 seconds, wide and upright, in `art/kaos-trailer` on the PC. Not in a repo. The phone screens are placeholders until there are recordings.
- **Arch Linux plan** ([plan](../exec-plans/active/arch-linux.md)). The base image is downloaded and its signature checked. Nothing is unpacked.

## Not committed
- `kaos/scripts/build-phoc-chroot.sh` and `hybris/kaos-configs/build-rootfs.sh`: wait for the check of the Kali image of 31 December.

## For the next session
1. Arch step 1: does systemd 263 start on our kernel, beside Android and without a screen?
2. Read the running recording after the phone was unplugged for a while: what does the shorter waking time save?
3. Check the Kali image, then commit the two build scripts.
4. Does a notification reach iOS while the phone sleeps? Wi-Fi traffic wakes it now.
5. Trailer: recordings, music check by ear, and a version without iOS. It shows Debian and Arch in the start menu; neither starts on its own yet, so don't publish it before that is true or changed.

## Lessons
- **The test phone's battery is worn** (about 680 mAh of 3200). Compare `charge_counter`, never percent or hours. The counter jumps when the cable is pulled, so start after that.
- Save the kernel's messages while testing sleep. They named the cause at once; without them the first night told us nothing.
- Two trailer renders at once must not unpack the menu at the same moment: run `--still` once first.

## Commits
`kaos-boot-animation` `0f4b631` and `0ad801f`, pushed. `kaos`: see its log for 2027-01-01.
