# Kaos Recovery Extension Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Strip all TWRP vestiges from the recovery tree and wire the existing NetHunter boot selector and distro installer into the LineageOS recovery via a lean `KaosDevice` subclass.

**Architecture:** `KaosDevice` extends LineageOS `Device`, appends one "Kaos Tools" menu entry, and drives `BootSelectorUI` and `ChrootInstaller` from an inner submenu. `make_device()` in `librecovery_ui_kaos` returns a `KaosDevice`. All TWRP code and orphaned sources are deleted.

**Tech Stack:** C++17, Android recovery (`librecovery_ui`, `libminui`, `ScreenRecoveryUI`), Soong build system (`Android.bp`).

---

## File Map

| Action | Path |
|--------|------|
| Delete dir | `bootable/recovery/twrp_ui/` |
| Delete dir | `device/xiaomi/perseus/recovery.disabled/` |
| Delete files | `device/xiaomi/perseus/recovery/recovery_main.cpp`, `twrp_device_perseus.cpp`, `twrp_device_perseus.h` |
| Delete file | `bootable/recovery/multirom/gui_compat.cpp` |
| Delete files | `bootable/recovery/multirom/mrominstaller.cpp.bak.1774791045`, `multirom.cpp.bak.1774791045`, `multiromedify.cpp.bak.1774791045` |
| Delete files | `bootable/recovery/nethunter/decrypt_data.cpp`, `decrypt_data.h`, `file_picker.cpp`, `file_picker.h`, `partition_flasher.cpp`, `partition_flasher.h` |
| Create | `bootable/recovery/nethunter/kaos_device.h` |
| Replace | `bootable/recovery/nethunter/kaos_device.cpp` |
| Modify | `bootable/recovery/nethunter/chroot_installer.h` — add `InstallToPath` |
| Modify | `bootable/recovery/nethunter/chroot_installer.cpp` — implement `InstallToPath` |
| Modify | `bootable/recovery/nethunter/Android.bp` — strip dead sources + deps |
| Modify | `bootable/recovery/Android.bp` — remove `libtwrp_ui` definition + refs |
| Modify | `device/xiaomi/perseus/BoardConfig.mk` — remove all `TW_*`/`MR_*` flags |

---

## Task 1: Delete TWRP Artifacts and Orphaned Files

**Files:** All deletions listed above.

- [ ] **Step 1: Delete the full TWRP UI directory**

```bash
rm -rf bootable/recovery/twrp_ui/
```

- [ ] **Step 2: Delete the abandoned TWRP recovery attempt**

```bash
rm -rf device/xiaomi/perseus/recovery.disabled/
```

- [ ] **Step 3: Delete orphaned recovery/ sources** (not in any `srcs` block, but confusing)

```bash
rm device/xiaomi/perseus/recovery/recovery_main.cpp
rm device/xiaomi/perseus/recovery/twrp_device_perseus.cpp
rm device/xiaomi/perseus/recovery/twrp_device_perseus.h
```

- [ ] **Step 4: Delete multirom dead files**

```bash
rm bootable/recovery/multirom/gui_compat.cpp
rm bootable/recovery/multirom/mrominstaller.cpp.bak.1774791045
rm bootable/recovery/multirom/multirom.cpp.bak.1774791045
rm bootable/recovery/multirom/multiromedify.cpp.bak.1774791045
```

- [ ] **Step 5: Verify nothing references the deleted TWRP dir**

```bash
grep -r 'twrp_ui\|libtwrp_ui\|TwrpUI\|TwrpDevice' bootable/recovery/nethunter/ device/xiaomi/perseus/recovery/
```
Expected: no output (only `libtwrp_ui` references should remain in `bootable/recovery/Android.bp` for now — addressed in Task 3).

- [ ] **Step 6: Commit**

```bash
git add -u
git commit -m "recovery: delete TWRP artifacts, recovery.disabled, and orphaned sources"
```

---

## Task 2: Delete Dead NetHunter Sources

**Files:** `nethunter/decrypt_data.*`, `file_picker.*`, `partition_flasher.*`

- [ ] **Step 1: Delete the three unused source pairs**

