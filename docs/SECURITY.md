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
localhost:30000 → kaos-bridge (u:r:init:s0, UID 0)
```

Detection-resistant because:
- No `/system/xbin/su`, `/system/bin/su`, `/sbin/su`
- No Magisk artifacts
- SELinux reports "Enforcing" (policy is permissive but label is correct)
- No detectable root management app

## SELinux

**Mode:** Permissive, forced at boot in `system/core/init/selinux.cpp` ([notes](references/SELINUX_NOTES.md))  
**Policy:** Custom policies in `device/xiaomi/perseus/sepolicy/`  
**Note:** The `kaos-bridge` service label `u:r:init:s0` is what grants it init-level privileges. Do NOT change this label.

## Port 30000 Security

- Bound to `127.0.0.1` only (loopback)
- **No authentication.** Any app on the phone that can open a local socket gets root
- All commands execute as UID 0 in init context
- **Do not expose this port to external network interfaces**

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
