# Report: upstream + sister-device comparison (gmp-generate-info, minimedia/minisf boot integration)

Research-only. No source was edited and no device was changed.

---

## Part A — Upstream comparison

### 1. `droid-hal-startup.sh` upstream/template version

The only locally present upstream/generic template is:

- `/home/jimmy/hadk/hybris/droid-configs/droid-configs-device/sparse/usr/bin/droid/droid-hal-startup.sh` (206 lines)

Its boot-start loop (lines 171–181) is:

```sh
# Explicitly start HAL services that were disabled by class_start main removal.
# Audio and vibrator are in class main/late_start, so they don't auto-start.
for svc in vendor.audio-hal vendor.qti.vibrator; do
    if [ -x /system/bin/setprop ]; then
        /system/bin/setprop ctl.start "$svc" 2>/dev/null && log "Started $svc via setprop"
    elif [ -x /vendor/bin/setprop ]; then
        /vendor/bin/setprop ctl.start "$svc" 2>/dev/null && log "Started $svc via setprop"
    else
        log "setprop not found, cannot start $svc"
    fi
done
```

**Finding:** The upstream/template `droid-hal-startup.sh` does **not** start `minimedia` or `minisf` at boot. It starts only `vendor.audio-hal` and `vendor.qti.vibrator`.

The `sparse-10` through `sparse-16` directories contain service overrides and helper scripts but **no** alternate `droid-hal-startup.sh`.

### 2. Perseus current `droid-hal-startup.sh`

File: `/home/jimmy/hadk/hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh` (1026 lines)

It still labels the droidmedia binaries (lines 133–156):

- `libdroidmedia.so`, `libminisf.so`, `libdroidmedia_binder_compat.so` → `system_lib_file`
- `minimediaservice` → `mediaserver_exec`
- `minisfservice` → `surfaceflinger_exec`

It still prepares the camera directory (lines 898–904):

```sh
# PHASE 0 HEADLESS-MINISF FIX: minimedia+minisf are temporarily removed from the
# boot start list because minisf grabs the HWComposer display from lipstick.
# See docs/references/BRIEF-headless-minisf.md.

# minimediaservice needs /data/misc/camera to exist with the right owner before it
# starts, otherwise media.camera never registers. Android normally creates this via
# init.rc post-fs-data, but that step does not run in the hybris namespace.
mkdir -p /data/misc/camera
chmod 0771 /data/misc/camera
chown system:camera /data/misc/camera
log "Ensured /data/misc/camera exists (system:camera 0771)"
```

But the active boot-start loop (lines 906–914) is:

```sh
for svc in vendor.nv_mac vendor.cnss-daemon vendor.qti.vibrator vendor.qcrild vendor.qcrild2 vendor.adsprpcd; do
    if [ -x /system/bin/setprop ]; then
        /system/bin/setprop ctl.start "$svc" 2>/dev/null && log "Started $svc via setprop"
    elif [ -x /vendor/bin/setprop ]; then
        /vendor/bin/setprop ctl.start "$svc" 2>/dev/null && log "Started $svc via setprop"
    else
        log "setprop not found, cannot start $svc"
    fi
done
```

**Finding:** The current perseus `droid-hal-startup.sh` does **not** start `minimedia`/`minisf` at boot. The "PHASE 0 HEADLESS-MINISF FIX" already removed them. The script only keeps the SELinux labeling and `/data/misc/camera` setup.

Git history confirms `minimedia` was once in the loop (`git log -p ... | grep '+for svc in ... minimedia'`) but is no longer present in HEAD.

### 3. `gmp-generate-info.sh`

**Local source:** Not found anywhere under `/home/jimmy/hadk`. The only local matches are the brief documents themselves (`BRIEF-upstream-comparison.md`, `BRIEF-headless-minisf.md`).

**Cached RPMs:** Checked `/home/jimmy/hadk/droid-local-repo/perseus/*.rpm` and `~/.scratch`. No RPM owns `gmp-generate-info.sh` or any `/usr/lib/oneshot.d/gmp*` path.

