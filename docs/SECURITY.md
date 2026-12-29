# Security Guide — Kaos

## Threat Model

This is a **penetration testing and research device**, not a hardened consumer device. The threat model prioritizes:
1. Stealth from app-level root detection (banking, streaming, anti-cheat)
2. Reliable privileged access for Kaos tools
3. Namespace isolation between Android and Linux distros

This is NOT a hardened device — the goal is flexibility and capability, not lock-down.

## Root Architecture

**No `su` binary anywhere in the system.** Root access goes through:

```
/dev/kaos/root.sock → kaos-rootd checks the caller → root shell
```

Detection-resistant because:
- No `/system/xbin/su`, `/system/bin/su`, `/sbin/su`
- No Magisk artifacts
- SELinux reports "Enforcing" (policy is permissive but label is correct)
- No detectable root management app

## SELinux

**Mode:** Permissive, forced at boot in `system/core/init/selinux.cpp` ([notes](references/SELINUX_NOTES.md))  
**Policy:** Custom policies in `device/xiaomi/perseus/sepolicy/`  
**Note:** The `kaos-rootd` service label `u:r:init:s0` is what grants it init-level privileges. Do NOT change this label.

## Root Service Security

- Only the Kaos app, `adb` and Android's own root programs are let in ([who and how](design-docs/root-bridge-design.md#who-gets-in))
- Apps, websites and programs inside distros are refused and logged
- Until 2026-12-29 this was port 30000 with no authentication: any app with internet access got root. **ROM builds from before then still have that hole**
- **Still open:** the picture, touch and sound sockets in `/dev/socket` accept any app

## App Compatibility Table

| App Category | Status | Mechanism |
|-------------|--------|-----------|
| Banking apps | ✅ Works | No su binary to detect |
| Netflix / streaming | ✅ Works | No root indicators |
| Anti-cheat games | ✅ Works | SELinux appears enforcing |
| Kaos Manager | ✅ Works | Uses bridge |
| Traditional root apps (expecting `su`) | ⚠️ May fail | No su binary |

## Distro Isolation

Linux distros run in PID namespaces — they share the kernel but are isolated at process level. They can see Android hardware nodes because those are bind-mounted. This is by design: full hardware access requires sharing.

**Network:** Not namespaced by default. Linux distros share Android's network stack. Docker/LXC bridge networking requires `CONFIG_BRIDGE_NETFILTER` (not built — see TRD-003).

## Data Encryption

`/data/.stowaway/` uses `encryption=None` in `init.kaos.rc`. This is required for cold-boot distro selection (trampoline runs before FBE key unlock). This means distro rootfs data is **not encrypted at rest**.

<!-- TODO: confirm whether this is acceptable for user data stored in distros -->
