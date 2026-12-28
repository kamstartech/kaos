---
name: root-bridge-design
description: How root access works (port 30000 bridge) and why there is no su binary
metadata:
  type: reference
---

# Design Doc: Root Bridge (Port 30000)

**Decided:** about January 2026. Merged on 2026-12-27 from this page and four older root access docs, now in [archive](../archive/README.md).

## How it works

```
app or script → kaos (or nc) → 127.0.0.1:30000 → kaos-bridge → root shell
```

| Part | Source | On the phone |
|---|---|---|
| `kaos-bridge`: a loop around `nc -L` that gives each connection a root shell | `kaos/scripts/kaos-bridge` | `/system/bin/kaos-bridge` |
| `kaos`: command-line client | `kaos/scripts/kaos.c` | `/system/bin/kaos` |
| Service: `class late_start`, `user root`, `seclabel u:r:init:s0` | `kaos/init.kaos.rc` | |

```bash
adb shell "echo id | nc 127.0.0.1 30000"      # one command
adb shell "nc 127.0.0.1 30000"                # root shell
adb shell "stop kaos-bridge; start kaos-bridge"   # if the connection is refused
```

## Why not su or Magisk

| Option | Why not |
|---|---|
| `su` binary | Android 15 blocks setuid programs started by apps |
| Magisk | Patches the boot image, fragile across updates |
| `adb root` | Needs USB, so apps can't use it |

## Limits

- **No authentication.** It listens only on loopback, but any app on the phone that can open a local socket gets root. Never bind it to another address.
- Every connection is a new shell, so nothing carries over between commands.
- A command that keeps running, such as `kaos-service start`, can hang the `nc` call. Check the log instead.
- Apps that expect a `su` binary don't work.
- The older docs say banking, streaming and anti-cheat apps work because no `su` is found. No test record for that was found.