**Upstream repos:** No cached `droid-hal-configs`, `droid-config-common`, or upstream gecko/qtmozembed packaging source is present in `.repo/`. Only `droid-hal-version-perseus` is present, and it contains no references to `gmp-generate-info`.

**Device-log evidence:** The script does run on the device as `/etc/oneshot.d/0/gmp-generate-info.sh`, but the observed behavior is a **quick failure**, not a hang:

```
Mär 11 17:15:46 Mix3 root[1794]: rich-core: arguments: --pid=1726 --signal=6 --name=generate-info
Mär 11 17:15:46 Mix3 oneshot[1704]: oneshot: /etc/oneshot.d/0/gmp-generate-info.sh - FAIL
Mär 11 17:15:46 Mix3 systemd[1]: Started Oneshot stuff for root.
Mär 11 17:15:46 Mix3 start-autologin[1821]: Starting autologin for 100000
```

The `generate-info` process was killed by SIGABRT (signal 6). Despite the FAIL, `oneshot-root.service` reached `Started Oneshot stuff for root` and `start-autologin.service` started immediately.

There is a perseus drop-in that mentions gmp-generate-info:

- `/home/jimmy/hadk/hybris/droid-configs/sparse/etc/systemd/system/oneshot-root.service.d/10-wait-for-droid-hal.conf`

```ini
[Unit]
# Ensure /apex is activated before GMP generate-info runs (it needs libandroidicu.so).
After=droid-hal-init.service
```

This suggests the script depends on `/apex/com.android.i18n` being active. On the logged boot, `apexd-bootstrap` partially failed (`Failed to activate 3 APEX packages`), which may explain the gmp-generate-info crash.

**Finding:** `gmp-generate-info.sh` is **not present in local source**. Its RPM ownership and whether it is stock vs. perseus-specific are **UNKNOWN — no local reference found**. The device logs show it fails fast (SIGABRT) and does **not** block `oneshot-root.service` or `start-autologin` on the boots examined.

---

## Part B — Sister-device comparison (SDM845 / hybris-15/16)

### Local device-tree scan

No other SailfishOS device port is checked out under `/home/jimmy/hadk`.

| Path | What it is |
|------|------------|
| `device/xiaomi/perseus` | Only local SailfishOS device tree |
| `device/xiaomi/sdm845-common` | LineageOS common tree, not a SailfishOS port |
| `hybris/droid-configs` | perseus-specific droid-configs repo |
| `hybris/droid-hal-version-perseus` | perseus-specific version package |

Manifest files contain no sister-device remotes:

- `.repo/local_manifests/roomservice.xml` — only generic hardware projects (`hardware/xiaomi`, `hardware/sony/timekeep`, `hardware/samsung`) and `device/xiaomi/sdm845-common`
- `.repo/manifests/snippets/lineage.xml` — generic LineageOS/qcom projects

### Per-device findings

#### `perseus` (Xiaomi Mi Mix 3)

- `droid-hal-startup.sh` does **not** start `minimedia`/`minisf` at boot in current HEAD (see Part A).
- It still labels them with `chcon` and creates `/data/misc/camera`.
- `droid-hal-init` parses their `.rc` files (`minimediaservice.rc`, `minisfservice.rc`) but does not start them because `class_start main` is removed from `init.rc`.
- No udev rules or systemd socket/D-Bus activation for them was found.
- The only systemd mention is the perseus-slider service that can launch/kill `jolla-camera`; it does not start `minisf`/`minimedia`.

#### `droid-configs-device` (upstream/generic template)

- `droid-hal-startup.sh` has no `minimedia`/`minisf`/`droidmedia` references at all.
- It starts only `vendor.audio-hal` and `vendor.qti.vibrator`.
- No `/data/misc/camera` setup.

#### `sdm845-common` (LineageOS only)

