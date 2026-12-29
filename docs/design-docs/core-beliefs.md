---
name: core-beliefs
description: Agent-first operating principles for the Kaos ROM project
metadata:
  type: reference
---

# Core Beliefs — Kaos

## How Work Is Done Here

1. **Security through isolation, not through hiding.** Root access is granted via a privileged service (`kaos-rootd`) running in init context — not via `su` binary. Apps don't need to detect root; they get an explicit privileged channel. This is more auditable than setuid hacks and survives Android 15 sandbox restrictions.

2. **Android is the hardware substrate, not the target OS.** Android provides the kernel, HAL drivers, and display server. The goal is to expose that hardware to Linux userspace via LibHybris. Android is a means, not an end.

3. **Distro namespaces, not VMs.** Linux distros run in PID namespaces with bind-mounts to Android hardware nodes — no hypervisor overhead. The kernel is shared; isolation is namespace-level. This is intentional: hardware access is direct and latency is minimal.

4. **Kernel version reality: design for 4.9.** The Mi Mix 3 runs kernel 4.9 permanently. Features requiring kernel ≥5.x (such as cgroup v2 delegation) must have fallbacks. Code that silently fails on 4.9 is a bug.

5. **Build reproducibility over convenience.** The `m` build command can fail with release config errors. Always use `soong_ui.bash --make-mode` for component builds. Undocumented shortcuts that work once and break later are rejected.

6. **`/data/.stowaway` is sacred.** It holds all Linux distro rootfs trees. It must be `encryption=None` (accessible before FBE key unlock). The `distros.conf` inside is user-editable and must not be overwritten on boot.

7. **Agents write code; humans set direction.** Architectural decisions (new distro support, display method changes, kernel config changes) require human review. Script and logic changes can be agent-authored.

8. **Verify on device, not just in simulation.** This is a ROM project — the only ground truth is the running device. `adb shell + nc -U /dev/kaos/root.sock` is the canonical verification method for the root service. Log everything to `/data/adb/*.log`.

## Forbidden Patterns

- Do NOT use `su` binary for root access — Android 15 sandbox blocks it reliably
- Do NOT write to `distros.conf` unconditionally in init scripts — use conditional copy
- Do NOT assume a newer systemd works on kernel 4.9 without testing it on the device
- Do NOT use `m` as the build command without qualifying it works in the current env
- Do NOT push trampoline to only one path — both `/system/bin/init` AND `/system/bin/trampoline` required
- Do NOT re-add a ROM selector hook to `first_stage_init.cpp`; screen and input nodes do not exist that early
