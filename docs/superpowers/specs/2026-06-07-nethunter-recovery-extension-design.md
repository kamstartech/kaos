# NetHunter Recovery Extension — Design Spec

**Date:** 2026-06-07  
**Status:** Approved  
**Scope:** Strip all TWRP vestiges from the recovery tree; wire existing NetHunter features cleanly into the LineageOS recovery extension model via a lean `NethunterDevice`.

---

## Problem Statement

The current recovery is a partially-migrated hybrid: a failed TWRP attempt left `libtwrp_ui`, `recovery.disabled/`, orphaned source files, and dead `TW_*` BoardConfig flags. `make_device()` creates a plain `Device` — none of the NetHunter features (`boot_selector`, `chroot_installer`, etc.) are reachable from the recovery menu. The TWRP layer was abandoned but never cleaned up.

---

## Goals

- LineageOS recovery as the unmodified base — no TWRP dependency anywhere
- NetHunter branding (`NetHunterUI`) on the recovery UI
- Three NetHunter-specific recovery use cases accessible from a submenu:
  1. **Boot selector** — choose a Linux distro to boot into from recovery
  2. **Distro installer** — install a rootfs archive from OTG/SD card
  3. **On-screen keyboard** — PIN/passphrase entry (via `nethunter_keyboard`)
- All TWRP artifacts deleted

## Non-Goals

- No `libmultirom` in recovery (lives in system partition, not needed here)
- No custom `decrypt_data`, `file_picker`, `partition_flasher` (LineageOS recovery covers these natively)
- No TWRP touch UI, no `TwrpDevice`, no `TwrpUI`

---

## Architecture

### Deletion List

| Path | Reason |
|------|--------|
| `bootable/recovery/twrp_ui/` | Entire TWRP UI library — unused |
| `device/xiaomi/perseus/recovery.disabled/` | Abandoned TWRP attempt |
| `bootable/recovery/multirom/gui_compat.cpp` | Orphaned, references non-existent TWRP headers |
| `bootable/recovery/multirom/*.bak.*` | Pre-port snapshots (3 files) |
| `bootable/recovery/nethunter/decrypt_data.cpp/.h` | Covered by LineageOS recovery |
| `bootable/recovery/nethunter/file_picker.cpp/.h` | Covered by LineageOS recovery |
| `bootable/recovery/nethunter/partition_flasher.cpp/.h` | Covered by LineageOS recovery |

### Runtime Dependency Chain (post-cleanup)

```
librecovery_ui_perseus
    └── librecovery_ui_nethunter
            └── libnethunter_recovery
                    ├── nethunter_ui.cpp        (NetHunterUI : ScreenRecoveryUI)
                    ├── nethunter_keyboard.cpp
                    ├── boot_selector.cpp
                    ├── boot_selector_ui.cpp
                    ├── chroot_installer.cpp
                    └── nethunter_device.cpp    (NethunterDevice : Device)
```

`librecovery_ui_perseus` remains a zero-src passthrough wrapper — no change needed there.

---

## Component Design

### `NethunterDevice` (new)

**Files:** `bootable/recovery/nethunter/nethunter_device.h` (new), `nethunter_device.cpp` (replace existing)

Extends LineageOS `Device`. Responsibilities:

- `GetMenuItems()` — returns standard LineageOS items plus one appended entry: `"NetHunter Tools"`
- `InvokeMenuItem(int)` — intercepts the NetHunter Tools index; all other indices delegate to `Device::InvokeMenuItem()`
- NetHunter submenu rendered via `NetHunterUI::ShowMenu()` over `ScreenRecoveryUI`'s existing `ShowMenu()` — no custom drawing

**Submenu items:**
```
Boot selector
Install distro from SD card / OTG
── Back ──
```

**`make_device()`:**
```cpp
extern "C" Device* make_device() {
    auto* ui = new nethunter::NetHunterUI();
    auto* device = new nethunter::NethunterDevice(ui);
    ui->SetDevice(device);
    return device;
}
```

`NethunterDevice` takes ownership of the UI pointer — same contract as standard LineageOS `Device`.

---

### Boot Selector Flow

No bridge, no Android userspace — operates entirely on mounted partitions.

1. `BootSelector` reads `/data/.stowaway/distros.conf` directly
2. Parses INI sections, filters to `status=installed` entries
3. `BootSelectorUI` renders name list via `NetHunterUI::ShowMenu()`
4. On selection: write distro name to `/mnt/vendor/persist/hybridos_boot`
5. Call LineageOS `Reboot(REBOOT_SYSTEM)` — trampoline picks up the flag on next boot and performs `switch_root` into the selected distro

