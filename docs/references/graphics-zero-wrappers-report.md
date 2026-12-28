# Graphics / Homescreen Zero-Wrapper Report

**Device:** Xiaomi Mi Mix 3 (perseus) — SDM845 / Adreno 630  
**Kernel:** 4.9.337-perf (KGSL-only GPU, `msm_drm` display-only SDE)  
**Rootfs:** SailfishOS 5.0.0.76 on LineageOS 22.2 (Android 15)  
**Date:** 2026-06-13

---

## 1. Where we are

| Item | Status |
|------|--------|
| Lipstick setgid restored (real + effective `privileged`) | ✅ done |
| Black screen fixed without a wrapper | ✅ done via `/etc/drirc` forcing `dri_driver=zink` for `msm` |
| Booster protocol failures / lockscreen unlock | ✅ fixed by `Type=oneshot` + wait for `/run/display/wayland-0` |
| Devicelock services unmasked | ✅ done |
| `sailfish-homescreen-services` wrapper | ⚠️ still present (live fix only) |
| Lockscreen left/right swipe tested | ❌ not tested yet |

The `/etc/drirc` change is **not** a wrapper — it is a Mesa configuration file that is read before Mesa’s `__normal_user()` guard, so it works for the setgid `lipstick` binary. It has now been added to source control at:

`hybris/droid-configs/sparse/etc/drirc`

This means it will survive a redeploy; previous live-only changes would not.

---

## 2. Why native `msm` Gallium cannot drive lipstick

Lipstick needs `EGL_WL_bind_wayland_display` so it can call `eglBindWaylandDisplayWL()` and share buffers with the Wayland compositor.

In Mesa’s EGL DRI2 code (`src/egl/drivers/dri2/egl_dri2.c`), that extension is only advertised when the screen reports **both** `DRM_PRIME_CAP_IMPORT` and `DRM_PRIME_CAP_EXPORT`:

```c
if (dri2_dpy->has_dmabuf_import && dri2_dpy->has_dmabuf_export)
   flags |= WAYLAND_DRM_PRIME;
```

On this device the Adreno 630 GPU is exposed only through `/dev/kgsl-3d0`, not through an `msm` DRM render node. The native Gallium `msm` driver therefore queries `DRM_CAP_PRIME` on a KGSL file descriptor and gets **no export capability**, so `EGL_WL_bind_wayland_display` is missing and lipstick shows a black screen.

Zink avoids this because it sits on top of Turnip Vulkan, and Turnip explicitly sets:

```c
caps->dmabuf = DRM_PRIME_CAP_IMPORT | DRM_PRIME_CAP_EXPORT;
```

when the Vulkan device supports `KHR_external_memory_fd`, `EXT_external_memory_dma_buf`, and `EXT_queue_family_foreign` — which Turnip/KGSL does.

### Kernel-patch angle

A kernel patch that makes the **KGSL** driver export GPU memory as dma-buf would let native Gallium `msm` advertise prime export and would eliminate the need for Zink/Turnip. However:

- The downstream 4.9 KGSL driver in `kernel/xiaomi/sdm845/drivers/gpu/msm/kgsl.c` currently only **imports** dma-buf (see `KGSL_GPUOBJ_IMPORT`, `dma_buf_get`, `dma_buf_attach`, etc.).
- There is no `gem_prime_export` / `prime_handle_to_fd` path for KGSL memory.
- Adding one is a **non-trivial feature**: it needs a `dma_buf_ops` implementation for KGSL `kgsl_mem_entry` objects, handling cache coherency, IOMMU mappings, and fence synchronization.

This is not a one-line fix and would require careful validation. It is the “pure native driver” path, but it is a project of its own.

---

## 3. Remaining wrapper: `sailfish-homescreen-services`

### Problem

`sailfish-homescreen-services` is installed setgid `privileged`, but it does **not** reset its real GID on startup. Lipstick’s lockscreen selector checks the **real** GID and rejects the daemon, so swipe-to-unlock fails without the wrapper.

The current live fix is a small setgid wrapper that does:

```c
setregid(getegid(), getegid());
execv("/usr/libexec/sailfish-homescreen-services.real", argv);
```

This works but violates the “no wrappers” rule.

### Zero-wrapper options

| # | Fix | Pros | Cons |
|---|-----|------|------|
| A | Patch the daemon source to call `setregid(getegid(), getegid())` at startup. | Cleanest, no privilege widening. | Needs SailfishOS source/SRPM for `sailfish-homescreen-services`; not in this tree. |
| B | Systemd service: set `Group=privileged` (and drop wrapper). | No source needed, no wrapper. | Daemon runs with real GID `privileged`; may create files with that group. Needs D-Bus/session-bus verification. |
| C | Add `defaultuser` to the `privileged` group. | Simplest. | Widens `privileged` access to every process running as `defaultuser`. |

**Recommended first step:** try option B on the live rootfs. The service likely runs under the user session, so a drop-in override can be tested without rebuilding packages:

```ini
# /etc/systemd/system/sailfish-homescreen-services.service.d/00-privileged-gid.conf
[Service]
Group=privileged
```

Then:

```bash
systemctl daemon-reload
systemctl --user restart sailfish-homescreen-services   # or systemctl restart, depending on unit type
```

If the unit is a user service, the override may need to be placed under `~defaultuser/.config/systemd/user/...` instead of `/etc/systemd/system/`.

---

## 4. Zink vs native driver for apps

You mentioned some apps do not work well with Zink. The current `/etc/drirc` forces Zink for **all** processes that Mesa would otherwise load as `msm`. Once lipstick is confirmed working, we can narrow it so only lipstick (and startup-wizard) use Zink, while other apps use native Gallium `msm`:

```xml
<driconf>
  <device driver="msm">
    <application name="lipstick">
      <option name="dri_driver" value="zink" />
    </application>
    <application name="startup-wizard">
      <option name="dri_driver" value="zink" />
    </application>
  </device>
</driconf>
```

Apps only need `DRM_PRIME_CAP_IMPORT` to consume Wayland buffers from the compositor; they do not need `EGL_WL_bind_wayland_display`, so native `msm` may be sufficient for them. This needs testing app-by-app.

---

## 5. Recommended next steps

1. **Remove the `sailfish-homescreen-services` wrapper live**
   - Back out the current wrapper.
   - Apply the systemd `Group=privileged` override.
   - Reboot and test lockscreen left/right swipe.

2. **Test narrow `drirc`**
   - Restrict Zink to lipstick/startup-wizard only.
   - Verify apps that were problematic under Zink now work under native `msm`.

3. **If you still want native `msm` for lipstick too**
   - This requires either:
     - a Mesa change to make Gallium/KGSL advertise and implement dma-buf export (large), or
     - a kernel change to add dma-buf export to KGSL (large).
   - Both are feasible but are separate engineering tracks, not quick patches.

4. **Source durability**
   - The `/etc/drirc` file is now in `hybris/droid-configs/sparse/etc/drirc`.
   - Any systemd override for homescreen-services should be added to the same `sparse` tree once tested.

---

## 6. Open questions

- Which apps are failing under Zink, and what are the failure modes? (visual corruption, crashes, performance, shader link warnings?)
- Is `sailfish-homescreen-services` a system unit or a user unit? The exact override path depends on this.
- Does lockscreen swipe work once the homescreen-services GID issue is fixed?

---

*Report generated from local source analysis; no device commands were executed because the SSH approval was rejected. Re-run with device access if live verification is needed.*
