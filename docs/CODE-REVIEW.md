# Code Review Standards — Kaos

## Review Checklist

Every change touching init scripts, the root bridge, or namespace management:

- [ ] **Root access path**: Does this use `kaos-rootd`? No `su` binary calls?
- [ ] **Kernel 4.9 compat**: Does this assume cgroup v2 or systemd as PID 1? Add fallback.
- [ ] **`distros.conf` safety**: Any writes to distros.conf conditional on first boot?
- [ ] **`encryption=None`**: Any new `mkdir /data/...` in init.rc that needs early access?
- [ ] **Trampoline dual-push**: If trampoline binary changed, both paths updated?
- [ ] **SELinux label preserved**: `kaos-rootd` still has `seclabel u:r:init:s0`?
- [ ] **Argument order**: Script argument parsing positional (`$2/$3/$4`), not awk?
- [ ] **Log output**: Does new service/script log to `/data/adb/` for debugging?

## Severity Levels

| Level | Definition | Action |
|-------|-----------|--------|
| BLOCKER | Breaks boot, bricks device, drops root access | Must fix before merge |
| MAJOR | Breaks a distro namespace, corrupts distros.conf | Fix in same PR |
| MINOR | Missing log, fragile parsing, no error handling | Fix if easy, track in tech-debt otherwise |
| NIT | Style, naming, whitespace | Optional |

## Security-Sensitive Areas (Extra Scrutiny)

- `kaos-rootd` binary and init service definition — runs as UID 0, init context
- `kaos-chroot-install` — extracts archives as root to `/data/.stowaway/`
- Any addition to `init.kaos.rc` — executes at boot with root privileges
- `sepolicy/` changes — could break SELinux enforcement

## Anti-Patterns to Flag

- `su` binary calls anywhere outside `kaos/kaos-term/` legacy assets
- Unconditional writes to `/data/.stowaway/distros.conf`
- `exec` calls inside init services without `oneshot` or restart policy
- Root commands offered on a network port, or to callers that `kaos-rootd` would refuse
- Systemd assumed present without kernel version check
- Trampoline pushed to only one path

## When to Request Human Review

Always get human review for:
- Changes to `first_stage_init.cpp` or `init.cpp` (boot critical)
- Changes to `trampoline.c` or `reboot.cpp` (reboot/handover logic)
- New SELinux policy rules in `sepolicy/`
- Enabling/disabling any `#if 0` block in init code
