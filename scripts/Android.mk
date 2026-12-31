LOCAL_PATH := $(call my-dir)

# unshare_kaos — custom unshare(1) compiled from source.
# Required because Android's toybox unshare lacks -C (cgroup namespace) support.
include $(CLEAR_VARS)
LOCAL_MODULE            := unshare_kaos
LOCAL_MODULE_CLASS      := EXECUTABLES
LOCAL_SRC_FILES         := unshare.c
LOCAL_CFLAGS            := -Wall -static
LOCAL_FORCE_STATIC_EXECUTABLE := true
include $(BUILD_EXECUTABLE)

# kaos-display-bridge — SF surface lifecycle daemon for Phosh display.
# Talks to SurfaceFlinger directly via libgui (no libhybris compat layer --
# see header comment in kaos-display-bridge.cpp for why).
include $(CLEAR_VARS)
LOCAL_MODULE            := kaos-display-bridge
LOCAL_MODULE_TAGS       := optional
LOCAL_SRC_FILES         := kaos-display-bridge.cpp
LOCAL_SHARED_LIBRARIES  := libcutils libutils liblog libEGL libGLESv2 libbinder libgui libui
LOCAL_CFLAGS            := -Wall -Werror
include $(BUILD_EXECUTABLE)

# kaos-audio-bridge — plays a distro's sound through Android's audio service.
include $(CLEAR_VARS)
LOCAL_MODULE            := kaos-audio-bridge
LOCAL_MODULE_TAGS       := optional
LOCAL_SRC_FILES         := kaos-audio-bridge.cpp
LOCAL_SHARED_LIBRARIES  := libaaudio liblog
LOCAL_CFLAGS            := -Wall -Werror
include $(BUILD_EXECUTABLE)

# kaos-files — shows Android's shared storage inside a distro as an SD card.
include $(CLEAR_VARS)
LOCAL_MODULE            := kaos-files
LOCAL_MODULE_TAGS       := optional
LOCAL_SRC_FILES         := kaos-files.c
LOCAL_STATIC_LIBRARIES  := libfuse
LOCAL_CFLAGS            := -Wall -Werror -D_FILE_OFFSET_BITS=64 -DFUSE_USE_VERSION=317
include $(BUILD_EXECUTABLE)

# kaos-ios-bridge — joins iOS's screen and touch to kaos-display-bridge.
include $(CLEAR_VARS)
LOCAL_MODULE            := kaos-ios-bridge
LOCAL_MODULE_TAGS       := optional
LOCAL_SRC_FILES         := kaos-ios-bridge.c
LOCAL_CFLAGS            := -Wall -Werror
include $(BUILD_EXECUTABLE)

# kaos-ios-wifi — Wi-Fi for iOS when Android's Java side is off.
include $(CLEAR_VARS)
LOCAL_MODULE            := kaos-ios-wifi
LOCAL_MODULE_TAGS       := optional
LOCAL_SRC_FILES         := kaos-ios-wifi.c
LOCAL_CFLAGS            := -Wall -Werror
include $(BUILD_EXECUTABLE)

# kaos-ios-services — lets Android's sound service start when its Java side is off.
include $(CLEAR_VARS)
LOCAL_MODULE            := kaos-ios-services
LOCAL_MODULE_TAGS       := optional
LOCAL_SRC_FILES         := kaos-ios-services.c
LOCAL_SHARED_LIBRARIES  := libbinder_ndk liblog
LOCAL_CFLAGS            := -Wall -Werror
include $(BUILD_EXECUTABLE)

# kaos-display-ctl — CLI to send show/hide/quit to kaos-display-bridge.
include $(CLEAR_VARS)
LOCAL_MODULE            := kaos-display-ctl
LOCAL_MODULE_TAGS       := optional
LOCAL_SRC_FILES         := kaos-display-ctl.c
LOCAL_CFLAGS            := -Wall -Werror
include $(BUILD_EXECUTABLE)

# kaos-touch-input — uinput touchscreen bridge for Phosh native touch.
include $(CLEAR_VARS)
LOCAL_MODULE            := kaos-touch-input
LOCAL_MODULE_TAGS       := optional
LOCAL_SRC_FILES         := kaos-input.c
LOCAL_CFLAGS            := -Wall -Werror
include $(BUILD_EXECUTABLE)

# kaos-rootd — root shell for the Kaos app and adb only.
include $(CLEAR_VARS)
LOCAL_MODULE            := kaos-rootd
LOCAL_MODULE_TAGS       := optional
LOCAL_SRC_FILES         := kaos-rootd.c
LOCAL_SHARED_LIBRARIES  := liblog
LOCAL_CFLAGS            := -Wall -Werror
include $(BUILD_EXECUTABLE)

# kaos.c — compiled Kaos helper binary.
include $(CLEAR_VARS)
LOCAL_MODULE            := kaos
LOCAL_MODULE_CLASS      := EXECUTABLES
LOCAL_SRC_FILES         := kaos.c
LOCAL_CFLAGS            := -Wall -Werror
include $(BUILD_EXECUTABLE)