- No `droid-hal-startup.sh`, no SailfishOS config, no `minimedia`/`minisf` references.
- Mentions other Xiaomi SDM845 codenames (`dipper`, `equuleus`, `perseus`, `ursa`, `beryllium`) only in LineageOS-specific code.

#### `beryllium`, `dipper`, `polaris`, `wayne`, `fajita`, `enchilada`, `guacamole`, `cepheus`, `tissot`, etc.

- **No source trees present** under `/home/jimmy/hadk/device/` or `/home/jimmy/hadk/hybris/`.
- **No remotes** in any manifest.
- For every item: `UNKNOWN — no local reference found`.

---

## Part C — Synthesis

### 1. Is `gmp-generate-info.sh` stock or perseus-specific?

**UNKNOWN — no local reference found.** It is not in the local source tree, not in any cached RPM, and no upstream packaging source is cached. The script does execute on the device (path `/etc/oneshot.d/0/gmp-generate-info.sh`), so it is installed by some RPM in the rootfs, but that RPM is not present in local caches.

### 2. Does the current boot hang match the brief's hypothesis?

**No, based on the available logs.** The brief hypothesizes that `gmp-generate-info.sh` hangs `oneshot-root.service`, which blocks `start-autologin`, causing black screen / no user account. The device journals show:

- `gmp-generate-info.sh` fails fast (SIGABRT) at boot.
- `oneshot-root.service` still reaches `Started Oneshot stuff for root`.
- `start-autologin.service` starts immediately afterwards.

The separately diagnosed black-screen/no-user boot hang (`DIAGNOSIS-boot-hang-2026-07-05.md`) is attributed to `booster-silica-media.service` hanging in user-session startup, not to `gmp-generate-info.sh`.

Therefore, **the premise that `minimedia`/`minisf` at boot break `gmp-generate-info.sh` is not supported by local logs**. The current perseus source already has `minimedia`/`minisf` removed from the boot-start list.

### 3. Do reference devices start a second SurfaceFlinger unconditionally at boot?

**No local reference does.**

- The upstream `droid-configs-device` template does not start `minimedia`/`minisf`.
- The current perseus source does not start them.
- No sister SailfishOS port source is available locally to confirm or deny the pattern elsewhere.

The only local evidence of an unconditional second SurfaceFlinger is the earlier perseus state described in `BRIEF-headless-minisf.md`, which was intentionally reverted because `minisf` grabbed the HWComposer display from lipstick.

### 4. Proposal for perseus

Given the evidence:

1. **Do not restore `minimedia`/`minisf` to the unconditional boot-start list.** They are already removed, and upstream/generic templates never had them there.
2. **Do not chase `gmp-generate-info.sh` as a boot-hang root cause** unless new logs show it actually hanging (current logs show a fast SIGABRT that does not block the boot transaction). If the SIGABRT is undesirable, debug it separately; it appears to be an APEX-activation dependency issue (`libandroidicu.so` from `/apex/com.android.i18n`).
3. **If camera requires `minimedia`/`minisf`**, investigate an on-demand or headless path rather than unconditional boot start:
   - Test whether camera works with `minimedia` only and `minisf` omitted entirely.
   - If `minisf` is required, investigate a headless/minimal SurfaceFlinger mode that registers `ISurfaceComposer`/`BufferQueue` services without opening the display HWC/DRM path.
   - Consider socket/D-Bus activation that starts `minisf` only when a camera application opens the camera stack, and stops it when done.

**Recommended next step:** Validate the current boot behavior (with `minimedia`/`minisf` already removed from the boot list) against the actual black-screen symptom, and separately test camera with `minimedia`-only to determine whether `minisf` is needed at all.

---

## Evidence inventory

