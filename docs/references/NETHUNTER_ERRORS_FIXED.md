# NetHunter Build Errors - Fixed

## Error 1: Init Script Syntax Error

**Error Message:**
```
host_init_verifier: device/xiaomi/perseus/kaos/init.nethunter.rc: 72: start requires 1 argument
```

**Problem:**
Line 72 had:
```rc
start nethunter-mode stealth  ❌ Wrong - 'start' only takes service name
```

**Fix:**
Changed to use `exec_background` instead:
```rc
exec_background /vendor/bin/nh-mode stealth  ✅ Correct
```

---

## Error 2: Duplicate Property Assignment

**Error Message:**
```
error: found duplicate sysprop assignments:
ro.adb.secure=0
ro.adb.secure=1
```

**Problem:**
Two conflicting assignments:
1. `PRODUCT_DEFAULT_PROPERTY_OVERRIDES += ro.adb.secure=0` (enable ADB root)
2. `PRODUCT_PROPERTY_OVERRIDES += ro.adb.secure=1` (stealth mode)

**Fix:**
Removed both conflicting lines. ADB root is now controlled by:
- Developer Options → Root Access (user controlled)
- Default behavior from LineageOS

---

## Changes Made

### File 1: `init.nethunter.rc`
**Line 72:**
```diff
- start nethunter-mode stealth
+ exec_background /vendor/bin/nh-mode stealth
```

### File 2: `nethunter.mk`
**Lines 18-26:**
```diff
# Stealth mode properties (default)
PRODUCT_PROPERTY_OVERRIDES += \
-   ro.adb.secure=1 \
    ro.secure=1 \
    ro.debuggable=0 \
    persist.sys.root_access=0 \
    ro.build.tags=release-keys

-# Enable ADB root by default (can be hidden in stealth mode)
-PRODUCT_DEFAULT_PROPERTY_OVERRIDES += \
-   ro.adb.secure=0
+# Enable ADB root by default (controlled by Developer Options)
+# Removed ro.adb.secure from here to avoid conflict
```

---

## Status

✅ **Init script syntax fixed**
✅ **Property conflict removed**
⏳ **Ready to rebuild**

## Rebuild Command

```bash
mka systemimage
```

Build should now complete successfully!