```bash
rm bootable/recovery/nethunter/decrypt_data.cpp
rm bootable/recovery/nethunter/decrypt_data.h
rm bootable/recovery/nethunter/file_picker.cpp
rm bootable/recovery/nethunter/file_picker.h
rm bootable/recovery/nethunter/partition_flasher.cpp
rm bootable/recovery/nethunter/partition_flasher.h
```

- [ ] **Step 2: Verify no other nethunter source includes them**

```bash
grep -r 'decrypt_data\|file_picker\|partition_flasher' bootable/recovery/nethunter/
```
Expected: no output.

- [ ] **Step 3: Commit**

```bash
git add -u
git commit -m "recovery: remove decrypt_data, file_picker, partition_flasher (LineageOS handles these natively)"
```

---

## Task 3: Strip `Android.bp` and `BoardConfig.mk`

**Files:** `bootable/recovery/nethunter/Android.bp`, `bootable/recovery/Android.bp`, `device/xiaomi/perseus/BoardConfig.mk`

- [ ] **Step 1: Edit `bootable/recovery/nethunter/Android.bp` — strip dead sources and deps from `libkaos_recovery`**

In `libkaos_recovery`, remove from `srcs`:
```
"decrypt_data.cpp",
"file_picker.cpp",
"partition_flasher.cpp",
```

Remove from `static_libs`:
```
"libdm",
"liblp",
```

The result `srcs` block should contain only:
```
"kaos_ui.cpp",
"kaos_keyboard.cpp",
"boot_selector.cpp",
"boot_selector_ui.cpp",
"chroot_installer.cpp",
```

- [ ] **Step 2: Edit `bootable/recovery/Android.bp` — remove `libtwrp_ui` definition and any target that references it**

Search for and remove:
- The entire `cc_library_static { name: "libtwrp_ui" ... }` block
- Any `"libtwrp_ui"` entry in `static_libs` or `whole_static_libs` of other targets

Do NOT remove `libtwrp_data` — it is still used by `libmultirom` (system partition build).

Verify after edit:
```bash
grep -n 'libtwrp_ui' bootable/recovery/Android.bp
```
Expected: no output.

- [ ] **Step 3: Edit `device/xiaomi/perseus/BoardConfig.mk` — remove all TWRP/MultiROM flags**

Delete every line matching `TW_`, `TWRP_`, or `MR_`. Keep exactly these four recovery lines:

```makefile
BOARD_RECOVERYIMAGE_PARTITION_SIZE := 67108864
BOARD_INCLUDE_RECOVERY_DTBO := true
TARGET_RECOVERY_FSTAB := $(DEVICE_PATH)/recovery.fstab
TARGET_RECOVERY_UI_LIB := librecovery_ui_perseus
```

Verify after edit:
```bash
grep -E '^TW_|^TWRP_|^MR_' device/xiaomi/perseus/BoardConfig.mk
```
Expected: no output.

- [ ] **Step 4: Build the recovery library to catch any broken deps**

```bash
source build/envsetup.sh && lunch lineage_perseus-bp1a-userdebug
build/soong/soong_ui.bash --make-mode libkaos_recovery
```
Expected: `[100% N/N] ...` with no errors.

- [ ] **Step 5: Commit**

```bash
git add device/xiaomi/perseus/BoardConfig.mk \
        bootable/recovery/Android.bp \
        bootable/recovery/nethunter/Android.bp
git commit -m "recovery: strip TWRP flags from BoardConfig and Android.bp, clean libkaos_recovery deps"
```

---

## Task 4: Add `ChrootInstaller::InstallToPath`

**Files:** `bootable/recovery/nethunter/chroot_installer.h`, `bootable/recovery/nethunter/chroot_installer.cpp`

`InstallToPath` extracts a distro archive to an arbitrary path under `/data/.stowaway/` and appends an entry to `distros.conf`. This is distinct from the legacy `InstallFromZip` (which targets the fixed `/data/local/nhsystem` path).

- [ ] **Step 1: Add declaration to `chroot_installer.h`**

Inside `class ChrootInstaller`, after the existing `InstallFromZip` declaration, add:

