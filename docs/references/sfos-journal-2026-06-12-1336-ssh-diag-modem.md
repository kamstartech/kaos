# SFOS 5.0.0.76 Modem/Radio Live Diagnostics — TRD-010

**Date:** 2026-06-12  
**Host:** `/home/jimmy/hadk/.tmp/tmux_ssh_run.sh` → tmux pane `0:4.1`  
**Remote session:** `defaultuser@192.168.2.15` (SailfishOS on Xiaomi Mi Mix 3 / perseus)  
**Device time is wrong** — timestamps below are taken from the device kernel log but should be treated as relative only.

---

## 1. Environment verification

```bash
whoami; uname -a; hostname
```

```
defaultuser
Linux localhost 4.9.337-perf-g6d3a382ef236-dirty #30 SMP PREEMPT Sun May 3 16:05:36 CAT 2026 aarch64 GNU/Linux
localhost
```

Root options checked:

```bash
which sudo; sudo -n whoami 2>&1; which devel-su; which su
```

```
sudo: not found
/usr/bin/devel-su
/bin/su
```

- `sudo` is not installed.
- `devel-su` is present but requires a password and fails in non-interactive use (`Auth failed`).
- `su` exists at `/usr/bin/su`; per project guidance it was **not used**.
- `/proc` is mounted `gid=3009,hidepid=2`, so `defaultuser` cannot see system processes (`ps -A` only shows the user’s own processes).
- `pkexec` is available but cannot authorize because the polkit daemon cannot read `/proc/<pid>/status` under `hidepid=2`.

**Conclusion:** root access is **not safely obtainable** from this SSH session. Diagnostics that require `/proc/<pid>` (maps, fd, strace) are blocked.

---

## 2. `qcrild` process status

At the start of the session no `qcrild` PID was visible to `defaultuser` because of `hidepid=2`, but the kernel log showed it had started during boot:

```
[   52.358880] droid-hal-init: starting service 'vendor.qcrild'...
[   52.369310] droid-hal-init: ... started service 'vendor.qcrild' has pid 6525
[   52.419701] droid-hal-startup: DIAG: qcrild PID 6525 domain = u:r:rild:s0
```

The process was confirmed alive with:

```bash
kill -0 6525
# bash: can't kill pid 6525: Operation not permitted
# exit=0   <-- process exists
```

There is no `qcrild.service` in systemd; it is an Android init service started by `droid-hal-init`.

---

## 3. Capturing `qcrild` stderr live

`qcrild.rc` is patched to send stdio to `/dev/kmsg` (droid-hal-debug log confirms `stdio_to_kmsg`). `qcrild` was restarted once to capture startup output, then left running:

```bash
echo 'Stopping qcrild'; /system/bin/setprop ctl.stop vendor.qcrild; sleep 2
echo 'Starting qcrild'; /system/bin/setprop ctl.start vendor.qcrild; sleep 3
```

Result:

```
[ 1083.575731] droid-hal-init: Sending signal 9 to service 'vendor.qcrild' (pid 6525) process group...
[ 1085.595531] droid-hal-init: starting service 'vendor.qcrild'...
[ 1085.605943] droid-hal-init: ... started service 'vendor.qcrild' has pid 48575
[ 1085.775463] SELinux: avc:  denied  { find } for pid=48575 uid=1001 \
    name=android.system.suspend.ISystemSuspend/default \
    scontext=u:r:rild:s0 tcontext=u:object_r:default_android_vndservice:s0 \
    tclass=service_manager permissive=0
```

After the restart the new `qcrild` re-ran modem boot:

```
[ 1085.782957] subsys-restart: __subsystem_get(): Changing subsys fw_name to modem
[ 1085.888056] pil-q6v5-mss 4080000.qcom,mss: MBA boot done
[ 1088.288411] pil-q6v5-mss 4080000.qcom,mss: modem: Brought out of reset
[ 1088.350420] ipc_router_log_msg: Modem QMI Readiness RX cmd:0x2 ADDR:0x0
[ 1088.360985] sysmon-qmi: sysmon_clnt_svc_arrive: Connection established between QMI handle and modem's SSCTL service
```

Then it emitted a QMI IPC-router rejection and a series of read-only property warnings:

```
[ 1088.650416] IPC_RTR: process_new_server_msg: Server 00001002 create rejected, version = 0
...
[ 1089.407887] droid-hal-init: Unable to set property 'ro.ril.oem.sno' from uid:1001 gid:1001 pid:48575: Read-only property was already set
[ 1089.413034] droid-hal-init: Unable to set property 'ro.ril.oem.psno' ... Read-only property was already set
[ 1089.428216] droid-hal-init: Unable to set property 'ro.ril.region' ... Read-only property was already set
[ 1089.428527] droid-hal-init: Unable to set property 'ro.ril.operator' ... Read-only property was already set
[ 1089.428825] droid-hal-init: Unable to set property 'ro.ril.nal' ... Read-only property was already set
[ 1089.829266] droid-hal-init: Unable to set property 'ro.vendor.ril.svlte1x' ... Read-only property was already set
[ 1089.829595] droid-hal-init: Unable to set property 'ro.vendor.ril.svdo' ... Read-only property was already set
```

After this point `qcrild` produced no further kernel output and remained alive (`kill -0 48575` returned `Operation not permitted`).

### Key observations
- `qcrild` does **not** print to logcat (`/var/log/qcril-logcat.log` contains 0 `qcril*`/`radio*`/`ril*` lines; only repeated `libperfmgr` power-HAL crashes).
- Live stderr via `/dev/kmsg` is the usable source, but output is sparse.
- The `IPC_RTR: Server 00001002 create rejected, version = 0` message appears both before and after the restart and correlates with the point where `qcrild` stops producing output.

---

## 4. Binder / hwbinder service state

`binder-list` is not installed on the device. Alternatives used:

### `/system/bin/service list` (binder)

```bash
/system/bin/service list
```

```
Found 0 services:
```

### `/system/bin/lshal` (hwbinder)

```bash
/system/bin/lshal | grep -iE 'radio|sim|ims|phone|config|IRadio'
```

Result: no `IRadio`, `IRadioConfig`, `ISim`, `IImsRadio`, or phone services registered. The only matches are unrelated passthrough implementations:

```
X     ? vendor.qti.hardware.btconfigstore@1.0::I*/* (/vendor/lib64/hw/)
X     ? vendor.qti.hardware.capabilityconfigstore@1.0::I*/* (/vendor/lib64/hw/)
```

The first table of `lshal` (“All HIDL binderized services registered with hwservicemanager”) is **empty**.

### Binder device nodes

```bash
ls -l /dev/binder /dev/hwbinder /dev/vndbinder
```

```
crw-rw-rw- 1 root root 10, 55 /dev/binder
crw-rw-rw- 1 root root 10, 54 /dev/hwbinder
crw-rw-rw- 1 root root 10, 53 /dev/vndbinder
```

The binder nodes are world-accessible; the problem is not node permissions but the absence of registered services.

---

## 5. `/proc/<qcrild_pid>/maps` and `/proc/<qcrild_pid>/fd`

Blocked: `/proc` visibility is restricted by `hidepid=2`. Even though the PIDs are known (`6525`, then `48575`), `/proc/48575/exe`, `/proc/48575/fd`, and `/proc/48575/maps` all return “No such file or directory” for `defaultuser`.

From the startup log, the relevant `libbinder.so` bindings are:

```
TRD-018: bound /vendor/lib/libbinder.so -> /system/lib/libbinder.so
TRD-018: bound /vendor/lib64/libbinder.so -> /system/lib64/libbinder.so
```

---

## 6. `ofono` status and logs

```bash
systemctl status ofono --no-pager -q
```

```
● ofono.service - Telephony service
   Loaded: loaded (/usr/lib/systemd/system/ofono.service; disabled; vendor preset: enabled)
   Active: active (running) since ...
 Main PID: 2027
    Tasks: 8
   Memory: 6.3M
   CGroup: /system.slice/ofono.service
           └─2027 /usr/sbin/ofonod -n --nobacktrace --noplugin=...,ril
```

Ofono plugins directory (`/usr/lib64/ofono/plugins`) contains only:

```
amlplugin.so
binderplugin.so
```

The legacy `ril` plugin is explicitly disabled (`--noplugin=...,ril`), so ofono relies on `binderplugin.so` for HIDL IRadio. The ril config file still points to the legacy socket:

