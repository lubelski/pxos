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
- Merge by rebase: `gh pr merge <n> --rebase`. This is a trial of rebase merges
  and small pull requests, started 2026-12-01 at the owner's direction; GitHub
  allows only rebase merges here, and a ruleset keeps `main` linear.
  - Aim for one commit per pull request, or a few that each stand alone and
    build. The branch's commits land on `main` as written, so write each
    message to be read there, with no session link.
  - Before merging, tidy the branch: squash fixups into the commit they fix and
    rebase onto `origin/main`. Force-pushing your own task branch for this is
    fine. Avoid stacking pull requests that touch the same files; merge one,
    then start the next from `main`.
- Autonomous merging is permission, not a requirement to merge changes with
  unresolved risks or failed relevant checks.
- Keep generated screenshot evidence in the pull request body for visual work.

## License

This project's original code is MIT (see LICENSE). Third-party code keeps its
own license, listed in THIRD_PARTY.md. Do not copy in GPL code, such as
TernOS (GPL-2.0), even as a starting point.

## Worktrees and branches

- Work in a worktree under `.wt/`, numbered in order: `.wt/wt-01`, `.wt/wt-02`,
  and so on. Name the branch for the work, prefixed with the authoring model:
  `git worktree add .wt/wt-NN -b opus/<topic> origin/main`.
- `./scripts/sim_test.sh` and `./scripts/host_test.sh` are cheap and need no
  toolchain. `./scripts/build.sh` in a worktree uses the main checkout's
  `.pio-core/` toolchain (about 5.5 GB, downloaded once), so a worktree
  downloads nothing large. Do not delete that folder while worktrees build.
- Remove a finished worktree with `git worktree remove`. No `--force` is
  needed, because the FreeInk SDK is vendored rather than a submodule.
- The FreeInk SDK in `third_party/freeink-sdk/` changes only through
  `scripts/update-vendored-freeink-sdk.sh <commit>`, or with the edit listed
  as a local patch in its `VENDORED.md`.

## Hardware

Simulator success is not hardware validation. Coordinate exclusive access to
the device before opening serial connections, resetting or flashing. Preserve
verified stock backups and check the actual unit's flash/partition layout;
do not assume another unit matches the documented one. Never publish backups.