```cpp
  // Install distro rootfs archive to /data/.stowaway/<distro_name>/.
  // Supports .zip (via libziparchive) and .tar.{xz,gz,bz2} (via subprocess tar).
  // Appends a distros.conf entry with status=installed on success.
  // progress_callback(percentage 0-100, status_message)
  InstallStatus InstallToPath(
      const std::string& archive_path,
      const std::string& dest_path,
      const std::string& distro_name,
      std::function<void(int, const std::string&)> progress_callback);
```

Also add this private helper declaration:

```cpp
  // Extract a .tar.{xz,gz,bz2} archive via subprocess.
  bool ExtractTar(const std::string& archive_path,
                  const std::string& dest_path,
                  std::function<void(int, const std::string&)> progress_callback);

  // Append or update a distros.conf entry for the installed distro.
  void UpdateDistrosConf(const std::string& distro_name,
                         const std::string& dest_path);
```

- [ ] **Step 2: Implement `InstallToPath` in `chroot_installer.cpp`**

Add at the end of the file, before the closing `}` of the `nethunter` namespace:

```cpp
InstallStatus ChrootInstaller::InstallToPath(
    const std::string& archive_path,
    const std::string& dest_path,
    const std::string& distro_name,
    std::function<void(int, const std::string&)> progress_callback) {

  progress_callback(0, "Checking space...");

  // Require at least 2 GB free on /data
  if (GetAvailableSpace("/data") < 2ULL * 1024 * 1024 * 1024) {
    progress_callback(0, "Insufficient space on /data (need 2 GB)");
    return InstallStatus::INSUFFICIENT_SPACE;
  }

  // Create destination directory
  if (mkdir(dest_path.c_str(), 0755) != 0 && errno != EEXIST) {
    PLOG(ERROR) << "mkdir " << dest_path;
    return InstallStatus::PERMISSION_ERROR;
  }

  progress_callback(5, "Extracting archive...");

  bool ok = false;
  const std::string ext4 = ".zip";
  if (archive_path.size() > 4 &&
      archive_path.substr(archive_path.size() - 4) == ext4) {
    ok = ExtractZip(archive_path, dest_path, progress_callback);
  } else {
    ok = ExtractTar(archive_path, dest_path, progress_callback);
  }

  if (!ok) return InstallStatus::EXTRACTION_FAILED;

  progress_callback(95, "Updating distros.conf...");
  UpdateDistrosConf(distro_name, dest_path);

  progress_callback(100, "Done.");
  return InstallStatus::SUCCESS;
}

bool ChrootInstaller::ExtractTar(
    const std::string& archive_path,
    const std::string& dest_path,
    std::function<void(int, const std::string&)> progress_callback) {

  // Determine decompression flag from extension
  std::string flag;
  if (archive_path.size() > 7 &&
      archive_path.substr(archive_path.size() - 7) == ".tar.xz") {
    flag = "-xJf";
  } else if (archive_path.size() > 7 &&
             archive_path.substr(archive_path.size() - 7) == ".tar.gz") {
    flag = "-xzf";
  } else if (archive_path.size() > 8 &&
             archive_path.substr(archive_path.size() - 8) == ".tar.bz2") {
    flag = "-xjf";
  } else {
    LOG(ERROR) << "Unknown archive extension: " << archive_path;
    return false;
  }

  // tar -xJf <archive> -C <dest>
  // Use execvp so we don't shell-expand any arguments (no injection risk).
  pid_t pid = fork();
  if (pid < 0) { PLOG(ERROR) << "fork"; return false; }

  if (pid == 0) {
    // child
    const char* args[] = {
      "tar", flag.c_str(), archive_path.c_str(), "-C", dest_path.c_str(), nullptr
    };
    execvp("tar", const_cast<char* const*>(args));
    _exit(127);
  }

  // parent: poll for completion (no real progress available from tar)
  progress_callback(10, "Extracting (this may take several minutes)...");
  int status;
  waitpid(pid, &status, 0);

  if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
    LOG(ERROR) << "tar exited with status " << WEXITSTATUS(status);
    return false;
  }

  progress_callback(90, "Extraction complete.");
  return true;
}

void ChrootInstaller::UpdateDistrosConf(const std::string& distro_name,
                                         const std::string& dest_path) {
  static constexpr const char* kDistrosConf = "/data/.stowaway/distros.conf";

  // Read existing file (may not exist on first install)
  std::string existing;
  android::base::ReadFileToString(kDistrosConf, &existing);

  // Skip update if this distro section already exists
  std::string section_header = "[" + distro_name + "]";
  if (existing.find(section_header) != std::string::npos) {
    // Replace status=available with status=installed if present
    std::string old_status = "status=available";
    std::string new_status = "status=installed";
    size_t pos = existing.find(old_status, existing.find(section_header));
    if (pos != std::string::npos) {
      existing.replace(pos, old_status.size(), new_status);
      android::base::WriteStringToFile(existing, kDistrosConf);
    }
    return;
  }

  // Append new section
  // Extract path component relative to /data/.stowaway/
  std::string rel_path = distro_name;  // dest_path basename
  size_t slash = dest_path.rfind('/');
  if (slash != std::string::npos) rel_path = dest_path.substr(slash + 1);

  std::string entry =
      "\n[" + distro_name + "]\n"
      "name=" + distro_name + "\n"
      "type=directory\n"
      "path=" + rel_path + "\n"
      "arch=arm64\n"
      "shell=/bin/bash\n"
      "init=/sbin/init\n"
      "hostname=" + distro_name + "\n"
      "status=installed\n"
      "url=local\n"
      "archive_format=tar.xz\n"
      "mode=hybridos\n";

  android::base::WriteStringToFile(existing + entry, kDistrosConf);
}
```

