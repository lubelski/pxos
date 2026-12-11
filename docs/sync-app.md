# Sync, the app

Sync is how a person syncs the device's memos with PxOS Sync on a Mac
([mac-programs.md](mac-programs.md)): open Sync from the launcher, press the
large button, and the device joins its Wi-Fi network, finds the Mac by
itself, runs one session ([sync.md](sync.md)), and turns the radio off.
Nothing is typed on the device. The first time, the device pairs with the
Mac: it shows six digits, which a person types into PxOS Sync's window
([sync.md](sync.md#pairing-and-sealed-sessions)). It follows Palm's
HotSync application: one button, the computer it syncs with, how the last
sync went, a short log.

**The radio and the lookup have not run on the device yet.** The
simulator models the radio, the networks in range and the Macs that answer
(`sim/wifi_model.cpp`, `--mac`); the session itself is the one the sync
tests already run. What to try on the device is at the end.

## The screen

Upright, from the top (turned, the button and its lines on the left and
the steps or log on the right):

- **The button,** 220 x 120: Sync's mark (two arrows round a rounded
  square, the launcher's icon, `drawSyncMark()`) and Sync.
  While a session runs it reads Stop, with a square, at the same size, so
  nothing moves (design axiom 3). After Stop it reads Stopping… until the
  radio's wait in hand returns, within a few tens of ms.
- **Mac:** the Mac kept (its computer name, as it advertises itself), or
  "Not found yet", or "Not paired" when the device keeps no pairing (or
  the Mac said it no longer knows it). **Last sync:** "Today, 9:41", "Yesterday, 9:41",
  "29 Nov, 9:41" or Never. **Memos:** how many went each way the last time
  it synced: "9 sent, 0 received", or "Nothing to sync".
- **A sentence,** three lines kept whatever it says: what to do first
  ("Press Sync to sync your memos with PxOS Sync on your Mac.", or "Press
  Sync to pair with PxOS Sync on your Mac." before pairing), "Syncing with
  Placeholder Mac…" while a session runs, "Type this code into PxOS Sync
  on Placeholder Mac." while it pairs, or how the last one ended.
- **The log,** under a rule: the last three sessions, the latest first,
  each with its time and what happened ("0 sent, 1 received", "No Mac
  found"), or "No syncs". While a session runs, the same place shows **This sync**: its
  steps as they happen, the done ones ticked and the current one marked.
  While the device pairs, it shows **Pairing code**: the six digits in the
  display digits, three and three, until the Mac has checked them.
- **Wi-Fi…** at the lower left, only after an end that needs Preferences
  > Wi-Fi (Wi-Fi off, no network, could not join). It opens the panel.
- **Options:** Forget This Mac… (after a question: "Forget Placeholder
  Mac? This device pairs again, with a new code, at its next sync." The
  Mac kept and the pairing are forgotten; the next sync finds a Mac again,
  asks when several answer, and pairs) and About.

No room is taken for a setting to sync before sleep or while charging: it
belongs in an app's Preferences… dialog, which Sync can gain without moving
anything on this screen.

### The steps

| Step | While it runs | When it is done |
|---|---|---|
| Join the network | Joining Placeholder Net… | Joined Placeholder Net |
| Find the Mac (up to 3 s) | Looking for a Mac… | Found Placeholder Mac |
| Connect, and the hello | Connecting… | Connected |
| Pair (the first time, or after either side forgot), the code shown | Pairing… | Paired |
| The device's changes | Sending changes… | Sent 9 memos, or Nothing to send |
| The Mac's changes | Receiving changes… | Received 1 memo, or Nothing received |
| Results and the Mac's acknowledgement | Finishing… | (the end) |
| A restore confirmed here (below) | Restoring… | (the end) |

### Restore from the Mac

When a person has chosen a backup to restore in PxOS Desktop
([sync.md](sync.md#restore-from-the-mac)), the next sync ends with a
question over the screen, **Restore**: "Restore the backup of 5 Dec,
10:29? 14 memos, 3 tasks, 2 events. Records not in it are removed.", a
box, **Restore settings too**, then Restore or Cancel. Nothing has
changed yet. The box is off for this device's own backup, and ticked for
one from before the device was erased (another store id), which the
question says ("…from before this device was erased?"): an erased device
wants everything back. The time is the device's own clock when it made
the backup.

- **Restore** starts a sync at once that asks for the backup and restores
  it (the step "Restoring…"), then says "Restored" with what changed: "1
  changed, 2 back, 1 removed." ("Settings too." when they came back).
- **Cancel** changes nothing; the Mac still offers it, and the next sync
  asks again. Cancel Restore in PxOS Desktop takes the choice back.
- **Nothing restored**, with why, and nothing changed: "The battery is
  low. Charge it, then sync again." (under 20% and not charging); "That
  backup is from newer firmware. Update this device first."; "That backup
  did not check out."; "The Mac could not keep a backup first. Sync
  again."; "The Mac no longer offers that backup."; "The sync ended first.
  Sync again."

To undo a restore, restore the backup the Mac received in the same sync,
just before it.

### How it ends

Each end has a sentence (`syncSentence()` in `src/ui/app_sync.cpp`) and a
log word:

| End | Sentence |
|---|---|
| Synced | Synced with Placeholder Mac. |
| Stopped | Stopped. Nothing is lost: sync again to finish. |
| No network set | No Wi-Fi network is set. Choose one in Preferences > Wi-Fi. (Wi-Fi…) |
| Wi-Fi off | Wi-Fi is off. Turn it on in Preferences > Wi-Fi. (Wi-Fi…) |
| Could not join | Could not join Placeholder Net: wrong password. (or: it did not answer; the radio did not start) (Wi-Fi…) |
| No Mac found | No Mac found on Placeholder Net. Turn on PxOS Sync on a Mac. |
| Several Macs | 2 Macs answered. Choose the one to sync with. (the list) |
| The Mac did not answer | Placeholder Mac did not answer. Is PxOS Sync still on? |
| Refused | Placeholder Mac syncs with another device. Forget it in PxOS Sync. |
| The device is older | PxOS Sync on Placeholder Mac is newer. Update this device. |
| PxOS Sync is older | PxOS Sync on Placeholder Mac is older. Update PxOS Sync. |
| Connection lost | The connection to Placeholder Mac was lost. Sync again. |
| Anything else | The sync did not finish. Sync again. |
| Wi-Fi busy | Wi-Fi is busy in Preferences. Sync again in a moment. |
| The Mac forgot this device | Placeholder Mac no longer knows this device. Sync to pair again. |
| The code did not match | The code did not match. Sync again for a new code. |
| Pairing cancelled on the Mac | Pairing was cancelled on Placeholder Mac. |
| Nobody typed the code | No code was typed on Placeholder Mac in 2 minutes. Sync again. |
| The Mac is busy pairing | Placeholder Mac is busy pairing. Sync again in a moment. |
| Not the paired Mac (another key, or its answer tampered with) | Placeholder Mac did not prove it is the paired Mac. Nothing was synced. |
| This device's own encryption failed (mbedTLS refused one of its calls) | Encryption failed on this device. Nothing was synced. Sync again. |

A session whose frames were tampered with ends as "lost": to the person it
is a dropped connection, and nothing was half-applied
([sync.md](sync.md#sealed-sessions-noise)). "Refused" ("syncs with another
device") came from PxOS Sync before pairing; a paired Mac no longer says it.

**Pairing on screen.** The code is made at random for each pairing (six
digits, each of the million equally likely), shown until the Mac has
checked it, and never kept or logged. Stop works while it is shown: the
device then keeps nothing, and the Mac's window says the device stopped.

**Wi-Fi off means off.** With Preferences > Wi-Fi set Off, Sync does not
turn the radio on: it says so and gives the way to the panel. A network
must be set first; with none, that is what it says, before the switch.

## Finding the Mac

PxOS Sync advertises a DNS-SD service, `_pxos-sync._tcp`, on the port it
listens on, through Bonjour, for as long as it listens. Its name is the
Mac's computer name. The device, joined, sends one mDNS query for the
service and listens for 3 s (ESP-IDF's `mdns` component, `findMacs()` in
`src/net/wifi_esp32.cpp`); Bonjour answers with the service's port and the
Mac's address alongside. No address is typed or kept: the device keeps
only the chosen Mac's name (NVS `sync-mac`, 64 bytes at most), and finds
its address again at each sync.

- **One Mac answers:** it is synced with, and kept.
- **Several answer:** the one kept, if it is among them. Else the session
  ends with the list; a tap on a name keeps it and syncs at once.
- **The Mac kept does not answer, another does:** the other is synced with
  and kept instead (one answering is the usual case; a choice appears only
  when there is one to make).

What another computer would use to advertise the same service: on Linux,
Avahi (`avahi-daemon`, through its D-Bus interface or `avahi-publish -s`);
on Windows 10 1809 and later, `DnsServiceRegister` in `dnsapi`, or Bonjour
for Windows. The device needs nothing else: any responder that answers the
PTR query with SRV and A records works.

## On the main loop, with Stop

The session runs on the main loop, as the serial `sync` command's does:
nothing else touches the record store meanwhile, and the screen shows
each step with one fast refresh as it starts. Taps are read between steps
and while the radio waits, every 30 ms or so: `net::setWaitHook()` is
called from the join's wait, the lookup's poll and each read and write on
the link. A tap on Stop stops the session at the next wait or step; any
other tap, and the side and bottom buttons, are logged as ignored
(`ui: tap ignored reason=syncing`), not lost silently. Stopping mid-session
is what a cut-off session is to the protocol: nothing is half-applied
([sync.md](sync.md)). Auto-sleep and idle compaction wait for the session.

A session asked for while Preferences > Wi-Fi scans or joins ends "Wi-Fi
busy"; the panel's worker and a session never use the radio together.

## State

`as-sync`, one app state record of eight numbers (`kSyncState`): the last
sync that synced (when, and its counts), then the last three sessions
(when, and one number holding the end and both counts). Written when a
session ends. A record from before Sync existed reads as never synced.

## Logs

| Line | When |
|---|---|
| `ui: sync app open mac=kept\|none last=N` | Sync opens |
| `ui: sync app press`, `ui: sync app choose index=N` | a session asked for |
| `ui: sync app session start`, `ui: sync app step n=N` | each step drawn |
| `ui: sync app found ok= macs= ms=` | the lookup |
| `ui: sync app mac kept bytes=N`, `ui: sync app mac forgotten pairing=1` | the Mac kept, or forgotten with the pairing |
| `ui: sync app pairing code=shown\|hidden` | the code on screen, and off it (never the code) |
| `ui: sync pair ok= reason= desktop_sync= ms=`, `ui: sync secure ok= reason= handshake_ms=` | pairing, when it pairs, and the sealed session's handshake ([sync.md](sync.md)) |
| `ui: sync crypto failed where= code=` | mbedTLS refused one of the device's own calls: which, and its code ([sync.md](sync.md#sealed-sessions-noise)) |
| `ui: sync app stop`, `ui: tap ignored reason=syncing`, `ui: input ignored reason=syncing` | taps during a session |
| `ui: sync done\|failed ...` | the session, as the serial command logs it ([sync.md](sync.md)) |
| `ui: sync app outcome=... ms=`, `ui: sync app end outcome= sent= received= macs=` | the end |

Neither the network's password nor its name is logged; a Mac's name is
logged only by its length.

## Testing

`sync-tests/run_sync_app.py` (run by `scripts/sync_test.sh`) starts
pxos-desktop listening, gives the simulator the Mac with
`--mac "Placeholder Mac=127.0.0.1:PORT"`, and runs
`sim/scenarios/ui-sync-app-*.txt`: a first sync that pairs (the code on
screen) and its steps, a second that brings the Mac's new memo without
pairing, the log, Forget This Mac… and its question, two Macs and the
choice and pairing again, turned; Wi-Fi off, no network, a wrong password,
no Mac, the Mac's refusal, both version mismatches, a dropped connection,
Stop, a wrong code, a Mac that forgot the device, and Stop while the code
is shown. The simulator and the desktop are given the same code
(`--pair-code`), as a person would type it; the log must not hold it. The
refusal, the versions, the wrong code, the forgotten pairing and the Mac
that waits come from a small stand-in in the script that answers the hello
with the error a desktop would send, or nothing. Screenshots go to
`dist/sync-app/`. `test_sync_app` in `test/host/test_ui.cpp` covers the
screen with no radio at all.

## What to try on the device

1. With PxOS Sync listening on a Mac on the same network, and the network
   joined once in Preferences > Wi-Fi: Sync, then the button. The device
   shows six digits and PxOS Sync opens its Pair a Device window; type
   them there and press Pair. The steps should then run through in a few
   seconds, and the memos be on the Mac. Note the log's `ui: sync pair ...
   ms=` and `ui: sync secure ... handshake_ms=`.
2. Press Sync again after adding a memo in PxOS Desktop: "1 received".
3. Stop while it looks for the Mac: "Stopped", and the next sync finishes.
4. Quit PxOS Sync: "No Mac found" after about 3 s.
5. Set Wi-Fi Off in Preferences: Sync says so and does not turn the radio
   on (no `wifi join` line in the log).
6. Press Sync again: no code this time. Then a wrong code (type other
   digits on the Mac): "The code did not match", and nothing synced. Forget
   This Device… in PxOS Sync, then Sync: "no longer knows this device";
   Sync again pairs.
7. Restore: in PxOS Desktop, Backups, choose yesterday's backup, Restore
   to Device…. Sync on the device: the question. Cancel, sync again: it
   asks again. Restore: "Restored" with its counts, and `ui: sync restore
   result=applied ... ms=` in the log (note `ms` and `bytes`). Sync once
   more: the Mac's memos match, and Backups no longer marks one "To
   restore". Undo it by restoring the backup received just before.
8. Watch for `ui: sync app found ok=1 macs=1`; if the lookup finds nothing
   with PxOS Sync listening, check that the Mac allowed PxOS Sync on the
   local network (System Settings, Privacy & Security, Local Network).
