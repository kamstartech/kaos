# Concurrent Android Guest Container via harbour-containers

**Date:** 2026-07-16
**Author:** Claude Code (brainstorming session)
**Device:** Xiaomi Mi Mix 3 (perseus)
**Status:** Design approved, pending implementation plan

---

## Problem Statement

The device currently supports Android and SailfishOS as mutually exclusive boot personalities: `HybridOS` hands PID 1 from one to the other via `switch_root`, so only one OS's userspace is ever resident at a time. There is no way to run Android *while SailfishOS is the active session*.

`harbour-containers` (forked to `kamstartech/harbour-containers`, cloned at `hybris/mw/harbour-containers`) already gives SailfishOS a working LXC container manager — Debian/Arch/Kali guests get an Xwayland desktop bridged into an SFOS window via a `qxcompositor` companion process. That mechanism doesn't work for Android as-is: Android's `SurfaceFlinger` doesn't speak Wayland or X11 natively, and a second, independent instance of Android's own HAL daemons would contend with the ones SailfishOS's own `lipstick` (via the `hwcomposer` QPA plugin) already owns.

## Goal

Run Android's real userspace (`init`, `hwservicemanager`, `SurfaceFlinger`, `Zygote`/`system_server`, apps) as a new LXC container type inside `harbour-containers`, sourced from this project's own built ROM (`out/target/product/perseus`) rather than a downloaded generic image, with its UI appearing as an ordinary window on the SailfishOS desktop via the existing `qxcompositor` bridge.