- [ ] **Step 3: Add missing includes to `chroot_installer.cpp`** (if not already present)

At the top of `chroot_installer.cpp`, ensure these includes exist:

```cpp
#include <sys/wait.h>
#include <android-base/file.h>
```

- [ ] **Step 4: Build to verify no compile errors**

```bash
build/soong/soong_ui.bash --make-mode libkaos_recovery
```
Expected: builds without error.

- [ ] **Step 5: Commit**

```bash
git add bootable/recovery/nethunter/chroot_installer.h \
        bootable/recovery/nethunter/chroot_installer.cpp
git commit -m "recovery: add ChrootInstaller::InstallToPath for multi-distro installs to /data/.stowaway/"
```

---

## Task 5: Create `KaosDevice`

**Files:** `bootable/recovery/nethunter/kaos_device.h` (new), `bootable/recovery/nethunter/kaos_device.cpp` (replace)

- [ ] **Step 1: Create `kaos_device.h`**

```cpp
// bootable/recovery/nethunter/kaos_device.h
#pragma once

#include <string>
#include <vector>

#include "recovery_ui/device.h"

namespace kaos {

// KaosDevice extends the LineageOS Device with one extra menu entry:
// "Kaos Tools", which opens a submenu for boot selection and distro install.
class KaosDevice : public Device {
 public:
  explicit KaosDevice(RecoveryUI* ui);
  ~KaosDevice() override = default;

  // Appends "Kaos Tools" to the standard LineageOS menu.
  const std::vector<std::string>& GetMenuItems() override;

  // Intercepts the "Kaos Tools" index; delegates all others to Device.
  BuiltinAction InvokeMenuItem(size_t menu_position) override;

 private:
  std::vector<std::string> menu_items_;

  void ShowNetHunterSubmenu();
  void ShowBootSelector();
  void ShowChrootInstaller();

  // Returns full paths of distro archives found on /sdcard and /mnt/media_rw.
  std::vector<std::string> FindArchives();
};

}  // namespace kaos
```

- [ ] **Step 2: Replace `kaos_device.cpp`** (full file — replaces the existing plain `Device` + `make_device()`)

