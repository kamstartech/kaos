# Plan: Arch Linux as the seventh system

**Status:** step 1 done, 2027-01-01: Arch with systemd 263 starts beside Android as `arch-bare`, and Plasma Mobile 6.8.4 draws its home screen there on the graphics chip. Next: picture and touch in the Kaos app. Starting on its own is not tried.
**Target (decided by the user 2027-01-01):** Arch with Plasma Mobile, only Arch's own packages and no parts of other distributions, beside Android and on its own, installed from the Kaos app.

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

## Result of step 1

Base image without its kernel, firmware, passwords and network services (703 MB unpacked), systemd 261.2, glibc 2.43, kernel 4.9.337: `systemctl is-system-running` says `running` after 2.2 s, no service failed, login as `defaultuser` and HTTPS work, and Android kept its Wi-Fi. The log only has the BPF and virtual terminal warnings of an old kernel. `ui=none` in `distros.conf` was not respected: `kaos-service` still wrote its Phosh files.

After `pacman -Su` (85 packages): systemd 263-2, `running` after 2.1 s, no service failed. **No kernel work was needed.**

## Plasma Mobile, first picture

`kwin_wayland --virtual` plus `plasmashell -p org.kde.plasma.mobileshell`, all from Arch's packages (441 MB download). Findings:

- KWin's software mode needs `/dev/udmabuf`, which kernel 4.9 lacks. Without any device it runs but draws nothing. `KWIN_RENDER_NODES=/dev/dri/card1` works: `card1` is VGEM, a virtual device in our kernel, not Android's screen. `kaos-service` doesn't create that node in a system's `/dev` yet.
- KWin multiplies `--width` and `--height` by `--scale`: 432 x 936 at 2.5 gives 1080 x 2340.
- On VGEM KWin can't draw into its own output buffers (`EGL_BAD_ALLOC`, "Rendering a layer failed"). On the graphics chip this error is gone.
- KWin ignores `--scale` for what programs see; `kscreen-doctor output.Virtual-0.scale.2.5` after the start gives the right size.
- **On the graphics chip:** Zink on Turnip, Adreno 630, OpenGL 4.6, with `KWIN_RENDER_NODES=/dev/dri/renderD128` and the variables that `kaos-service` sets for Debian. Our Mesa refuses `card1`. At rest Plasma uses almost no processor time.
- **KWin must not have its file capability.** Arch gives `kwin_wayland` `cap_sys_nice`, and then the libraries ignore `LD_LIBRARY_PATH` and `GBM_BACKENDS_PATH` ("Failed to create gbm device"). `setpriv --no-new-privs` doesn't help on 4.9, because its `cap_bprm_secureexec()` still looks at the file. The test uses a copy without it; for the image, a `pacman` hook should remove it after each KWin update.
- **Why our own Mesa:** Arch's Mesa is built with `freedreno-kmds=msm,virtio`, without `kgsl`, so it can't use this phone's chip. Our own Mesa, built for Arch, has to sit beside it as in Debian. `scripts/arch/build-package.sh mesa-kgsl` builds it as the `pacman` package `kaos-mesa-kgsl` in `/usr/local/mesa-kgsl` (built and working 2027-01-01). It is Mesa 26.3.3, Arch's own version, without patches: three of the four fixes in `mesa-kgsl` 25.1.4 are upstream now, and `platforms=wayland,x11` replaces the fourth. Our kernel lacks `KGSL_PROP_GPU_VA64_SIZE`, sparse memory and `GPU_AUX_COMMAND`; the source treats them as optional.
- **Picture to the Kaos app:** KWin has its own screencast and input protocols; `kaos-gnome-capture.c` speaks mutter's and needs a KWin version.

## Which phone shell

What decides is whether the shell can draw through Android's graphics driver, which starting on its own needs. Package versions are from Arch Linux ARM and the AUR, 2027-01-01.

| Shell | On Arch ARM | Through Android's driver | Verdict |
|---|---|---|---|
| Phosh | 0.59, packaged | Yes, our `phoc` and `wlroots`, in daily use in Kali | Was first; the user chose Plasma |
| Plasma Mobile | 6.8.4, packaged | KWin dropped it; Droidian's KWin with it is from 2023. Droidian runs Plasma Mobile 6.5 on Wayfire instead (`plasma-mobile-wf`, November 2025), which uses `wlroots` like Phosh | **Chosen**, with Arch's unchanged KWin instead of Droidian's parts |
| GNOME Shell with phone changes | AUR package is for GNOME 48, marked out of date; Arch has 51.2 | Not directly. Droidian's GNOME 51 uses Lindroid's screen driver | Later |
| Lomiri | Not packaged | Yes, in Ubuntu Touch | No, we have it there |
| Sxmo | AUR only, August 2025 | Would need Sway on our `wlroots` | No |
| niri, Hyprland, COSMIC, Sway | Packaged | No | Desktop shells, not for phones |

**Lindroid's screen driver** (`lindroid-drm-loopback`, GPL-2.0, active in December 2026) is a kernel module that gives Linux a normal virtual screen and hands the pictures to Android's side. Unchanged shells could then run, perhaps all of them. Whether it builds on 4.9 and how it would fit our direct start is not checked.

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
