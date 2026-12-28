# Live libbinder diagnostics — TRD-018 (system/vendor mismatch)

**Device:** Xiaomi Mi Mix 3 (perseus)  
**Session:** SailfishOS 5.0.0.76, SSH via tmux pane `0:4.1` as `defaultuser@192.168.2.15`  
**Report path:** `docs/references/sfos-journal-2026-06-12-1336-ssh-diag-libbinder.md`  
**Date:** 2026-06-12 (device timestamps are wrong; ignored)

## Constraints encountered

- No root: `sudo` missing, `devel-su` is interactive, `/proc` mounted `hidepid=2,gid=3009`.
- Cannot read `/proc/<pid>/maps` or `strace` other processes.
- `/vendor/etc/init/qcrild.rc` and `/vendor/bin/hw/` are not listable/readable as `defaultuser`.
- Worked around with `sfos-diag` logs (run by root/systemd), `linker64 --list`, `mount`, `md5sum`, and host source review.

---

## 1. qcrild service definition and environment

### Commands

```bash
systemctl cat qcrild
# => No files found for qcrild.service.

grep -r qcrild /etc/init /usr/libexec/droid-hybris /var/lib 2>/dev/null
# => (no output)

/system/bin/getprop init.svc.vendor.qcrild
# => running
```

### Host source for `patch_rc_qcrild`

File: `/home/jimmy/hadk/hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh`

```sh
patch_rc_qcrild() {
    ...
    # AIRTIGHT (TRD-018): do NOT inject LD_LIBRARY_PATH. qcrild's entire dependency
    # tree is vendor-resolvable. ...
    sed -e "/^service vendor\.qcrild /a\\    seclabel u:r:rild:s0" \
        -e "/^service vendor\.qcrild2 /a\\    seclabel u:r:rild:s0" \
        -e "/^service vendor\.qcrild3 /a\\    seclabel u:r:rild:s0" \
        -e "/^service vendor\.qcrild /a\\    stdio_to_kmsg" \
        -e "/^service vendor\.qcrild2 /a\\    stdio_to_kmsg" \
        -e "/^service vendor\.qcrild3 /a\\    stdio_to_kmsg" \
        "$orig" > "$tmp"
    mount --bind "$tmp" "$orig" && log "Patched $(basename $orig): seclabel + stdio_to_kmsg (NO LD_LIBRARY_PATH — airtight vendor resolution, TRD-018)" \
        || log "WARN: failed to bind-mount qcrild patch for $orig"
}
```

### Boot log confirms no `LD_LIBRARY_PATH` injection

```bash
grep -i 'qcrild\|TRD-018\|libbinder' /var/log/droid-hal-debug.log
```

```
08:58:51 startup: Patched qcrild.rc: seclabel + stdio_to_kmsg (NO LD_LIBRARY_PATH — airtight vendor resolution, TRD-018)
08:58:52 startup: TRD-018: bound /vendor/lib/libbinder.so -> /system/lib/libbinder.so
08:58:52 startup: TRD-018: bound /vendor/lib64/libbinder.so -> /system/lib64/libbinder.so
...
08:59:08 startup: Started vendor.qcrild via setprop
08:59:08 startup: qcrild process detected after 1s
08:59:08 startup: DIAG: qcrild PID 5288 domain = u:r:rild:s0
```

**Finding:** The currently deployed `patch_rc_qcrild` does **not** set `LD_LIBRARY_PATH`. It only adds `seclabel u:r:rild:s0` and `stdio_to_kmsg`. Any previous `/system/lib64` first `LD_LIBRARY_PATH` injection has already been removed.

---

## 2. Library files on disk

```bash
ls -la /system/lib64/libbinder.so /vendor/lib64/libbinder.so
file /system/lib64/libbinder.so /vendor/lib64/libbinder.so
md5sum /system/lib64/libbinder.so /vendor/lib64/libbinder.so
ls -li /system/lib64/libbinder.so /vendor/lib64/libbinder.so
```

