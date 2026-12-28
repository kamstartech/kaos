# Quality Score — Kaos

> Snapshot from June 2026, not re-graded. Current state is in [STATUS](STATUS.md).

Last updated: 2026-06-07

## Domain Grades

| Domain | Grade | Notes |
|--------|-------|-------|
| Android Base (LineageOS) | A | Upstream quality; device patches minimal |
| Kaos Root Bridge | B+ | Functional and verified; no auth layer |
| Namespace Manager (`kaos-service`) | B | Kernel version detection solid; error messages sparse |
| Distro Installer | B- | Positional arg parser fragile; no idempotency checks |
| Trampoline/MultiROM | B | 6-phase switch_root correct; primary boot hook disabled |
| LibHybris Layers (4/6 functional) | B+ | HWC2/Input/SF/UI solid; camera/media blocked |
| SailfishOS Integration | C+ | Works but requires manual fixup step |
| Android Apps (Kaos Phosh, Kaos Terminal) | B | Functional; Kotlin/Gradle stack |
| Documentation | B+ | CLAUDE.md comprehensive; architecture now tracked |
| Build System | B- | `m` unreliable; `soong_ui.bash` workaround required |

## Gap Tracking

| Gap | Domain | Priority |
|-----|--------|----------|
| `kaos-chroot-install` fragile arg parser | Distro Installer | Medium |
| No atomicity guarantee on distro extract | Distro Installer | Medium |
| Camera/Media libhybris disabled | LibHybris | Medium |
| Trampoline primary boot hook disabled | Trampoline | High |
| Docker/LXC no bridge networking | Namespace Manager | Medium |
| SailfishOS manual fixup required | SailfishOS Integration | Low |
| No integration test suite for ROM | All | Low |