`BootSelector` and `BootSelectorUI` are existing classes. During implementation, audit `boot_selector.cpp` for: (a) direct `distros.conf` file reads (not bridge calls), (b) writing to `/mnt/vendor/persist/hybridos_boot`, and (c) calling a reboot primitive that works in recovery context. Implement any missing piece; do not assume the bridge-based Android-side flow applies here.

---

### Chroot Installer Flow

No bridge — extracts directly to mounted data partition.

1. `NethunterDevice::InvokeMenuItem()` calls LineageOS recovery's built-in `BrowseDirectory()` to locate archive on OTG/SD card — no custom file picker
2. Selected path passed to `ChrootInstaller`
3. `ChrootInstaller` prompts for distro name (shown as text prompt via `NetHunterUI`)
4. Extracts archive to `/data/.stowaway/{distro}/` — use `tar` subprocess or `libziparchive` depending on archive format (`.tar.xz`, `.tar.gz`, `.tar.bz2`)
5. Writes/updates `distros.conf` entry with `status=installed`
6. Progress shown via `NetHunterUI::ShowProgress()`

---

### BoardConfig.mk Cleanup

Remove all `TW_*` and `MR_*` flags from `device/xiaomi/perseus/BoardConfig.mk`. Keep only the LineageOS-standard recovery flags:

```makefile
# Keep
BOARD_RECOVERYIMAGE_PARTITION_SIZE := 67108864
BOARD_INCLUDE_RECOVERY_DTBO := true
TARGET_RECOVERY_FSTAB := $(DEVICE_PATH)/recovery.fstab
TARGET_RECOVERY_UI_LIB := librecovery_ui_perseus
```

Remove: `TW_INCLUDE_MULTIROM`, `TW_EXCLUDE_TWRPAPP`, `TW_INCLUDE_CRYPTO_FBE`, `TW_INCLUDE_FB2PNG`, `TWRP_INCLUDE_LOGCAT`, `MR_DEVICE_HOOKS`, `MR_FSTAB`, `MR_INIT_DEVICES`, and all other `TW_*`/`MR_*` entries.

---

### `Android.bp` Changes

**`bootable/recovery/nethunter/Android.bp`:**
- `libnethunter_recovery` srcs: remove `decrypt_data.cpp`, `file_picker.cpp`, `partition_flasher.cpp`
- `libnethunter_recovery` static_libs: remove `libdm`, `liblp` (only used by removed sources)
- `librecovery_ui_nethunter` srcs: `nethunter_device.cpp` stays here — it is already in this target, just replace its content

**`bootable/recovery/multirom/Android.bp`:**
- `gui_compat.cpp` is not in srcs (confirmed) — no change needed; delete the file only

**`bootable/recovery/Android.bp`:**
- Remove `libtwrp_ui` from any targets that reference it
- Do NOT remove `libtwrp_data` globally — `libmultirom` (system partition use) still depends on it; it will naturally become unreferenced once `libtwrp_ui` is deleted

---

## Verification

```bash
# Build recovery image
source build/envsetup.sh && lunch lineage_perseus-bp1a-userdebug
build/soong/soong_ui.bash --make-mode recoveryimage

# Deploy
adb reboot bootloader
fastboot flash recovery out/target/product/perseus/recovery.img
fastboot reboot recovery

# Verify NetHunter submenu appears
# Navigate: main menu → "NetHunter Tools" → submenu shows Boot selector + Install distro

# Verify boot selector reads distros.conf
# Select an installed distro → device reboots → trampoline picks up persist flag

# Verify installer
# Connect OTG drive with distro archive → Install distro → browse → select → extraction starts
```

---

## File Change Summary

| Action | File |
|--------|------|
| Delete dir | `bootable/recovery/twrp_ui/` |
| Delete dir | `device/xiaomi/perseus/recovery.disabled/` |
| Delete file | `bootable/recovery/multirom/gui_compat.cpp` |
| Delete files | `bootable/recovery/multirom/*.bak.*` (3 files) |
| Delete files | `nethunter/decrypt_data.cpp/.h`, `file_picker.cpp/.h`, `partition_flasher.cpp/.h` |
| Create | `bootable/recovery/nethunter/nethunter_device.h` |
| Replace | `bootable/recovery/nethunter/nethunter_device.cpp` |
| Edit | `bootable/recovery/nethunter/Android.bp` |
| Edit | `bootable/recovery/Android.bp` |
| Edit | `device/xiaomi/perseus/BoardConfig.mk` |