Output:

```
-rw-r--r-- 1 root root 867032 Jan 1 2009 /system/lib64/libbinder.so
-rw-r--r-- 1 root root 867032 Jan 1 2009 /vendor/lib64/libbinder.so

/system/lib64/libbinder.so: ELF 64-bit LSB shared object, ARM aarch64, BuildID=d3ee5befc6254ec4276450baeea2ce65
/vendor/lib64/libbinder.so: ELF 64-bit LSB shared object, ARM aarch64, BuildID=d3ee5befc6254ec4276450baeea2ce65

bad7e67ec43cd425975e48ef3b83fd54  /system/lib64/libbinder.so
bad7e67ec43cd425975e48ef3b83fd54  /vendor/lib64/libbinder.so

1415 -rw-r--r-- ... /system/lib64/libbinder.so
1415 -rw-r--r-- ... /vendor/lib64/libbinder.so
```

**Finding:** `/system/lib64/libbinder.so` and `/vendor/lib64/libbinder.so` have the **same inode (1415)**, identical `md5sum`, identical `BuildID`. The TRD-018 bind-mount `vendor -> system` is active.

`libbinder_ndk.so` only exists under `/system/lib64`; there is no vendor copy:

```
-rw-r--r-- 1 root root 159336 Apr 23 2026 /system/lib64/libbinder_ndk.so
```

---

## 3. Library resolution tests (no root)

The live qcrild binary is not listable, but the path `/vendor/bin/hw/qcrild` is executable. Android's `linker64 --list` shows actual runtime resolution.

### Default `LD_LIBRARY_PATH`

```bash
/system/bin/linker64 --list /vendor/bin/hw/qcrild | grep -B2 -A2 libbinder
```

```
libsqlite.so => /vendor/lib64/libsqlite.so
libbinder.so => /vendor/lib64/libbinder.so
libmdmdetect.so => /vendor/lib64/libmdmdetect.so
...
libbinder_ndk.so => /system/lib64/libbinder_ndk.so
libbinder.so => /system/lib64/libbinder.so
libutils.so => /system/lib64/libutils.so
```

The **first** `libbinder.so` resolution is `/vendor/lib64/libbinder.so`. A second `libbinder.so` is pulled in via the system/NDK namespace chain (`libbinder_ndk.so` -> ... -> `libbinder.so`).

### Explicit ordering tests

```bash
# vendor first
LD_LIBRARY_PATH=/vendor/lib64:/system/lib64 /system/bin/linker64 --list /vendor/bin/hw/qcrild | grep libbinder
# => libbinder.so => /vendor/lib64/libbinder.so
# => libbinder_ndk.so => /system/lib64/libbinder_ndk.so

# system first
LD_LIBRARY_PATH=/system/lib64:/vendor/lib64 /system/bin/linker64 --list /vendor/bin/hw/qcrild 2>&1 | head
# => linker: CANNOT LINK EXECUTABLE ... library "libandroidicu.so" not found:
#    needed by /system/lib64/libsqlite.so in namespace (default)
```

**Finding:**

- With no `LD_LIBRARY_PATH`, qcrild's main dependency chain resolves `libbinder.so` to `/vendor/lib64/libbinder.so` **first**.
- Putting `/system/lib64` **before** `/vendor/lib64` breaks linking entirely because `/system/lib64/libsqlite.so` requires `libandroidicu.so`, which is not in the default namespace.
- The second `libbinder.so` path is `/system/lib64/libbinder.so`, but because of the active bind-mount it is the **same file/inode** as the vendor copy.

---

## 4. Linker namespace config

```bash
find / -maxdepth 5 \( -name '*linkerconfig*' -o -name 'ld.config*' \) 2>/dev/null | head
head -80 /linkerconfig/ld.config.txt
awk '/^\[vendor\]/{p=1} p{print; if(/^\[/ && NR>763){exit}}' /linkerconfig/ld.config.txt
```

