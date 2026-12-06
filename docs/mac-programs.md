# The Mac programs

Two programs on the Mac sit on the desktop library ([sync.md](sync.md)) through its C
interface:

- **PxOS Desktop**, a window that reads and edits the memos the device syncs, and lists
  the backups of the whole device that syncs bring. It says nothing about sync itself.
- **PxOS Sync**, in the menu bar, which listens for the device and does the syncing. It has
  to be running for the device to sync.

Both open a **Versions** window. PxOS Sync also opens **Pair a Device** by itself when a
device asks to pair. The design is the Figma page "Desktop app", round 2.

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

- **Left: the apps, and the device.** Memos, the only app built, then Backups under
  Device.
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

**Backups** (Device > Backups in the sidebar) lists every backup of the whole device this
Mac keeps ([sync.md](sync.md#the-backup)), newest first: the paired device's under "This
Device", and an earlier store's (a device erased since) under "Store <id>" after it. A row
is when the Mac received it, then its counts per app and its size ("14 memos, 3 tasks, 2
events · 2 KB"). The backup chosen shows on the right: its records per app (Memos, Tasks,
Datebook), whether it holds the preferences and the categories, when the device made it
by its own clock ("Its clock was not set" when it had none), its size, its store, and
**Show in Finder**, since the files are plain text a person can read. With none yet, the
list says "No Backups Yet" and that each sync brings one when something on the device has
changed. It updates by itself, as Memos does, when PxOS Sync keeps a new one.

**Restore to Device…** on a backup asks first ("Restore this backup to the device? The
device asks to confirm at its next sync, then restores it at the sync after. Records on it
that are not in this backup are removed there."), then marks it "To restore" in the list
and says in its pane what happens next, with **Cancel Restore** in place of the button. One
backup is chosen at a time; choosing another replaces it. The mark goes once the device
has applied it ([sync.md](sync.md#restore-from-the-mac)). The backup chosen is kept
whatever the retention rule says.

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
  any device has synced, it says so. Then whether a device is paired ("Paired with the
  device.", or "No device is paired. Press Sync on the device to pair it.").
- **How the device finds it:** "The device finds this Mac as “Placeholder Mac” when you
  press Sync on it." while listening, else "Turn on Listen, and the device finds this Mac
  by itself." Nothing is typed on the device.
- **Forget This Device…** (when one is paired; it asks first: the device syncs with this
  Mac again only after pairing again, with a new code), and a note when a device that is
  not paired tried to sync and was turned away.
- **Calendars on the device:** how many of this Mac's calendars Datebook on
  the device shows and their events in the window ("2 of 5 calendars, 412
  events", or "None chosen"), and **Choose Calendars…**
  ([below](#calendars-on-the-device)).
- **Open PxOS Desktop**, **Animate the icon during a sync**, **Start at login**,
  **Versions…** (both programs, the library and the device), and **Quit PxOS Sync**.

### Pair a Device

A small window with a plain title bar ("Pair a Device"), made of the system's own
controls, that opens by itself and comes to the front when a device asks to pair (the
device shows six digits when its Sync button is pressed and it is not paired):

- "A PxOS device asks to sync with this Mac." and "Type the code its Sync screen shows.",
  a field for the six digits (it takes digits only, spaces ignored), the device's firmware
  build, and, when this Mac is paired with a device already, "This replaces the pairing
  with the device that synced before." in a line whose room is kept either way.
- **Pair** (Return) once six digits are typed, **Cancel** (Escape). Closing the window
  while the device waits cancels too.
- Then how it ended, and OK: "Paired. The device syncs with this Mac now." (the device
  goes on to sync at once), "The code did not match. Press Sync on the device for a new
  code.", "Pairing was cancelled.", "No code was typed in 2 minutes…", or "The device
  stopped pairing."

A device asking while the window is open is refused at once, not queued; so is one in the
10 s after a pairing that failed or was cancelled ([sync.md](sync.md#pairing-ec-j-pake)).
The window can be raised by any host on the network that asks to pair: that is the cost of
opening it by itself, which is what a person who just pressed Sync on the device expects.

### Calendars on the device

**Choose Calendars…** opens a small window, made of the system's own
controls, its size the same in every state: "The calendars you choose show
in Datebook on the device, read-only. They are changed here, on this Mac."
Then:

- **Before access:** "PxOS Sync needs access to your calendars to read
  them. macOS asks you first." and **Allow Access to Calendars…**, which is
  what shows macOS's prompt. Nothing asks at launch.
- **Turned down:** where to turn it on (System Settings, Privacy &
  Security, Calendars), and **Open Privacy & Security**.
- **With access:** every calendar this Mac has, by account (iCloud,
  Google, Exchange, subscribed, On My Mac), a checkbox and its color each,
  all off until ticked; under them how many events go ("412 events, from
  30 days ago to 180 days ahead, go to the device at its next sync."), and
  how many farther ahead were left out past the device's 4,000.

PxOS Sync reads the ticked calendars through EventKit
(`EventKitSource`), puts each occurrence in the device's form in this Mac's
time zone (`OutsideCalendarsModel`), and keeps them through the library
(`outside.txt`, [sync.md](sync.md#outside-calendars)) at launch, when the
calendars change (`EKEventStoreChanged`), at midnight and every 15
minutes; the device's next sync takes what changed. Unticking every
calendar clears them from the device at its next sync. The choice is kept
in PxOS Sync's defaults (`outsideCalendars`), by calendar identifier.
Nothing logs a calendar's name or an event's title.

**Why PxOS Sync holds the access:** it is always running and runs the
sessions, so what it reads is current when the device syncs; PxOS Desktop
is open only sometimes, and macOS asks per program, so one program asking
is one prompt. **Why EventKit and not Google's API:** the Mac's accounts
already bring Google, iCloud and Exchange calendars through it, with no
Google Cloud project, OAuth client or tokens to keep; the cost is one
privacy prompt and that it is the Mac's only (a Linux or Windows front end
would need CalDAV or Google's API). macOS has no read-only grant: write-only
access cannot read, so PxOS Sync asks for full access and never writes.

**Signing:** `Info.plist` carries `NSCalendarsFullAccessUsageDescription`
("PxOS Sync reads the calendars you choose and shows them in Datebook on
your PxOS device. It never changes them."), and `bundle.sh` signs PxOS
Sync with `Resources/pxos-sync.entitlements`
(`com.apple.security.personal-information.calendars`), which the hardened
runtime of a Developer ID signature needs for calendar access.

### Decisions

**The listener's safety.** PxOS Sync listens all the time. Only the device it is paired
with syncs, and every session is authenticated both ways and encrypted
([sync.md](sync.md#pairing-and-sealed-sessions)). What else it does:

- It can be stopped: the switch at the top of the panel, remembered.
- It keeps one pairing. A device that is not paired is answered `error
  reason=not_paired` at its hello, before anything is read or changed, and the panel
  notes it. **Forget This Device…** forgets the pairing. Pairing replaced the first-device
  rule of before (`accepted-device.txt`, which a pairing or Forget removes).
- It listens on port 7820 on all of this Mac's networks, since the device comes over
  Wi-Fi.
- The pairing key is `pairing.txt` in the data folder, readable by this Mac's user only.
  The Keychain is the later step, once the programs are Developer ID signed (an ad hoc
  signed build would ask for Keychain access after every rebuild).

What someone on the network can and cannot do is in [sync.md](sync.md#limits): in short,
they can see that a sync happens and stop it, and raise the pairing window, but not read
or change memos, replay a session, or pose as the paired device or Mac.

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
| Backups: the model, the list and the pane | `desktop/mac/Sources/PxOSCore/BackupsModel.swift`, `PxOSUI/BackupsView.swift` |
| PxOS Desktop | `desktop/mac/Sources/pxos-desktop/` |
| PxOS Sync: the panel's model (pairing too), the panel, the Pair a Device window, the menu bar icon, the program | `desktop/mac/Sources/PxOSCore/SyncModel.swift`, `PxOSUI/SyncPanel.swift`, `PxOSUI/PairingView.swift`, `PxOSUI/MenuBarIcon.swift`, `desktop/mac/Sources/pxos-sync/` |
| The render tool | `desktop/mac/Sources/PxOSRender/` |
| Tests, the end-to-end check with the simulator | `desktop/mac/Tests/PxOSCoreTests/` |
| The icons (Icon Composer files) and their pictures | `desktop/mac/Resources/`, `desktop/mac/docs/` |
| The data folder's one name | `desktop/mac/Sources/PxOSCore/DataFolder.swift` |
| Calendars on the device: the model, EventKit, the window, the entitlements | `desktop/mac/Sources/PxOSCore/OutsideCalendars.swift`, `EventKitSource.swift`, `PxOSUI/CalendarsView.swift`, `Resources/pxos-sync.entitlements` |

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
has synced with this Mac yet", "No device is paired", and how the device finds this Mac.
What macOS may show
(expected, not seen: nothing here was launched):

- **The firewall:** if the Mac's firewall is on, "Do you want the application "PxOS
  Sync.app" to accept incoming network connections?" when it starts listening. Allow.
- **Local Network:** macOS's local network privacy may ask "Allow "PxOS Sync" to find
  devices on local networks?" with the usage string above, the first time PxOS Sync
  listens and advertises itself, or the device connects. Allow. If it was denied, System Settings, Privacy &
  Security, Local Network turns it on. Whether macOS asks for a program that only accepts
  connections is not settled here; the string is there so the prompt says why if it does.
- **Start at login** is off; nothing is registered until the switch is turned on.

Then on the device, Sync and its button: the device finds this Mac by itself and shows six
digits, and PxOS Sync's Pair a Device window opens. Type the digits there and press Pair:
the device syncs at once, and every sync after needs no code.

**Calendars on the device, the first time** (the privacy prompt is the
owner's to answer; nothing here was launched, so the prompt's wording is
macOS's and expected, not seen):

1. Open PxOS Sync (it must be the build with this change: `scripts/bundle.sh`,
   then copy `build/PxOS Sync.app` over the one in use and open it).
2. Click its menu bar icon, then **Choose Calendars…** under "Calendars on
   the device". The window says PxOS Sync needs access.
3. Press **Allow Access to Calendars…**. macOS asks: ""PxOS Sync" Would
   Like Full Access to Your Calendar", with the usage string above. Press
   **Allow Full Access**. (Denied by mistake: System Settings, Privacy &
   Security, Calendars, turn PxOS Sync on, and open the window again.)
4. The window lists this Mac's calendars by account. Tick the ones the
   device should show; the line under them counts the events.
5. On the device, Sync. Datebook shows them in gray, the calendar's name
   at the right in the Day view; a tap shows one, read-only. The device
   needs firmware of sync version 6 too: an older one stops at the hello,
   and PxOS Sync's panel says which side is older.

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
- Forget This Device… and a device that is not paired being turned away, on real devices.
- The Pair a Device window opening by itself and coming to the front when the device asks,
  typing the code into it, and its end; Escape and closing it cancelling.
- The title bar with "PxOS Desktop" centered on screen (the `*-window-*` renders draw it
  in a window never shown), and that the window lives through use: PxOS Desktop's first
  run ended twice in an exception from layout, when the title bar code took away the
  toolbar SwiftUI kept putting back (fixed 2026-12-01; `WindowLayoutTests`).
- Typing in a memo, the save a moment after, and that nothing jumps when a sync lands.
- The popups and the Edit Categories sheet's dialogs (New, Rename, merge, Delete).
- The split view's column widths and resizing, and the sidebar's selection.
- The Versions window from the app menu.
- Calendars: macOS's prompt on **Allow Access to Calendars…** and its
  wording, the list of this Mac's real accounts and calendars, the line's
  count after ticking, a change in Calendar reaching the device at the next
  sync, and how long a read of a busy calendar takes.
