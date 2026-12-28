# Product Spec: HybridOS Operating Modes

**Status:** Verified  
**Acceptance:** All three modes verified functional (April 2026)

## Three Modes

### Mode 1: Android Mode (Default)
- Full LineageOS 22.2 Android experience
- Kaos apps available (Phosh display, Kaos Terminal)
- Root bridge running on Port 30000 (invisible to user)
- Banking apps, streaming, games all work (no su binary detectable)

### Mode 2: HybridOS (Concurrent Android + Linux)
- Android continues running
- Linux distro (Kali, SailfishOS, etc.) runs in a PID namespace alongside Android
- Display: Phosh UI visible via Android PhoshDisplayActivity or SurfaceFlinger bridge
- Touch: routed to Phosh via `kaos-wl-input` / `wlr-virtual-pointer-unstable-v1`
- SSH accessible on Port 22 from within Android (or external network)
- Trigger: `kaos-starter start` or auto-boot at Android startup

### Mode 3: Full Linux (switch_root / reboot deep)
- Android userspace completely replaced
- Linux distro takes PID 1 via `switch_root`
- Full hardware access (no Android mediation)
- Trigger: `reboot deep` → ROM selector → select distro
- Return to Android: cold reboot (default selection is Android)

## Switching

| From | To | Method |
|------|----|--------|
| Android | HybridOS | `kaos-starter start` |
| Android | Full Linux | `reboot deep` or `reboot hybridos,{distro}` |
| HybridOS | Android | `kaos-starter stop` |
| Full Linux | Android | Reboot (hardware power button) |

## Acceptance Criteria

- [ ] Root bridge accessible: `nc 127.0.0.1 30000` returns root shell
- [ ] Namespace starts: `kaos-service --distro kali status` → Active
- [ ] Namespace login: `kaos-starter --distro kali exec /bin/bash` → kali shell
- [ ] Phosh UI reachable via Android app
- [ ] `reboot deep` shows ROM selector on device screen
- [ ] `reboot hybridos,kali` boots directly into Kali
