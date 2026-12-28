# Planning Conventions — Kaos

## When to Write an Exec Plan

Write a plan in `docs/exec-plans/active/` when:
- The work spans multiple files and components
- The work requires a specific order of operations (dependencies)
- The work is risky (could break boot, could brick device)
- Multiple agents or sessions will work on the same task

Skip the plan for:
- Single-file script changes
- Hot-deploy fixes (push script to device, verify, done)
- Documentation updates

## Exec Plan Format

```markdown
# Plan: {Title}

**Status:** active | paused | blocked
**Started:** YYYY-MM-DD
**Target:** What success looks like

## Steps

- [ ] Step 1: description
- [ ] Step 2: description (depends on Step 1)

## Decision Log

- YYYY-MM-DD: Decision made, reasoning

## Blockers

- Description of what is blocking progress
```

## Conventions

- **One plan per feature/fix.** Don't combine unrelated work.
- **Update status in the file**, not in git commit messages.
- **Move to `completed/` when done.** Don't delete — history is valuable.
- **Date all entries** so they remain interpretable across sessions.
- **Absolute dates only** — "Thursday" rots; "2026-06-12" doesn't.

## Active Plans

Check `docs/exec-plans/active/` for currently in-progress work.

## Completed Plans

Check `docs/exec-plans/completed/` for finished work context.
