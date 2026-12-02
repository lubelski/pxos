# The Mac programs

Two programs on the Mac sit on the desktop library ([sync.md](sync.md)) through its C
interface:

- **PxOS Desktop**, a window that reads and edits the memos the device syncs. It says
  nothing about sync.
- **PxOS Sync**, in the menu bar, which listens for the device and does the syncing. It has
  to be running for the device to sync.

Both open a **Versions** window. The design is the Figma page "Desktop app", round 2.

They are one Swift package, `desktop/mac/`: a core library of view models over the C
interface (`PxOSCore`, tested without a window), the SwiftUI views (`PxOSUI`), the programs,
a render tool, and tests. Logic stays in the Rust library; the Swift stays thin, so the
Linux and Windows front ends later are ports of the views.

| | |
|---|---|
| ![PxOS Desktop's icon](../desktop/mac/docs/pxos-desktop-icon.png) | ![PxOS Sync's icon](../desktop/mac/docs/pxos-sync-icon.png) |

## PxOS Desktop

Three panes, in a window with a plain title bar and "PxOS Desktop" centered in it, the
sidebar's button at its left (SwiftUI's own toolbar, the name its middle item):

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

## PxOS Sync

A menu bar program with no Dock icon. Its icon is the app icon's two arrows, a template
image 18 pt tall, so the menu bar tints it: full when listening, faded to 40% when not,
turning while a session runs if **Animate the icon during a sync** is on (it is by
default; Reduce Motion stops it). Clicking it shows one panel, made of the system's own
controls:

- **Its name and state:** "Listening for the device", "Syncing…" with counts as the
  session's progress events arrive ("3 from the device, 1 to the device"), or "Not
  listening". The counts' line keeps its room when empty, so nothing moves when a session
  starts or ends.
- **The listen switch,** beside the name: the visible way to stop listening. It is
  remembered across launches; on by default.
