# Kaos Documentation

All project docs live here, in the `kaos` repo. `~/hadk/docs` is a symlink to this folder.
**This repo is public.** Never write passwords, WiFi keys, IMEIs or server logins here.

## Start here
- [STATUS](STATUS.md): what works, what's broken, what's next
- [Latest handoff](handoffs/README.md)
- [ARCHITECTURE](ARCHITECTURE.md): how the pieces fit together
- [TROUBLESHOOTING](TROUBLESHOOTING.md)

## Where things go
| Kind of doc | Folder |
|---|---|
| Current state | `STATUS.md` only |
| End-of-session notes | [handoffs/](handoffs/README.md), `SESSION_HANDOFF_YYYY-MM-DD.md` |
| Known bugs and debt | [tech-debt-tracker](exec-plans/tech-debt-tracker.md) |
| Work plans | `exec-plans/active/`, then `completed/` ([conventions](PLANS.md)) |
| Design decisions | [design-docs/](design-docs/index.md) |
| Feature specs | [product-specs/](product-specs/index.md) |
| Investigations and research | [references/](references/README.md) |
| Outdated docs | [archive/](archive/README.md), with a banner naming the replacement |
| Older generated specs and plans | `superpowers/` |

## Guides
[Security](SECURITY.md) · [Reliability](RELIABILITY.md) · [Code review](CODE-REVIEW.md) · [Package repo](PACKAGE-REPO.md) · [Quality score, June 2026](QUALITY-SCORE.md)

## Component docs kept beside their code
Paths are from `~/hadk`.
- `hybris/droid-configs/SAILFISHOS_DEPLOY.md`: read before any SailfishOS deploy
- `hybris/droid-configs/TODO-sfos-verification.md`
- `hybris/droidian-configs/DROIDIAN_DEPLOY.md`
- `hybris/ubports-configs/README.md`
- `hybris/mw/sailfish-fpd-community/`: fingerprint investigations
- `hybris/mw/kspotify/`
- `packages/apps/KaosAgent/KAOS_AGENT_PLAN.md`
- `kernel/xiaomi/sdm845/HYBRID_KERNEL_MI_MIX3.md`
- `system/extras/multirom/AGENTS.md`, `external/libhybris/AGENTS.md`

## Files moved on 2026-12-27
Some older docs still use the old paths.
| Old | New |
|---|---|
| `kaos/SESSION_HANDOFF_*.md` | `kaos/docs/handoffs/` |
| `kaos/*_FINDINGS.md` | `kaos/docs/references/` |
| Other loose `kaos/*.md`, `kaos/chroot/*.md`, `SAILFISHOS_RESEARCH.md` | `kaos/docs/archive/` |