**Milestone 1 (this design's bar for "working"):** SurfaceFlinger running inside the container successfully renders *any* frame into an SFOS-visible Wayland window. Zygote, apps, and input are explicitly out of scope for milestone 1.

## Non-Goals

- Not building a generic "install any Android image" flow — this is scoped to this device's own ROM build.
- Not touching the existing HybridOS `switch_root` boot mechanism at all; this is fully additive.
- Not attempting full app-store-grade Android compatibility (Zygote/app support is a later phase, not milestone 1).
- Not exposing real, FBE-unlocked native Android user data before Phase 4, and even then, never by enrolling new gatekeeper/TEE credentials (see Risks).

---

## Prior Art (verified, not assumed)

- **Upstream Waydroid** (actively maintained, currently 1.6.3; this design references the pinned `1.5.4` submodule commit cloned into `hybris/mw/waydroid/upstream`) does not patch SurfaceFlinger's core. It ships a replacement **hwcomposer HAL module** (`wayland-hwc`) that backs onto a Wayland client connection instead of real display hardware, and passes through host DRM render nodes for GPU accel. SurfaceFlinger itself is stock AOSP.
- **`sailfishos-open/waydroid`** (cloned at `hybris/mw/waydroid`) is a thin, currently-maintained (last commit 2025-08-29) Sailfish packaging layer around unmodified upstream Waydroid: a systemd unit, a Jolla Settings QML toggle, and — the genuinely reusable piece — `/etc/gbinder.d/` config (`anbox-hybris.conf` / `anbox-mainline.conf`) mapping device-specific binder node names and AIDL/HIDL protocol versions for `gbinder`.
- Both use **LXC** (matching `harbour-containers`' own container tech) and **gbinder** for binder marshalling — the same bridge this project's TRD-035 NFC fix (`libgbinder` `BINDER_SYS_HEADER`/`BINDER_VND_HEADER`) touched. That fix resolved one protocol-header/vendor-stability issue in `vndservicemanager`; it's evidence this project can debug `gbinder`/service-manager problems, not evidence the full HIDL/AIDL service-enumeration surface for Android 15 is already understood.
- `upstream/tools/helpers/lxc.py::generate_nodes_lxc_config()` is the concrete reference for exactly which device nodes a guest needs (binder, ashmem, ion, GPU render node, framebuffer, `/dev/kgsl-3d0`, etc.), each wired via a plain `lxc.mount.entry` bind line in the container's own LXC config — no host-side staging step.
- Critically, for hybris-type devices that same function does **not** give the guest an independent `/vendor` mount. It `rbind`s the **host's own already-mounted `/vendor`** plus the host's `/dev/hwbinder` (as `host_hwbinder`) into the container, so the guest's HIDL/AIDL clients talk to the host's *already-running* HAL daemons instead of spawning a second, contending set. This is the mechanism that avoids the hardware-contention problem this design worried about at the outset. **Open question, not yet resolved by this design:** the host confirmed-running `vndservicemanager`/`hwservicemanager` (per TRD-035) has its own single-registration assumptions. Whether the guest runs its own manager instance for the `/dev/binder` (framework) domain while deferring to the host's manager only for the `host_hwbinder` (vendor/hw) domain — or whether any manager-level contention exists even with that split — is unverified and needs to be answered in Phase 0/1, not assumed here.

## Live Device Findings (verified via SSH against the running device, not assumed)

Device was live-inspected while booted into SailfishOS 5.0.0.76 (kernel 4.9.337) at the time of this design:

- `/system`, `/vendor`, `/product`, `/odm`, `/system_ext` are **already active** dynamic partitions (`dm-1` through `dm-5`, confirmed via `dmsetup table`), mounted read-only by `droid-hal-startup.sh` for the host's own hybris compat-layer needs. No `liblp`/dynamic-partition-activation work is needed — this was the design's single biggest assumed risk, and it's already solved by existing boot infrastructure.
- What's mounted right now is the **host's own masked view**: `disabled_services.rc` (`/usr/libexec/droid-hybris/system/etc/init/disabled_services.rc`) uses Android init's `override + disabled` trick, applied via **tmpfs mounted directly over each `.rc` file path**, to kill `surfaceflinger`, `cameraserver`, `audioserver`, `netd`, `installd`, `update_engine`, `lmkd`, `storaged`, `bootanim`, and `gpu` — because the host's own `lipstick` doesn't want any of Android's own service processes running. The guest needs several of these *enabled* (`surfaceflinger`, `audioserver`, `netd`, `lmkd`, `installd`), so it cannot simply bind-mount the host's already-masked `/system`. A **fresh, independent mount** of the same already-active `dm-1` device is unaffected by the host's per-mountpoint tmpfs masks, and gets its own, much shorter disable list via the identical mechanism.
- `/data` (`/dev/sda22`, by-name `userdata`) is **the same live, read-write partition the running SailfishOS session is already using** — not a separate untouched Android partition. It already holds `.stowaway/` (HybridOS's own distro storage) alongside real native Android userdata (`/data/data`, `/data/user`, `/data/system`, etc.). `/data/data` currently shows garbled/encrypted-looking directory names, consistent with Android's file-based encryption never having been unlocked in a SailfishOS session (`vold` is one of the masked services).
- SailfishOS's own boot already shadows `/data/misc` with a scratch overlay (`lowerdir=/data/misc,upperdir=/tmp/misc-upper`) rather than writing back to the real partition for that subtree — direct precedent for treating sensitive/risky `/data` subtrees as protected-by-overlay rather than raw shared writes.

---

## Architecture

```
┌─────────────────────────────────────────────────────────────┐
│ SailfishOS (host)                                            │
│  lipstick ── owns the real HWComposer HAL (hwcomposer QPA)   │
│                                                                │
│  harbour-containers daemon.py (root, D-Bus system service)   │
│    ├─ existing: arch/debian/kali container methods (lxc.py)  │
│    └─ NEW: android container methods (lxc_android.py)        │
│         ├─ writes LXC config referencing already-active       │
│         │  dm-1/3/4/5 (system/product/odm/system_ext) as      │
│         │  fresh direct mounts                                │
│         ├─ rbinds host's live /vendor + /dev/hwbinder          │
│         │  (host_hwbinder) — reuses host's HAL daemons,        │
│         │  no independent vendor mount                        │
│         ├─ bind-mounts host's live /data — Phase 4 ONLY,      │
│         │  not independent (see Phased Plan / Risks)          │
│         ├─ activates guest APEX modules + guest linkerconfig   │
│         │  (independent of host's own APEX/linkerconfig)      │
│         ├─ applies guest-specific disabled_services.rc-style  │
│         │  overlay via lxc.hook.mount (before pivot_root)      │
│         └─ starts the LXC container                           │
│                                                                │
│  qxcompositor (runs as defaultuser) ── existing Wayland-bridge│
│    binary reused as-is; daemon.py's xsession orchestration    │
│    methods need Android-specific wiring, not a drop-in reuse  │
└─────────────────────────────────────────────────────────────┘
                          │ LXC boundary
┌─────────────────────────────────────────────────────────────┐
│ Android guest container                                      │
│  init → hwservicemanager → SurfaceFlinger → Zygote/system_   │
│  server → apps                                                │
│                                                                │
│  gbinder bridges HIDL/AIDL calls to the HOST's hybris HAL      │
│  daemons via host_hwbinder, using /etc/gbinder.d/-style        │
│  device-node config (adapted from waydroid-gbinder-config-    │
│  hybris)                                                       │
│                                                                │
│  SurfaceFlinger's output goes through Waydroid's Wayland-     │
│  backed hwcomposer HAL (wayland-hwc), NOT the real HWC        │
│  device — connects out as an ordinary Wayland client, same    │
│  as qxcompositor's existing container windows.                │
└─────────────────────────────────────────────────────────────┘
```

## Components

**A. `harbour-containers` daemon layer** — new `service/libs/lxc_android.py` alongside the existing `lxc.py`; new `daemon.py` D-Bus methods (`android_container_create`/`_start`/`_stop`/`_attach`) mirroring the existing polkit-gated pattern. QML gets a single fixed "Android" entry rather than the generic dist/arch/release picker used for Debian/Arch/Kali, since there's exactly one source ROM.

**B. Rootfs provisioning:**
- `system`, `product`, `odm`, `system_ext` (`dm-1`/`dm-3`/`dm-4`/`dm-5`): fresh `lxc.mount.entry = /dev/dm-N <path> ext4 ro 0 0` lines in the container's own LXC config. Safe because these are read-only; multiple independent read-only mounts of the same block device are fine.
- `vendor`: **not** independently mounted. `rbind` the host's live `/vendor` (`lxc.mount.entry = /vendor vendor_extra none rbind,optional 0 0`) plus the host's `/dev/hwbinder` as `dev/host_hwbinder`, modeled on `sailfishos-open/waydroid`'s hybris-mode pattern. Note: that pattern was designed for a host that is a *normal* Linux system consuming vendor HALs as a library client, not a second Android-derived userspace with its own `vndservicemanager` already running (per TRD-035) — see the open question flagged in Prior Art.
- `data`: bind-mount (not independent mount — ext4 read-write cannot safely support two independent concurrent mounts of the same device) of the host's live `/data`, deferred to Phase 4 (see Risks).
- Device/HAL nodes (binder, ashmem, ion, GPU render node, framebuffer, `/dev/kgsl-3d0`, etc.): reused near-verbatim from `upstream/tools/helpers/lxc.py::generate_nodes_lxc_config()`.

**C. Init/service overlay** — applies only to the guest's own `system` mount (independent/unmasked by construction). Guiding principle for the disable-list: mask only services that would fight the host for exclusive hardware it already owns outright (camera, for instance, if the host's own compat layer claims it exclusively); leave running everything the guest needs to actually boot as Android (`surfaceflinger`, `audioserver`, `netd`, `lmkd`, `installd`) — the inverse of the host's own `disabled_services.rc`, not a copy of it. The exact list is determined empirically during Phase 1 (see Phased Plan), since it depends on which host-owned resources actually collide under real testing. Applied via an `lxc.hook.mount` hook so the mask lands before Android's `init` reads the files, using the same tmpfs-over-`.rc`-file mechanism already proven live on this device.

**D. LXC container config** — adapted from Waydroid's `config_base` (caps, cgroup/proc mounts, includes) — no template/download step needed, unlike Debian/Arch/Kali containers.

**E. Binder bridge** — `gbinder`, configured via a `/etc/gbinder.d/`-style file for this device's binder node names/AIDL version, adapted from `waydroid-gbinder-config-hybris`.

**F. Display bridge** — Waydroid's existing `wayland-hwc` hwcomposer HAL module, unmodified, connecting to `harbour-containers`' existing `qxcompositor` binary. `qxcompositor` itself is a generic nested-Wayland-compositor socket server — it doesn't care whether the client connecting to it is Xwayland (today's Debian/Arch/Kali guests) or `wayland-hwc` (a native Wayland client), so the binary is reusable as-is. What is **not** a drop-in reuse: `daemon.py`'s existing `container_xsession_*` D-Bus methods are written around the Xwayland guest lifecycle (start/kill/setup scripts, `startx`-based flow) and need Android-specific equivalents, not just being called unmodified against a new container type.

**G. APEX activation** — Android 15's `/system/apex/*.apex` are loop-mounted images activated by `apexd` at boot; a fresh `dm-1` mount only provides the packaged files, not an activated runtime tree. The guest needs its own `apexd` run + its own `/data/apex`/`/apex` mount tree, independent of the host's own APEX activation (the host activates its own subset — `com.android.tzdata`, `com.android.runtime`, etc. — for unrelated compat-layer purposes, confirmed live on-device this session). Not addressed by any of the prior-art references (Waydroid's Android 13 base predates or minimizes APEX dependence relative to Android 15).

**H. Guest linkerconfig / VNDK namespace** — the guest needs its own `linkerconfig` output, generated for its own view of `/system`+`/vendor`, independent of the host's persisted linkerconfig (`/mnt/vendor/persist/ld.config.txt`, restored each SailfishOS boot for the host's own hybris needs — this project has prior incidents in exactly this area, see `CLAUDE.md` SailfishOS lipstick-crash troubleshooting). Reusing the host's linkerconfig for the guest is very unlikely to have correct paths for the guest's VNDK version.

**I. Guest SELinux mode** — **permissive for Phase 1**. Android 15 defaults to enforcing, but running enforcing requires a correct policy for the guest's actual services (including whatever `wayland-hwc`'s neverallow surface needs) and this project has a documented history of SELinux permissive-state instability on this exact device (see the superseded `2026-06-12-selinux-permissive-watchdog-design.md` in this same directory). The guest is a separate, independent Android userspace with its own `/sys/fs/selinux` view inside the container's mount namespace, so starting with the lower-risk, lower-effort option for Phase 1's headless-boot goal matches the pattern already established for this project's host SELinux handling. Moving to enforcing is future work once boot is proven and an actual guest policy can be written and tested.

