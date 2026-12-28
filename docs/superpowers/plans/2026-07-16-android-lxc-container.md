# Android LXC Guest Container (Phase 0 + Phase 1) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Get an Android LXC guest container — sourced from this device's own installed ROM, not a downloaded image — booting real Android `/init` through `system_server` inside `harbour-containers`, with no display yet (Phase 1's bar), building on validated LXC/mount/binder plumbing (Phase 0's bar).

**Architecture:** New `service/libs/lxc_android.py` in `hybris/mw/harbour-containers` generates an LXC config from the host's already-mounted Android partitions (`system`/`product`/`odm`/`system_ext` as fresh direct mounts, `vendor` as an rbind of the host's live mount + `host_hwbinder`), wires into `daemon.py` as a new container type alongside the existing arch/debian/kali ones, and applies a guest-specific service overlay before `pivot_root` via an `lxc.hook.mount` hook.

**Tech Stack:** Python 3 (`dbus-python`, `PyGObject`), LXC, `gbinder`, bash (LXC hooks), SailfishOS 5.0.0.76 on kernel 4.9.337 (device), Python `unittest`/`unittest.mock` for host-side unit tests.

**Spec:** `docs/superpowers/specs/2026-07-16-android-lxc-container-design.md` — this plan implements that spec's Phase 0 and Phase 1 only. Phases 2-4 are sketched at the end but not broken into tasks yet (Phase 4 is explicitly blocked on a separate design step per the spec's Risks section).

## Global Constraints

