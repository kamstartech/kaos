# Android LXC Guest — APEX + Linkerconfig Findings

> Device: Xiaomi Mi Mix 3 (perseus), SailfishOS 5.0.0.76, kernel 4.9.337  
> Date: 2026-07-17  
> Inspect-only; no code changes in this task.

---

## 1. APEX Package Inventory

`/system/apex/*.apex` on this Android 15 build contains 12 APEX packages:

```
-rw-r--r--    1 root     root        360448 Jul 10 02:13 /system/apex/com.android.apex.cts.shim.apex
-rw-r--r--    1 root     root      23601152 Jul 10 02:13 /system/apex/com.android.btservices.apex
-rw-r--r--    1 root     root       6488064 Jul 10 02:13 /system/apex/com.android.devicelock.apex
-rw-r--r--    1 root     root      12935168 Jul 10 02:13 /system/apex/com.android.healthfitness.apex
-rw-r--r--    1 root     root      39579648 Jul 10 02:12 /system/apex/com.android.i18n.apex
-rw-r--r--    1 root     root       3305472 Jul 10 02:13 /system/apex/com.android.os.statsd.apex
-rw-r--r--    1 root     root       1515520 Jul 10 02:13 /system/apex/com.android.rkpd.apex
-rw-r--r--    1 root     root      11276288 Jul 10 10:56 /system/apex/com.android.runtime.apex
-rw-r--r--    1 root     root        921600 Jul 10 02:13 /system/apex/com.android.sdkext.apex
-rw-r--r--    1 root     root        946176 Jul 10 02:13 /system/apex/com.android.tzdata.apex
-rw-r--r--    1 root     root        798720 Jul 10 02:13 /system/apex/com.android.virt.apex
```

