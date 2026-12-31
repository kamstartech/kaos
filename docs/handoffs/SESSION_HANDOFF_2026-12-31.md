# Session handoff — 2026-12-31

Scope: Ubuntu Touch without Android, settings shared between systems, restarting from the app, sharing Android's files, and faster image builds. Current state is in [STATUS](../STATUS.md).

## Done
- **Ubuntu Touch starts directly**, in a separate test copy (`ubuntu-touch-direct`): touch, WiFi, sound, vibration, power button and restart work. Set aside until there is a SIM to test calls with.
- **Shared settings live once**, in `hybris/droid-configs/sparse`. `hybris/droid-configs/shared-files` lists which ones Kali, Debian and Ubuntu Touch take.
- **Restarting from the app.** The button did nothing, because the root shell may not restart the phone. The app asks Android now, which needs `privapp-permissions-kaos.xml` installed with it. A system set to replace Android says "Restart into".
- **Sharing Android's files** with a system beside Android. A small program, `kaos-files`, shows them to the system and tells Android what changed. Tested in Kali, SailfishOS, Ubuntu Touch and Debian.
- **Building on a Mac or ARM machine.** `kaos-rootfs-manifest` downloads everything, checked in an empty folder. The first build on a Mac stopped because `libhybris` couldn't find its generated Wayland header; fixed in `5aba9d5`. No full build from a clean download has finished yet.

## Not committed
- `hybris/kaos-configs/build-rootfs.sh`: saves finished stages and compiled code, so a repeat build redoes only what changed; `--fresh` starts over. Also adds Nautilus, and Ctrl+C removes the container.
- `kaos/scripts/build-phoc-chroot.sh`: keeps its downloaded sources for the next build.

Both wait for one good Kali build. It was started on 2026-12-31 at 13:47. Expect about 2.5 hours for the first one; it has nothing saved to reuse.

## Written, not in the source
- **SailfishOS NFC and Bluetooth.** `nfcd` crashes `vndservicemanager` at every direct start, which restarts all hardware services. The fix is a callback in `libgbinder` plus a 10-second limit on the Bluetooth helper. Not built or tested.

## On the phone
- `kali-new` is the Kali image of 2026-12-31, installed next to the old `kali`. Sharing works there. Its picture, touch, keyboard and sound, and a direct start, are not tested.
- Sharing is on for `kali-new`, SailfishOS, Ubuntu Touch and Debian. The switch in the app has not been tried.
- `kaos-files`, `kaos-service` and the app are pushed to `/system`, so installing an older ROM removes them.

## For the next session
1. Check the new Kali image: Nautilus is in it, no private files, and both checkpoints were saved. Then commit the two build scripts.
2. Build on the Mac from a clean download.
3. Test the new Kali on the phone, beside Android and directly, then publish it. Use a `--fresh` build for that.
4. Full ROM build, then install every system on a wiped phone.
5. Debian 13 ([plan](../exec-plans/active/debian-direct-start.md)).
6. Smaller: Ubuntu Touch's Gallery doesn't list shared photos, and sharing with iOS is not tested.

## Lessons
- **A build that works here can fail from a clean download.** Git ignores generated files, so an old one can hide a missing step. `git status --ignored` shows them; test with a fresh clone.
- Don't edit `kaos/scripts`, `build-rootfs.sh` or `droid-configs/sparse` while an image is building. The build reads them as it goes.
- SailfishOS and Ubuntu Touch keep their changes beside Android in `/data/.stowaway/.beside/<system>/upper`. Look in `/data/rootfs` for the live files, not in `/data/.stowaway/<system>`.
- To run a test inside a system from Android, use `nsenter -t <pid> -m -p -u --`. The kernel has no IPC namespace.
- Files that root writes to Android's storage don't show up in Android's apps until they are scanned: `content call --uri content://media --method scan_file --arg <path>`.

## Commits
`kaos` `76f05e1` to `5aba9d5`, `phosh-app` `26e3630` and `92378ad`, `kaos-configs` `e2f2efa` to `324aec0`, `droid-config-perseus` `6a6b78a`. All pushed.
