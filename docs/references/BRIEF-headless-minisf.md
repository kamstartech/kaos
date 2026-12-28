# Brief: make minisf (camera SurfaceFlinger) coexist with lipstick — fix black screen

Claude diagnosed; you (kimi) implement under Claude's direction. Investigate and
PROPOSE before changing anything load-bearing; stop at each REPORT/PROPOSAL for
Claude's decision. Claude owns fix decisions.

## The problem (confirmed from logs)
The camera work added `minisf` (a SurfaceFlinger instance) + `minimedia` to the
Sailfish boot (`droid-hal-startup.sh`: `for svc in ... minimedia minisf`, plus
`mkdir /data/misc/camera` and chcon labeling). On perseus **lipstick is the
EXCLUSIVE HWComposer client** (this is the whole basis of the working display —
the QT_QPA_FORCE_HWC2=1 dual-instance fix). `minisf` starting a second
SurfaceFlinger fights lipstick for the display → no compositor registers → MCE
logs `no compositor; going to logical off` → **black screen**. Evidence in the
Sailfish journal: `started service 'minisf' has pid 5564`, SurfaceFlinger service
add, then `mce: no compositor; going to logical off`; `init-done`/`oneshot-root`
killed by signal. Aggravator: `/data` in Sailfish is a **64MB tmpfs** (long-standing,
for modem) and the media stack writes big files there → repeated `No space left on
device` (42/31/25MB allocations). Net: display dead + session killed.

The libhybris linker change is NOT the cause (HWComposer itself loads fine).

## Goal
Camera gets whatever SurfaceFlinger/binder service it actually needs, WITHOUT
grabbing the display or exhausting /data, so lipstick keeps the compositor and the
screen works. Keep all camera *source* work; change only HOW/WHETHER minisf runs.

## Device access (currently unusable / black screen)
- Device is in **Android** now: `adb -s ae712b83` (adb root works). Edit the Sailfish
  rootfs at `/data/.stowaway/sailfish/...` directly via adb — no rebuild for scripts/configs.
- Boot to Sailfish to test: `adb reboot hybridos,sailfish`. Back to Android: plain
  reboot from Android lands there.
- SSH to Sailfish (192.168.2.15) is flaky right now because broken boots reset
  `/home/defaultuser` perms; Claude already put valid keys (id_rsa+id_ed25519) in
  the rootfs authorized_keys. Once the boot COMPLETES normally, key auth should work.
  While iterating, prefer adb + pull logs; don't fight SSH.
- Logs (persist on disk): `/data/.stowaway/sailfish/var/log/droid-hal-debug.log`,
  `.../droid-hal-kmsg.log`, `.../var/log/journal/*/system.journal` (pull + `journalctl --file`).
- No ROM builds. If the proper fix needs a droidmedia rebuild, STOP and flag it for the user.

## Phase 0 — Restore a working baseline FIRST (do immediately)
Get the screen and access back so you can iterate:
- In `hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh`, remove
  `minimedia` and `minisf` from the `for svc in ...` start list (leave the chcon
  labeling and /data/misc/camera — harmless). Push the edited script to the device
  rootfs, `adb reboot hybridos,sailfish`, confirm the SCREEN COMES BACK (ping +
  droid-hal-debug shows compositor, ideally SSH works). This both restores the
  device AND proves the diagnosis. REPORT 0 with the result.

## Phase 1 — Investigate the real fix (no load-bearing changes)
Answer, with evidence:
1. Does the camera path (jolla-camera → gst-droid/droidcamsrc, and minimediaservice
   /cameraservice) ACTUALLY need `minisf`/SurfaceFlinger at all? Or does it only need
   `minimedia` (cameraservice) + gralloc + a local BufferQueue? If minisf is not
   required, the fix is simply: never start it. Verify by testing camera with
   minimedia-only (minisf disabled).
2. If minisf IS needed: why does it grab the display? Inspect droidmedia's
   minisfservice / libminisf (hybris/mw/droidmedia-localbuild or external/droidmedia):
   how it constructs SurfaceFlinger, whether it opens the composer HAL / becomes HWC
   client / takes DRM master. Find the headless lever — SF properties, a "no display"
   / binder-only init path, or a droidmedia option. (Android SF can run providing
   ISurfaceComposer for BufferQueues without owning a display.)
3. The 64MB tmpfs /data: what writes the big files (minimedia? camera?)? Can
   /data/misc/camera and media scratch point at real rootfs storage instead of the
   tmpfs, or does the tmpfs need to be larger? Note that tmpfs consumes RAM.
**PROPOSAL:** exact mechanism to (a) keep the display (minisf headless or omitted)
and (b) avoid /data exhaustion. STOP for Claude's approval before implementing.

## Phase 2 — Implement + validate (after Claude approves)
- Apply in source (`hybris/droid-configs/sparse/...`, correct exec bits, survives
  clean deploy). Deploy to device, reboot to Sailfish.
- MUST verify BOTH: (a) screen works — lipstick compositor up, MCE not "logical off";
  (b) camera prerequisite present — whatever binder service the camera needs is
  registered (e.g. media.camera via minimedia), without a second display owner.
- Confirm no `No space left`, no signal-killed init-done, system reaches a normal
  state. REPORT with evidence. Do not claim camera "works" end-to-end unless you can
  actually stream — separate concern; the bar here is display-safe + camera unblocked.

## Reporting
Terse, factual, evidence-backed. Flag "DECISION NEEDED:" / "PROPOSAL" / "REPORT N".
Stop for Claude at each. Don't touch .agents/. Don't revert Claude's or the user's
non-camera changes.
