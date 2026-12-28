# Product Spec: Distro Installation Pipeline

**Status:** Verified  
**Acceptance:** End-to-end pipeline verified (April 2026)

## User Flow

1. User opens Kaos Phosh app (Android)
2. Selects distro from list (sourced from `distros.conf`)
3. App sends install command via TCP to Port 30000
4. Bridge execs `kaos-chroot-install --distro {name} -c restore {archive} /data/.stowaway/{path}`
5. Archive extracted to `/data/.stowaway/{distro}/`
6. User can start distro via "Start" button → `kaos-service --distro X start`

## Command Interface (kaos-chroot-install)

```bash
# Argument order (positional, NOT awk-based):
# CMD=$2; ARG1=$3; ARG2=$4
kaos-chroot-install --distro kali -c restore <archive_path> /data/.stowaway/kali
kaos-chroot-install --distro kali -c backup <dest_path>
```

**Warning:** Verify the parser version on device before running installs:
```bash
grep -n 'CMD=\|ARG1=\|awk' /system/bin/kaos-chroot-install | head -5
# Must show: CMD="$2"; ARG1="$3"; ARG2="$4"  (NOT awk-based)
```

## Data Locations

| Data | Path | Notes |
|------|------|-------|
| Distro rootfs | `/data/.stowaway/{distro}/` | `encryption=None` — cold-boot accessible |
| Distro registry | `/data/.stowaway/distros.conf` | INI format, seeded once on first boot |
| Service logs | `/data/adb/kaos-service.log` | Lifecycle events |
| Namespace entry log | `/data/.stowaway/{distro}/var/log/ns-entry.log` | Per-distro |

## Failure Modes

| Symptom | Check | Fix |
|---------|-------|-----|
| Empty `/data/.stowaway/{distro}/` after install | Parser version mismatch | Re-push `kaos-chroot-install` |
| Install cut short | Check bridge log: `tail /data/adb/kaos-service.log` | Retry via bridge |
| Distro missing from list | `distros.conf` entry wrong/missing | Edit `/data/.stowaway/distros.conf` |