## Data Flow / Lifecycle

```
User taps "Android" in harbour-containers
  → QML → Daemon.qml → org.sailfishcontainers.daemon (D-Bus, system bus)
  → daemon.py: android_container_create()
      polkit check (org.sailfishcontainers.daemon.auth)
      → lxc_android.py writes LXC config:
          - config_base (adapted from Waydroid)
          - config_nodes: binder/ashmem/ion/GPU/fb bind entries
          - system/product/odm/system_ext: direct dm-N ext4 mounts
          - vendor: rbind host /vendor + host_hwbinder
          - data: bind-mount host's live /data (Phase 4 only)
          - guest apexd activation + guest linkerconfig generation
          - lxc.hook.mount: applies guest-specific service overlay

User taps "Start"
  → daemon.py: android_container_start() → lxc.start("android")
  → LXC mounts everything per config, runs the mount hook, pivot_roots,
    execs Android's /init as container PID 1
  → init → hwservicemanager → gbinder bridges HIDL/AIDL calls to host
    HAL daemons (via host_hwbinder) → SurfaceFlinger starts, using
    Waydroid's Wayland-backed hwcomposer HAL

User taps "X session" (existing harbour-containers button;
                        daemon-side xsession methods get Android-
                        specific handling, see Component F)
  → daemon._create_display() → qxcompositor spawned as defaultuser
  → SurfaceFlinger's Wayland client connects to that qxcompositor socket
  → Android's rendered output appears as an SFOS window
```