- **The device:** what it last said (its firmware build), when it last synced ("2 hours
  ago", by this Mac's clock, for display only), and how many changes wait for it. When its
  sync version differs, which side is older and that nothing was synced or changed. Before
  any device has synced, it says so.
- **How the device finds it:** "The device finds this Mac as “Placeholder Mac” when you
  press Sync on it." while listening, else "Turn on Listen, and the device finds this Mac
  by itself." Nothing is typed on the device.
- **Forget This Device…**, and a note when another device tried to sync and was turned away.
- **Open PxOS Desktop**, **Animate the icon during a sync**, **Start at login**,
  **Versions…** (both programs, the library and the device), and **Quit PxOS Sync**.

### Decisions

**The listener's safety, until pairing exists.** A session is not authenticated or
encrypted, and PxOS Sync listens all the time, which is new. What it does:

- It can be stopped: the switch at the top of the panel, remembered.
- It accepts one device. The first device store that syncs with it is recorded
  (`accepted-device.txt` in the data folder); any other is answered `error
  reason=other_device` at its hello, before anything is read or changed on either side,
  and the panel notes that another device was turned away. **Forget This Device…** clears
  it, and the next device that syncs is accepted. The command-line listener does not do
  this; the library's `one_device` option is PxOS Sync's ([sync.md](sync.md#versions)).
- It listens on port 7820 on all of this Mac's networks, since the device comes over
  Wi-Fi.

What this does **not** protect against: anyone on the same network can connect to port
7820. One who claims the accepted device's store id (which crosses the network in the
clear in every session) is taken as that device: it can read every memo, and change or
delete them, and so can anyone who can watch the network during a session. A device that
is not the accepted one learns only that PxOS Sync is there. Nothing is encrypted. So:
run PxOS Sync on a network you trust, turn listening off when you are elsewhere, and treat
this as a probe until pairing and encryption exist.

**Starting at login:** a switch in the panel, off by default, through `SMAppService`. It is
changed only by that switch, never prompted for and never registered by anything else; it
reads its state back after each change and says when System Settings must allow it.

**The port and finding the Mac:** 7820, fixed. While it listens, PxOS Sync advertises a
DNS-SD service, `_pxos-sync._tcp`, on that port through Bonjour (`SyncAdvertiser`, the
`dnssd` API), named with the Mac's computer name; the device's Sync app looks it up and
shows that name ([sync-app.md](sync-app.md)). Listening on this Mac only (the tests), it
advertises on this Mac only. Turning Listen off withdraws it. A Linux front end would
advertise through Avahi, a Windows one through `DnsServiceRegister` or Bonjour for
Windows. `Info.plist` lists the service under `NSBonjourServices`.

**The local network prompt.** `Info.plist` carries a local network usage string: "PxOS
Sync listens on your local network for your PxOS device, and announces itself there, so
the device can find this Mac and sync its memos with it." Advertising with Bonjour may count
as local network use, so macOS may ask the first time PxOS Sync listens. See [What the owner sees the first time](#what-the-owner-sees-the-first-time).

**The icons:** drawn in code (`AppIconDrawing`): a memo page for PxOS Desktop, two
chasing arrows for PxOS Sync, which the menu bar icon reuses.

**An empty new memo stays on this Mac.** New Memo puts an empty memo in the store at once,
and PxOS Sync can sync at any moment. The library now holds back a memo made on the desktop
and still empty: it is not written to the device and does not count as waiting, until it
has text. If it is left empty, PxOS Desktop throws it away, as the device's Done does. This
lives in the library, so every front end gets it.

![PxOS Sync's menu bar icon, listening, not listening, and turning](../desktop/mac/docs/menu-bar-icon.png)

## Versions

A small window both programs open (PxOS Desktop: the app menu, Versions…; PxOS Sync: its
panel). PxOS Sync's names both programs. One line each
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
| PxOS Sync: the panel's model, the panel, the menu bar icon, the program | `desktop/mac/Sources/PxOSCore/SyncModel.swift`, `PxOSUI/SyncPanel.swift`, `PxOSUI/MenuBarIcon.swift`, `desktop/mac/Sources/pxos-sync/` |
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
scripts/e2e.sh           # the simulator's device syncing through ListenerRunner and SyncModel
scripts/render.sh        # the windows, the panel and the menu bar icon to build/renders/*.png
scripts/render-icon.sh   # the icons and the menu bar icon's picture, after changing the drawing
scripts/bundle.sh        # build/PxOS Desktop.app and build/PxOS Sync.app, signed; launches nothing
```

`scripts/build-rust.sh` (run by each of these) builds the Rust C interface as a static
library and wraps it with its header in `build/PxOSDesktopC.xcframework`, the binary target
`Package.swift` names; run a script before a bare `swift build`. The bundle's version is
0.1 (`PXOS_MAC_VERSION` overrides it), its build number the commit count, and it carries
the commit as `PxOSGitCommit`. It is signed with a Developer ID certificate when the
keychain has one (else ad hoc), with the SDK stamped as the Mac app recipes say. There is no
updater, notarization or release script: releases are by hand from the repo for now.

To run them, copy both apps into `~/Applications` (or anywhere, side by side, so Open PxOS
Desktop finds it) and open PxOS Sync first: it puts its icon in the menu bar and starts
listening. Built on this Mac they should open without a Gatekeeper warning; on another Mac
an un-notarized copy needs Open in the Finder's menu the first time.

## What the owner sees the first time

**PxOS Sync** puts its two-arrow icon in the menu bar, with no Dock icon and no window,
and starts listening on port 7820. Its panel says "Listening for the device", "No device
has synced with this Mac yet", and the command to type on the device. What macOS may show
(expected, not seen: nothing here was launched):

- **The firewall:** if the Mac's firewall is on, "Do you want the application "PxOS
  Sync.app" to accept incoming network connections?" when it starts listening. Allow.
- **Local Network:** macOS's local network privacy may ask "Allow "PxOS Sync" to find
  devices on local networks?" with the usage string above, the first time PxOS Sync
  listens and advertises itself, or the device connects. Allow. If it was denied, System Settings, Privacy &
  Security, Local Network turns it on. Whether macOS asks for a program that only accepts
  connections is not settled here; the string is there so the prompt says why if it does.
- **Start at login** is off; nothing is registered until the switch is turned on.

Then on the device, Sync and its button: the device finds this Mac by itself. The first
device that syncs is the one PxOS Sync accepts.

**PxOS Desktop** opens with an empty list and "No Memo Selected", no categories, and
makes `~/Library/Application Support/pxos/` (with a desktop id) if PxOS Sync has not. It
asks for nothing. After the first sync the device's memos and its categories appear by
themselves.

## What only the running programs can show

The renders draw each state; these need the programs running:

- PxOS Sync's icon in the menu bar: its tint, its fade when not listening, its turn during
  a session (and that it stops with Reduce Motion), and that it has no Dock icon.
- The panel opening from the icon, its switches as the system draws them in an active
  panel, and the counts arriving during a real session.
- The firewall and local network prompts, if any, and a sync from the device over Wi-Fi.
- Start at login: the switch registering and unregistering, and the System Settings note.
- Open PxOS Desktop finding the other program, and the Versions window from the panel.
- Forget This Device… and a second device being turned away, on real devices.
- The title bar with "PxOS Desktop" centered on screen (the `*-window-*` renders draw it
  in a window never shown), and that the window lives through use: PxOS Desktop's first
  run ended twice in an exception from layout, when the title bar code took away the
  toolbar SwiftUI kept putting back (fixed 2026-12-01; `WindowLayoutTests`).
- Typing in a memo, the save a moment after, and that nothing jumps when a sync lands.
- The popups and the Edit Categories sheet's dialogs (New, Rename, merge, Delete).
- The split view's column widths and resizing, and the sidebar's selection.
- The Versions window from the app menu.
