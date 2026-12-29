# Session handoff — 2026-12-29

Scope: Ubuntu Touch beside Android. Current state is in [STATUS](../STATUS.md); the design and every fix are in the [plan](../exec-plans/active/ubuntu-touch-beside-android.md).

## Done
- Ubuntu Touch starts and stops through `kaos-service --distro ubuntu-touch`. Ubuntu (Phosh) was not touched.
- 15 of 16 bundled apps tried open. Camera crashes.
- Ten start/stop cycles: no failed units, no leftover mounts or processes, and Android's processes kept their IDs.
- `PhoshApp` is built and installed. Start, Connect and Stop work with Ubuntu Touch, and Start and Connect still work with SailfishOS.
- Powering off from inside stops only Ubuntu Touch.
- SailfishOS got the shared display, internet and notification changes. Start, touch, drawer, Store page, internet and a test notification work. Kali still starts and draws.

### Later the same day
- New kernel flashed: the `CLONE_PIDFD` fix, mount propagation, `MAP_FIXED_NOREPLACE`, `MADV_WIPEONFORK` and `pidfd_getfd()`. All kernel tests pass, and the four distros start on it.
- The last three are for [iDroid](https://github.com/tiann/iDroid), which runs iOS on Android. The idea is to run its engine under `kaos-service` as another card in the Kaos app. Next step: a first iOS start from `adb shell`, which needs an 11 GB download from Apple.
- Removed from the phone at the user's request: Ubuntu (Phosh), `kali.old` and `kali.prev`.
- iDroid's 134 on-phone tests: 132 pass. `iosurfacetest` needs hole punching on `/data`, and `inocachetest` needs case-insensitive folders; neither should stop iOS from starting. Its main test set (`scripts/test-abi.sh`) needs a Mac to build and iOS files to run.
- Kernel build 75 flashed: `MADV_FREE` fix (`3672388e9859`) and ext4 hole punching behind a switch, off by default (`1b72cad00baa`). All kernel tests pass and the four distros start.

## For the next session
1. The `kernel/fork.c` fix is flashed; try Ubuntu Touch without the `CLONE_PIDFD` half of `kaos-fixes.c`.
2. Listen to sound, and try a long sleep.

## Test tips
- `input tap` never reaches a distro, because the bridge reads the real touchscreen. Write to the `kaos-touch` device inside the distro.
- Run one distro at a time; memory is tight.
- Commits: `kaos` (this one), `0eb02be` in `phosh-app`, and `a51b261c941d` in the kernel, all pushed. The kernel also got `b0e702a631af` and `2c8834d44f07`.