## Phased Plan (each phase is a hard go/no-go checkpoint)

- **Phase 0 — plumbing validation only, not an Android-boot proof.** Bring up an LXC container using the direct `dm-1`/`dm-3/4/5` mounts + `vendor_extra`/`host_hwbinder` rbind + the `config_nodes` device list, with no Android code running (trivial init substitute). This validates cgroup/mount/binder-node mechanics under kernel 4.9 cheaply, ruling out a whole class of "LXC itself is broken on this kernel" failures — it does **not** validate that real Android `/init` (property service, SELinux, APEX, seccomp, vendor `init.rc` trees) will survive; that's Phase 1's job specifically.
- **Phase 1 — headless Android boot.** Real Android `/init` → `hwservicemanager` → `system_server`, no display. `/data` **not yet mounted**; guest `vold`/`keystore`/`gatekeeperd` masked off; guest `apexd` activation and guest linkerconfig (Components G/H) and the service-manager open question (Prior Art) are resolved here. This is the phase most likely to reveal that the design's core premise needs revision — treat a failure here as a real signal to reassess, not just debug through.
- **Phase 2 — milestone 1, visible output.** Enable guest `surfaceflinger` with Waydroid's Wayland hwcomposer HAL, wire `qxcompositor`. Bar: any frame in an SFOS window.
- **Phase 3 — input + home screen.** Zygote/launcher, touch input routed in.
- **Phase 4 — real `/data`, explicitly re-gated.** Only here does guest `vold`/`keystore`/`gatekeeperd` get enabled against the bind-mounted real `/data`. Requires a documented understanding of existing TEE/gatekeeper enrollment state on this device *before* the phase starts, and requires separate, explicit go-ahead from the project owner even after this design doc is approved — this is not covered by the general design approval.

