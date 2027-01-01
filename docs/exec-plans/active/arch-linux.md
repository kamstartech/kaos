# Plan: Arch Linux as the seventh system

**Status:** plan only, written 2027-01-01. The base image is downloaded and its signature is good; nothing is built or tested.
**Target:** Arch with Phosh, beside Android and on its own, installed from the Kaos app.

## Finding

Arch itself has no official ARM version, so this uses [Arch Linux ARM](https://archlinuxarm.org/). It is current and already has Phosh. Kali is the closest system we have: also rolling, also Phosh on libhybris.

| Package | Arch Linux ARM | What it means here |
|---|---|---|
| systemd | 263 | Officially needs kernel 5.10 since 260. Kali's 262 runs on our 4.9 kernel with our fixes; 263 is untested |
| glibc | 2.43 | Same version as Kali, which works |
| Phosh / `phoc` | 0.59 / 0.59 | Our `phoc` is 0.47. **Largest open question**, see risks |
| Mesa | 26.3.3 | Not used: Phosh draws through libhybris, as in Kali |
| `libgbinder` | 1.1.57 | We build our own fork; Arch's must not replace it |
| Base image | 829 MB, 5 August 2026 | `ArchLinuxARM-aarch64-latest.tar.gz`; check its signature before use |

Versions are from the package pages on archlinuxarm.org on 2027-01-01.

## Choices

| Way | Verdict |
|---|---|
| Base image plus `pacman` in our build script | **Chosen.** Official files, and the steps after it match Kali |
| `pacstrap` from nothing | Smaller image, but needs an Arch ARM build container first. Possible later |
| A ready phone image (DanctNIX) | Made for PinePhone, with its own kernel and graphics setup to remove |

## Steps

1. **Does it start?** Unpack the base image as a test copy, `arch-bare`, and start it beside Android. Check systemd, `journalctl`, logins, internet and `pacman -Syu`. No screen yet. **Stop here if systemd 263 needs kernel work, and decide again.**
2. **Build script.** `build-rootfs.sh` calls `apt-get` and `debootstrap` directly in `stage_installs`. Give Arch its own version of that stage with the same package groups; keep `stage_compile` and `stage_settings` shared. Remove Arch's own kernel and firmware packages.
3. **Screen beside Android.** Build libhybris, `wlroots-hwcomposer` and `phoc` in it as for Kali. Check picture, touch, keyboard, sound, internet and time zone.
4. **On its own.** Use Kali's direct start in `kaos.init` (and its app copy). Check Wi-Fi, power button, sound and restart.
5. **Name, colour and logo** in every place that lists systems: `distros.conf`, `distros-lib.sh`, `kaos-service`, `DistroManager.standardName()`, `Ui.color()`, `looks[]` in `system_menu.c`, `menu_logos/`, and the boot animation's `OS_LOGOS` (seven logos, 360/7 degrees apart).
6. **Publish** the image and the list, after asking.

## Risks

- **Phosh 0.59 with our `phoc` 0.47.** Phosh may ask for features the older `phoc` lacks. Ways out: move our `phoc` and `wlroots` changes to the newer version, or build an older Phosh for Arch. Compare with Kali's Phosh version first.
- **Updates.** Arch changes daily and doesn't support partial updates, but our parts replace its `phoc` and `wlroots` files. List those packages in `IgnorePkg`, and expect to publish new images more often than for Debian.
- **No old versions.** Arch Linux ARM keeps no dated archive that we know of, so a build can't be repeated exactly. Keep the packages of each published image.
- **`pacman` on an old kernel.** Its download sandbox uses Landlock, which 4.9 lacks. `DisableSandbox` in `pacman.conf` probably solves it.
- **Default logins.** The base image comes with publicly known passwords. Remove them in the build, and let the app set the user's own.
- **Space.** The size of the finished system is not measured.
