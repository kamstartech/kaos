---
name: root-bridge-design
description: How root access works (kaos-rootd) and why there is no su binary
metadata:
  type: reference
---

# Design Doc: Root Service (kaos-rootd)

**Decided:** about January 2026. Merged on 2026-12-27 from this page and four older root access docs, now in [archive](../archive/README.md). On 2026-12-29 `kaos-rootd` replaced the port 30000 bridge (`kaos-bridge`), which gave root to every app.

## How it works

```
app or script → kaos (or nc -U) → /dev/kaos/root.sock → kaos-rootd checks the caller → root shell
```

| Part | Source | On the phone |
|---|---|---|
| `kaos-rootd`: checks who is connecting, then gives them a root shell | `kaos/scripts/kaos-rootd.c` | `/system/bin/kaos-rootd` |
| `kaos`: command-line client | `kaos/scripts/kaos.c` | `/system/bin/kaos` |
| Service: `class late_start`, `user root`, `seclabel u:r:init:s0` | `kaos/init.kaos.rc` | |

```bash
adb shell "echo id | nc -U /dev/kaos/root.sock"   # one command
adb shell "nc -U /dev/kaos/root.sock"             # root shell
adb shell "stop kaos-rootd; start kaos-rootd"     # if the connection is refused
```

## Who gets in

The kernel reports the caller's user number and process (`SO_PEERCRED`), so a caller can't fake them.

| Caller | Allowed |
|---|---|
| Android's root programs (0) and `adb shell` (2000) | Yes |
| `com.kaos.phosh`, if it is a system app signed with the ROM's key | Yes |
| Any other app, including the Kaos assistant | No |
| Anything inside a distro, root included (it has another PID namespace) | No |

Refusals are logged: `adb logcat -s kaos-rootd`. The socket is in `/dev/kaos`, not `/dev/socket`, because any app can write to `/dev/socket` and distros can see it.

## Why not su or Magisk

| Option | Why not |
|---|---|
| `su` binary | Android 15 blocks setuid programs started by apps |
| Magisk | Patches the boot image, fragile across updates |
| `adb root` | Needs USB, so apps can't use it |

## Limits

- Anyone with approved `adb` access gets root.
- SELinux is permissive, so this check is the only barrier.
- Every connection is a new shell, so nothing carries over between commands.
- A command that keeps running, such as `kaos-service start`, can keep the `nc` call open. Check the log instead.
- Apps that expect a `su` binary don't work.
- The older docs say banking, streaming and anti-cheat apps work because no `su` is found. No test record for that was found.
