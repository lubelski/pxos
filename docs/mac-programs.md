# The Mac programs

Two programs on the Mac sit on the desktop library ([sync.md](sync.md)) through its C
interface:

- **PxOS Desktop**, a window that reads and edits the memos the device syncs. It says
  nothing about sync.
- **PxOS Sync**, in the menu bar, which listens for the device and does the syncing. It has
  to be running for the device to sync. *Not built yet: it is the next pull request.* Until
  then `pxos-desktop listen` ([sync.md](sync.md#running-it)) syncs the same folder.

Both open a **Versions** window. The design is the Figma page "Desktop app", round 2.

They are one Swift package, `desktop/mac/`: a core library of view models over the C
interface (`PxOSCore`, tested without a window), the SwiftUI views (`PxOSUI`), the programs,
a render tool, and tests. Logic stays in the Rust library; the Swift stays thin, so the
Linux and Windows front ends later are ports of the views.

| | |
|---|---|
| ![PxOS Desktop's icon](../desktop/mac/docs/pxos-desktop-icon.png) | ![PxOS Sync's icon](../desktop/mac/docs/pxos-sync-icon.png) |

## PxOS Desktop

Three panes, in a window with a plain title bar and "PxOS Desktop" centered in it:

- **Left: the apps.** Memos is the only one built, so it is the only one shown.
- **Middle: the memo list.** Above it, the category popup: All, the categories A to Z,
  Unfiled, and Edit Categories… under a rule, as the device's title picker has them; and
  a New Memo button (Command-N). Each row is a memo's first line and the start of the
  next.
- **Right: the memo.** Its text, editable, and a popup for its category (Unfiled and the
  categories), and Delete Memo….

It does what the device does for Memos, in the device's words ([memos.md](memos.md),
"Categories"; [storage.md](storage.md#categories)):

- A new memo goes in the category showing; under All, in Unfiled. A memo left empty is
  thrown away, as the device's Done does. A memo holds at most 4,000 bytes; typing past
  that takes nothing more, as the device's keyboard does.
- **Edit Categories…** lists the names A to Z, with New…, Rename… and Delete…, each change
  made as it is done, and OK. A name is up to 15 characters, at most 15 names; All and
  Unfiled are built in. A taken name says "Work exists. Choose another name."; the
  sixteenth says "15 categories is the most. Delete one to make room."; Rename onto a name
  that exists asks "Personal exists. Move Travel's 2 memos into Personal?" and merges;
  Delete… asks "Delete Work? Its 3 memos move to Unfiled." and moves them. A list showing
  a category renamed, merged or deleted follows it, as on the device.
- **A memo kept twice** (both sides changed it in one sync, [sync.md](sync.md#memos-kept-twice-pairs))
  is one row, marked "2 versions". Its pane has two tabs, "From this Mac" and "From the
  device", each showing that version, and two buttons: **Keep this version** (the other
  is deleted, here and, at the next sync, on the device) and **Keep both as two memos**.
  The device still shows two memos until then.

**When PxOS Sync changes the store,** the window updates by itself. It reads the folder's
generation number twice a second (one small file) and reloads only when it moved. Rows are
identified by memo id and only what changed is reassigned, so nothing that stayed the same
moves. Text being typed is kept: the open memo's typing is not replaced by what was
synced, and is saved a moment after typing stops. If the save lands while a sync session
holds the folder, it waits up to 2 s, then tries again at the next keystroke or on leaving
the memo, with the text still in hand.

`desktop/mac/scripts/render.sh` draws each state into `desktop/mac/build/renders/` (not
committed); the pull requests carry them.

## Versions

A small window both programs open (PxOS Desktop: the app menu, Versions…). One line each
for the program's version, the library's, and the device (what it last said: its firmware
build), each with the sync version it speaks. When the device's sync version differs, it
says which side is older and that nothing was synced or changed, and what to update. Before
any device has synced it says so.

## Where things are

| What | Where |
|---|---|
| The package | `desktop/mac/Package.swift` |
| The view models: the store, memos and categories, pairs, the listener, versions | `desktop/mac/Sources/PxOSCore/` |
| The views, the title bar, the icons' drawing | `desktop/mac/Sources/PxOSUI/` |
| PxOS Desktop | `desktop/mac/Sources/pxos-desktop/` |
| The render tool | `desktop/mac/Sources/PxOSRender/` |
| Tests, the end-to-end check with the simulator | `desktop/mac/Tests/PxOSCoreTests/` |
| The icons (Icon Composer files) and their pictures | `desktop/mac/Resources/`, `desktop/mac/docs/` |
| The data folder's one name | `desktop/mac/Sources/PxOSCore/DataFolder.swift` |

**The data folder** is `~/Library/Application Support/pxos/`, for both programs, named in
`DataFolder` and nowhere else. A `--data-folder <path>` launch argument points elsewhere.
Tests and renders always use a temporary folder, never that one. Not sandboxed.

## Building

```sh
cd desktop/mac
scripts/test.sh          # the C interface, then swift build and swift test
scripts/e2e.sh           # the end-to-end check: the simulator's device syncs through ListenerRunner
scripts/render.sh        # the windows to build/renders/*.png, from sample memos, no window shown
scripts/render-icon.sh   # the icons, after changing AppIconDrawing.swift
scripts/bundle.sh        # build/PxOS Desktop.app, signed; installs and launches nothing
```

`scripts/build-rust.sh` (run by each of these) builds the Rust C interface as a static
library and wraps it with its header in `build/PxOSDesktopC.xcframework`, the binary target
`Package.swift` names; run a script before a bare `swift build`. The bundle's version is
0.1 (`PXOS_MAC_VERSION` overrides it), its build number the commit count, and it carries
the commit as `PxOSGitCommit`. It is signed with a Developer ID certificate when the
keychain has one (else ad hoc), with the SDK stamped as the Mac app recipes say. There is no
updater, notarization or release script: releases are by hand from the repo for now.

To run it, copy `build/PxOS Desktop.app` anywhere and open it. Built on this Mac, it opens
without a Gatekeeper warning; on another Mac an un-notarized copy needs Open in the Finder's
menu the first time.

## What the owner sees the first time

PxOS Desktop opens with an empty list and "No Memo Selected", no categories, and makes
`~/Library/Application Support/pxos/` (with a desktop id). It asks for nothing: no
permission, no network. After the first sync (with `pxos-desktop listen` for now, or PxOS
Sync later) the device's memos and its categories appear by themselves.

## What only the running program can show

The renders draw each state; these need the program running:

- The title bar with "PxOS Desktop" centered (the renders draw the content only).
- Typing in a memo, the save a moment after, and that nothing jumps when a sync lands.
- The popups and the Edit Categories sheet's dialogs (New, Rename, merge, Delete).
- The split view's column widths and resizing, and the sidebar's selection.
- The Versions window from the app menu.
