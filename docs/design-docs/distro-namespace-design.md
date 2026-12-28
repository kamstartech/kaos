---
name: distro-namespace-design
description: Architectural decision record for Linux distro namespace approach vs VMs vs chroots
metadata:
  type: reference
---

# Design Doc: Linux Distro Namespace Isolation

**Status:** Verified  
**Decision Date:** ~December 2025

## Context

Kaos needs to run Linux distros (Kali, SailfishOS, Ubuntu Touch, etc.) with access to Android hardware (GPU, input, display). The isolation model determines performance, compatibility, and hardware access patterns.

## Options Considered

| Option | Hardware Access | Overhead | Android 15 Compatible |
|--------|----------------|----------|----------------------|
| Full VM (QEMU/KVM) | Para-virt only | High | Yes |
| Container (Docker/LXC) | Via device pass-through | Medium | No (kernel flags missing) |
| chroot only | Direct (but no isolation) | None | Yes |
| PID namespace + bind-mounts | Direct | Minimal | Yes |

## Decision

**PID namespaces with hardware bind-mounts.** Each distro runs in an unshare'd PID namespace. Key Android hardware nodes are bind-mounted into the namespace:
- `/dev/dri/*` → GPU access
- `/dev/input/*` → touch/input access
- `/dev/graphics/fb0` → framebuffer
- Network interfaces (shared, no network namespace by default)

The kernel is shared with Android. No hypervisor. SailfishOS and Ubuntu Touch run their own init (systemd or upstart) inside the namespace.

## Init Selection (corrected 2026-12-27)

`ns-entry` in `kaos-service` takes the first usable candidate from `/sbin/init`, `/usr/lib/systemd/systemd`, `/usr/local/sbin/kaos-init`. There is no kernel version check.
- systemd candidates are skipped if no private cgroup hierarchy could be mounted.
- `PROFILE_INIT_PRIORITY` overrides the order, but only for rootfs images without systemd.
- If nothing matches, an idle keeper holds the namespace open.

## Distro Registry (`distros.conf`)

INI-format file at `/data/.stowaway/distros.conf`:
- Seeded from `/system/etc/distros.conf` **only on first boot**
- User edits are preserved across reboots
- Two distro types: `directory` (tarball-extracted) and `image` (ext4 loop mount)
- Two modes: `hybridos` (namespace) and `official` (legacy path)

## Distros Considered (June 2026; current state is in [STATUS](../STATUS.md))

| Distro | Type | Status | Notes |
|--------|------|--------|-------|
| Kali Native (Phosh) | directory | installed | Full Phosh/Wayland stack |
| Kali Pro | directory | installed | Headless, penetration tools |
| SailfishOS | directory | installed | `sailfish-fixup.sh` required |
| Ubuntu Touch | directory | installed | Halium-based |
| Arch Linux | directory | available | Standard tarball |
| Alpine Linux | directory | available | Minimal |
| Void Linux | directory | available | |
| Gentoo | directory | available | |
| NixOS | directory | available | |
| Droidian | image | available | ext4 image |
| Mobian | image | available | ext4 image |