```cpp
// bootable/recovery/nethunter/kaos_device.cpp
#include "kaos_device.h"

#include <dirent.h>
#include <sys/stat.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include <android-base/logging.h>

#include "boot_selector_ui.h"
#include "chroot_installer.h"
#include "nethunter_ui.h"
#include "recovery_ui/ui.h"

namespace kaos {

static const std::vector<std::string> kArchiveExts = {
    ".tar.xz", ".tar.gz", ".tar.bz2", ".zip",
};

static const std::vector<std::string> kSearchPaths = {
    "/sdcard",
    "/mnt/media_rw",
};

KaosDevice::KaosDevice(RecoveryUI* ui) : Device(ui) {}

const std::vector<std::string>& KaosDevice::GetMenuItems() {
  menu_items_ = Device::GetMenuItems();  // copy base items
  menu_items_.push_back("Kaos Tools");
  return menu_items_;
}

BuiltinAction KaosDevice::InvokeMenuItem(size_t menu_position) {
  // Index of "Kaos Tools" is base item count (we appended it last).
  size_t nethunter_idx = Device::GetMenuItems().size();
  if (menu_position == nethunter_idx) {
    ShowNetHunterSubmenu();
    return NO_ACTION;
  }
  return Device::InvokeMenuItem(menu_position);
}

void KaosDevice::ShowNetHunterSubmenu() {
  RecoveryUI* ui = GetUI();
  const std::vector<std::string> items = {
      "Boot selector",
      "Install distro from SD card / OTG",
      "Back",
  };
  while (true) {
    int sel = ui->ShowMenu(
        {"Kaos Tools"}, items, 0, /*menu_only=*/true,
        [this](int key, bool visible) { return HandleMenuKey(key, visible); },
        /*swiping_allowed=*/false);

    if (sel < 0 || sel == 2) return;  // Back or cancelled
    if (sel == 0) ShowBootSelector();
    if (sel == 1) ShowChrootInstaller();
  }
}

void KaosDevice::ShowBootSelector() {
  auto sel_ui = std::make_unique<boot_selector::BootSelectorUI>(GetUI(), this);
  sel_ui->ShowBootMenu();
}

void KaosDevice::ShowChrootInstaller() {
  RecoveryUI* ui = GetUI();

  // --- Step 1: find archives on external storage ---
  std::vector<std::string> archives = FindArchives();

  if (archives.empty()) {
    ui->ShowText(true);
    ui->Print("No distro archives found.\n\n");
    ui->Print("Place a .tar.xz / .tar.gz / .tar.bz2 / .zip\n");
    ui->Print("archive on your SD card or OTG drive root.\n\n");
    ui->Print("Press any key to go back.\n");
    ui->WaitInputEvent();
    return;
  }

  // --- Step 2: pick archive ---
  std::vector<std::string> archive_names;
  for (const auto& p : archives) {
    archive_names.push_back(p.substr(p.rfind('/') + 1));
  }
  archive_names.push_back("Back");

  int asel = ui->ShowMenu(
      {"Select distro archive"}, archive_names, 0, /*menu_only=*/true,
      [this](int key, bool visible) { return HandleMenuKey(key, visible); },
      /*swiping_allowed=*/false);

  if (asel < 0 || asel == static_cast<int>(archives.size())) return;
  const std::string archive_path = archives[asel];

  // --- Step 3: pick distro slot ---
  // Offer well-known distro keys that match distros.conf entries.
  // User picks the slot name; archive is extracted there regardless of filename.
  const std::vector<std::string> distro_slots = {
      "kali",         "kali-pro",    "kali_native",
      "sailfish",     "ubuntu-touch",
      "arch-arm64",   "alpine-arm64","void-arm64",
  };
  std::vector<std::string> slot_items = distro_slots;
  slot_items.push_back("Back");

  int dsel = ui->ShowMenu(
      {"Install to distro slot"}, slot_items, 0, /*menu_only=*/true,
      [this](int key, bool visible) { return HandleMenuKey(key, visible); },
      /*swiping_allowed=*/false);

  if (dsel < 0 || dsel == static_cast<int>(distro_slots.size())) return;
  const std::string distro_name = distro_slots[dsel];
  const std::string dest_path = std::string("/data/.stowaway/") + distro_name;

  // --- Step 4: run installer ---
  ui->ShowText(true);
  ui->Print("Installing '%s'\nfrom: %s\nto:   %s\n\n",
            distro_name.c_str(),
            archive_path.substr(archive_path.rfind('/') + 1).c_str(),
            dest_path.c_str());
  ui->SetProgressType(RecoveryUI::DETERMINATE);
  ui->ShowProgress(1.0, 0);

  kaos::ChrootInstaller installer;
  auto status = installer.InstallToPath(
      archive_path, dest_path, distro_name,
      [ui](int pct, const std::string& msg) {
        ui->SetProgress(pct / 100.0f);
        ui->Print("[%3d%%] %s\n", pct, msg.c_str());
      });

  ui->SetProgressType(RecoveryUI::EMPTY);

  if (status == kaos::InstallStatus::SUCCESS) {
    ui->Print("\nInstall complete. '%s' is ready.\n", distro_name.c_str());
  } else {
    ui->Print("\nInstall FAILED (error %d).\n", static_cast<int>(status));
    ui->Print("Check /tmp/recovery.log for details.\n");
  }
  ui->Print("\nPress any key to continue.\n");
  ui->WaitInputEvent();
}

std::vector<std::string> KaosDevice::FindArchives() {
  std::vector<std::string> result;
  for (const auto& base : kSearchPaths) {
    DIR* dir = opendir(base.c_str());
    if (!dir) continue;
    struct dirent* entry;
    while ((entry = readdir(dir)) != nullptr) {
      if (entry->d_type != DT_REG) continue;
      std::string name = entry->d_name;
      for (const auto& ext : kArchiveExts) {
        if (name.size() > ext.size() &&
            name.compare(name.size() - ext.size(), ext.size(), ext) == 0) {
          result.push_back(base + "/" + name);
          break;
        }
      }
    }
    closedir(dir);
  }
  std::sort(result.begin(), result.end());
  return result;
}

}  // namespace kaos

// Recovery framework entry point — dlopen'd by the recovery binary.
extern "C" Device* make_device() {
  auto* ui = new kaos::KaosUI();
  auto* device = new kaos::KaosDevice(ui);
  ui->SetDevice(device);
  return device;
}
```