| Claim | Evidence |
|-------|----------|
| Upstream template does not start minimedia/minisf | `hybris/droid-configs/droid-configs-device/sparse/usr/bin/droid/droid-hal-startup.sh:171-181` |
| Perseus current source does not start minimedia/minisf | `hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh:891-914` |
| Perseus labels droidmedia binaries | `hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh:133-156` |
| Perseus prepares `/data/misc/camera` | `hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh:898-904` |
| minimedia/minisf were once in perseus boot loop | `git log -p ...` shows `+for svc in ... minimedia` |
| gmp-generate-info.sh not in local source | Greps across entire `/home/jimmy/hadk` and `~/.scratch` found nothing |
| gmp-generate-info.sh not in cached RPMs | `rpm -qlp` over `/home/jimmy/hadk/droid-local-repo/perseus/*.rpm` found nothing |
| gmp-generate-info.sh fails fast on device | `device-logs/sfos-boot-20260611-223000/.../system.journal`: `oneshot: /etc/oneshot.d/0/gmp-generate-info.sh - FAIL` plus rich-core SIGABRT |
| oneshot-root.service and start-autologin still proceed | Same journal: `Started Oneshot stuff for root.` and `start-autologin[1821]: Starting autologin for 100000` |
| No sister SailfishOS ports present | `.repo/project.list`, `.repo/local_manifests/roomservice.xml`, `device/` and `hybris/` scans |
| Upstream gecko/qtmozembed packaging not cached | `.repo/` scan found no `droid-hal-configs`, `droid-config-common`, or related packaging source |

---

## Constraints respected

- No ROM builds.
- No source edits.
- No device changes.
- `.agents/` untouched.
- Network not used; all findings are from local/cached sources under `/home/jimmy/hadk` and `~/.scratch`.


---

## Addendum — OnePlus 6 (`enchilada`), same SDM845 SoC

The OnePlus 6 SailfishOS port (`VerdandiTeam/droid-config-enchilada`, formerly `sailfish-oneplus6/droid-config-enchilada`) is checked-out source for the same Snapdragon 845 generation as perseus. It is **not present locally**; the information below comes from the public GitHub repository.

### Repository

