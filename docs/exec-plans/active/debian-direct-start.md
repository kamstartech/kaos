# Plan: Debian on its own, without Android

**Status:** step 1 is in `build-rootfs.sh` since 2026-12-31. Nothing is built or tested.
**Target:** one Debian image that shows GNOME beside Android, as today, and Phosh when it starts on its own.

## Finding

Move Debian from 12 (bookworm) to 13 (trixie) first. Phosh was tried on Debian 12 and dropped because our `phoc` needs `gio-2.0` 2.80 or newer (note in `build-rootfs.sh`). Debian 12 has also been on long-term support only since July 2026.

| Package | Debian 12 | Debian 13 | Needed |
|---|---|---|---|
| glib (`gio-2.0`) | 2.74.6 | 2.84.4 | 2.80, for `phoc` |
| Wayland | 1.21.0 | 1.23.1 | 1.22, for `wlroots-hwcomposer` |
| meson | 1.0.1 | 1.7.0 | 1.3, for Mesa |
| Phosh | 0.24.0 | 0.46.0 | our `phoc` is 0.47 |
| GNOME Shell | 43.9 | 48.7 | works beside Android with 43.9 only so far |
| systemd | 252 | 257 | Kali's 262 runs on this kernel with our fixes |

Versions are from Debian's archive on 2026-12-31. Kali's built files can't be copied over: they are linked against glibc 2.43 and Debian 12 has 2.36.

## Choices

| Way | Verdict |
|---|---|
| Phosh for direct starts, GNOME beside Android | **Chosen.** Kali already draws this way on this phone |
| Phosh for both | Less to maintain, but Debian becomes a second Kali and loses the GNOME work |
| GNOME drawing through Android's screen service | GNOME's `mutter` has no such backend; writing one is a large project |
| GNOME headless, with a small program that shows its picture | Possible later. It copies every frame, and touch takes a detour |

## What each start must do

Both desktops live in one image, so each start has to switch the other one off, whatever ran before.

| Part | Beside Android (`kaos-service`) | On its own (`kaos.init`) |
|---|---|---|
| `kaos-gnome.service` | runs | must not start: `ConditionPathExists=/etc/kaos-overlay-active` |
| `phosh.service` | must not start: mask it for the `gnome` profile, because `kaos.init` leaves it enabled | runs, already set up by `kaos.init` |
| `gdm3` | masked, as today | must not start: mask it in the image |
| `environment.d/90-kaos-mesa-kgsl.conf` | written, as today | removed, or apps started by the user's systemd use the wrong graphics driver |
| NetworkManager | off | on, as in Kali (`build-rootfs.sh` already does this) |

## Steps

1. **Debian 13, same features.** In `build-rootfs.sh`: suite `trixie`, no backports. Build, install as a separate test copy, and check GNOME 48 beside Android: picture, touch, keyboard, sound, internet, hidden sharing button, Firefox. GNOME 45 removed the `appMenu` button that the `kaos` shell mode in `kaos-service` still lists; check that it is ignored. Most at risk: the `kaos` shell mode and `kaos-gnome-capture.c`, both written for GNOME 43.
2. **Add Phosh to the image.** Let Debian also run the block that builds `libhybris`, `wlroots-hwcomposer` and `phoc` for Kali, and mount those sources for it. Keep Debian's own `kaos-ui-capture`. Give it Kali's `gnome-keyring` and open-files settings.
3. **Switch between them.** The table above, in `kaos.init` (and its app copy), `kaos-service` and the image.
4. **Direct start of the test copy.** Order to check: Android's services, picture, touch, keyboard, WiFi, sound, power button, restart.
5. **Back and forth.** Beside Android, direct, beside Android again: only the right desktop may start each time.
6. **Publish** the image, after asking. Existing installs need a reinstall to get it.

Step 1 is useful alone, so it can be published even if Phosh takes longer.

## Risks

- GNOME 48 may behave differently headless. Debian 12 stays installed until the new copy passes.
- `phoc` from Debian and ours share file names, so a Debian update can overwrite ours. Hold the package; check whether Kali needs the same.
- Both desktops share one home folder and its settings, such as scaling and the on-screen keyboard.
- The image grows. The amount is not measured.
- Kali's open faults will probably appear here too: the camera service, no sleep and slow shutdown ([STATUS](../../STATUS.md#kali-cold-boot-gaps)).
