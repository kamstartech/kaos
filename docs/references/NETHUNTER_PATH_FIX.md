# NetHunter Build Path Fix

## Issue Found

**Error:**
```
FAILED: ninja: 'device/xiaomi/perseus/kaos/nethunter/scripts/nh-su', needed by 'out/target/product/perseus/system/xbin/nh-su', missing and no known rule to make it
```

**Root Cause:** Double path in `nethunter.mk`

In this file, `$(LOCAL_PATH)` already equals `device/xiaomi/perseus/kaos/`, so we were incorrectly adding `nethunter/` again:

```makefile
# WRONG (double nethunter/)
$(LOCAL_PATH)/nethunter/scripts/nh-su
# Expands to: device/xiaomi/perseus/kaos/nethunter/scripts/nh-su ❌
```

## Fix Applied

**Before:**
```makefile
PRODUCT_COPY_FILES += \
    $(LOCAL_PATH)/nethunter/scripts/nethunter-installer.sh:...
    $(LOCAL_PATH)/nethunter/scripts/nh-mode:...
    $(LOCAL_PATH)/nethunter/scripts/nh-su:...
    $(LOCAL_PATH)/nethunter/init.nethunter.rc:...
```

**After:**
```makefile
PRODUCT_COPY_FILES += \
    $(LOCAL_PATH)/scripts/nethunter-installer.sh:...
    $(LOCAL_PATH)/scripts/nh-mode:...
    $(LOCAL_PATH)/scripts/nh-su:...
    $(LOCAL_PATH)/init.nethunter.rc:...
```

## Files Fixed

1. All script paths (6 files)
2. Init script path (1 file)

## Status

✅ **Fixed** - Paths corrected
✅ **Verified** - All source files exist
⏳ **Ready to rebuild**

## Rebuild Command

```bash
# Continue the build
mka systemimage
```

The build should now complete successfully!