Key paths found:

```
/linkerconfig/ld.config.txt
/linkerconfig/default/ld.config.txt
/linkerconfig/bootstrap/ld.config.txt
/apex/com.android.runtime/bin/linkerconfig
```

`[vendor]` namespace default search order:

```
namespace.default.search.paths = /odm/${LIB}
namespace.default.search.paths += /vendor/${LIB}
namespace.default.search.paths += /vendor/${LIB}/hw
namespace.default.permitted.paths = /odm
namespace.default.permitted.paths += /vendor
namespace.default.permitted.paths += /system/vendor
```

**Finding:** `/system/${LIB}` is **not** currently in the `[vendor]` default search paths, and `/system` is not in the permitted paths. The source script's `patch_vendor_linkerconfig()` did **not** apply because its anchor lines (`/vendor/${LIB}/egl` and `namespace.default.permitted.paths += /system`) are absent from this linkerconfig snapshot. This does **not** break qcrild at the moment because qcrild resolves `libc++.so` to `/vendor/lib64/libc++.so`.

---

## 5. Other processes and live logs

`sfos-diag` (run by root) already captured TRD-018 state:

```
########## TRD-018: libbinder system/vendor mismatch (Parcel SYST/VNDR) ##########
--- REAL mix: processes mapping BOTH /system AND /vendor libbinder.so ---
  REAL-MIX: main [6525] /system libbinder.so=4 /vendor libbinder.so=4
--- per-process libbinder*.so origin ---
  qcrild [6525]:
      /system/lib64/libbinder.so
      /system/lib64/libbinder_ndk.so
      /vendor/lib64/libbinder.so
  qseecomd [4145]:
      /vendor/lib64/libbinder.so
```

Live checks for current warnings:

```bash
dmesg | grep -iE 'libbinder|Parcel|Mixing copies' | tail -40
journalctl -b --no-pager | grep -iE 'libbinder|Parcel|Mixing copies' | tail -40
grep -rl 'Mixing copies' /var/log 2>/dev/null
```

All returned **no output** in this session.

**Finding:** qcrild is the only live process that still has both `/system/lib64/libbinder.so` and `/vendor/lib64/libbinder.so` mapped, but they are the same inode/file. No fresh `Parcel: Expecting header ... Mixing copies of libbinder?` warnings are appearing in `dmesg` or the journal after the current boot.

---

## 6. Host source review

Search:

```bash
grep -R "patch_rc_qcrild\|qcrild" /home/jimmy/hadk/device/xiaomi/perseus /home/jimmy/hadk/hybris 2>/dev/null | head -80
```

Confirmed the active code lives in:

- `/home/jimmy/hadk/hybris/droid-configs/sparse/usr/bin/droid/droid-hal-startup.sh`
- `/home/jimmy/hadk/hybris/droid-configs/sparse/usr/bin/droid/sfos-diag.sh`

Relevant TRD-018 handling in `droid-hal-startup.sh`:

1. `patch_rc_qcrild` — no `LD_LIBRARY_PATH`, only `seclabel` + `stdio_to_kmsg`.
2. `patch_vendor_linkerconfig` — intended to append `/system/${LIB}` to `[vendor]` search paths (after `/vendor`), but currently a no-op due to missing anchor lines.
3. Global bind-mount of `/vendor/lib*/libbinder.so` over `/system/lib*/libbinder.so`.
4. Temporary disable of `android.hardware.camera.provider@2.4-service.rc` and `vendor.display.color@1.0-service.rc` (noted as the real offenders of the 51 `Mixing copies` warnings).

---

## 7. Analysis: which `libbinder.so` loads first and why

