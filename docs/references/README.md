# References Directory

LLM-optimized reference docs for key external dependencies.

## Candidates for LLM Reference Docs

These external dependencies are used heavily enough to warrant reference docs:

| Library | Used By | Priority |
|---------|---------|----------|
| LibHybris API | `compat/` layers, `phosh-display-bridge` | High |
| Android init `.rc` syntax | All init scripts | Medium (AOSP docs exist) |
| Wayland/wlr protocols | `phosh-display-bridge`, `kaos-wl-input` | Medium |
| Linux namespace unshare API | `kaos-service`, `ns-entry.sh` | Medium |

## Adding a Reference Doc

Format: `{library}-llms.txt`  
Content: Key API surfaces, common patterns, gotchas — optimized for LLM context, not human reading.

---

## Historical Investigation & Analysis Reports

This directory also contains ad-hoc investigation, diagnosis, and analysis reports from device bring-up and debugging sessions. These are hand-written (or LLM-generated) documents that capture findings at a point in time — they may be partially or fully superseded by later fixes and are kept for historical traceability.

### Kernel & NetHunter Verification (from `device/xiaomi/perseus/`)

| File | Description |
|------|-------------|
| `KERNEL_VERIFICATION.md` | On-device kernel feature verification and test results |
| `NETHUNTER_BUILD_FIX.md` | Build fixes applied for NetHunter kernel integration |
| `NETHUNTER_ERRORS_FIXED.md` | Known errors fixed during NetHunter development |
| `NETHUNTER_PATH_FIX.md` | Path resolution fixes for NetHunter components |
| `UNIFIED_KERNEL_ACHIEVEMENT.md` | Summary of unified kernel bring-up achievements |

### SailfishOS Investigation Briefs (from `hybris/droid-configs/`)

| File | Description |
|------|-------------|
| `BRIEF-headless-minisf.md` | Headless minimediaservice investigation |
| `BRIEF-upstream-comparison.md` | Comparison against upstream droid-configs |
| `DIAGNOSIS-boot-hang-2026-07-05.md` | Diagnosis of a boot hang on 2026-07-05 |
| `INSPECTION-BRIEF-camera-slider-aibutton.md` | Camera slider / AI button hardware inspection |
| `INVESTIGATION-BRIEF-boot-hang.md` | Investigation of a boot hang condition |
| `REPORT-upstream-comparison.md` | Detailed upstream configuration comparison report |

### Graphics & Display Research (from `.research/`)

| File | Description |
|------|-------------|
| `graphics-zero-wrappers-report.md` | Analysis of zero-wrapper GPU/display approaches |

### Device Log Analysis (from `device-logs/`)

| File | Description |
|------|-------------|
| `device-logs-fresh-test2-analysis.md` | Analysis of fresh-test2 boot logs |
| `sfos-journal-2026-06-12-1336-analysis-summary.md` | Summary of 2026-06-12 SailfishOS journal analysis |
| `sfos-journal-2026-06-12-1336-ssh-diag-audio.md` | SSH audio diagnostics from 2026-06-12 session |
| `sfos-journal-2026-06-12-1336-ssh-diag-consolidated.md` | Consolidated SSH diagnostics from 2026-06-12 session |
| `sfos-journal-2026-06-12-1336-ssh-diag-libbinder.md` | libbinder namespace diagnostics from 2026-06-12 |
| `sfos-journal-2026-06-12-1336-ssh-diag-modem.md` | Modem/radio diagnostics from 2026-06-12 |
| `sfos-journal-2026-06-12-1336-ssh-diag-sensors.md` | Sensors diagnostics from 2026-06-12 |

### Halium and libhybris research (August 2026)

| File | Description |
|------|-------------|
| `TLSDESC_RESEARCH_FINDINGS.md` | TLS descriptor relocations in libhybris |
| `LIBDL_SO_RESEARCH_FINDINGS.md` | `libdl.so` not found in the hybris linker |
| `PLATFORM_PROBE_RESEARCH_FINDINGS.md` | Mir android2 platform probe returning 0 |
| `REAL_HALIUM_VOLD_FBE_FINDINGS.md` | How real Halium treats vold and data encryption |
| `android-lxc-apex-linkerconfig-findings.md` | APEX and linkerconfig in the Android LXC guest |

### Other

| File | Description |
|------|-------------|
| `SELINUX_NOTES.md` | Why the device is permissive, and how to verify it |
| `mainline-kernel-port-qcom-linux-dt-analysis.md` | Device tree analysis for the [mainline kernel plan](../exec-plans/active/mainline-kernel-port-qcom-linux.md) |
| `sailfish-log-analysis-2026-06-12*.md` | SailfishOS boot log analyses from 2026-06-12 |