The guest container will see these same `.apex` files through its independent read-only `/system` mount (Task 1's direct mount of `/dev/dm-1` → `system_root` + bind to `system`). `/system/apex` is part of that device, so no separate copy step is needed.

Host-side, `apexd` has already activated a much larger set of APEX modules under `/apex` (69 entries visible, including versioned `@352090000` directories and `.bootstrap-apex-info-list.xml` / `.default-apex-info-list.xml`). The guest cannot reuse the host's `/apex` mount tree directly because that tree is built by the host's own `apexd` in the host mount namespace and includes host-specific activated state. The guest needs its own `/apex` built from the `.apex` files in its own `/system/apex`.

---

## 2. `apexd` Presence and Host Invocation

`/system/bin/apexd` exists in this build.

Host invocation is defined in `/usr/libexec/droid-hybris/system/etc/init/apexd.rc`:

```
service apexd /system/bin/apexd
    interface aidl apexservice
    class core
    user root
    group system
    oneshot
    disabled # does not start with the core class
    reboot_on_failure reboot,apexd-failed
    # CAP_CHOWN, CAP_DAC_OVERRIDE, CAP_DAC_READ_SEARCH required for apexdata snapshot & restore
    # CAP_SYS_ADMIN is required to access device-mapper and to use mount syscall
    capabilities CHOWN DAC_OVERRIDE DAC_READ_SEARCH FOWNER SYS_ADMIN

service apexd-bootstrap /system/bin/apexd --bootstrap
    user root
    group system
    oneshot
    disabled
    reboot_on_failure reboot,bootloader,bootstrap-apexd-failed
    # CAP_SYS_ADMIN is required to access device-mapper and to use mount syscall
    # apexd-bootstrap doesn't manage apexdata snapshot & restore, hence no need for other capabilities.
    capabilities SYS_ADMIN

service apexd-snapshotde /system/bin/apexd --snapshotde
    user root
    group system
    oneshot
    disabled
    # CAP_CHOWN, CAP_DAC_OVERRIDE, CAP_DAC_READ_SEARCH required for apexdata snapshot & restore
    # apexd-snapshotde doesn't mount APEXes, hence no need for SYS_ADMIN capability
    capabilities CHOWN DAC_OVERRIDE DAC_READ_SEARCH FOWNER
```

`apexd --bootstrap` is the early-boot path that scans `/system/apex`, creates device-mapper block devices, and mounts the APEX modules into `/apex`. `apexd` (without `--bootstrap`) then runs as the ongoing APEX service. `servicemanager.rc` also has `onrestart restart --only-if-running apexd`.

For the guest container, the implication is that guest `/init` will need to run `apexd --bootstrap` itself (or have it triggered by guest init) so the guest gets its own `/apex` tree in the guest mount namespace.

---

## 3. Linkerconfig Generation Mechanism

### `linkerconfig` binary

No `linkerconfig` binary exists at the standard paths on the host:

- `which linkerconfig` → not found
- `/system/bin/linkerconfig` → not found
- Search under `/system`, `/vendor` → not found

The `linkerconfig` executable is **not present** in the host rootfs that this inspection could reach.

### Host's generated `/linkerconfig`

Despite the missing binary, the host has a fully populated `/linkerconfig` tree:

```
/linkerconfig/ld.config.txt              (231486 bytes)
/linkerconfig/bootstrap/ld.config.txt
/linkerconfig/com.android.adbd/ld.config.txt
/linkerconfig/com.android.art/ld.config.txt
/linkerconfig/com.android.configinfrastructure/ld.config.txt
/linkerconfig/com.android.conscrypt/ld.config.txt
/linkerconfig/com.android.media/ld.config.txt
/linkerconfig/com.android.media.swcodec/ld.config.txt
/linkerconfig/com.android.mediaprovider/ld.config.txt
/linkerconfig/com.android.os.statsd/ld.config.txt
/linkerconfig/com.android.profiling/ld.config.txt
/linkerconfig/com.android.sdkext/ld.config.txt
/linkerconfig/com.android.tethering/ld.config.txt
/linkerconfig/default/ld.config.txt
```

### How the host creates/restores it

`/usr/bin/droid/droid-hal-startup.sh` documents the mechanism:

- Line 497: notes the old SYST/VNDR `libbinder` mix concern (TRD-018) no longer applies now that `linkerconfig` is used.
- Line 511: Android 11+ uses `/linkerconfig` for dynamic linker configuration.
- Line 515: `LIVE_LDCFG=/linkerconfig/ld.config.txt`
- Line 516: `mkdir -p /linkerconfig`
- Lines 633-636: verifies `/linkerconfig/ld.config.txt` exists; logs a warning if missing.
- Lines 760-764: explains that `droid-hal-early-init` provides a working `linkerconfig` because the binary is missing, resulting in a hand-faked `/apex` fixture and a frozen `/linkerconfig` snapshot.
- Lines 897-913: waits for `droid-hal-init`'s `SetupMountNamespaces` to replace `/linkerconfig` with a fresh tmpfs, then re-mounts the patched linkerconfig saved in `/run/` by early-init.

A pre-generated, patched `ld.config.txt` is also persisted at:

```
-rw-rw-rw-    1 root     root        231318 Jun 24 21:11 /mnt/vendor/persist/ld.config.txt
```

Head of that file:

```
dir.system = /usr/libexec/droid-hybris/
dir.system = /system/bin/
dir.system = /system/xbin/
dir.system = /system_ext/bin/
dir.product = /product/bin/
dir.vendor = /odm/bin/
dir.vendor = /vendor/bin/
...
```

This confirms the host does **not** run `/system/bin/linkerconfig` at runtime on this build. Instead, `droid-hal-early-init` / `droid-hal-startup.sh` supplies a pre-built, patched `/linkerconfig` snapshot (sourced from `/mnt/vendor/persist/ld.config.txt` or generated at image-build time).

---

## Implications for the Guest Container

1. **APEX activation**: The guest must run `apexd --bootstrap` during its own init so it gets its own `/apex` tree in the guest mount namespace. The guest's `/system/apex` already has the 12 `.apex` files via the independent `/dev/dm-1` mount; no separate copy is needed. This will create additional loop/device-mapper mounts and a tmpfs-backed `/apex` inside the guest.

2. **Linkerconfig**: Because the `linkerconfig` binary is absent, the guest cannot generate `/linkerconfig` on-demand the way a stock Android 15 device would. Two options:
   - Copy the host's pre-built `/mnt/vendor/persist/ld.config.txt` into the guest's `/linkerconfig` early in boot (before `zygote` or any linker-namespace-sensitive process starts), then let guest `droid-hal-init` / `SetupMountNamespaces` handle it the same way the host does.
   - Generate a guest-specific `ld.config.txt` at container-create time that points at the guest's own `/system`, `/vendor_extra`, `/product`, `/odm`, `/system_ext`, and `/apex` paths rather than the host's persisted one, and bind-mount it into `/linkerconfig` before guest init starts.

3. **Mount namespace re-verification needed, not an unresolved blocker.** TRD-040's `turn_into_dependent_mounts` EINVAL was investigated and the container's actual isolation was verified directly (diffed the container's and host's `shared:` propagation group IDs — zero overlap; see the corrected TRD-040 entry, an earlier pass at this same entry reached the wrong conclusion and was fixed). The warning does not currently represent a real leak. It does **not**, however, automatically cover mounts that don't exist yet: APEX activation and linkerconfig setup both add new mounts inside the guest, and TRD-040 explicitly calls out that the group-ID diff must be re-run whenever the container's mount set changes materially — this is exactly that case. Before trusting isolation for the APEX/linkerconfig implementation, re-run the same diff (container `/proc/self/mountinfo` `shared:` groups vs. host's) with those new mounts present, rather than assuming the earlier zero-overlap result still holds.

---

## Task 9 Follow-up (Not in This Plan)

Implement guest APEX activation + linkerconfig generation based on the above:

- Invoke guest `apexd --bootstrap` so the guest builds its own `/apex` from `/system/apex/*.apex`.
- Supply a working `/linkerconfig/ld.config.txt` inside the guest before linker-namespace-sensitive processes start, either by copying the host's persisted config or by generating a guest-specific one.
- Verify both `/apex` and `/linkerconfig` are populated inside the guest and that `zygote`/`system_server` can resolve `libbinder` / `libhwbinder` namespaces correctly.