## Risks

- **Kernel 4.9 cgroup/LXC compatibility is unvalidated for this specific use** — the project has prior cgroup v2 delegation issues with `nethunter-service` (a different subsystem, systemd-specific), but LXC's own requirements haven't been checked against this kernel for this workload. This is exactly what Phase 0 exists to answer before any Android-specific work is at risk.
- **TEE/gatekeeper lockout.** This device has a documented incident where enrolling a new gatekeeper-backed devicelock on this shared-TEE dual-boot setup permanently bricked Android's PIN/data. Phase 4's guest `vold`/`keystore`/`gatekeeperd` work sits on the same risk surface. Hard constraint: the guest must never be allowed to enroll a new credential or reformat/reinitialize FBE key state — only ever attempt to work with pre-existing state. **Honesty check on enforcement:** as written, this constraint is procedural (a sign-off gate and a documented intention), not a technical mechanism — nothing in this design currently stops guest code from writing a new enrollment once `/data` is bind-mounted read-write and `gatekeeperd` is running. Phase 4 planning must produce an actual technical enforcement (candidates: keep `/data` read-only until each specific operation is needed, block the specific gatekeeper/keystore write paths at the LXC/seccomp level, or mount only non-credential `/data` subtrees) before Phase 4 implementation starts, not rely on the sign-off gate alone.
- **`/data` corruption if the bind-mount discipline slips.** Any implementation change that turns the `/data` bind-mount into an independent second mount of `/dev/sda22` risks corrupting the live filesystem the host SailfishOS session (and every other on-device OS personality sharing that partition) depends on.
- **No reference implementation targets this Android version.** Both `sailfishos-open/waydroid` and upstream Waydroid's public images top out around Android 13; this project's base is Android 15. The `gbinder`/HAL-bridge concepts should carry over, but exact service/property/SELinux differences between Android 13 and 15 are unverified and may surface new blockers at any phase — APEX activation (Component G) in particular is a much larger part of Android 15 boot than of the older bases these references target.
- **GPU/render-node contention beyond the HWC device.** Avoiding a second claimant on the real HWComposer device (the contention this design set out to solve) doesn't guarantee the guest's `wayland-hwc` EGL/GL context and the host `lipstick`'s own KGSL usage (`/dev/kgsl-3d0`) can safely coexist as two concurrent GPU clients. Unverified; a Phase 2 concern.
- **Two Android-derived service managers on one binder domain is unverified, not assumed-safe.** The host already runs a real `vndservicemanager`/`hwservicemanager` (confirmed by TRD-035). Whether the guest's own manager and the host's coexist safely via the `host_hwbinder` split, or whether singleton/registration assumptions inside the vendor HAL daemons break under a second concurrent Android userspace, is the single largest unverified premise in this design (see Prior Art open question). This is a Phase 1 finding, not a Phase 0 one.
- **Single physical test device, no brick-recovery path.** All testing happens on the one Mi Mix 3 that's also the project's daily/primary device. Unlike most of this project's other work (which can be recovered via re-flash or a spare rootfs), a TEE/gatekeeper misstep destroys access to encrypted `/data` with no second device or fallback to recover from. This compounds the existing TEE/gatekeeper risk above — it's the reason Phase 4 gets its own explicit sign-off gate rather than being treated as routine.

## Testing

- **Phase 0:** container starts and stays up; `dmesg`/LXC logs show no mount/cgroup failures; binder device nodes appear correctly inside the container's namespace.
- **Phase 1:** `logcat`-equivalent inside the container shows `init` progressing past early boot; `hwservicemanager`/`system_server` process presence confirmed via `lxc-attach` + `ps`.
- **Phase 2:** visual confirmation of a frame appearing in an SFOS window — the actual milestone-1 bar, verified by looking at the screen, not just logs.
- **Phase 3:** manual interaction — tap/touch reaches the guest, launcher responds.
- **Phase 4:** verify (before enabling) the existing TEE/gatekeeper enrollment state via read-only inspection; after enabling, confirm no write path exists that could create a new enrollment; native Android boot (the existing HybridOS flow) re-tested afterward to confirm it still works unaffected.
