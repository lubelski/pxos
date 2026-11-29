# Agent guidance

## Scope and records

Read README.md and the relevant docs before working. Keep hardware observations
in docs/hardware-journal.md and development decisions and offline findings in
docs/dev-journal.md. Separate hardware evidence from simulator results.

This repository is public. Never commit device identifiers, flash backups,
credentials, personal records, private logs or session histories.

## Branches, checks and merging

Agents may merge their own pull requests autonomously in this project
(owner's direction, 2026-11-29). This permission includes implementation
subagents and supersedes the general coordinator-only merge default here.

- Work on task branches in worktrees; do not push directly to main.
- Review the diff and run relevant build/tests before merging. Record what
  passed, what was not run, and remaining limitations in the pull request.
- Squash-merge by default. Autonomous merging is permission, not a requirement
  to merge changes with unresolved risks or failed relevant checks.
- Keep generated screenshot evidence in the pull request body for visual work.

## Hardware

Simulator success is not hardware validation. Coordinate exclusive access to
the device before opening serial connections, resetting or flashing. Preserve
verified stock backups and check the actual unit's flash/partition layout;
do not assume another unit matches the documented one. Never publish backups.