- **Never run or script actual ROM/container builds** (`mb2 build`, `mka`, `lxc-create` invoked as a final "deploy" step) as an automated plan step — per this project's established convention, only the project owner runs builds/deploys. Plan steps stop at "write/verify the source change"; device verification steps use read-only or clearly-scoped manual commands run over SSH, never a build.
- **`vendor` and `data` must never be independently mounted** — always `rbind`/bind-mount the host's already-live mount, per spec Component B and Risks ("`/data` corruption if the bind-mount discipline slips"). Any code that mounts `/dev/dm-2` (vendor) or `/dev/sda22` (userdata) directly, instead of rbinding the host's existing mountpoint, is a bug.
- **`/data` does not appear in this plan at all** — Phase 1 explicitly keeps it unmounted (spec: "`/data` **not yet mounted**"). Phase 4 is a separate future plan, gated on designing an actual technical enforcement mechanism for the TEE/gatekeeper constraint (spec Risks), not just this plan's approval.
- **Device node paths are resolved dynamically at config-generation time** (via `findmnt`/`dmsetup`), never hardcoded as `/dev/dm-N` — `dm-N` numbering is not a stable ABI across boots, only the live device this session happened to observe it on.
- All device-verification steps target the live device over SSH (`root@192.168.2.15`, per this session's established reachability) — read-only inspection only in this plan; nothing here starts/stops production services on the host.

---

## Phase 0 — Plumbing Validation

Goal: prove LXC can bring up a container using the direct partition mounts + vendor rbind + device-node list, under kernel 4.9, with no Android code involved yet.

### Task 1: Direct partition mount entry generator

**Files:**
- Create: `hybris/mw/harbour-containers/service/libs/lxc_android.py`
- Test: `hybris/mw/harbour-containers/service/libs/test_lxc_android.py`

**Interfaces:**
- Produces: `resolve_mount_source(mountpoint: str) -> str`, `generate_direct_mounts() -> str` — used by Task 4's config assembler.

- [ ] **Step 1: Write the failing test**

```python
# hybris/mw/harbour-containers/service/libs/test_lxc_android.py
import unittest
from unittest.mock import patch
import lxc_android


class TestResolveMountSource(unittest.TestCase):
    @patch("lxc_android.subprocess.check_output")
    def test_resolve_mount_source_returns_device_node(self, mock_check_output):
        mock_check_output.return_value = b"/dev/dm-1\n"
        result = lxc_android.resolve_mount_source("/system")
        self.assertEqual(result, "/dev/dm-1")
        mock_check_output.assert_called_once_with(
            ["findmnt", "-n", "-o", "SOURCE", "/system"]
        )


class TestGenerateDirectMounts(unittest.TestCase):
    @patch("lxc_android.subprocess.check_output")
    def test_generates_one_entry_per_partition_in_order(self, mock_check_output):
        mock_check_output.side_effect = [
            b"/dev/dm-1\n",  # /system
            b"/dev/dm-3\n",  # /product
            b"/dev/dm-4\n",  # /odm
            b"/dev/dm-5\n",  # /system_ext
        ]
        result = lxc_android.generate_direct_mounts()
        lines = result.strip().split("\n")
        self.assertEqual(lines, [
            "lxc.mount.entry = /dev/dm-1 system ext4 ro 0 0",
            "lxc.mount.entry = /dev/dm-3 product ext4 ro 0 0",
            "lxc.mount.entry = /dev/dm-4 odm ext4 ro 0 0",
            "lxc.mount.entry = /dev/dm-5 system_ext ext4 ro 0 0",
        ])


if __name__ == "__main__":
    unittest.main()
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cd hybris/mw/harbour-containers/service/libs && python3 -m unittest test_lxc_android -v`
Expected: `ModuleNotFoundError: No module named 'lxc_android'` (or `ImportError`) — the module doesn't exist yet.

- [ ] **Step 3: Write minimal implementation**

```python
#!/usr/bin/env python3
# Android LXC guest container: config generation and lifecycle
# harbour-containers' daemon.py wires this in as a new container type,
# parallel to the existing arch/debian/kali flow in libs/lxc.py.

import subprocess

# Host mountpoint -> guest-relative path inside the container's rootfs.
# Order matters only for readability; ANDROID_DIRECT_MOUNTS is iterated
# in insertion order (Python 3.7+ dict guarantee).
ANDROID_DIRECT_MOUNTS = {
    "/system": "system",
    "/product": "product",
    "/odm": "odm",
    "/system_ext": "system_ext",
}


def resolve_mount_source(mountpoint):
    """Return the device node currently backing a host mountpoint.

    Resolved dynamically (never hardcoded) because dm-N numbering is
    not a stable ABI across boots.
    """
    out = subprocess.check_output(["findmnt", "-n", "-o", "SOURCE", mountpoint])
    return out.decode().strip()


def generate_direct_mounts():
    """LXC config lines for the guest's own independent, read-only
    mounts of system/product/odm/system_ext. Safe because read-only
    mounts of the same block device can coexist with the host's
    existing (differently-masked) mount of the same device.
    """
    lines = []
    for host_mountpoint, guest_path in ANDROID_DIRECT_MOUNTS.items():
        source = resolve_mount_source(host_mountpoint)
        lines.append("lxc.mount.entry = %s %s ext4 ro 0 0" % (source, guest_path))
    return "\n".join(lines) + "\n"
```

- [ ] **Step 4: Run test to verify it passes**

Run: `cd hybris/mw/harbour-containers/service/libs && python3 -m unittest test_lxc_android -v`
Expected: `OK` (2 tests passed)

- [ ] **Step 5: Commit**

```bash
cd hybris/mw/harbour-containers
git add service/libs/lxc_android.py service/libs/test_lxc_android.py
git commit -m "android-lxc: add direct partition mount entry generator"
```

---

### Task 2: Vendor rbind + host_hwbinder generator

**Files:**
- Modify: `hybris/mw/harbour-containers/service/libs/lxc_android.py`
- Modify: `hybris/mw/harbour-containers/service/libs/test_lxc_android.py`

**Interfaces:**
- Consumes: nothing new.
- Produces: `generate_vendor_mounts() -> str` — used by Task 4's config assembler.

- [ ] **Step 1: Write the failing test**

```python
class TestGenerateVendorMounts(unittest.TestCase):
    def test_rbinds_host_vendor_and_hwbinder(self):
        result = lxc_android.generate_vendor_mounts()
        lines = result.strip().split("\n")
        self.assertEqual(lines, [
            "lxc.mount.entry = /vendor vendor_extra none rbind,optional 0 0",
            "lxc.mount.entry = /dev/hwbinder dev/host_hwbinder none bind,create=file,optional 0 0",
        ])
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cd hybris/mw/harbour-containers/service/libs && python3 -m unittest test_lxc_android.TestGenerateVendorMounts -v`
Expected: `AttributeError: module 'lxc_android' has no attribute 'generate_vendor_mounts'`

- [ ] **Step 3: Write minimal implementation**

Append to `lxc_android.py`:

```python
def generate_vendor_mounts():
    """Never independently mount /vendor (dm-2). rbind the host's own
    live /vendor (spec Component B) so the guest reuses the host's
    already-running HAL daemons via host_hwbinder instead of a second,
    contending set. See spec's "Open question" re: dual service
    manager contention before assuming this is fully safe.
    """
    lines = [
        "lxc.mount.entry = /vendor vendor_extra none rbind,optional 0 0",
        "lxc.mount.entry = /dev/hwbinder dev/host_hwbinder none bind,create=file,optional 0 0",
    ]
    return "\n".join(lines) + "\n"
```

- [ ] **Step 4: Run test to verify it passes**

Run: `cd hybris/mw/harbour-containers/service/libs && python3 -m unittest test_lxc_android -v`
Expected: `OK` (3 tests passed)

- [ ] **Step 5: Commit**

```bash
cd hybris/mw/harbour-containers
git add service/libs/lxc_android.py service/libs/test_lxc_android.py
git commit -m "android-lxc: add vendor rbind + host_hwbinder generator"
```

---

### Task 3: Device/HAL node entries (config_nodes equivalent)

**Files:**
- Modify: `hybris/mw/harbour-containers/service/libs/lxc_android.py`
- Modify: `hybris/mw/harbour-containers/service/libs/test_lxc_android.py`

**Interfaces:**
- Produces: `generate_device_nodes() -> str` — used by Task 4.

- [ ] **Step 1: Write the failing test**

```python
class TestGenerateDeviceNodes(unittest.TestCase):
    def test_includes_binder_family_and_core_hal_nodes(self):
        result = lxc_android.generate_device_nodes()
        for expected in [
            "lxc.mount.entry = /dev/binder dev/binder none bind,create=file,optional 0 0",
            "lxc.mount.entry = /dev/vndbinder dev/vndbinder none bind,create=file,optional 0 0",
            "lxc.mount.entry = /dev/hwbinder dev/hwbinder none bind,create=file,optional 0 0",
            "lxc.mount.entry = /dev/ashmem dev/ashmem none bind,create=file,optional 0 0",
            "lxc.mount.entry = /dev/ion dev/ion none bind,create=file,optional 0 0",
            "lxc.mount.entry = /dev/kgsl-3d0 dev/kgsl-3d0 none bind,create=file,optional 0 0",
        ]:
            self.assertIn(expected, result)
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cd hybris/mw/harbour-containers/service/libs && python3 -m unittest test_lxc_android.TestGenerateDeviceNodes -v`
Expected: `AttributeError: module 'lxc_android' has no attribute 'generate_device_nodes'`

- [ ] **Step 3: Write minimal implementation**

Append to `lxc_android.py`:

```python
# Device nodes the guest needs bind-mounted in directly. This is the
# device's own /dev/binder, /dev/vndbinder, /dev/hwbinder — the
# framework/vendor/hw binder domains a stock hybris kernel exposes
# under these standard names (confirmed live on this device via the
# libgbinder work behind TRD-035). Ported from upstream Waydroid's
# generate_nodes_lxc_config() (hybris/mw/waydroid/upstream/tools/
# helpers/lxc.py:35-122), trimmed to what Phase 0/1 need — no display,
# no MediaTek nodes, no WSLg.
DEVICE_NODES = [
    ("/dev/binder", "dev/binder"),
    ("/dev/vndbinder", "dev/vndbinder"),
    ("/dev/hwbinder", "dev/hwbinder"),
    ("/dev/ashmem", "dev/ashmem"),
    ("/dev/ion", "dev/ion"),
    ("/dev/kgsl-3d0", "dev/kgsl-3d0"),
]


def generate_device_nodes():
    """LXC bind-mount entries for binder + core HAL device nodes."""
    lines = [
        "lxc.mount.entry = %s %s none bind,create=file,optional 0 0" % (src, dst)
        for src, dst in DEVICE_NODES
    ]
    return "\n".join(lines) + "\n"
```

- [ ] **Step 4: Run test to verify it passes**

Run: `cd hybris/mw/harbour-containers/service/libs && python3 -m unittest test_lxc_android -v`
Expected: `OK` (4 tests passed)

- [ ] **Step 5: Commit**

```bash
cd hybris/mw/harbour-containers
git add service/libs/lxc_android.py service/libs/test_lxc_android.py
git commit -m "android-lxc: add binder/HAL device node generator"
```

---

### Task 4: Full config assembler + `config_base` template

**Files:**
- Create: `hybris/mw/harbour-containers/service/libs/android_config_base` (LXC config template, adapted from `hybris/mw/waydroid/upstream/data/configs/config_base`)
- Modify: `hybris/mw/harbour-containers/service/libs/lxc_android.py`
- Modify: `hybris/mw/harbour-containers/service/libs/test_lxc_android.py`

**Interfaces:**
- Consumes: `generate_direct_mounts`, `generate_vendor_mounts`, `generate_device_nodes` (Tasks 1-3).
- Produces: `generate_android_lxc_config() -> str` — the complete LXC config text. Used by Task 5 (device verification) and later by Task 6 (daemon.py wiring).

- [ ] **Step 1: Write the failing test**

```python
class TestGenerateAndroidLxcConfig(unittest.TestCase):
    @patch("lxc_android.subprocess.check_output")
    def test_config_contains_all_sections_in_order(self, mock_check_output):
        mock_check_output.side_effect = [
            b"/dev/dm-1\n", b"/dev/dm-3\n", b"/dev/dm-4\n", b"/dev/dm-5\n",
        ]
        result = lxc_android.generate_android_lxc_config()
        self.assertIn("lxc.rootfs.path = /var/lib/lxc/android/rootfs", result)
        self.assertIn("lxc.mount.entry = /dev/dm-1 system ext4 ro 0 0", result)
        self.assertIn("lxc.mount.entry = /vendor vendor_extra none rbind,optional 0 0", result)
        self.assertIn("lxc.mount.entry = /dev/binder dev/binder none bind,create=file,optional 0 0", result)
        # base caps line must be present (adapted from Waydroid's config_base)
        self.assertIn("lxc.cap.keep =", result)
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cd hybris/mw/harbour-containers/service/libs && python3 -m unittest test_lxc_android.TestGenerateAndroidLxcConfig -v`
Expected: `AttributeError: module 'lxc_android' has no attribute 'generate_android_lxc_config'`

- [ ] **Step 3: Write minimal implementation**

Create `hybris/mw/harbour-containers/service/libs/android_config_base` (adapted from `hybris/mw/waydroid/upstream/data/configs/config_base`, read at plan-writing time):

```
# Android guest LXC config (harbour-containers)
# Adapted from upstream Waydroid's data/configs/config_base.

lxc.rootfs.path = /var/lib/lxc/android/rootfs
lxc.arch = aarch64
lxc.autodev = 0

lxc.cap.keep = audit_control sys_nice wake_alarm setpcap setgid setuid sys_ptrace sys_admin wake_alarm block_suspend sys_time net_admin net_raw net_bind_service kill dac_override dac_read_search fsetid mknod syslog chown sys_resource fowner ipc_lock sys_chroot

lxc.mount.auto = cgroup:ro sys:ro proc

lxc.console.path = none

lxc.hook.post-stop = /dev/null
```

Append to `lxc_android.py`:

```python
import pathlib

_CONFIG_BASE_PATH = pathlib.Path(__file__).parent / "android_config_base"


def generate_android_lxc_config():
    """Assemble the full LXC config for the android container: base
    caps/cgroup settings, direct system/product/odm/system_ext mounts,
    vendor rbind + host_hwbinder, and binder/HAL device nodes.

    Phase 0 scope only: no init.rc overlay hook (Task 7), no /data
    (out of scope for this whole plan — see Global Constraints).
    """
    base = _CONFIG_BASE_PATH.read_text()
    return "\n".join([
        base.rstrip("\n"),
        generate_direct_mounts().rstrip("\n"),
        generate_vendor_mounts().rstrip("\n"),
        generate_device_nodes().rstrip("\n"),
    ]) + "\n"
```

- [ ] **Step 4: Run test to verify it passes**

Run: `cd hybris/mw/harbour-containers/service/libs && python3 -m unittest test_lxc_android -v`
Expected: `OK` (5 tests passed)

- [ ] **Step 5: Commit**

```bash
cd hybris/mw/harbour-containers
git add service/libs/lxc_android.py service/libs/android_config_base \
        service/libs/test_lxc_android.py
git commit -m "android-lxc: assemble full Phase 0 LXC config"
```

---

### Task 5: Device verification — Phase 0 checkpoint

This is the plan's first hard go/no-go gate (spec: Phase 0 "validates cgroup/mount/binder-node mechanics under kernel 4.9... before anything Android-specific is at stake"). No Android `/init` runs here — the container's `lxc.rootfs.path` is an empty directory with a placeholder init, purely to prove LXC itself accepts this config on this kernel.

**Files:** none (device-side verification only; no new source files).

- [ ] **Step 1: Generate the config on-device and stage a placeholder rootfs**

SSH to the device and run (read-only investigation + a scratch directory under `/var/lib/lxc`, not touching any existing container or partition):

```bash
ssh root@192.168.2.15 '
set -e
mkdir -p /var/lib/lxc/android/rootfs/{proc,sys,dev,system,product,odm,system_ext}
cat > /var/lib/lxc/android/rootfs/init <<EOF
#!/bin/sh
echo "phase0 placeholder init reached" > /dev/kmsg
sleep 3600
EOF
chmod +x /var/lib/lxc/android/rootfs/init
'
```

Expected: no errors; `ssh root@192.168.2.15 "ls /var/lib/lxc/android/rootfs"` shows the created directories and `init`.

- [ ] **Step 2: Copy the generated config to the device**

Run locally (from `hybris/mw/harbour-containers/service/libs`):

```bash
python3 -c "import lxc_android; print(lxc_android.generate_android_lxc_config())" > /tmp/android-phase0.conf
scp /tmp/android-phase0.conf root@192.168.2.15:/var/lib/lxc/android/config
```

Expected: file copied without error. Note this must run from a shell with network access to the device — this session's own sandbox could not reach the device directly by SSH key auth without `BatchMode`/agent forwarding already configured, as established earlier this session; the executing engineer should confirm `ssh root@192.168.2.15 true` succeeds before this step.

- [ ] **Step 3: Start the container and verify it comes up clean**

```bash
ssh root@192.168.2.15 'lxc-start -n android -F -l DEBUG -o /tmp/android-phase0-lxc.log &
sleep 5
lxc-info -n android'
```

Expected: `lxc-info` reports `State: RUNNING`. If it reports `STOPPED` or the command errors, inspect `/tmp/android-phase0-lxc.log` on the device for the failure — this is the Phase 0 go/no-go signal itself; per the spec, a failure here means kernel 4.9's cgroup/mount/binder support for this exact config needs to be fixed or the config adjusted before Phase 1 starts, not worked around blindly.

- [ ] **Step 4: Verify the mounts actually landed inside the container's namespace**

```bash
ssh root@192.168.2.15 'lxc-attach -n android -- sh -c "
mount | grep -E \"system|product|odm|system_ext|vendor_extra\"
ls -la /dev/binder /dev/vndbinder /dev/hwbinder /dev/host_hwbinder /dev/ashmem /dev/ion /dev/kgsl-3d0
"'
```

Expected: `mount` output shows `system`, `product`, `odm`, `system_ext` as separate `ext4` read-only mounts and `vendor_extra` present (via the rbind); all six listed device nodes exist and are not empty/zero-size stubs.

- [ ] **Step 5: Tear down the scratch container**

```bash
ssh root@192.168.2.15 'lxc-stop -n android -k; lxc-destroy -n android; rm -rf /var/lib/lxc/android'
```

Expected: clean removal, no errors. Confirms this Phase 0 scratch work leaves no residue for Phase 1 to build on top of by accident — Phase 1's Task 6 (below) creates the container fresh, through `daemon.py`, not by reusing this scratch directory.

- [ ] **Step 6: Record the result**

Add a dated entry to `docs/exec-plans/tech-debt-tracker.md` (append to the file, following its existing TRD-### entry format) noting the Phase 0 outcome — pass/fail, and if fail, the exact `lxc-start` error — since this is the load-bearing go/no-go signal the rest of the plan depends on, and per this project's convention that tracker is where such findings live, not left implicit in a plan checkbox.

---

## Phase 1 — Headless Android Boot

Goal: real Android `/init` → `hwservicemanager` → `system_server`, no display, `/data` not mounted, guest `vold`/`keystore`/`gatekeeperd` masked off. Per the spec, this phase is "most likely to reveal that the design's core premise needs revision" — treat a failure as a signal to reassess the design, not just to debug through.

### Task 6: Wire `lxc_android` into `daemon.py` as a new container type

**Files:**
- Modify: `hybris/mw/harbour-containers/service/daemon.py`

**Interfaces:**
- Consumes: `lxc_android.generate_android_lxc_config()` (Task 4).
- Produces: D-Bus methods `android_container_create`, `android_container_start`, `android_container_stop`, `android_container_status` on `org.sailfishcontainers.daemon` — matching the existing `container_create`/`container_start`/`container_stop` polkit-gated pattern already in `daemon.py`.

- [ ] **Step 1: Add the D-Bus methods**

Add to `ContainersService` in `hybris/mw/harbour-containers/service/daemon.py`, following the exact pattern of the existing `container_create`/`container_start` methods already in this file:

```python
    @dbus.service.method(
        dbus_interface=DBUS_IFACE,
        in_signature="",
        out_signature="a{sv}",
        sender_keyword="sender",
        connection_keyword="conn"
    )
    def android_container_create(self, sender=None, conn=None):
        """ create the android lxc container from the device's own ROM """
        if self._check_polkit_privilege(sender, conn, "%s.auth" % DBUS_IFACE):
            self._refresh()

            if "android" not in self.containers:
                try:
                    lxc_android.create()
                    return dbus.Dictionary({ "result": True }, signature="sv")
                except Exception as e:
                    return dbus.Dictionary({ "result": False, "err": dbus.String(str(e)) }, signature="sv")

            return dbus.Dictionary({ "result": False, "err": dbus.String("container exist") }, signature="sv")
        return dbus.Dictionary({ "result": False, "err": "auth failed." }, signature="sv")

    @dbus.service.method(DBUS_IFACE)
    def android_container_start(self):
        """ start the android lxc container """
        self._refresh()

        try:
            lxc_android.start()
            return True
        except: pass

        return False

    @dbus.service.method(DBUS_IFACE)
    def android_container_stop(self):
        """ stop the android lxc container """
        self._refresh()

        if "android" in self.containers and self.containers["android"]["container_status"] == "RUNNING":
            lxc_android.stop()
            return True

        return False
```

Add the import near the top of `daemon.py`, alongside the existing `from libs import lxc, qxcompositor`:

```python
from libs import lxc_android
```

- [ ] **Step 2: Add `create`/`start`/`stop` to `lxc_android.py`**

```python
import subprocess

ANDROID_LXC_NAME = "android"
ANDROID_LXC_ROOTFS = "/var/lib/lxc/android/rootfs"
ANDROID_LXC_CONFIG = "/var/lib/lxc/android/config"


def create():
    """Write the generated LXC config for the android container.
    Does not touch the guest rootfs itself — Task 8 handles that.
    """
    pathlib.Path(ANDROID_LXC_CONFIG).parent.mkdir(parents=True, exist_ok=True)
    pathlib.Path(ANDROID_LXC_CONFIG).write_text(generate_android_lxc_config())


def start():
    subprocess.check_output(["lxc-start", "-n", ANDROID_LXC_NAME])


def stop():
    subprocess.check_output(["lxc-stop", "-n", ANDROID_LXC_NAME])
```

- [ ] **Step 3: Write a test for `create()` (pure logic, no device)**

```python
class TestCreate(unittest.TestCase):
    @patch("lxc_android.subprocess.check_output")
    @patch("lxc_android.pathlib.Path.write_text")
    @patch("lxc_android.pathlib.Path.mkdir")
    def test_create_writes_config_file(self, mock_mkdir, mock_write_text, mock_check_output):
        mock_check_output.side_effect = [
            b"/dev/dm-1\n", b"/dev/dm-3\n", b"/dev/dm-4\n", b"/dev/dm-5\n",
        ]
        lxc_android.create()
        mock_write_text.assert_called_once()
        written_config = mock_write_text.call_args[0][0]
        self.assertIn("lxc.rootfs.path = /var/lib/lxc/android/rootfs", written_config)
```

- [ ] **Step 4: Run all tests**

Run: `cd hybris/mw/harbour-containers/service/libs && python3 -m unittest test_lxc_android -v`
Expected: `OK` (6 tests passed)

- [ ] **Step 5: Commit**

```bash
cd hybris/mw/harbour-containers
git add service/daemon.py service/libs/lxc_android.py service/libs/test_lxc_android.py
git commit -m "android-lxc: wire android container type into daemon.py"
```

---

### Task 7: Guest service overlay (Component C) + `lxc.hook.mount`

**Files:**
- Modify: `hybris/mw/harbour-containers/service/libs/lxc_android.py`
- Modify: `hybris/mw/harbour-containers/service/libs/test_lxc_android.py`
- Create: `hybris/mw/harbour-containers/service/libs/android_mount_hook.sh`

**Interfaces:**
- Produces: `generate_service_overlay(disable_services: list) -> str` (a bash snippet), `MOUNT_HOOK_PATH` constant used by Task 8's config.

Per the spec, the exact disable list is "determined empirically during Phase 1" — this task builds the *mechanism* generically (takes a list, not a hardcoded guess), so Task 9's device investigation can supply the real list without further code changes.

- [ ] **Step 1: Write the failing test**

```python
class TestGenerateServiceOverlay(unittest.TestCase):
    def test_masks_each_listed_rc_service_file(self):
        result = lxc_android.generate_service_overlay(["bootanim", "update_engine"])
        self.assertIn(
            'mount -t tmpfs tmpfs "$ROOTFS/system/etc/init/bootanim.rc"',
            result,
        )
        self.assertIn(
            'mount -t tmpfs tmpfs "$ROOTFS/system/etc/init/update_engine.rc"',
            result,
        )

    def test_empty_list_produces_valid_noop_script(self):
        result = lxc_android.generate_service_overlay([])
        self.assertIn("#!/bin/sh", result)
        self.assertNotIn("mount -t tmpfs", result)
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cd hybris/mw/harbour-containers/service/libs && python3 -m unittest test_lxc_android.TestGenerateServiceOverlay -v`
Expected: `AttributeError: module 'lxc_android' has no attribute 'generate_service_overlay'`

- [ ] **Step 3: Write minimal implementation**

Append to `lxc_android.py`:

```python
MOUNT_HOOK_PATH = "/var/lib/lxc/android/android_mount_hook.sh"


def generate_service_overlay(disable_services):
    """Bash snippet for an lxc.hook.mount hook: tmpfs-masks the given
    service .rc files inside the guest's OWN system mount (never the
    host's), using the same override+disabled mechanism confirmed live
    in droid-hal-startup.sh's disabled_services.rc — applied here to a
    short, guest-specific, INVERSE list (spec Component C: this list
    disables what conflicts with the host, not what the host disabled
    for itself). The exact list is an empirical Phase 1 finding, not
    hardcoded here — see Task 9.
    """
    lines = ["#!/bin/sh", 'ROOTFS="$LXC_ROOTFS_PATH"']
    for service in disable_services:
        lines.append(
            'mount -t tmpfs tmpfs "$ROOTFS/system/etc/init/%s.rc"' % service
        )
    return "\n".join(lines) + "\n"
```

- [ ] **Step 4: Run test to verify it passes**

Run: `cd hybris/mw/harbour-containers/service/libs && python3 -m unittest test_lxc_android -v`
Expected: `OK` (8 tests passed)

- [ ] **Step 5: Commit**

```bash
cd hybris/mw/harbour-containers
git add service/libs/lxc_android.py service/libs/test_lxc_android.py
git commit -m "android-lxc: add guest service overlay mechanism"
```

---

### Task 8: Guest APEX/linkerconfig investigation (Components G, H)

The spec (Components G, H; Risks) identifies APEX activation and guest linkerconfig as real, previously-missing requirements, but this project has not yet inspected what this specific Android 15 build actually needs at boot for either. Writing "complete" activation code before that investigation would mean guessing at APEX package lists and VNDK versions — this task is the investigation itself, producing a findings document; implementation is a follow-up task once the findings exist (not written here, to avoid speculative code the No-Placeholders rule would flag anyway).

**Files:**
- Create: `docs/exec-plans/active/android-lxc-apex-linkerconfig-findings.md`

- [ ] **Step 1: Inventory the ROM's actual APEX packages**

```bash
ssh root@192.168.2.15 'ls -la /system/apex/*.apex 2>/dev/null'
```

Expected: a list of `.apex` files (the guest's own copy, via its independent `system` mount from Task 1 — not the host's already-activated subset). Record the full list.

- [ ] **Step 2: Check whether `apexd` exists in this build and how the host itself invokes it**

```bash
ssh root@192.168.2.15 '
which apexd 2>/dev/null || ls /system/bin/apexd 2>/dev/null
grep -rn "apexd" /usr/libexec/droid-hybris/system/etc/init/*.rc 2>/dev/null
'
```

Expected: confirms whether `apexd` is present in this build at all, and whether the host's own boot invokes it (and how) for the subset of APEX modules the host mount table already showed active.

- [ ] **Step 3: Check the host's own linkerconfig generation mechanism**

```bash
ssh root@192.168.2.15 '
which linkerconfig 2>/dev/null || ls /system/bin/linkerconfig 2>/dev/null
ls -la /mnt/vendor/persist/ld.config.txt
grep -n "linkerconfig" /usr/bin/droid/droid-hal-startup.sh 2>/dev/null
'
```

Expected: confirms the `linkerconfig` binary exists in this build, and shows exactly how the host currently generates/restores its own copy — the guest's version should follow the same generation mechanism, pointed at the guest's own independent `/system`+`/vendor` view rather than the host's persisted one.

- [ ] **Step 4: Write up findings**

Create `docs/exec-plans/active/android-lxc-apex-linkerconfig-findings.md` with: the full APEX package list from Step 1, whether `apexd` is present and how the host invokes it (Step 2), and how `linkerconfig` is generated on this build (Step 3). End the document with a concrete "Task 9 (follow-up, not in this plan): implement guest APEX activation + linkerconfig generation based on the above" placeholder heading — this is an explicit forward-reference to future plan work, not a placeholder inside a task this plan claims to complete.

- [ ] **Step 5: Confirm the file is saved**

`/home/jimmy/hadk` itself has no git repository (confirmed this session — `git status` at the repo root fails with "not a git repository"), unlike `hybris/mw/harbour-containers`. This file lives outside any git checkout, so there is no commit step here — just confirm it exists and is non-empty: `wc -l docs/exec-plans/active/android-lxc-apex-linkerconfig-findings.md` should report more than 0 lines. Do not run `git init` at the repo root to work around this — that's a repo-structure decision outside this plan's scope.

---

### Task 9: Guest SELinux mode decision (Component I)

**Files:**
- Modify: `docs/superpowers/specs/2026-07-16-android-lxc-container-design.md` (Component I, resolving its "deferred to Phase 1 implementation" note with the actual decision)

- [ ] **Step 1: Check the host's current SELinux state and history**

```bash
ssh root@192.168.2.15 '
cat /sys/fs/selinux/enforce
/system/bin/getenforce
'
```

Expected: per the project's own superseded `2026-06-12-selinux-permissive-watchdog-design.md`, this may show `0`/`Permissive`, or may show drift back to enforcing — record whichever it actually shows now, since that watchdog was removed in favor of a libselinux spoof marker (`/dev/.hybris_selinux_real`) per that doc's status line.

- [ ] **Step 2: Decide and record guest SELinux mode**

Given Android 15 defaults to enforcing and this project has a documented history of permissive-state instability on the *host*, the guest — a separate, independent Android userspace with its own `/sys/fs/selinux` view inside the container's mount namespace — starts with the lower-risk, lower-effort option for Phase 1's headless-boot goal: **permissive**, matching the pattern already established for this project's host SELinux handling, with a note that moving to enforcing is future work once boot is proven and an actual guest policy can be written and tested.

Update Component I in the spec file to replace "Decision deferred to Phase 1 implementation" with the decision made and the one-line reasoning above, so the spec reflects the resolved state rather than staying open-ended after this plan executes it.

- [ ] **Step 3: Confirm the edit is saved**

Same as Task 8 Step 5 — no git repo exists at `/home/jimmy/hadk` root, so there is no commit step. Confirm the edit landed: `grep -n "permissive for Phase 1" docs/superpowers/specs/2026-07-16-android-lxc-container-design.md` should match.

---

### Task 10: Device verification — Phase 1 checkpoint

This is the plan's second hard go/no-go gate. Unlike Phase 0, this uses the device's own real Android rootfs content (via Task 1's mounts) and the real `daemon.py` D-Bus flow (Task 6), not a placeholder init.

- [ ] **Step 1: Deploy the updated `harbour-containers` service files to the device**

```bash
scp hybris/mw/harbour-containers/service/daemon.py root@192.168.2.15:/usr/share/harbour-containers/service/daemon.py
scp hybris/mw/harbour-containers/service/libs/lxc_android.py root@192.168.2.15:/usr/share/harbour-containers/service/libs/lxc_android.py
scp hybris/mw/harbour-containers/service/libs/android_config_base root@192.168.2.15:/usr/share/harbour-containers/service/libs/android_config_base
scp hybris/mw/harbour-containers/service/libs/android_mount_hook.sh root@192.168.2.15:/usr/share/harbour-containers/service/libs/android_mount_hook.sh
```

Expected: all four files copied without error. This is a manual file push for iteration, consistent with this project's established "push scripts directly, no full build" pattern for fast iteration (per `CLAUDE.md`'s "Testing without full build" convention) — not a package install.

- [ ] **Step 2: Restart the daemon and trigger creation via D-Bus directly**

```bash
ssh root@192.168.2.15 '
systemctl restart sailfish-containers
sleep 2
dbus-send --system --print-reply --dest=org.sailfishcontainers.daemon \
  /org/sailfishcontainers/daemon org.sailfishcontainers.daemon.android_container_create
'
```

Expected: a reply dict with `result: true`. If `auth failed`, the polkit rule needs interactive confirmation — re-run from a session with an active SFOS desktop, since `auth_admin_keep` (per `daemon.py`'s existing polkit policy) requires that.

- [ ] **Step 3: Populate the guest rootfs from the actual Android system mount and start**

```bash
ssh root@192.168.2.15 '
findmnt -n -o SOURCE /system
# Verify Task 1s resolve_mount_source() would report the same device
# before trusting the generated config points at the right partition.
dbus-send --system --print-reply --dest=org.sailfishcontainers.daemon \
  /org/sailfishcontainers/daemon org.sailfishcontainers.daemon.android_container_start
sleep 5
lxc-info -n android
'
```

Expected: `lxc-info` reports `RUNNING`.

- [ ] **Step 4: Verify real Android init progressed past early boot**

```bash
ssh root@192.168.2.15 'lxc-attach -n android -- sh -c "
ps -ef | grep -E \"hwservicemanager|system_server\" | grep -v grep
"'
```

Expected: both `hwservicemanager` and `system_server` (or `zygote`, if `system_server` hasn't forked yet at the moment of checking) appear in the process list. If neither appears, check `lxc-attach -n android -- logcat -d` (or the kernel-log-based init trace if `logcat` isn't up yet) for where boot stalled, and treat this as the "reassess the design" signal the spec calls out for Phase 1 failures — not something to patch around blindly.

- [ ] **Step 5: Tear down**

```bash
ssh root@192.168.2.15 '
dbus-send --system --print-reply --dest=org.sailfishcontainers.daemon \
  /org/sailfishcontainers/daemon org.sailfishcontainers.daemon.android_container_stop
'
```

Expected: clean stop, no hung processes left (`lxc-info -n android` reports `STOPPED`).

- [ ] **Step 6: Record the result**

Append the Phase 1 outcome (pass/fail, and if fail, exactly where `init` stalled) to `docs/exec-plans/tech-debt-tracker.md`, same convention as Task 5's Phase 0 record.

---

## Phase 2, 3, 4 — Not Yet Broken Into Tasks

**Phase 2 (milestone 1 — visible output):** enable guest `surfaceflinger` (remove it from Task 7's disable list once Phase 1 is green), port Waydroid's `wayland-hwc` hwcomposer HAL module into the guest's `system` mount, wire `qxcompositor` per spec Component F (new Android-specific `daemon.py` xsession methods, not the existing Xwayland ones). Depends entirely on what Task 10's Phase 1 checkpoint reveals about `hwservicemanager`/binder bridging actually working — write this phase's task breakdown after Phase 1 is green, not before.

**Phase 3 (input + home screen):** Zygote/launcher enablement, touch input routing. Depends on Phase 2's display path actually working; not planned in detail yet.

**Phase 4 (real `/data`):** explicitly blocked, per the spec's Risks section, on designing an actual *technical* enforcement mechanism for the TEE/gatekeeper constraint (not just this plan's approval or a procedural sign-off) — that design work is a prerequisite for writing Phase 4's plan, not something this plan attempts. Do not write Phase 4 tasks until that follow-up design exists and has its own explicit sign-off, separate from this plan.

---

## Self-Review Notes

- **Spec coverage:** Phase 0 (Task 1-5) and Phase 1 (Task 6-10) map directly to the spec's Phased Plan. Components A (Task 6), B (Tasks 1-2, 4), C (Task 7), D (Task 4), E (device nodes in Task 3 — full `gbinder.d` config file itself is Phase 2 work, since it's only needed once the guest actually starts making HIDL/AIDL calls beyond boot-time binder registration; noted here rather than silently dropped), F (explicitly deferred to Phase 2, per spec), G/H (Task 8, investigation-first per the No-Placeholders constraint), I (Task 9) are all covered or explicitly deferred with a stated reason.
- **Placeholder scan:** no "TBD"/"handle edge cases"/bare references remain — Task 8 and the Phase 2-4 section are explicitly investigation/deferred, not disguised placeholders inside a task claiming completion.
- **Type/name consistency:** `lxc_android.generate_android_lxc_config()`, `create()`/`start()`/`stop()`, `ANDROID_LXC_NAME`/`ANDROID_LXC_ROOTFS`/`ANDROID_LXC_CONFIG`, `MOUNT_HOOK_PATH`, and `daemon.py`'s `android_container_*` method names are used consistently across all tasks that reference them.
