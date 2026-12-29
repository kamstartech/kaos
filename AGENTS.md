<!-- Parent: AGENTS.md -->

# Distro Boot Subsystem

> Root bridge, namespace lifecycle, distro registry, and Android apps. This subsystem predates the broader Kaos scope and still carries the `kaos` path name; it now serves Kali, SailfishOS, Ubuntu Touch, Droidian, and future distros.

## Constraints

- **Root Access via kaos-rootd:** Root access is strictly handled via `/dev/kaos/root.sock`, for the Kaos app and adb only — do not call the `su` binary directly.
- **Kernel 4.9:** systemd runs as namespace PID 1. `kaos-init` is only the fallback when a rootfs has no systemd or no private cgroup hierarchy could be mounted.
- **Safe Seeding:** [distros.conf](scripts/distros.conf) copies must check `[ -f ... ]` to avoid wiping user registry changes.
- **Data Encryption Bypass:** Any directory under `/data/` that is needed before FBE keys are unlocked (e.g. `/data/.stowaway`) must be declared with `encryption=None`.
- **Root Service Context:** The `kaos-rootd` service must maintain the `seclabel u:r:init:s0` directive.
- **Dynamic Partition Detection:** Android partition block paths are resolved at boot by the `/kaos.init` hook (`hybris/droid-configs/sparse/kaos.init`, run by the trampoline before init handoff), which populates `/run/droid/*` for the native `.mount` units. The old `droid-mount-setup.service` was removed 2026-08-17 — do not reintroduce `Requires=`/`After=droid-mount-setup.service` into the `.mount` units or `droid-hal-prepare.service`.

## Working Here

Scripts in [scripts/](scripts/) can be hot-deployed without a full build:
```bash
adb push kaos/scripts/{script} /system/bin/
adb shell "chmod 755 /system/bin/{script}"
```

Verify the root service after any kaos-rootd/init.rc change:
```bash
adb shell "ls -l /dev/kaos/root.sock"
adb shell "echo id | nc -U /dev/kaos/root.sock"
```

Verify namespace after service changes:
```bash
adb shell "cat /data/.stowaway/kali/var/log/ns-entry.log | tail -20"
```

## Docs

All docs are in [docs/](docs/README.md). Read [STATUS](docs/STATUS.md) and the newest [handoff](docs/handoffs/README.md) before working here; several changes only make sense together.

## Key Files

| File | Purpose |
|------|---------|
| [kaos-rootd](scripts/kaos-rootd.c) | Root shell for the Kaos app and adb only. |
| [kaos-service](scripts/kaos-service) | Namespace lifecycle daemon manager. |
| [kaos-starter](scripts/kaos-starter) | Command-line client for namespaces. |
| [kaos-chroot-install](scripts/kaos-chroot-install) | Helper for extracting distribution tarballs. |
| [distros.conf](scripts/distros.conf) | INI-based registry of installed distributions. |
| [distros-lib.sh](scripts/distros-lib.sh) | Shell script library to parse `distros.conf`; `resolve_distro` + `distro_manifest` (conf keys > profile file > generic). |
| [distro-profiles/](scripts/distro-profiles/) | Per-distro `PROFILE_*` modules (fallback/example set; `distros.conf` behavior keys are authoritative). |
| [device.conf](scripts/device.conf) | Device hardware declaration (DRM nodes/majors, display size, Mesa/KGSL prefix); sourced by `kaos-service` and `/kaos.init`. |
| [kaos-init-drift-check.sh](scripts/kaos-init-drift-check.sh) | Byte-identity guard between the `/kaos.init` oracle and its `res/raw` mirror. |
| /kaos.init | Cold-boot adapter (`hybris/droid-configs/sparse/kaos.init`): dm-node refresh + feature-detected `adapt_boot` (SELinux, DRM nodes, phosh wiring; skips sailfish). Runs from the trampoline before init handoff. |
| [sailfish-fixup.sh](scripts/sailfish-fixup.sh) | DEPRECATED (July 2026) — do not run. Rootfs is built for perseus; the script's Mesa/eglfs compositor rewrite clobbers the hwcomposer QPA display config. No longer invoked by kaos-service. |
| [kali-preinit](scripts/kali-preinit) | Early boot wrapper (PID 1) within the Kali namespace. |
| [kali-compat-init](scripts/kali-compat-init) | Fallback PID 1 loop for old Kali rootfs images without systemd. |
| [kali-hybridos-prepare](scripts/kali-hybridos-prepare) | Systemd state preparation script for systemd boot on Kali. |
| [kali-hybridos-verify](scripts/kali-hybridos-verify) | Handoff verification check for mounts within the Kali distro. |
| [kaos-phosh](scripts/kaos-phosh) / [phosh-start](scripts/phosh-start) | Desktop session starting wrappers. |
| [init.kaos.rc](init.kaos.rc) | Android init service rules. |
| [init.extraenv.arm64-v8a.rc](init.extraenv.arm64-v8a.rc) | Environmental helpers for target CPU architecture. |
| [apexd-hybris.rc](apexd-hybris.rc) / [logd-hybris.rc](logd-hybris.rc) / [servicemanager-hybris.rc](servicemanager-hybris.rc) | Hybris-specific AOSP services overrides. |
| [hybris_display.te](sepolicy/vendor/hybris_display.te) | SELinux policy overrides for display bridge. |

## Dependencies
- **Depends on:** AOSP init config, custom SELinux vendor policy rules.
- **Depended on by:** Distro installer/manager apps (including legacy NetHunter Manager), NeoTerm Emulator interface, early boot ROM selector UI.
