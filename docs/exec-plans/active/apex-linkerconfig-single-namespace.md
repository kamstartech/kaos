# APEX activation + linkerconfig regeneration via single-namespace droid-hal-init

**Status:** Stage 1 DONE & verified (2026-06-12) — frozen snapshot solved. Residual: libbinder mix + HAL crashes characterized as a separate follow-up (see Results).
**Date:** 2026-06-12
**Owner:** jimmykamanga
**Related:** TRD-018 (libbinder mix), TRD-020 (apex capex), the "frozen linkerconfig snapshot" problem

---

## Goal

Make SailfishOS follow Android's **normal** APEX + linkerconfig flow so `/linkerconfig/ld.config.txt` is **regenerated every boot** by the real `linkerconfig` instead of restored from a frozen persist snapshot. This removes the bespoke hand-fixtures (`apex-post-setup.sh` population, persist-restore) — "less to maintain, only stub what we don't need."

---

## Root cause (verified 2026-06-12)

The frozen snapshot is the end of a chain, each link confirmed from device logs/source:

1. **`/dev/device-mapper` control node missing** in droid-hal-init's environment → apexd-bootstrap: `Failed to open device-mapper` → `DM_DEV_CREATE failed` for every package → **no APEX activates**, including `com.android.runtime` which holds the `linkerconfig` binary (`/apex/com.android.runtime/bin/linkerconfig`, NOT `/system/bin`).
   - **FIXED** (`droid-hal-startup.sh` creates the node from `/proc/misc` minor before launching init). Verified: runtime apex now mounts.

2. **`perform_apex_config` fails `Failed to find current mount namespace`** even after the dm fix, because `SetupMountNamespaces()` — which records `bootstrap_ns_id`/`default_ns_id` (`mount_namespace.cpp:144,160,186`) — is **compiled out for hybris**:
   ```cpp
   // init.cpp:1058
   #ifndef HYBRIS_BUILD
       if (!SetupMountNamespaces()) { PLOG(FATAL) << "SetupMountNamespaces failed"; }
   #endif
   ```
   With those IDs empty, the namespace lookup at `mount_namespace.cpp:239` matches neither → error → linkerconfig never regenerates → persist snapshot stays load-bearing.

3. **Why it was disabled:** commit `37db14e9a` ("init: add HYBRIS_BUILD/SYSTEMD_SELINUX conditional compilation guards", 2026-04-12) is a **blanket sweep** that guarded cgroups, mount namespaces, selinux, subcontext all at once to get `droid_hal_init` compiling/booting. It was **not** disabled because single-namespace mode was tried and failed. Re-enabling it carefully is a fresh, well-reasoned fix.

### The deeper architectural reason (not the `/data` apexes)

`NeedsTwoMountNamespaces()` (`mount_namespace.cpp:79`) is **unconditional** (true except recovery/microdroid) — it never inspects the `/data` apexes. Android's two-namespace model exists to separate bootstrap (read-only `/system` apexes) from default (+ updatable `/data` apexes), and it assumes **init is PID 1** so its "default" namespace is the universal one every app inherits.

In SailfishOS that assumption is inverted: **`systemd` is PID 1**, the app session (lipstick, sandboxed apps) descends from systemd, and `droid-hal-init` is a **leaf service** — a sibling of the app session, not its ancestor. So if init `unshare`s and marks `/apex` `MS_PRIVATE` (the two-namespace path), apexd's mounts land in init's private namespace that the app session can never see.

The `/data`/compressed (`.capex`) apexes are downstream noise: their decompression failing is benign (unused by SFOS; only conscrypt matters and is hand-faked). Fixing them would **not** help — the two-namespace isolation would still hide apexes from the SFOS session.

### Why single-namespace is correct (not a hack)

