# Vendored FreeInk SDK

These files are copied unchanged from the FreeInk SDK. They are not a
git submodule. Do not edit them in place without listing the change
under "Local patches" below.

- Upstream: https://github.com/Free-Ink/freeink-sdk
- Commit: `de19f154ef0963879592f3baf6da68606122797c` (2026-11-25)
- License: MIT. See `LICENSE` and `NOTICE` in this folder.
- Updated with: `./scripts/update-vendored-freeink-sdk.sh <commit>`

## Paths copied

Each path is copied from the upstream repository root to the same path
here. Each library's own `test/` folder is left out.

- `LICENSE`
- `NOTICE`
- `libs/hardware/BoardConfig`
- `libs/hardware/XteinkDetect`
- `libs/hardware/InputManager`
- `libs/display/FreeInkDisplay`

## Local patches

None.

## Rule

Any change to a file in this folder, other than this record, is a local
patch. List each one above with the file, what changed, and why. The
update script refuses to run while patches are listed, so that an update
never drops one silently.