- [ ] **Step 3: Add `kaos_device.h` to the include list in `librecovery_ui_kaos`'s Android.bp**

In `bootable/recovery/nethunter/Android.bp`, the `librecovery_ui_kaos` target already has `kaos_device.cpp` in `srcs`. Confirm `export_include_dirs` or `local_include_dirs` covers `.` so the new header is found. No change needed if already set.

```bash
grep -A5 'librecovery_ui_kaos' bootable/recovery/nethunter/Android.bp | grep 'include_dirs\|export'
```

- [ ] **Step 4: Build `librecovery_ui_kaos` to verify no compile errors**

```bash
build/soong/soong_ui.bash --make-mode librecovery_ui_kaos
```
Expected: clean build.

- [ ] **Step 5: Commit**

```bash
git add bootable/recovery/nethunter/kaos_device.h \
        bootable/recovery/nethunter/kaos_device.cpp
git commit -m "recovery: add KaosDevice with Kaos Tools submenu (boot selector + distro installer)"
```

---

## Task 6: Build and Flash Recovery Image

- [ ] **Step 1: Build full recovery image**

```bash
source build/envsetup.sh && lunch lineage_perseus-bp1a-userdebug
build/soong/soong_ui.bash --make-mode recoveryimage
```
Expected: `out/target/product/perseus/recovery.img` produced with no errors.

- [ ] **Step 2: Flash**

```bash
adb reboot bootloader
fastboot flash recovery out/target/product/perseus/recovery.img
fastboot reboot recovery
```

- [ ] **Step 3: Verify NetHunter submenu appears**

On device in recovery:
- Navigate main menu — confirm "Kaos Tools" appears as the last item
- Select it — confirm submenu shows "Boot selector" and "Install distro from SD card / OTG"

- [ ] **Step 4: Verify boot selector**

- Enter "Boot selector"
- Confirm installed distros from `/data/.stowaway/distros.conf` are listed
- Select one — confirm device reboots and trampoline picks up the persist flag

- [ ] **Step 5: Verify distro installer (smoke test)**

- Place a small `.tar.gz` on SD card
- Enter "Install distro from SD card / OTG"
- Confirm archive appears in list
- Select archive and distro slot
- Confirm extraction runs and progress is shown
- After completion, verify `/data/.stowaway/{distro}/` exists on device:

```bash
adb shell ls /data/.stowaway/
```

- [ ] **Step 6: Final commit if any last-minute fixes were made during testing**

```bash
git add -u
git commit -m "recovery: post-flash fixups from device verification"
```