- HTML: [VerdandiTeam/droid-config-enchilada](https://github.com/VerdandiTeam/droid-config-enchilada)
- Default branch: `hybris-16.0`
- `droid-configs-device` submodule: `mer-hybris/droid-hal-configs` @ `fa339dea81aa201d4e6ac808836e85a650b8d37b`

### `droid-hal-startup.sh`

The enchilada repo has **no per-device `droid-hal-startup.sh` override**. It relies entirely on the upstream `droid-configs-device` template:

- File: `mer-hybris/droid-hal-configs/sparse/usr/bin/droid/droid-hal-startup.sh` @ `fa339dea...`
- Content (verbatim):

```sh
#!/bin/sh
cd /
touch /dev/.coldboot_done

export LD_LIBRARY_PATH=

# Save systemd notify socket name to let droid-init-done.sh pick it up later
echo $NOTIFY_SOCKET > /run/droid-hal/notify-socket-name

# Use exec nohup since systemd may send SIGHUP, but droid-hal-init doesn't
# handle it. This avoids having to modify android_system_core, which would
# require different handling for every different android version.
exec nohup /sbin/droid-hal-init
```

**Key difference from perseus:** enchilada does **not** strip `class_start main` from `init.rc`, does **not** selectively start individual HAL services, and does **not** manually manage `/data/misc/camera` or linkerconfig. It lets Android init run its normal service-start sequence.

### Disabled services

`sparse/usr/libexec/droid-hybris/system/etc/init/disabled_services.rc` disables stock Android services that would conflict with SailfishOS:

```ini
service audioserver audioserver_HYBRIS_DISABLED
    disabled
    override
service cameraserver cameraserver_HYBRIS_DISABLED
    disabled
    override
service media mediaserver_HYBRIS_DISABLED
    disabled
    override
service surfaceflinger surfaceflinger_HYBRIS_DISABLED
    disabled
    override
service vendor.audio-hal-2-0 audio-hal_HYBRIS_DISABLED
    disabled
    override
... (and others)
```

**Important:** `minimedia`, `minisf`, and `miniaf` are **not** in the disabled list.

### How `minimedia`/`minisf` start on enchilada

Because:

1. `droid-hal-startup.sh` simply execs `/sbin/droid-hal-init`;
2. `init.rc` still contains `class_start main` (nothing strips it);
3. `disabled_services.rc` does **not** disable `minimedia`/`minisf`;
4. The droidmedia RPM installs `minimediaservice.rc` and `minisfservice.rc` as `class main` services;

`minimedia` and `minisf` are started **unconditionally at boot** as part of Android init's normal `class_start main`.

This is corroborated by SailfishOS boot logs from various devices (including enchilada-era hardware) that show:

```
droid-hal-init: starting service 'minimedia'...
droid-hal-init: starting service 'minisf'...
droid-hal-init: starting service 'miniaf'...
```

(Source: public SailfishOS boot logs indexed by web search, e.g., [hanslub.org boot log](https://hanslub.org/pub/Jolla/boot-without-statusbar.log) and [Rodrigosolari gist](https://gist.github.com/Rodrigosolari/b57b868f35ca2c16ed3dc10b75412838).)

### Camera / display coexistence

The enchilada repo does not contain any special headless-minisf logic or camera-on-demand activation. The working assumption of that port is that `minisf` (the droidmedia SurfaceFlinger wrapper) can run alongside lipstick without seizing the display. This is likely because:

- enchilada is a **hybris-16.0 / Android 9** port, where the display/composer architecture differs from perseus's Android 15 / `QT_QPA_FORCE_HWC2=1` dual-instance fix;
- perseus explicitly makes lipstick the **exclusive HWComposer client**; starting a second SurfaceFlinger breaks that design.

There is no `/data/misc/camera` setup in the enchilada tree; Android's normal `post-fs-data` path creates it because `class_start main` and related init actions run in the hybris namespace.

### Addendum synthesis

| Question | OnePlus 6 / enchilada | perseus (current) |
|----------|----------------------|-------------------|
| Custom `droid-hal-startup.sh`? | No; uses upstream template | Yes; 1026-line heavily patched script |
| Strips `class_start main`? | No | Yes |
| Starts `minimedia`/`minisf` at boot? | Yes, via normal Android init class main | No; explicitly removed (Phase 0 headless-minisf fix) |
| Disables stock `surfaceflinger`? | Yes (`surfaceflinger_HYBRIS_DISABLED`) | Yes (stubbed with `/tmp/hybris-stub`) |
| `/data/misc/camera` setup? | No (relies on Android init) | Yes (manual mkdir/chown) |
| Display model | Stock hybris-16.0 composer coexistence | lipstick exclusive HWComposer client (`QT_QPA_FORCE_HWC2=1`) |

### Updated proposal for perseus

1. **The OnePlus 6 proves that starting `minimedia`/`minisf` at boot is a normal, working SailfishOS pattern on SDM845.** The fact that perseus breaks when doing so is therefore **specific to perseus's display/HWC architecture**, not a universal SDM845 problem.
2. **Do not blindly copy enchilada's approach.** Perseus's `QT_QPA_FORCE_HWC2=1` + exclusive-lipstick design makes an unconditional second SurfaceFlinger unsafe.
3. **The correct perseus path remains:**
   - Keep `minimedia`/`minisf` out of the unconditional boot list (current state is correct).
   - If camera requires these services, start them **on demand** (e.g., when `jolla-camera` opens) or run `minisf` in a **headless/binder-only** mode that does not open the display HWC/DRM path.
   - Test whether `minimedia` alone is sufficient; if `minisf` is not actually needed for the camera pipeline, omit it entirely.

---

*Addendum added after user requested OnePlus 6 / `enchilada` comparison. Sources: public GitHub `VerdandiTeam/droid-config-enchilada` and `mer-hybris/droid-hal-configs` repositories, plus public SailfishOS boot logs.*
