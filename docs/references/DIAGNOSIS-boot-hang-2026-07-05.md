# SailfishOS Diagnosis — perseus, 2026-07-05

Boot inspected: uptime 4–7 min, release 5.0.0.76. Facts only.

## Summary state
- `systemctl is-system-running` (system) = **starting** (never reaches running).
- `multi-user.target`, `graphical.target`, `user-session.target` = **inactive**.
- User manager (`--user`) = running, but with incomplete start jobs.

## Root-cause chain (confirmed)
1. **`booster-silica-media.service` (user) is stuck `activating (start)`** for 7+ min.
   - Main unit: `Type=forking`, `ExecStart=/usr/bin/invoker --type=silica-session -o /usr/libexec/mapplauncherd/booster-silica-media --daemon`, `PIDFile=%t/mapplauncherd/silica-media.pid`.
   - Drop-in `/usr/lib/systemd/user/booster-silica-media.service.d/99-pidfile-fix.conf` overrides `Type=oneshot`, `RemainAfterExit=yes`, `PIDFile=`, `Restart=no`.
   - `Type=oneshot` requires the ExecStart process to exit before the unit is "started". Main PID 5215 (`invoker`) is still alive → systemd waits indefinitely.
   - Same drop-in exists on `booster-silica-qt5.service`; there the invoker exited (`active (exited) 0/SUCCESS`). The hang is specific to booster-silica-media, whose invoker process does not exit.
2. The incomplete `booster-silica-media` start job blocks the **user-session.target** transaction → `user-session-init-done.service` stays **waiting** → flag `/run/user-session/user-init-done.flag` is **not created** (`/run/user-session/` is empty).
3. System unit **`init-done.service`** is `activating (start-pre)`; its `ExecStartPre=/usr/lib/startup/wait-for-file /run/user-session/user-init-done.flag` (PID 4101) blocks on the missing flag.
4. `init-done.service` is a dependency of `graphical.target`/`multi-user.target` → both never activate → system stays **starting**.

## Downstream units blocked (state: waiting, never started)
- System: `policies-setup.service`, `oneshot-root-late.service`, `rich-core-early-collect.service`, `oneshot-user-late-privileged@100000.service`.
- User: `user-session-init-done.service`, `post-user-session.target`, `post-user-session-init-done.service`, `oneshot-user-late.service`, `tracker-miner-fs-3.service`, `contactsd.service`, `jolla-alarm-ui-notifications.service`, `booster-qt5-signal.service`.

## Other failed unit
- **`droid-bootctl.service`** = failed, `status=70`, log: "Failed to get bootctl module" / "Marking boot as successful". Unit is `disabled`; Android boot_control HAL not present. No dependency blocks observed from this failure.

## Confirmed working (facts)
- Display: lipstick running (pid 4818), `QT_QPA_PLATFORM=hwcomposer`, `QT_QPA_FORCE_HWC2=1`; wayland socket `/run/display/wayland-0` present; HWComposer service `composer@2.3-service` running (pid 2957).
- Audio: `droid_card.primary` loaded; sinks `sink.primary_output`, `sink.deep_buffer` (s16le); default sink = `sink.primary_output`. (`adsp-audio-wait-and-load.sh` chmod 755 fix in effect this boot.)
- Fingerprint: `init.svc.fingerprint-2-1 = running`.
- USB: `rndis0` = 192.168.2.15/24.
- Wi-Fi: `wlan0` = 192.168.1.168/24.
- Sensors: `sensorfwd` active.

## Source-tree locations of the implicated files
- `hybris/droid-configs/sparse/usr/lib/systemd/user/booster-silica-media.service.d/99-pidfile-fix.conf`
- `hybris/droid-configs/sparse/usr/lib/systemd/user/booster-silica-qt5.service.d/99-pidfile-fix.conf`
