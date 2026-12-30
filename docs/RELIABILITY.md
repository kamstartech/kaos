# Reliability Guide — Kaos

## What "Reliable" Means Here

This is a ROM project. "Reliability" means:
- Device boots to Android on every cold boot
- Root bridge starts and accepts connections after every boot
- Distro namespaces start without manual intervention (auto-boot)
- A normal restart consistently shows the ROM selector
- Distro installations are atomic (no partial extracts left)

There are no SLOs or error budgets — this is a single-device development ROM.

## Boot Sequence Reliability

### Known Fragile Points

| Point | Risk | Mitigation |
|-------|------|-----------|
| FBE key unlock timing | `/data/.stowaway` not accessible if encryption=None missing | `encryption=None` on mkdir in init.rc |
| Root bridge startup | Bridge crash → no root for session | `class late_start`, auto-restart by init |
| Namespace auto-boot | `kaos-initializer` runs with 5s delay | Delay absorbs Android startup race |
| `distros.conf` seeding | Overwrite user edits | Conditional copy: `[ -f ... ] || cp ...` |

### Verifying Boot Health

```bash
# Root service up?
adb shell "ls -l /dev/kaos/root.sock"

# Auto-boot working?
adb shell "echo '/system/bin/kaos-service --distro kali status' | nc -U /dev/kaos/root.sock"
# Expected: Active (PID <n>)

# Logs
adb shell "cat /data/adb/kaos-service.log | tail -30"
```

## Build Reliability

### Trampoline Deploy Checklist

After any `kaos-service`, `kaos-starter`, or `trampoline.c` change:

```bash
# Build
source build/envsetup.sh && lunch lineage_perseus-bp1a-userdebug
build/soong/soong_ui.bash --make-mode trampoline_system   # ~23 seconds

# Deploy (MUST push to both paths)
adb root && adb remount
adb push out/target/product/perseus/system/bin/trampoline /system/bin/init
adb push out/target/product/perseus/system/bin/trampoline /system/bin/trampoline
```

**If only one path is pushed, the boot chain breaks.**

### Script Hot-Deploy

Scripts in `kaos/scripts/` can be pushed without rebuilding:

```bash
adb push kaos/scripts/{script} /system/bin/
adb shell "chmod 755 /system/bin/{script}"
```

## Distro Namespace Stability

### Systemd Failures

See [TROUBLESHOOTING](TROUBLESHOOTING.md#systemd-units-fail-in-a-namespace-on-kernel-49).

### SailfishOS Fixup

`sailfish-fixup.sh` is deprecated since July 2026. Do not run it; it overwrites the hwcomposer display config.

## Flash Reliability

### fastboot Write Failures

"Write to device failed (No such device)" during `fastboot flash boot`:
- USB connection dropped mid-transfer
- Device uses userspace fastbootd (not legacy kernel fastboot)
- Fix: `fastboot reboot bootloader` → retry
- Always verify flash succeeded: `fastboot flash` exit code 0 before rebooting
