# Investigation Brief: SailfishOS boot-hang (booster-silica-media)

You (kimi) do the hands-on investigation and report findings. Claude makes the
fix decisions. **Investigate and report back BEFORE changing any source file or
choosing a fix.** Work in phases; stop at each "REPORT" and wait.

## Context (read first)
- Full confirmed diagnosis: `docs/references/DIAGNOSIS-boot-hang-2026-07-05.md`. Read it.
- One-line summary: system never reaches `running` because
  `booster-silica-media.service` (user unit) is stuck `activating (start)`. Its
  drop-in `99-pidfile-fix.conf` forces `Type=oneshot`, but its ExecStart
  (`invoker … --daemon`) does not exit, so systemd waits forever. That blocks
  user-session.target → the `/run/user-session/user-init-done.flag` is never
  created → system `init-done.service` blocks → graphical/multi-user.target never
  activate.
- `booster-silica-qt5.service` has the SAME drop-in but starts fine (its invoker
  exits). The difference between the two boosters is the crux.

## Device access (the only test unit — one physical Mi Mix 3 in SailfishOS)
- Shell: `sshpass -p '1234567890' ssh defaultuser@192.168.2.15 '<cmd>'`
- Root: wrap with `echo 1234567890 | devel-su sh -c '<cmd>'`
- User systemd: prefix `export XDG_RUNTIME_DIR=/run/user/$(id -u);` then `systemctl --user …`
- If SSH times out, the device may be rebooting; retry for ~2 min. Do NOT nc/bridge.

## Hard constraints
- **Do NOT run ROM builds** (`mka`, `m`, `build_packages.sh`, `--mic`). This is
  config-only; only the user builds the ROM. If you think a build is needed, STOP
  and report.
- **Source before deploy**: the permanent fix lives in
  `hybris/droid-configs/sparse/usr/lib/systemd/user/…`. Test on the device with
  revertible drop-in overrides first; only edit source after Claude picks the fix.
- **Non-destructive on device**: back up any file you replace; keep changes revertible.
- Do NOT touch `.agents/`.
- Device data is disposable EXCEPT do not factory-reset or wipe.

## Phase 1 — Understand WHY the drop-in exists and WHY media hangs (no changes)
Answer, with evidence:
1. Why was `99-pidfile-fix.conf` added? Check `git log`/`git blame` on
   `hybris/droid-configs/sparse/usr/lib/systemd/user/booster-silica-media.service.d/99-pidfile-fix.conf`
   and the qt5 one; run `memory search "booster silica pidfile"` and
   `memory search "booster-silica-media boot hang"`. What original problem did it fix?
2. What is different between booster-silica-media and booster-silica-qt5 that makes
   the media invoker NOT exit while qt5 exits? Inspect both unit files, the
   `booster-silica-session.path`/`.service` deps, and the running invoker
   (`/proc/<pid>/stack`, `/proc/<pid>/wchan`, what it's blocked on). Look at
   mapplauncherd/invoker `--daemon` fork behavior.
3. Is the drop-in still needed at all, or was it a workaround for a pidfile problem
   that has another correct fix? Confirm the stock (no-drop-in) unit's Type/PIDFile.
**REPORT 1** to Claude: answers to 1–3 + your read on the candidate fixes. Wait for Claude.

## Phase 2 — Test candidate fixes LIVE on the device (revertible), do not touch source yet
Claude will tell you which candidate(s) to test. Likely candidates:
- (a) Remove the drop-in → stock `Type=forking` + `PIDFile`. Does the booster reach
  `active`? Does the original pidfile symptom return?
- (b) `Type=forking` but with the drop-in's PIDFile clearing / a corrected PIDFile.
- (c) other (Type=simple/notify, or fixing invoker invocation).
For each candidate: apply as a user drop-in override on the device, `systemctl --user
daemon-reload`, restart `booster-silica-media.service`, then check:
- `systemctl --user status booster-silica-media.service` reaches `active`
- `/run/user-session/user-init-done.flag` gets created
- `systemctl is-system-running` (root) progresses toward `running`
- `multi-user.target`/`graphical.target` become `active`
A full validation likely needs a **reboot** (`adb reboot hybridos,sailfish` from
Android, or coordinate with the user) — note whether a live restart is sufficient or
a reboot is required.
**REPORT 2** to Claude: which candidate works, with the evidence above. Wait for Claude's fix decision.

## Phase 3 — Apply chosen fix to source + validate (only after Claude decides)
- Edit the source under `hybris/droid-configs/sparse/…` as Claude specifies.
- Deploy to device, reboot, confirm `systemctl is-system-running` = `running` and all
  three targets active, flag present, no new failed units.
- Also note (do not fix unless told): `droid-bootctl.service` fails status=70
  ("Failed to get bootctl module") — report if it blocks anything.
**REPORT 3**: final state.

## Reporting format
Keep reports terse and factual (command + key output). Post them as your normal
output in this window; Claude reads this window. Flag any decision point explicitly
as "DECISION NEEDED:".