SFOS effectively has **only read-only `/system` apexes** — the exact condition that makes `NeedsTwoMountNamespaces()` return false for **microdroid** ("only one set of APEXes in built-in directories"). Forcing single-namespace:
- no `unshare` → apexd's mounts stay in the one shared namespace the SFOS session already sees;
- `bootstrap_ns_id == default_ns_id == current` → `perform_apex_config` finds the namespace → `linkerconfig` regenerates;
- `/apex` `MS_PRIVATE` still stops propagation into sailjail child namespaces (helps, doesn't hurt).

---

## Source changes (Stage 1)

### Change 1 — `system/core/init/mount_namespace.cpp` : force single namespace for hybris

```cpp
bool NeedsTwoMountNamespaces() {
    if (IsRecoveryMode()) return false;
    // In microdroid, there's only one set of APEXes in built-in directories include block devices.
    if (IsMicrodroid()) return false;
#ifdef HYBRIS_BUILD
    // SailfishOS (droid-hal-init) is NOT PID 1 — the app session descends from
    // systemd, not init. The two-namespace split would isolate apexd's mounts in
    // init's private namespace, invisible to the SFOS session. SFOS also has only
    // read-only /system APEXes (no updatable /data apexes), exactly the microdroid
    // condition. Single namespace keeps APEXes visible AND lets perform_apex_config
    // find the current mount namespace so linkerconfig regenerates.
    return false;
#endif
    return true;
}
```

### Change 2 — `system/core/init/init.cpp` : re-enable `SetupMountNamespaces()` for hybris, non-fatal

```cpp
#ifdef HYBRIS_BUILD
    // Re-enabled for hybris (single-namespace mode via NeedsTwoMountNamespaces()==false).
    // Records bootstrap_ns_id==default_ns_id==current so perform_apex_config works and
    // linkerconfig regenerates. NON-FATAL: some ChangeMount calls (/apex, /linkerconfig)
    // may misbehave in the hybris env; a partial failure must NOT brick boot — log and continue.
    if (!SetupMountNamespaces()) {
        LOG(ERROR) << "HYBRIS: SetupMountNamespaces partially failed (continuing)";
    }
#else
    if (!SetupMountNamespaces()) {
        PLOG(FATAL) << "SetupMountNamespaces failed";
    }
#endif
```

(Leave `InitializeSubcontext()` guarded off — vendor_init subcontext is a separate concern needing SELinux domains we don't have.)

### Build & deploy

```bash
source build/envsetup.sh && lunch lineage_perseus-bp1a-userdebug
# droid_hal_init target (hybris init); confirm exact target name in hybris-hal
mka droid_hal_init   # or the hybris-hal init target
adb root && adb remount
adb push out/.../droid-hal-init /data/.stowaway/sailfish/sbin/droid-hal-init
```

---

## Staged rollout (verification-gated)

**Stage 0 — safety net (keep).** Current boot works via script crutches: persist snapshot restore, `/dev/device-mapper` node, vendor `/system` linkerconfig patch, service stubs. **Do not remove any crutch until Stage 1–2 pass.**

**Stage 1 — init patch.** Apply Changes 1 & 2, build, deploy, boot. Verify:
- kmsg: `SetupMountNamespaces done` (or the hybris non-fatal log), and **no** `Failed to find current mount namespace`.
- `/linkerconfig/ld.config.txt` is **regenerated** (mtime this boot; not the persist copy).
- `ls /apex` over SSH shows the **real** apexd mounts (runtime/i18n/tzdata/conscrypt + others), not the hand-fake.
- Apps still launch (no sailjail regression); UI up; boot healthy.

**Stage 2 — reconcile config.** The regenerated config still isolates `[vendor]` from `/system` (Android policy), so **keep the vendor `/system` patch** but move it to run *after* regeneration. Verify: qcrild links (no `CANNOT LINK ... libc++.so`); sfos-diag `REAL-MIX = 0`; no `Mixing copies of libbinder`.

**Stage 3 — retire crutches (only after 1–2 pass).** Remove the persist-restore and `apex-post-setup.sh` hand-population. **Keep:** dm-node, service stubs (`patch_rc_disable_service`), vendor `/system` patch.

**Stage 4 — source-control + document.** Land surviving pieces in the sparse/device tree; update tech-debt-tracker and notes; move this doc to `completed/`.

---

## Orthogonal (do NOT conflate)

- **Modem OFFLINE (TRD-010):** kernel DT `pil-q6v5-mss: No pas_id found` — separate, unaffected.
- **Sensors dead (TRD-011):** ssu-sysinfo declares no sensor hw-features → sensorfw `[available]` gate — separate, unaffected.
- **Vendor `/system` libc++ patch:** needed **either way** (frozen or regenerated) because Android's generation isolates vendor from `/system` regardless. Not wasted work.

---

## Rollback

`droid-hal-init` is a single binary. Revert = push the previous `/sbin/droid-hal-init` (backups on device: `sbin/droid-hal-init.bak-pre-singlens`, `…bak-pre-bindmount`). The Stage-0 crutches remain in `droid-hal-startup.sh`, so the previous binary boots exactly as today.

---

## Results — 2026-06-12 (verified across multiple reboots)

### Stage 1: DONE ✅ — the frozen snapshot is solved

Source changes (in tree, **not yet committed**):
- `system/core/init/mount_namespace.cpp` — `NeedsTwoMountNamespaces()` returns `false` under `HYBRIS_BUILD`.
- `system/core/init/init.cpp` — `SetupMountNamespaces()` re-enabled for `HYBRIS_BUILD` (non-fatal) + libbinder bind loop right after it (HYBRIS-only).
- `hybris/droid-configs/.../droid-hal-startup.sh` — `/dev/device-mapper` node creation before launching init; removed qcrild's `LD_LIBRARY_PATH` injection (unnecessary — `/vendor` has libc++).
- Device: `droid-hal-init` rebuilt (`mka droid_hal_init`, stem `droid-hal-init`) and deployed to `/data/.stowaway/sailfish/sbin/`.

Verified on a clean boot:
- `SetupMountNamespaces done`; **0** `Failed to find current mount namespace`.
- `perform_apex_config --bootstrap … took 107ms and succeeded`.
- `linkerconfig generated /linkerconfig with mounted APEX modules info` — **regenerated, not persist-restored**.
- `/apex` shows **25 real apexd mounts** visible to the SFOS session (single-namespace working).
- qcrild + qseecomd **running**; lipstick (UI) up; `libc++` CANNOT LINK = 0.

**The dm-node was the keystone:** apexd-bootstrap was failing `Failed to open device-mapper` → couldn't activate any APEX (incl. runtime, which holds `linkerconfig`). `dm-2 = vendor`, `dm-1 = system` confirmed via `/sys/block/dm-*/dm/name`.

### Residual (separate follow-up, NOT blocking): libbinder mix + HAL crashes

- The init-level libbinder bind **works at the file level** — `stat` confirms `/system/lib64/libbinder.so` and `/vendor/lib64/libbinder.so` are the **same inode (1415)**. So the diag `REAL-MIX` (counts paths, not inodes) is a **false positive**, and the "two copies in one process" case is fixed.
- BUT `Mixing copies of libbinder` **still fires ~51×, after the bind ran** (kmsg ts 51–56M; bind at 24M). Since the bound paths are now one inode, this remaining error is NOT within-process two-files — it's from a libbinder path the bind doesn't cover (`/system_ext`, `/product`, or an apex libbinder) or a process in a mount namespace the bind didn't reach (sandboxed app).
- Vendor-HAL `signal 6` crash-loops are high (power-hal-aidl, memtrack, health, vibrator, nfc, light, drm-clearkey, lineage_health). **Likely a separate cause** — the SELinux `service_manager { add }` denials (TRD-016 class), not the binder mix.
- Mount topology note: `/system` is a bind of `/system_root/system` (same dm-1, peer group `shared:166` from systemd's post-switch_root `mount --make-rshared /`). The libbinder binds propagate across that peer group. This is SFOS-side (post-switch_root), not inherited from the trampoline handoff.

**Next concrete step for the residual** (a focused session, not more bind iterations):
1. Root-level per-process trace: for each process emitting `Mixing copies`, dump `grep -E 'libbinder.*\.so' /proc/PID/maps` to find the exact un-bound libbinder path (extend `sfos-diag.sh` to do this as root at boot).
2. Separately, triage the SELinux `service_manager { add }` denials — fix the vendor HAL service contexts in `sepolicy/` so they stop aborting on registration.
3. The within-process bind is correct and can stay; cover any extra path it misses (`/system_ext`, `/product`, apex) once the trace names it.

### To commit (Stage 4, when ready)
The init source changes (`mount_namespace.cpp`, `init.cpp`) and `droid-hal-startup.sh` (dm-node, qcrild LD_LIBRARY_PATH removal). The Stage-3 crutch removal (persist-restore, `apex-post-setup.sh` hand-population) is deferred until the residual is settled — they're harmless fallbacks now that linkerconfig regenerates.