- **qcrild's primary namespace** resolves `libbinder.so` to `/vendor/lib64/libbinder.so` first, because the `[vendor]` namespace search order has `/vendor/${LIB}` before `/system/${LIB}` and there is no `LD_LIBRARY_PATH` that would override it.
- **A second `libbinder.so`** is loaded via the system/NDK namespace chain (`libbinder_ndk.so` -> `libbinder.so`). This is why `sfos-diag` still sees both path strings in qcrild's maps.
- **Both paths point to the same file** (same inode, md5, BuildID) because `droid-hal-startup.sh` bind-mounts `/vendor/lib64/libbinder.so` over `/system/lib64/libbinder.so`. Therefore, despite two map entries, there is **no runtime header mismatch** — the SYST/VNDR warning is silenced.
- **Putting `/system/lib64` first via `LD_LIBRARY_PATH` is wrong**: it forces `/system/lib64/libsqlite.so`, which fails to link due to missing `libandroidicu.so`. This confirms the comment in the source that the old APEX-first `LD_LIBRARY_PATH` injection caused the problem.

---

## 8. Recommended fix

The current configuration is already functionally correct. To make it clean and permanent:

1. **Do not add `LD_LIBRARY_PATH` to `qcrild`.** Keep `patch_rc_qcrild` with only `seclabel u:r:rild:s0` and `stdio_to_kmsg`.
2. **Keep the vendor-first namespace order.** Ensure any future `[vendor]` linkerconfig changes always place `/vendor/${LIB}` before `/system/${LIB}`.
3. **Decide on the bind-mount vs. build-time fix:**
   - **Short term:** Keep the global bind-mount of `/vendor/lib*/libbinder.so` over `/system/lib*/libbinder.so`. It is safe because the files are byte-identical.
   - **Clean long-term:** Build a single `libbinder.so` variant for both system and vendor (or remove the dependency that causes the system/NDK namespace to load a second copy). Alternatively, patch the `[system]` namespace to resolve `libbinder.so` to the vendor copy for vendor-linked processes, avoiding the global bind-mount.
4. **Re-enable camera/display HALs only after fixing their namespace resolution.** The source comments already flag `android.hardware.camera.provider@2.4-service` and `vendor.display.color@1.0-service` as the true sources of the 51 warnings. Those services are currently disabled; before re-enabling, ensure their 32-bit/legacy namespaces cannot load a conflicting `libbinder.so` copy.
5. **Make `patch_vendor_linkerconfig` robust.** If `/system/${LIB}` access is ever needed in `[vendor]`, update the anchor matching so it actually applies (the current `awk` check for `/vendor/${LIB}/egl` does not match this linkerconfig).

---

## 9. Blockers and risks

- **Cannot read live `/proc/<qcrild>/maps` or environment** as `defaultuser`. Diagnosis depends on `sfos-diag` snapshots and `linker64 --list` static resolution. A root session would confirm the exact dynamic map state.
- **`sfos-diag` counts path strings, not build IDs.** A process mapping both `/system` and `/vendor` paths is flagged as a "REAL mix" even when the bind-mount makes them the same file. This is cosmetic but can be misleading.
- **Bind-mount is a global workaround.** If a future update changes `/vendor/lib64/libbinder.so` to a variant that is *not* ABI-compatible with the system copy, other processes that legitimately need the system copy may break.
- **Camera/display HALs remain disabled.** Re-enabling them without a per-namespace fix will likely resurrect the original `Mixing copies of libbinder` warnings.

---

## 10. Bottom line

- `/system/lib64/libbinder.so` is **not** being loaded before `/vendor/lib64/libbinder.so` for qcrild's main dependency chain.
- The wrong/old fix (`LD_LIBRARY_PATH=/system/lib64:/vendor/lib64`) is **not present** on the running system and would break qcrild linking.
- The current boot is using a vendor-first namespace plus a vendor-over-system `libbinder.so` bind-mount, and no fresh `Mixing copies of libbinder` warnings have appeared in `dmesg`/journal.
- Recommended: keep the no-`LD_LIBRARY_PATH` qcrild config, keep vendor-before-system namespace order, and either retain the bind-mount or replace it with a build-time single-copy fix before re-enabling camera/display HALs.