```
[ril_0]
socket=/dev/socket/rild
```

but the plugin is not loaded.

### D-Bus modem enumeration

```bash
dbus-send --system --print-reply --dest=org.ofono / org.ofono.Manager.GetModems
```

```
method return ...
   array [
   ]
```

No modems are exposed.

### Journal access

`journalctl -u ofono` is blocked for `defaultuser`:

```
No journal files were opened due to insufficient permissions.
```

The only kernel-level trace of ofono is:

```
[   34.936276] capability: warning: `ofonod' uses 32-bit capabilities (legacy support in use)
```

---

## 7. Radio properties

```bash
getprop | grep -i radio
```

Key values (excerpt):

```
[persist.radio.imei]: [<redacted>]
[persist.radio.meid]: [<redacted>]
[persist.radio.imei1]: [<redacted>]
[persist.radio.imei2]: [<redacted>]
[persist.radio.multisim.config]: [dsds]
[persist.radio.allow_mock_modem]: [false]
[persist.radio.operating_mode]: [5]
[persist.radio.airplane_mode_on]: [0]
[persist.radio.adb_log_on]: [0]
[persist.radio.report_codec]: [1]
[persist.radio.enableadvancedscan]: [false]
[persist.radio.apm_sim_not_pwdn]: [1]
[vendor.radio.db_upgrade]: [1]
[persist.vendor.radio.msim.stackid_0]: [0]
[persist.vendor.radio.msim.stackid_1]: [1]
[persist.vendor.radio.stack_id_0]: [0]
[persist.vendor.radio.stack_id_1]: [1]
[persist.vendor.radio.force_on_dc]: [true]
[persist.vendor.radio.flexmap_type]: [none]
[persist.vendor.radio.sglte_target]: [0]
```

`droid-getprop` exists but produced no output for this query.

---

## 8. Device nodes `/dev/radio*`, `/dev/qrt*`, `/dev/smd*`

```bash
ls -l /dev/radio* /dev/qrt* /dev/smd* 2>&1
```

```
ls: /dev/radio*: No such file or directory
ls: /dev/qrt*: No such file or directory
crw-rw---- 1 radio  radio     245, 7 /dev/smd11
crw-rw---- 1 bluetooth bluetooth 245, 5 /dev/smd7
crw------- 1 root     root      245, 6 /dev/smd8
crw-r----- 1 radio    radio     245, 4 /dev/smdcntl8
```

No legacy `/dev/radio` or `/dev/qrt*` nodes. SMD nodes are present and owned by `radio`/`bluetooth`.

---

## 9. `qseecomd` status

```bash
dmesg | grep -E "vendor.qseecomd|qseecomd"
```

```
[   39.781403] droid-hal-init: starting service 'vendor.qseecomd'...
[   39.802625] droid-hal-init: ... started service 'vendor.qseecomd' has pid 4145
[   39.895531] droid-hal-init: service 'vendor.qseecomd' requested start, but it is already running (flags: 2052)
```

`qseecomd` loaded its trustlets successfully:

```
[   39.74927] QSEECOM: qseecom_load_app: App (eseservi) ... now loaded
[   39.874927] QSEECOM: qseecom_load_app: App (mlipay) ... unloaded
[   40.45579] QSEECOM: qseecom_load_app: App (soter64) ... now loaded
```

No exit/crash messages for `vendor.qseecomd`; it is running.

---

## 10. Additional context: SELinux / hwservicemanager

The kernel audit log shows SELinux is effectively **enforcing** for the Android service_manager despite the startup script reporting `/sys/fs/selinux/enforce = 0`:

```bash
cat /sys/fs/selinux/enforce; /system/bin/getenforce
```

```
0
Enforcing
```

Every HAL service that tries to register with `hwservicemanager` is denied, then crashes with `SIGABRT`:

```
SELinux: avc:  denied  { add } for pid=... name=android.hardware.health.IHealth/default \
    scontext=u:r:hal_health_default:s0 tcontext=u:object_r:default_android_vndservice:s0 \
    tclass=service_manager permissive=0
