# Kaos

Runs Linux distros alongside or instead of Android. Developed on the Xiaomi Mi Mix 3 (`perseus`) with LineageOS 22.2 and kernel 4.9.

**Docs:** [index](docs/README.md) · [current status](docs/STATUS.md) · [architecture](docs/ARCHITECTURE.md) · [troubleshooting](docs/TROUBLESHOOTING.md)

## Two ways to run a distro
- **Overlay:** `kaos-service` starts the distro in its own namespace while Android keeps running. Its screen is captured and shown through SurfaceFlinger.
- **Cold boot:** the trampoline ROM selector hands the phone over to the distro, which replaces Android until the next reboot.

## Layout
| Path | What |
|---|---|
| `scripts/` | Runtime scripts, native helpers and distro build scripts |
| `scripts/distro-profiles/` | Per-distro behaviour (`PROFILE_*`) |
| `scripts/distros.conf` | Template for the distro registry |
| `patches/` | Changes to Android source folders that have no repo of ours |
| `apps/phosh-app/` | Kaos Manager Android app (separate git repo) |
| `kaos-term/` | Terminal app (separate git repo) |
| `init.kaos.rc`, `kaos.mk` | Android services and build wiring |
| `docs/` | All documentation |

Files that every Linux system needs live once, in the SailfishOS repo `hybris/droid-configs`: `shared-files` lists them, and `build-rootfs.sh` and `ubuntu-touch/direct/` read that list.

## Common commands
Privileged commands go through the [root service](docs/design-docs/root-bridge-design.md), `kaos-rootd`.
```bash
echo '/system/bin/kaos-service --distro ubuntu start' | adb shell "nc -U /dev/kaos/root.sock"
echo '/system/bin/kaos-service --distro ubuntu status' | adb shell "nc -U /dev/kaos/root.sock"
adb reboot                   # restarts the phone and shows the ROM selector
```

Kaos can include penetration testing tools. Use them only on systems you own or have permission to test.
