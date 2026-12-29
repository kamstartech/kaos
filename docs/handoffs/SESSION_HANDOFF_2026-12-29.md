# Session handoff — 2026-12-29

Scope: Ubuntu Touch beside Android. Current state is in [STATUS](../STATUS.md); the design and every fix are in the [plan](../exec-plans/active/ubuntu-touch-beside-android.md).

## Done
- Ubuntu Touch starts and stops through `kaos-service --distro ubuntu-touch`. Ubuntu (Phosh) was not touched.
- 15 of 16 bundled apps tried open. Camera crashes.
- Ten start/stop cycles: no failed units, no leftover mounts or processes, and Android's processes kept their IDs.
- `PhoshApp` is built and installed. Start, Connect and Stop work with Ubuntu Touch, and Start and Connect still work with SailfishOS.
- Powering off from inside stops only Ubuntu Touch.
- SailfishOS got the shared display, internet and notification changes. Start, touch, drawer, Store page, internet and a test notification work. Kali still starts and draws.

## For the next session
1. The user builds the kernel fix in `kernel/fork.c`; then try Ubuntu Touch without the `CLONE_PIDFD` half of `kaos-fixes.c`.
2. Listen to sound, and try a long sleep.

## Test tips
- `input tap` never reaches a distro, because the bridge reads the real touchscreen. Write to the `kaos-touch` device inside the distro.
- Run one distro at a time; memory is tight.
- Commits: `kaos` (this one), `0eb02be` in `phosh-app`, and `a51b261c941d` in the kernel, which is committed on the PC but not pushed.
