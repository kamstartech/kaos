# Inspection Brief: camera + slider + AI button (SailfishOS, perseus)

INSPECT ONLY — do not fix, do not edit source. Produce findings + root-cause read
for Claude to decide on. Same device access + constraints as the boot-hang brief
(sshpass defaultuser@192.168.2.15 / devel-su for root / XDG_RUNTIME_DIR for --user;
no ROM builds; revertible; don't touch .agents/).

## Claude's preliminary findings (start here, confirm/extend)
- Camera HAL stack is UP: `android.hardware.camera.provider@2.4-service` (pid 2929,
  ICameraProvider/legacy/0 served) + `minimediaservice` (pid 4084, serving
  cameraservice@2.0/2.1/2.2). So this is NOT a missing-stack problem — it fails higher up.
- Slider = the **`halls`** input device (hall sensors, /dev/input/event2). Kernel
  reports it; nothing in userspace acts on it → "no function attached".
- AI button = part of **`gpio-keys`** (/dev/input/event3). Kernel key event exists;
  likely unmapped in Sailfish.
- Relevant memory: "Camera permission fix — FakePermissionChecker + FakeAppOps in
  services_15_0_0.h blocked camera; needs `m minimediaservice` to apply." Verify
  whether THIS running minimediaservice includes that fix (or the camera is blocked
  by the runtime permission checker again).

## Issue 1 — Camera (deepest; the real feature)
Goal: identify the exact failure when jolla-camera tries to stream.
- Launch jolla-camera fresh and capture its failure: `journalctl --user -b` around the
  launch, the app's stderr, and `/usr/libexec/droid-hybris/system/bin/logcat` filtered
  for camera/gralloc/permission/droidcamsrc/gstreamer.
- Check the gstreamer droid camera source: does `gst-droid`/`droidcamsrc` open the
  provider? Any format/gralloc/EGL errors? Permission-denied from the HAL?
- Confirm whether the FakePermissionChecker/FakeAppOps camera fix is present in the
  running minimediaservice (strings/symbols, or behaviour). Report if the camera opens
  but yields no frames vs fails to open vs permission-denied.
- Do NOT rebuild. If the root cause needs `m minimediaservice` or a source change,
  report that as the finding.

## Issue 2 — Slider (halls / event2)  [needs physical actuation]
- Statically: `cat /proc/bus/input/devices` halls block; check its evbits/swbits
  (what SW_*/KEY_* codes it can emit). Check whether MCE or any daemon references it
  (grep /etc/mce, hall/lid handling, any gpio/slider service).
- Dynamic: run an evdev capture on /dev/input/event2 to a file for ~30s. **Claude will
  coordinate with the user to physically slide the mechanism during that window** — tell
  Claude when you are capturing. Report exactly which event codes fire on open/close.
- Read: is this purely "no userspace handler bound" (expected on a port), and what
  would attaching an action require (MCE mapping vs a small handler)?

## Issue 3 — AI button (gpio-keys / event3)  [needs physical actuation]
- Statically: gpio-keys evbits/keybits; what KEY_ code the AI button is wired to (check
  kernel dts/keylayout if present on device: /system/usr/keylayout, /vendor/usr/keylayout).
- Dynamic: evdev capture on /dev/input/event3 for ~30s. **Claude coordinates the user
  pressing the AI button.** Report the keycode emitted (or none).
- Read: is the keycode emitted-but-unmapped (easy: map in MCE/keymap) or not emitted at
  all (kernel/dts work)?

## Reporting
Terse, factual, per-issue. For the two actuation tests, tell Claude "READY: capturing
event2 for 30s — ask user to slide now" (and same for event3) so Claude can coordinate
timing. End with a per-issue root-cause read and a difficulty/class label (unhandled-input
vs HAL/app-bug vs kernel). Flag decisions as "DECISION NEEDED:". Do not fix anything.
