#!/bin/sh
# Build and install the KGSL-targeted Mesa (Zink-on-Turnip) used by the
# Ubuntu/Kali overlay-mode phoc renderer, inside a Kaos rootfs chroot.
# Called by hybris/kaos-configs/build-rootfs.sh during rootfs creation.
#
# This is NOT the same build as hybris/mw/mesa-freedreno's own README
# (that one targets SailfishOS cold boot: direct DRM/KMS scanout via
# card0, built+packaged with mb2/RPM). Overlay mode never does DRM/KMS
# scanout -- phoc runs WLR_BACKENDS=headless and hands frames to
# kaos-ui-capture/kaos-display-bridge instead -- so it only needs a GPU
# rendering context via a DRM *render node* (/dev/dri/renderD128), which
# is safely multi-client and doesn't fight Android's own SurfaceFlinger/
# HWC2 for the display the way a real scanout path would. This build
# targets exactly that: Turnip (Vulkan) driving the GPU via KGSL
# directly, with Zink translating phoc's GLES2 calls to Vulkan on top.
#
# This exact configuration was built and confirmed working by hand on
# the Ubuntu overlay rootfs around 2026-08-31 (see the dated comments in
# the generated phosh.service.d/kaos.conf), but was never captured as a
# script -- replacing that rootfs later lost it with no way to
# reproduce it. This script is the first attempt at making it
# reproducible; expect to iterate on missing apt deps or meson options
# the same way build-wlroots-hwcomposer-chroot.sh needed several rounds
# of "confirmed live" fixes.
#
# Source: Mesa 25.1.4, vendored at hybris/mw/mesa-kgsl (pulled from
# kamstar.tech's build-deps mirror, same version pinned in the kaos.conf
# comments) and copied into /usr/src/mesa-kgsl by build-rootfs.sh before
# this script runs, same as every other vendored build-dep here.
#
# Installed to an isolated prefix (/usr/local/mesa-kgsl), never /usr --
# this must NOT replace the system/apt Mesa that other GL consumers in
# the rootfs may still want. kaos.conf's LD_LIBRARY_PATH already points
# here ahead of /usr/lib/hybris for exactly this reason.
set -e

MESA_PREFIX="/usr/local/mesa-kgsl"
# GNOME needs "enabled": mutter links libglvnd's libGL, which can't drive a non-glvnd libEGL (black screen)
MESA_GLVND="${MESA_GLVND:-disabled}"

# python3-mako/python3-yaml: Mesa's own codegen (NIR opcodes, Vulkan
# entrypoints, etc.) requires both; python3-yaml is a Mesa 25.x-specific
# addition (see hybris/mw/mesa-freedreno's own git history for the same
# requirement on the SailfishOS RPM build). libexpat1-dev/zlib1g-dev/
# libzstd-dev are plain Mesa build deps (disk-cache compression, XML
# parsing) not already pulled in by the wlroots-hwcomposer/phoc apt
# install earlier in build-rootfs.sh. libwayland-egl-backend-dev: needed
# by -Dplatforms=wayland specifically, not covered by libwayland-dev
# alone. Confirmed live 2026-10-19: meson.build:2036 ERROR: Dependency
# "wayland-egl-backend" not found.
apt-get install -y \
    python3-mako python3-yaml libexpat1-dev zlib1g-dev libzstd-dev \
    libwayland-egl-backend-dev
[ "$MESA_GLVND" = "enabled" ] && apt-get install -y libglvnd-dev

cd /usr/src/mesa-kgsl

# -Dgallium-drivers=zink: Zink is Mesa's OpenGL(ES)-over-Vulkan driver --
#   this is what gives phoc's WLR_RENDERER=gles2 a working GPU backend
#   without a native GLES driver for this GPU/kernel combination.
# -Dvulkan-drivers=freedreno: Turnip, the open Adreno Vulkan driver Zink
#   rides on.
# -Dfreedreno-kmds=kgsl,msm: named explicitly in the kaos.conf comments.
#   kgsl = submit GPU commands via the Adreno kernel driver directly
#   (/dev/kgsl-3d0); msm = also build the msm_drm/render-node path Mesa's
#   own buffer allocation (GBM) needs. Both together is what lets Turnip
#   submit through kgsl while still importing/exporting dma-bufs via the
#   generic DRM render node -- the two sides of the "interop" that
#   docs/handoffs/SESSION_HANDOFF_2026-09-23.md's cold-boot scanout path never solved,
#   but which this headless/render-node-only use case does not need to
#   solve either (no scanout buffer import involved).
# -Dplatforms=wayland: phoc only ever asks for the Wayland EGL platform.
# -Dllvm=disabled: Zink/Turnip's NIR pipeline doesn't go through LLVM --
#   only llvmpipe/swrast and rusticl would need it, neither built here.
# -Dglx=disabled: no X11 in this path.
# --libdir=lib: Ubuntu's meson defaults libdir to lib/aarch64-linux-gnu
#   (multiarch), which doesn't match kaos.conf's hardcoded plain
#   /usr/local/mesa-kgsl/lib* paths. Confirmed live 2026-10-20.
# -Dgles2=enabled: defaults to disabled -- without it, no libGLESv2 and
#   no zink_dri.so get built at all (nothing to dispatch WLR_RENDERER=
#   gles2 to). Confirmed live 2026-10-20.
# -Dglvnd=disabled: meson auto-detects libglvnd-dev and defaults to
#   glvnd dispatch otherwise, which installs libEGL_mesa.so + a vendor
#   JSON instead of a plain libEGL.so.1 -- glvnd's own dispatcher always
#   loads the SYSTEM libEGL.so.1 and reads vendor config from a fixed
#   system path, so our LD_LIBRARY_PATH-first trick (same one wlroots-
#   hwcomposer relies on) has no effect on it at all. Confirmed live
#   2026-10-20.
meson setup build \
    --prefix="$MESA_PREFIX" \
    --libdir=lib \
    --buildtype=release \
    -Dgallium-drivers=zink \
    -Dvulkan-drivers=freedreno \
    -Dfreedreno-kmds=kgsl,msm \
    -Dplatforms=wayland \
    -Degl=enabled \
    -Dgbm=enabled \
    -Dglx=disabled \
    -Dllvm=disabled \
    -Dgles1=disabled \
    -Dgles2=enabled \
    -Dglvnd="$MESA_GLVND"
ninja -C build
ninja -C build install