...
droid-hal-init: Service 'vendor.health-default' (pid ...) received signal 6
```

The same pattern is observed for power-HAL, vibrator, NFC, light, memtrack, DRM, credstore, and system_suspend. The `system_suspend` service that `qcrild` tries to `find` is among the crashing services.

---

## 11. Interpretation

1. **`qcrild` is alive but silent.** It starts, boots the Qualcomm modem (MBA done, modem out of reset, QMI readiness), and then stalls after `IPC_RTR: Server 00001002 create rejected, version = 0` and read-only property warnings.
2. **No HIDL radio services are registered.** `lshal` shows an empty service table; `service list` shows 0 binder services. This is why `ofono`’s `binderplugin` cannot find `IRadio` / `IRadioConfig` and reports no modems.
3. **The immediate systemic cause is SELinux.** Kernel AVCs show `permissive=0` and every vendor HAL service is denied `{ add }` to `service_manager` with context `default_android_vndservice`, causing them to abort. `qcrild` itself is denied `{ find }` for `android.system.suspend.ISystemSuspend/default`.
4. **The permissive-mode setup is not sticking.** `/sys/fs/selinux/enforce` reads `0`, but `getenforce` and the audit log disagree. Either the permissive write is being reset by `droid-hal-init` policy load, or the two views are coming from different namespaces/LSM states.
5. **QMI IPC-router may be a secondary blocker.** The repeated `Server 00001002 create rejected, version = 0` around the point where `qcrild` goes silent suggests `qcrild` cannot register its QMI server with the IPC router, which likely prevents it from ever reaching the HIDL registration phase.

---

## 12. Recommended next steps for TRD-010

1. **Resolve the SELinux enforcing state first.** This is the highest-impact blocker:
   - Confirm when `/sys/fs/selinux/enforce` is being reset (race with `droid-hal-init` policy load?).
   - Either make the permissive setting persist across policy load, or add the missing sepolicy rules that allow vendor HAL domains (`hal_*_default`, `rild`, `system_suspend`, etc.) to `{ add find }` services in `default_android_vndservice` / `hwservicemanager`.
   - Verify with `getenforce` and by watching AVC `permissive=1` (denials allowed) or no new denials.

2. **Investigate the QMI IPC-router rejection.**
   - Determine what QMI service/instance `Server 00001002` represents.
   - Check whether the rejection is caused by an already-registered server, a missing QMI service ID mapping, or an SELinux/IPC-router permission issue.
   - Root access (`/proc/<qcrild_pid>/fd`, `strace`) is needed here; use the NetHunter root bridge on port 30000 if it can be started from a privileged context.

3. **Capture verbose `qcrild` logging.**
   - Once root is available, attach `strace -f -e trace=write,binder -p <qcrild_pid>` for a short window, or run `qcrild` manually with stderr redirected to a temp file.
   - Also enable `persist.radio.adb_log_on=1` if safe and restart `qcrild` to see whether logd output appears.

4. **Verify `ofono` plugin configuration.**
   - `/etc/ofono/ril_subscription.conf` still references the legacy `/dev/socket/rild`, but the `ril` plugin is disabled and only `binderplugin.so` is present. Ensure `binderplugin` is configured for the correct slot/IRadio instance and that it is not blacklisted.

5. **Check `hwservicemanager` health.**
   - It is running and `lshal` can talk to it, but with no registered services. Once SELinux is fixed, re-run `lshal` and confirm `IRadio`, `IRadioConfig`, `ISim`, and `IImsRadio` appear.

---

## 13. Blockers / risks encountered

- **No root access from SSH.** `devel-su` requires an interactive password; `pkexec` is broken under `hidepid=2`; `/proc` is `hidepid=2,gid=3009`. This blocked `/proc/<pid>/maps`, `/proc/<pid>/fd`, `strace`, and `journalctl -u ofono`.
- **Wrapper timing for slow commands.** The `tmux_ssh_run.sh` wrapper sends an `END` marker immediately after the command string, so output from slow pipelines (e.g., `grep` in multi-MB logs) often appears after the marker and is not returned by the wrapper. For those commands the pane output was read directly with `tmux capture-pane`.
- **`qcrild` was restarted once.** It came back up as pid `48575` and modem boot re-ran successfully. The service was left running; original state is restored.
- **No permanent changes were made.** No config files were edited; only read-only inspection and one controlled `ctl.stop`/`ctl.start` cycle of `vendor.qcrild` were performed.
