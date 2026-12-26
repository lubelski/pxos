# Sync with a desktop

A first probe of a modern HotSync: the device's Memos and a small organizer
program on a computer reconcile their records in a session the device
starts. It runs between the firmware's record store and a desktop program
written in Rust (`desktop/`): in the headless simulator over a TCP socket
on the same computer, and on the device over Wi-Fi, driven by serial
commands or the Sync app. **The Wi-Fi side has not run on the device
yet** ("[Over Wi-Fi](#over-wi-fi)" says what is built and how to try it).
The network is chosen in Preferences > Wi-Fi ([wifi.md](wifi.md)) or by
serial; the Sync app ([sync-app.md](sync-app.md)) starts a session with a
button and finds PxOS Sync on the network by itself (DNS-SD). A device
pairs with a Mac once, by a six-digit code it shows that a person types on
the Mac; every session after is authenticated both ways and encrypted
([Pairing and sealed sessions](#pairing-and-sealed-sessions)). Tasks are
not synced. Since sync version 4 every sync also carries a backup of the
whole device to the Mac when anything on it changed, and the Mac keeps
dated versions of it ([The backup](#the-backup)); since version 5 one of
them chosen on the Mac can be restored onto the device ([Restore from the
Mac](#restore-from-the-mac)); since version 6 the events of the Mac's own
calendars the person chose come to the device, for Datebook to show
read-only ([Outside calendars](#outside-calendars)).

This page describes the protocol and the formats as built, so a third
implementation can be written from it.

## The model

- **The device stays simple.** It hands over what changed and applies what
  it is sent, only when the record is still at the revision named.
- **The desktop decides.** It keeps its own copy of the records and, per
  device store, the state both sides held after the last sync (the *last
  agreed state*): the device's revision and the content hash of each
  record. That is how it tells "one side changed" from "both changed".
- **The device starts every session.** The desktop listens.
- **No clocks are compared.** Order comes from the device's sequence
  numbers and revisions; "changed" means a content hash differs.
- **Edited on both sides: both are kept.** The device's version keeps the
  id; the desktop's becomes a new memo, which is written to the device.
- **Deleted on one side, edited on the other: the edit wins.** The memo
  comes back where it was deleted.
- **One desktop per device in this build,** but the device keeps a mark per
  desktop, and the desktop keeps an agreed state per device store, so
  several are possible later.

## Where the code is

| Piece | Where |
|---|---|
| The device's side of a session, the per-desktop marks | `src/store/sync.h`, `sync.cpp` |
| The device's pairing and sealed sessions (EC J-PAKE, Noise) | `src/store/sync_secure.h`, `sync_secure.cpp`; the pairing kept in NVS in `src/main.cpp` (`sealedSync`) |
| The desktop's pairing and sealed sessions | `desktop/pxos-desktop-sync/src/pairing.rs`, `secure.rs`, `jpake.rs` (with `jpake_shim.c` and `build.rs`) |
| mbedTLS for the builds on a computer (host tests, simulator, the desktop) | `third_party/mbedtls/` ([VENDORED.md](../third_party/mbedtls/VENDORED.md)), `scripts/build_mbedtls_host.sh` |
| What the store gives it: changes after a sequence number, writes at a revision, deletions held, the seq mark | `src/store/collection.h` (`changedAfter`, `applySyncWrite`, `applySyncDelete`, `holdDeletionsAfter`) |
| The link: Wi-Fi and TCP on the device, a TCP socket and a model radio in the simulator | `src/net/wifi.h`, `src/net/wifi_esp32.cpp`, `sim/sync_link.cpp`, `sim/wifi_model.cpp` |
| The editor guard: the open memo saved before a session, reloaded after | `src/ui/app.h` (`App::beforeSync`, `afterSync`) |
| The serial commands that run a session and change memos | `src/main.cpp` (`syncCommand`, `memoCommand`) |
| The desktop: records, its store, the reconciler, the protocol | `desktop/pxos-desktop-sync/src/` |
| The desktop's command-line program | `desktop/pxos-desktop/src/main.rs` |
| The folder shared by two processes; listening with progress | `desktop/pxos-desktop-sync/src/shared_store.rs`, `listener.rs` |
| The C interface for front ends, and its C and Swift checks | `desktop/pxos-desktop-c/` (header in `include/`), `desktop/swift-check/` |
| The whole device's backup: the device's files (a card snapshot's), the Mac's checks and folders | `src/store/backups.h` (`snapshotFilesOf`, `snapshotStateOf`), `sync.cpp` (step 6); `desktop/pxos-desktop-sync/src/backups.rs` |
| The Mac's own calendars: the device's copy, step 8 | `src/store/outside.h`, `outside.cpp`, `sync.cpp` (`runOutside`); the desktop's `desktop/pxos-desktop-sync/src/outside.rs`, `protocol.rs` (`send_outside`) |
| Shared format files and session scripts | `sync-tests/` |
| Tests | `test/host/test_sync.cpp`, `test_sync_secure.cpp`, `desktop/pxos-desktop-sync/tests/`, `scripts/sync_test.sh` |

## A record on the wire: the card text

A record travels in the same plain-text form the device writes to its card
([storage.md](storage.md#on-the-card-one-text-file-per-record)), so there
is one text form everywhere:

```
id: 00000005
v: 1
rev: 1
hash: 40ec76b498452274
created: 2026-11-29T22:32:05
modified: 2026-11-29T22:32:05
category: Work

Delta
```

- `id`: 8 lowercase hex digits, not all zero. First line.
- `v`: the app's record version (memos: 1). Missing means 1.
- `rev`: a revision. On the device's side it is the record's revision on
  the device. In a write from the desktop it is **the revision the write
  expects to replace**, 0 for a record the device must not know.
- `hash`: 16 lowercase hex digits, the 64-bit FNV-1a (offset basis
  `cbf29ce484222325`, prime `100000001b3`) of every field line
  (`key: value\n`, in order), then `\n`, then the body: exactly the bytes
  after the store's own lines. A receiver checks it against the text.
- `created`, `modified`: the device's clock-chip times, as text, when it
  had one. The desktop keeps them for display and never compares them; it
  leaves them out of its writes (the device stamps its own).
- Any other `key: value` line is an app field, kept in order. Keys are 1 to
  32 of `a-z`, `0-9`, `-`, and not one of the six above; values are one
  line of at most 1000 bytes.
- `category`: a memo's category **by name**, as the card file has it
  (absent for Unfiled). The device keeps a number in flash
  (`category-number`) and turns one into the other with the card form it
  already uses for the card, Import and Restore
  ([storage.md](storage.md#categories)). A write naming a category the
  device does not hold makes it, as Import does, or files the memo Unfiled
  when the device has 15 already. Sync version 1 sent `category-number`
  as stored.
- A blank line, then the body exactly, UTF-8, LF line breaks, no line break
  added at the end.

`sync-tests/formats/records/` holds sample records. Each file is a card
text whose `hash:` line is the hash its fields and body must give, and
whose bytes are what writing that record must produce. Both
implementations' tests read them.

## A session

Since sync version 3 a session runs inside a sealed link, after a
cleartext hello and a handshake ([Pairing and sealed
sessions](#pairing-and-sealed-sessions)). What follows is the session
inside it, unchanged but for the version.

Every message is lines of space-separated words ending in LF: a verb, then
`key=value` words in any order. A line is at most 200 bytes. A record is a
line `record bytes=<n>` (from the device) or `write bytes=<n>` (from the
desktop), then exactly n bytes of card text, then a LF. Numbers are
decimal, ids 8 hex digits. Either side may send `error reason=<word>` in
place of a message and close. Records are at most 64 KB.

1. **Which store, and which version.** The device sends

   ```
   pxos-sync 6 hello store=5eed0001 app=memos firmware=b58_0dde9f2
   ```

   `5` is the sync version ([Versions](#versions)), `store` the device's
   store id (`/store/store.txt`,
   [storage.md](storage.md#whose-card-it-is-storetxt)), `firmware` its
   build with spaces as `_`, for display only. The desktop keeps what the
   hello said (`device-<store>.txt`), even when it goes no further. If the
   versions match it answers with its own id, how far it has caught up
   with that store (0 when it has no agreed state for it), its library's
   version, for display only, and the state of the newest backup of the
   whole device it keeps for that store (16 hex digits, 0 for none; step
   6), the state of the backup a person chose to restore onto the
   device (0 for none; step 7), and the state of the Mac's own calendars it
   keeps for the device (0 for none; step 8):

   ```
   pxos-sync 6 desktop=0d0d0d0d since=4 library=0.5.0 backup=0000000000000000 restore=0000000000000000 outside=186d7220e3c6ee4e
   ```

   Inside a sealed session the store must be the one the cleartext hello
   named, else `error reason=bad_hello`. If the versions do not match, it
   answers `error reason=version sync=6` (its own version) and closes; the device, given a version that is not its own in
   either line, stops too. Nothing has changed on either side.

2. **The device's changes.** The device takes the lower of its own mark for
   this desktop and the desktop's `since` (lower when the desktop lost its
   state, or the device lost its marks) and sends the latest state of every
   record whose last change has a sequence number after it, in sequence
   order: a live record as `record`, a deletion as `deleted`.

   ```
   changes since=4 top=7 count=3
   record bytes=133
   <card text>
   deleted id=00000003 rev=2
   record bytes=128
   <card text>
   categories count=2
   category number=1 name=Home
   category number=2 name=Work
   end
   ```

   `top` is the device's sequence number now. `since=0` is a full listing:
   every record the device holds, and every deletion it still remembers.
   Then every category name the app holds, each with its number, which
   never changes and is never given again: how the desktop tells a rename
   from a new name. `name=` is always last, and runs to the end of the
   line, since a name may hold spaces.

3. **The desktop's writes:** names added and renamed first, then the
   memos sorted by id, then names deleted, the order the device applies
   them in:

   ```
   writes count=4
   category add name=Garden
   write bytes=87
   <card text whose rev is the revision expected>
   delete id=00000004 rev=1
   write bytes=73
   <card text with rev 0: a record new to the device>
   end
   ```

   `delete`'s `rev` is the revision it expects to replace too. The name
   writes are `category add name=<name>`, `category rename number=<n>
   name=<name>` and `category delete number=<n>`.

4. **Which applied.** The device applies each write only when the record is
   at the revision expected: a live record gets the next revision; a
   deletion at that revision comes back with its id and place in the list
   (the edit wins); with 0, an id the device does not know is added at
   revision 1. A delete of a record already deleted, or unknown, counts as
   applied. All of a session's writes reach flash in one write. Then:

   ```
   results count=4 through=10
   category applied number=3
   applied id=00000001 rev=2
   applied id=00000004 rev=2
   refused id=0e0e0e0e rev=1 reason=changed
   end
   ```

   One line per write, in order. A name's line is `category applied
   number=<n>` (an added name's new number, or the number of one the device
   held already by that name, ignoring case) or `category refused
   number=<n> reason=<word>`: `full` (15 names already), `name` (not a
   valid name, or another holds it), `unknown` (no such number),
   `in_use` (a delete of a name a memo is still filed under). `rev` is the record's revision after an
   applied write, or the one the device holds after a refused one (0: none).
   Reasons: `changed` (another revision), `damaged` (the text does not
   parse, or its hash does not match), `too_large` (over the app's limit,
   4,000 bytes for a memo), `fields` (a field the store refuses).
   `through` is what the desktop will have once it has read the results:
   the device's sequence number after the writes, or `top` if anything else
   changed meanwhile.

5. **Acknowledged.** The desktop saves its records and the agreed state,
   then sends

   ```
   ack through=10
   ```

   The device sets this desktop's mark to `through` and from then on may
   forget, at its next compaction, deletions the desktop has had.

6. **The backup** of the whole device, since version 4. The memos are
   settled by now; what happens here is reported apart, and a backup that
   fails leaves the sync done. The device compares what it holds now with
   the state the desktop named in step 1. The same: one line, and the
   device closes without waiting.

   ```
   backup unchanged state=299b8b23c525fc19
   ```

   Otherwise, every file of a card snapshot ([The backup](#the-backup)),
   each counted, `snapshot.txt` last:

   ```
   backup state=299b8b23c525fc19 files=6
   file name=memos.txt bytes=727
   <the file's bytes>
   file name=tasks.txt bytes=...
   ...
   file name=snapshot.txt bytes=130
   <the file's bytes>
   end
   ```

   The desktop checks every file and keeps the backup, then answers
   `backup saved state=<hash>`; or keeps nothing and answers `error
   reason=backup`, and the session goes on. A device with nothing to
   send says `backup none`.

7. **A restore,** since version 5, only when step 1's answer named one
   (`restore=` not 0). The device asks what it is, unless the person
   confirmed that very backup on the device and step 6 left the Mac
   holding the device as it is (`saved` or `unchanged`):

   ```
   restore describe
   restore offer state=00000000000abcde store=5eed0001 received=1796495400 settings=yes memos=14 tasks=3 events=2 taken=2026-12-05T10:29:51
   ```

   `store` is the store the backup came from (another when the device was
   erased since), `received` when the Mac got it (its clock), `taken` the
   device's clock then (`-` for none), and a count for each app it holds.
   The device asks the person ([sync-app.md](sync-app.md#restore-from-the-mac))
   and changes nothing. Once they confirm, the next session asks for it:

   ```
   restore want state=00000000000abcde
   restore state=00000000000abcde files=6
   file name=categories.txt bytes=54
   <the file's bytes>
   ...
   file name=snapshot.txt bytes=141
   <the file's bytes>
   end
   restore applied changed=1 added=2 removed=1 unchanged=10 settings=no
   ```

   or `restore refused reason=<word>` (`battery`, `newer`, `read`,
   `state`, `busy`). The Mac forgets the choice only on `applied`. A
   backup no longer there is answered `error reason=restore_gone`.

8. **The Mac's own calendars,** since version 6 ([Outside
   calendars](#outside-calendars)). Whatever happened in steps 6 and 7,
   unless the link can carry nothing more. When the device holds the state
   step 1's answer named, one line, and the device closes:

   ```
   outside unchanged state=186d7220e3c6ee4e
   ```

   Otherwise it says what it holds, a calendar a line:

   ```
   outside have state=0000000000000000 count=0
   end
   ```

   and the Mac answers with every calendar it keeps, in its order: one the
   device holds as it is as `calendar same id=<id>`, any other whole, its
   events counted, each its card text:

   ```
   outside state=186d7220e3c6ee4e count=1
   calendar id=87f4b1aa state=80918e21d5fe9956 events=2 name=Work
   event bytes=119
   <card text>
   event bytes=90
   <card text>
   end
   ```

   The device checks every event's hash, every calendar's state and the
   whole's, then replaces what it held in one write: `outside applied
   calendars=1 events=2`. Or it keeps what it held and says `outside
   refused reason=<word>` (`damaged`, `state`, `full`, `unavailable`). A
   calendar the Mac does not name is gone.

`sync-tests/formats/session-device.txt` and `session-desktop.txt` are one
whole session's bytes, each side's, a backup included. The firmware's host test runs the
device against the desktop's file and must send the device's file byte for
byte; the desktop's Rust test does the reverse.

## The backup

A backup is what a card snapshot holds ([storage.md](storage.md#snapshots)),
in the same files and text: `memos.txt`, `tasks.txt` and `events.txt`
(every record, each its card text), `app-state.txt` and a `card-<app>.txt`
for each card app that has records, whether or not the app is on the card
([storage.md](storage.md#card-apps-records)), `settings.txt` (Preferences, each
app's preferences, the Reader's places among them), `categories.txt`
(every app's categories) and `snapshot.txt`, whose `state:` is the
snapshot's state hash and whose number is 0, since it is no snapshot on
the card. Books are not in it, nor the Wi-Fi password or the pairing key,
which live in NVS.

- **When:** after every sync's acknowledgement, when the device's state
  (`Backups::state()`: every record's id and content hash, the settings and
  the categories texts) differs from the newest the desktop keeps for its
  store. A sync with nothing changed sends one line more than version 3
  did, and waits for nothing. A sync that wrote memos to the device
  changes the device too, so a backup follows it.
- **The device** makes the files from the store in memory (`snapshotFilesOf`,
  the code card snapshots use) and sends one file at a time, freeing each
  as it goes, so the most it holds at once is the store's largest app
  file. It needs no card.
- **The desktop checks before it keeps anything:** `snapshot.txt` names
  this store and the state the device announced; each app's file reads
  whole, with the count `snapshot.txt` gives; every record's hash matches
  its text; the state recomputed from the files (the device's `StateHash`,
  `backups::state_of`) is the manifest's; and no file is there that the
  manifest does not name. Names are 1 to 32 of `a-z`, `0-9`, `-`, then
  `.txt`; at most 128 files of 16 MB each. (It was 16 files until
  2026-12-09. A Mac program from before then refuses the backup of a device
  with more than nine card apps that have records, and firmware from before
  then such a restore; the memos sync all the same.)
- **Kept where:** `backups/<store id>/<received>/` in the data folder,
  `<received>` the Mac's clock in UTC (`2026-12-05-183000Z`). The files go
  to `backups/<store id>/.incoming/`, are flushed, and the folder is
  renamed into place: a backup cut off, or a crash, leaves the others as
  they were, and the next backup clears `.incoming` away. The device's
  own clock, when it had one, is in `snapshot.txt`'s `taken:`.
- **Kept how long:** every backup received in the last 7 days, then the
  oldest of each calendar week before that (Monday to Sunday, UTC), with
  no limit on weeks, and the newest whatever its age. Pruned after every
  backup kept, by the backups' own folder dates, so pruning again keeps
  the same ones. Pruning removes only files of ours (their first line
  starts `pxos `), then the folder if nothing else is in it. Each store's
  backups are kept apart, so an erased device's new store id starts a
  folder of its own and the old store's stay.
- **Sizes:** the files are the card snapshot's, so a backup is about the
  store's size in card text: about 4 KB for a dozen memos and a few
  tasks, about 250 KB at 500 memos of 300 bytes. It goes in Noise frames
  of at most 4 KB. No time on the device has been measured.

## Restore from the Mac

A person picks a backup in PxOS Desktop's Backups and **Restore to
Device…**; the Mac keeps the choice in `restore.txt` (`pxos restore`,
`store:`, `folder:`, `state:`, `asked:`) until the device applies it or the
person cancels it. It goes to the paired device, whatever its store id: a
sealed session runs only with the paired device, and an erased device has
a new store id.

1. **The next sync offers it** (step 7, `restore describe`). The device
   changes nothing and asks the person, at the end of that sync, whether to
   restore it ([sync-app.md](sync-app.md#restore-from-the-mac)). Cancel
   leaves it chosen on the Mac, so the next sync asks again.
2. **Restore starts a sync** that asks for it (`restore want`). Before
   step 7 that sync has run the memos and step 6, so the Mac holds a backup
   of the device as it is just before the restore: that backup is what
   makes the restore undoable, and restoring it undoes it. If step 6 did
   not leave it so (the Mac refused or lost the backup), the device does
   not ask for the files (`no_backup`).
3. **The device reads every file whole, then checks** before anything
   changes (`Backups::restoreFrom`): `snapshot.txt` of a format this
   firmware reads (`format:`, [storage.md](storage.md#snapshots); a newer
   one is refused whole), each app's file whole with the count it gives,
   every record against its hash, and the whole hashing to the state the
   Mac offered. With the battery under 20% and not charging it applies
   nothing (`battery`).
4. **It applies as Restore snapshot does:** the categories, then each
   app's records in one write each, put back as new revisions, those not
   in it removed, apps it holds no file for left alone. The settings only
   with the box ticked, as "Restore settings too" applies them; older
   words read as they always have. The clock is not touched.
5. **The sync after** carries the restored memos to the Mac as the
   device's changes, as any edit on the device.

On an erased device the memos the Mac keeps come over first in the same
sync, with their ids, so the restore puts back the same records and makes
no second copy; tasks and events come back only through the restore. The
device logs `ui: sync restore result=<word> state= store= failed= changed=
added= removed= unchanged= settings= bytes= ms=`.

## Outside calendars

The Mac's own calendars (iCloud, Google and Exchange accounts in Internet
Accounts, subscribed calendars, On My Mac), which PxOS Sync reads through
EventKit when the person has chosen some ([mac-programs.md](mac-programs.md#calendars-on-the-device)),
shown in Datebook on the device, read-only ([datebook.md](datebook.md#the-macs-own-calendars)).
The device never talks to Google or Apple; the Mac reads, the sync
carries.

- **They are the Mac's.** The device never edits them, never sends them
  back, and keeps them apart from its own records: not in step 2's changes,
  the card copy, snapshots, the whole device's backup, Import or Restore.
  The Mac can always send them again.
- **What goes:** each occurrence from 30 days before the Mac's day to 180
  after, repeats expanded by the Mac (the device's events do not repeat),
  as an event's card text ([datebook.md](datebook.md#an-event)): `start:`
  and `end:` in the Mac's wall clock at the time it read them (Datebook has
  no time zones), a day alone for one all day, then `location:` when it has
  one, and the title as the body. No notes, no attendees. Titles and places
  are one line of at most 200 bytes, names 64. `rev` is always 1.
- **Ids stay put:** an event's is FNV-1a of its calendar's key, the
  event's and the occurrence's start (EventKit's identifiers), folded to 32
  bits; a calendar's the same from its key. So an unchanged calendar hashes
  the same at every read.
- **States:** a calendar's is FNV-1a of its name, a LF, then each event's
  card text and a LF; the whole set's is 0 for none, else FNV-1a of
  `<id> <state>\n` per calendar, in order. The hello's answer names the
  whole; a sync where nothing changed costs one line.
- **Limits:** 32 calendars, 4,000 events, 1 MB. Past them the Mac leaves
  out the events farthest ahead and says how many.
- **On the device:** `/store/outside.txt`, the same text as step 8's with
  a first line `pxos outside 1`, written whole (temp and rename) when a sync
  changes it, removed when there is none, read at boot (`ui: outside loaded
  ok= calendars= events=`, only when there are some, or it did not read).
  One that does not read is left as it is and not shown; the device then
  says it holds none, and the next sync replaces it. Datebook reads the
  events of the nine weeks around the day shown, not all of them, so a big
  calendar costs little memory.
- **On the Mac:** `outside.txt` in the data folder, its owner's only
  (0600), the same calendars with `state:`, `calendars:`, `events:` and
  `trimmed:` lines, kept through the folder's lock; the generation moves
  only when it changed. The Mac keeps no state about what the device holds:
  the device says it at every sync.
- **Never logged:** a calendar's name, an event's title or place, on either
  side. The device logs `ui: sync outside result= why= calendars= events=
  sent= bytes= stored=`; the desktop's session line `outside=` and
  `outside_events=`.

## What the desktop decides

**Category names first.** The device's list, with its numbers, against the
agreed list and the desktop's own:

| Device since agreed | Desktop since agreed | Outcome |
|---|---|---|
| renamed | unchanged | the desktop takes the device's name |
| unchanged | renamed | the rename is written to the device |
| renamed | renamed, differently | the device's name (counted as `category_conflicts`) |
| added | added the same name (ignoring case) | one name, the device's number |
| | added | added on the device, before the memos |
| deleted | any | gone on the desktop too, unless a desktop memo is still filed under it: then the name stays, and the device makes it again when that memo is written |
| any | deleted | deleted on the device after the memos, unless a memo is still filed under it on either side (one the device changed, or one the desktop has): then the name comes back on the desktop |

A rename carries every memo filed under the name, on both sides and in
the agreed state, so it is never a change to a memo and sends none. The
two deletion rows follow what the device does when a category is deleted
(its memos go to Unfiled, each a change) and Palm's habit of keeping
rather than losing: a memo filed under a name the other side deleted keeps
its category, and the name comes back. A memo the deleting side moved to
Unfiled stays there. With 15 names on the device, a name new on the
desktop cannot be added: its memos go to Unfiled (`unfiled_full`).

**Then each memo.** For each record the device sent, and each the desktop
changed, its content (every field but `category`, and the body) and its
category are compared with the agreed state apart:

| Device | Desktop since agreed | Outcome |
|---|---|---|
| the same content and category as the desktop | any | agreed; nothing sent |
| content changed | content changed, differently | both kept: the device's under the id, the desktop's as a new memo written to the device |
| changed | changed, but not both the content | one memo: the content from the side that changed it, the category from the side that changed it; if both changed the category, a named one beats Unfiled, else the device's |
| changed | deleted | the edit wins: the desktop takes the device's |
| deleted | unchanged | deleted on the desktop |
| deleted | changed | the edit wins: the desktop's written back, expecting the deletion's revision |
| deleted | deleted | forgotten |
| not sent (unchanged) | changed, or new | written to the device |
| not sent (unchanged) | deleted | deleted on the device |
| not in a full listing, agreed before | any | the device lost it: written back with rev 0 |
| not sent | new here and still empty | kept here: not written, not counted as waiting, until it has text (a New Memo not typed in yet) |

"Changed" means the content hash or the category differs from the agreed
one; "new" means no agreed state. A write expects the revision the device just sent, else
the agreed one, else 0.

Results settle the rest: an applied write's record is agreed at the
revision the device names; an applied delete forgets the agreed state. A
refused write with rev 0 expected (an id the device holds already, as
another record) gives the desktop's record a new id, to go next time. Any
other refusal records the device's revision with hash 0, which matches no
content, so the desktop's record goes again next time at that revision,
or both are kept if the device has changed it.

**The id of the desktop's copy in a conflict** is made from the store id,
the record's id and the desktop's content hash (FNV-1a over their 4, 4 and
8 little-endian bytes, the two halves XORed; 0 becomes 1). A session cut
off after the device applied the copy and retried picks the same id, finds
the device sending it back with the same content, and makes no second
copy. A random id there left a duplicate memo in the cut tests.

## Pairing and sealed sessions

A device syncs only with a Mac it has paired with, and every session
between them is authenticated both ways and encrypted. Pairing is once per
Mac: the device shows six digits, a person types them into PxOS Sync, and
the two agree a 32-byte key that each keeps. Nothing is home-made below the
protocol: the cryptography is mbedTLS's on the device (ESP-IDF's build,
3.6.6) and, on the Mac, snow and RustCrypto's crates, with mbedTLS's own
EC J-PAKE for pairing.

### The hello, in the clear

Every connection starts with the device's line, version 2's shape so that
a desktop of another version can answer with its own (below):

```
pxos-sync 3 hello store=5eed0001 app=memos firmware=b80 pair=new
pxos-sync 3 hello store=5eed0001 app=memos firmware=b80 pair=0123456789abcdef
```

`pair=new` asks to pair; `pair=<16 hex digits>` names the pairing a sealed
session uses. The desktop answers an id it does not hold with `error
reason=not_paired`, and a hello of another version with `error
reason=version sync=3`, before anything else.

### Pairing: EC J-PAKE

EC J-PAKE (RFC 8236) on P-256 with SHA-256, the code the password, the
device the client and the Mac the server, as mbedTLS implements it
(`mbedtls_ecjpake_*`; the format of its rounds is TLS's for EC J-PAKE, what
Thread uses to commission a device from a typed passphrase). After the
hello, counted messages (`<verb> bytes=<n>`, n bytes, a LF) and lines:

```
device: pake bytes=<n>   its round one
        (the Mac asks a person for the code, for up to 120 s)
mac:    pake bytes=<n>   its round one
        pake bytes=<n>   its round two
device: pake bytes=<n>   its round two
        confirm hmac=<64 hex>
mac:    paired id=<16 hex> desktop=<8 hex> hmac=<64 hex>
        or error reason=code (or cancelled, timeout, busy)
```

T is SHA-256 of every byte before the `confirm` line, both ways, in order,
the hello line with its LF included. From the J-PAKE secret S (SHA-256 of
the shared point's x coordinate, `mbedtls_ecjpake_derive_secret`),
HKDF-SHA256 with T as the salt gives three keys, by the info `pxos pairing
device`, `pxos pairing mac` and `pxos pairing key`. The device's
confirmation is HMAC-SHA256(device key, T); the Mac's is HMAC-SHA256(mac
key, T || `id=<id> desktop=<desktop>`), so the id and desktop it names are
covered. The third key is the pairing key.

- **A wrong code** makes another S on each side. The Mac finds the
  device's confirmation wrong and says `error reason=code`, without
  sending its own; neither keeps anything.
- **Offline guessing:** someone who recorded the exchange cannot test codes
  against it: every message is a J-PAKE value or an HMAC under a key that
  needs S, and S needs a code and a secret exponent of one side. That is
  what a PAKE is for.
- **Online guessing:** someone who talks to one side gets one guess at the
  code per run. A code is used for one run on each side: the device makes a
  new one each time it pairs (`makePairCode`, six digits from the hardware
  generator, each of the million equally likely), and the Mac's person
  types it for one run. After a pairing that failed, was cancelled or timed
  out, the Mac refuses `pair=new` for 10 s (`error reason=busy`), and while
  a person is asked, any other connection is answered `error reason=busy`
  at once, not queued.
- **The Mac's confirmation** proves to the device that the Mac the code was
  typed into is the one it talks to; a mismatch ends the pairing on the
  device (`reason=confirm`), which keeps nothing.

The Mac keeps the pairing before it answers `paired`. The device, once it
has checked that answer, keeps it too and goes on at once, on the same
connection, with a sealed session (the next hello). The desktop keeps one
pairing: a new one replaces it (which needs a person to type a code from
the new device's screen).

### Sealed sessions: Noise

`Noise_NNpsk0_25519_AESGCM_SHA256` ([the Noise spec, revision
34](https://noiseprotocol.org/noise.html)), the pairing key as the PSK, the
cleartext hello line with its LF as the prologue (so the hello is
authenticated too), the device the initiator:

```
device: <hello line> noise bytes=48   its ephemeral key and an empty payload's tag  (-> psk, e)
mac:    noise bytes=48                its ephemeral key and an empty payload's tag  (<- e, ee)
```

Then, both ways, frames: a 2-byte big-endian length, then a Noise transport
message (AES-256-GCM, nonces counting from 0 each way, no associated data).
A frame carries at most 4,096 bytes of the session; the device takes frames
up to 16 KB. The session of [A session](#a-session) runs inside unchanged.

- **Mutual authentication:** only a holder of the pairing key can make the
  device's first message (the Mac's check fails otherwise) or the Mac's
  answer (the device's). The device's first message alone can be replayed
  (it has nothing of the Mac's in it), but the replayer cannot finish:
  the session keys need its ephemeral secret.
- **Forward secrecy:** the keys come from both ephemeral X25519 keys as
  well as the pairing key, so a pairing key taken later does not open a
  recorded session.
- **Replay, reordering, tampering:** each session has new keys, so frames
  from another session fail their tag; a frame changed, dropped, repeated
  or reordered fails its tag. A frame that fails ends the session at once,
  as a dropped connection does: nothing is half-applied, since the device
  applies the desktop's writes only after reading all of step 3, and
  moves its mark only on the acknowledgement.

The device's Noise is written here to the spec (`src/store/sync_secure.cpp`,
about 300 lines over mbedTLS's X25519, HKDF, SHA-256 and AES-GCM); the
Mac's is the snow crate. `sync-tests/formats/noise-session.txt`, which
snow writes with fixed ephemeral keys, holds one session's opening and
frames both ways: the device's host test must send its bytes exactly and
read the Mac's from them, and the shared suite runs the two live against
each other in every session script.

**Zero-length GCM on the device.** The device's mbedTLS does GCM in
ESP-IDF's hardware port (`MBEDTLS_GCM_ALT`; ESP-IDF 5.5.5,
`components/mbedtls/port/aes/esp_aes_gcm.c`), whose `esp_aes_gcm_update()`
refuses a null input or output whatever the length ("No input supplied",
`MBEDTLS_ERR_GCM_BAD_INPUT`), and every zero-length message goes that way.
mbedTLS's own GCM, on a computer, takes a null with length 0. Noise's two
handshake messages carry empty payloads, so the first build failed every
session on the device after pairing (pairing uses no GCM). The GCM calls
now never pass a null; and on a computer `sync_secure.cpp` refuses a null
the way the device's port does, so the host tests, the simulator and the
shared suite fail where the device would. HKDF, HMAC, SHA-256 and J-PAKE
are never given an empty buffer by a null pointer either (ESP-IDF's
SHA-256 returns before looking at a zero-length input).

**The device's own failures.** When mbedTLS refuses one of the device's own
calls (as above), the reason is `crypto`, not `handshake`: the device logs
`ui: sync crypto failed where=<call> code=-0x<mbedTLS's code>` (`gcm_seal`,
`gcm_open`, `hkdf`, `sha256`, `hmac`, `x25519_public`, `x25519_key`,
`x25519_shared`, `jpake_*`) and the Sync app says "Encryption failed on
this device. Nothing was synced. Sync again." `handshake` stays for the
Mac's answer not authenticating (another key, or tampered with), and a
session frame that does not authenticate for tampering.

### Keys at rest

- **The device:** NVS key `sync-pair` (53 bytes: a version, the pairing's
  id, the Mac's desktop id, the key), and `sync-repair` when the Mac said it
  does not know the device. **NVS is not encrypted in this build, nor is
  the flash** (`CONFIG_NVS_ENCRYPTION` and flash encryption are off in
  ESP-IDF's prebuilt configuration): anyone holding the device can read the
  key over USB (`esptool read_flash`), as they can read the Wi-Fi password
  beside it and the memos on its card. Turning flash encryption on burns
  eFuses for good, so it is left for a decision of its own. Neither the key
  nor the code is ever printed or logged.
- **The Mac:** `pairing.txt` in the data folder, made readable and
  writable by its owner only (mode 0600) before anything is written to it,
  beside the memos it protects, which have the folder's protection. The
  Keychain is the later step, once the Mac programs are Developer ID
  signed: an ad hoc signed build gets a Keychain access prompt after every
  rebuild, and the command-line program and the tests use the same library
  on folders of their own.

### Forgetting

- **On the device:** Sync's Options > Forget This Mac… (and the serial
  command `sync forget`) removes the pairing; the next sync pairs again,
  with a new code.
- **On the Mac:** Forget This Device… in PxOS Sync (`pxos_forget_device`,
  `pxos-desktop pairing forget`) removes `pairing.txt`; the device is then
  answered `error reason=not_paired`, says "Placeholder Mac no longer knows
  this device. Sync to pair again.", and its next sync pairs again. It keeps
  its old pairing until a new one completes, so a forged `not_paired`
  cannot take it away.

## Versions

**The sync version** is one number, what the two sides must share to sync:
6 since the Mac's own calendars go to the device (step 8),
5 since a backup can be restored from the Mac (step 7), 4 since a sync
carries a backup of the whole device (step 6), 3 since
devices pair and sessions are sealed, 2 since memos carry their
category by name and the names sync, 1 for the first probe. Each side says
it first in every session (the device in its hello, the desktop in its
answer, or in its `error reason=version`), and a session between two
versions stops there: nothing is sent, applied, saved or acknowledged on
either side. The side with the smaller number needs updating. Both sides
log it: the device's `ui: sync failed step=1 reason=version ...
desktop_sync=<n> sync=5`, the desktop's "the device's sync version is 4,
this desktop's 5: the device needs updating".

**With a version-5 build:** a version-5 device and a version-6 Mac, either
way round, stop at the hello, say which side is newer, and keep the
pairing. The folder format stays 2: `outside.txt` is a new file, which a
version-5 desktop does not read; on the device `/store/outside.txt` is a
new file, which version-5 firmware does not read.

**With a version-4 build:** as with version 3 below: a version-4 device
and a version-5 Mac, either way round, stop at the hello, say which side
is newer, and keep the pairing. The folder format stays 2: `restore.txt`
is a new file, which a version-4 desktop does not read.

**With a version-3 build:** the version check is unchanged, so a
version-3 device meeting a version-4 Mac is answered `error reason=version
sync=4` before pairing or anything else, and says PxOS Sync is newer; a
version-4 device meeting a version-3 Mac is answered `sync=3` and says
PxOS Sync is older. The pairing is kept either way: nothing about it
changed. The folder format stays 2: `backups/` is a new folder, which a
version-3 desktop does not read.

**With a version-2 build:** the cleartext hello keeps version 2's shape for
this.

- A version-2 device meeting a version-3 desktop: the desktop answers
  `error reason=version sync=3` before any pairing; the old device says
  PxOS Sync is newer. The desktop keeps the hello as version 2.
- A version-3 device meeting a version-2 desktop: the old desktop answers
  `error reason=version sync=2`; the device says PxOS Sync is older, before
  pairing or anything else.

A version-1 build (before versions were checked) reads any `error` line as
the end of the session. A version-3 desktop never runs a session that is
not sealed, the command-line listener included. Its folder format stays 2:
`pairing.txt` is a new file, which a version-2 desktop does not read.

**One device:** before pairing, PxOS Sync accepted the first device store
it met (`accepted-device.txt`) and answered any other `error
reason=other_device`. Pairing replaces that: forgetting or a new pairing
removes the file, and the device still understands `other_device` from an
old Mac.

**The firmware's build and the library's version** travel in the hello
and its answer for display only. They are never compared.

## How the device keeps its side

- **Category names** are the categories collection's, as before
  (`/store/categories.db`, [storage.md](storage.md#categories)): sync
  adds, renames and deletes them through `store::Categories` as Memos >
  Category… does, and nothing about their storage changed. A rename from
  the desktop marks the card files of its memos for rewriting, as a rename
  on the device does.
- **The marks:** `/store/sync.txt`, written whole on each ack:

  ```
  pxos sync
  desktop: 0d0d0d0d memos 10
  ```

  New in this build; a store without it has no marks. Read at boot, before
  anything can compact.
- **Deletions are held.** A deletion stays in the collection's file until
  its card file is removed *and* every desktop with a mark has acknowledged
  a sequence number at or after it (`holdDeletionsAfter`, the lowest mark).
  Before sync, compaction forgot a deletion once its card file was gone, so
  a desktop would never have heard of it. With no desktop, nothing is held,
  as before.
- **The sequence number never goes back.** Loading takes the highest
  sequence number in the file. Compaction could forget the entry that held
  it (a deletion), and the next save would then reuse a number a desktop
  had already acknowledged, and be missed. A rewrite that drops it now
  writes a *seq mark*: a card-copy entry (kind 3) of revision 0 under id
  `ffffffff`, carrying the number. No record has revision 0, so it marks
  nothing as copied; firmware before this build reads it the same way.
  **The file's format is unchanged** (version 1); this is a new use of an
  existing entry kind, written only in that case.

## How the desktop keeps its side

`pxos-desktop --data DIR` keeps plain text in DIR:

| File | What |
|---|---|
| `desktop.txt` | `pxos desktop`, `format: 2`, then `id: <8 hex digits>`, made at first use |
| `memos.txt` | `pxos desktop memos, N records`, a blank line, then each memo as `--- <id>, <n> bytes ---` and its card text (its `rev` the desktop's own counter, its category by name), then `--- end ---`: the device's snapshot layout ([storage.md](storage.md#snapshots)) |
| `categories.txt` | `pxos desktop categories`, then `<number> <name>` per name: the device's number, or 0 for one the device has not had yet |
| `agreed-<store id>.txt` | `pxos agreed 2`, `store: <id>`, `since: <seq>`, then `memo <id> <device rev> <content hash> <category name>` per memo (the hash leaves the category out; an empty name is Unfiled) and `category <number> <name>` per name |
| `device-<store id>.txt` | `pxos device`, `store:`, `sync:` and `firmware:`: what that device's last hello said, written at every hello, matching or not, so a front end can show it without a session; `last-sync: <seconds since 1970>` once a session with it finished, by this computer's clock, for display only |
| `pairing.txt` | `pxos pairing`, `id: <16 hex>`, `store: <id>`, `key: <64 hex>`, `paired: <seconds since 1970>`: the device this desktop is paired with ([Keys at rest](#keys-at-rest)); its owner's only (0600); absent before pairing, or after Forget |
| `accepted-device.txt` | from before pairing (sync version 2): the one device store PxOS Sync accepted. No longer read; a pairing or Forget removes it |
| `pairs.txt` | `pxos desktop pairs`, then `<device memo id> <desktop memo id>` per memo kept twice and not yet resolved |
| `backups/<store id>/<received>/` | a backup of the whole device: a card snapshot's files ([The backup](#the-backup)) |
| `lock` | empty: the lock two processes take ([Two processes](#two-processes-one-folder)) |
| `generation.txt` | a number, the next at every save by either process |
| `outside.txt` | the Mac's own calendars kept for the device ([Outside calendars](#outside-calendars)); its owner's only (0600); absent when none are chosen |

**Folder format.** `desktop.txt`'s `format:` line is 2 since the sync
version went to 2; a folder without one is format 1. A folder of another
format is refused when opened, with an error that says which is newer and
to move the folder aside and sync again (the device holds every memo): a
format-1 folder's memos named categories by number, and its agreed hashes
included them, so it cannot be read as format 2 without a device to ask.

Each is written to a temp file and renamed. A session saves only after the
device's results, memos first, then the agreed state, and acknowledges
after both. Anything cut off before then leaves the folder as it was, and
the retry settles what the device applied by comparing content: a record
the device sends back with the desktop's own content is agreed, not a
conflict. A cut between the two files leaves memos newer than the agreed
state, settled the same way.

A record deleted on the desktop is removed from `memos.txt`; its agreed
line stays, which is how the next session knows to delete it on the
device. Keeping every past version later would add a folder beside these,
one file per id and revision, without changing them.

### Memos kept twice: pairs

When both sides changed a memo's content, both are kept: the device's
version under the id, the desktop's as a new memo written to the device
(above). The device shows two memos. The desktop remembers them as a pair,
which memo holds the device's version and which the desktop's, so a front
end can show them side by side to compare and reconcile. A pair is
resolved by:

- **keep one** (either memo): the other is deleted on the desktop, and the
  next sync deletes it on the device;
- **keep both**: the pair is forgotten and both memos stay.

A pair also ends by itself when either memo is deleted (on either side)
or the two become the same, content and category, which is checked at
every save. A session cut off and retried finds the copy it made and
remembers the pair once.

### Two processes, one folder

PxOS Sync (listening, syncing) and PxOS Desktop (reading, editing) will
use one folder at once. The library (`shared_store.rs`) keeps them from
losing each other's work:

- **One writer at a time.** Every change takes an exclusive lock on the
  folder's `lock` file (`File::lock`: an advisory lock, flock on macOS and
  Linux, LockFileEx on Windows), reads the folder again, makes the change,
  saves and lets go. A change is always made to what is on disk now, never
  to a copy read earlier, so neither process's edit is lost.
- **Readers see whole saves.** Reading takes a shared lock, so it never
  sees one file of a save and not the next; each file is also written to a
  temp file and renamed, so none is ever torn.
- **A session holds the lock from its hello to its acknowledgement.** An
  edit made meanwhile waits for it: on one computer, a fraction of a
  second; at worst, the session's 10 s read timeouts. A front end that
  must not wait gives up after its own limit (`update_within`, the C
  interface's `PXOS_BUSY` after 2 s by default) with the edit still in
  hand, and tries again.
- **Learning the other changed something:** every save writes the next
  number to `generation.txt`. Reading that one small file costs a file
  read; a front end polls it (`wait_for_change`, `pxos_wait_for_change`)
  or watches the folder with the platform's file events, and reloads when
  the number moved.

The cost: each change reads the whole folder again and writes it whole
(at hundreds of memos, a few hundred KB), and an edit can wait for a
session. Both are small at the sizes this is for; a per-record file
layout would cut the first if it ever matters.

## For front ends: the C interface

The Mac programs built on it are described in [mac-programs.md](mac-programs.md).

`desktop/pxos-desktop-c` is a C interface to the library, for the Swift
front ends now and Linux and Windows ones later. Its header,
`desktop/pxos-desktop-c/include/pxos_desktop.h`, says every call. Written
by hand, not generated: about thirty functions of strings and numbers,
no binding generator (the static library carries the vendored mbedTLS and
the crates it is built with), callable from any language with a C
foreign function interface. Lists come back as JSON (`pxos_memos_json`,
`pxos_categories_json`, `pxos_pairs_json`, `pxos_status_json`), which
Swift's `Codable` reads in a line, rather than as C structs whose memory
each language would manage. A generated binding (UniFFI, which writes
Swift and Kotlin) is the alternative if the surface grows; it brings its
own runtime and build step.

What it covers:

| Need | Calls |
|---|---|
| Open the store | `pxos_store_open`, `pxos_store_close`, `pxos_store_set_wait` |
| Memos with their category | `pxos_memos_json`, `pxos_memo_add`, `pxos_memo_edit`, `pxos_memo_delete`, `pxos_memo_file` |
| Category names | `pxos_categories_json`, `pxos_category_add`, `pxos_category_rename`, `pxos_category_delete` |
| Memos kept twice | `pxos_pairs_json`, `pxos_pair_keep`, `pxos_pair_keep_both` |
| What the device last said: sync version, firmware, when it last synced, changes waiting for it; the device paired | `pxos_status_json` |
| The whole device's backups kept, newest first | `pxos_backups_json` |
| Pairing: the code a person typed, or cancel; forget the paired device | `pxos_listener_pair_code`, `pxos_listener_pair_cancel` (after a `pair_requested` event, any thread), `pxos_forget_device` |
| The other process changed the store | `pxos_generation`, `pxos_wait_for_change` |
| Listen for one session or until stopped, with progress | `pxos_listener_open`, `pxos_listener_port`, `pxos_listener_run` (events as JSON to a callback), `pxos_listener_stop` (any thread), `pxos_listener_free` |
| The Mac's own calendars for the device: built a calendar and an event at a time, kept, and what is kept | `pxos_outside_new`, `pxos_outside_add_calendar`, `pxos_outside_add_event`, `pxos_outside_save`, `pxos_outside_free`, `pxos_outside_json` |
| Versions | `pxos_library_version`, `pxos_sync_version` |
| Errors | `PXOS_` codes, `pxos_last_error`, `pxos_string_free` |

**Linking it from Swift** (what `desktop/pxos-desktop-c/check/check.sh`
does, and `desktop/swift-check/` shows):

```sh
cd desktop
cargo build --release -p pxos-desktop-c        # target/release/libpxos_desktop_c.a
xcodebuild -create-xcframework \
  -library target/release/libpxos_desktop_c.a \
  -headers pxos-desktop-c/include \
  -output PxOSDesktopC.xcframework             # the library, the header, module.modulemap
```

In the Swift package, `.binaryTarget(name: "PxOSDesktopC", path:
"PxOSDesktopC.xcframework")`, a dependency of the app's target, and
`import PxOSDesktopC` in Swift. The module map (`include/module.modulemap`)
names the module and the library. The static library carries Rust's
standard library and needs nothing else at run time (`-lSystem -lc -lm`,
which every Mac program has). For an Intel and Apple-silicon app, build
both targets (`--target x86_64-apple-darwin` and `aarch64-apple-darwin`),
join them with `lipo -create`, and make the XCFramework from that. In
Swift, the `PXOS_` codes import as `Int` and the functions return `Int32`:
compare with `Int32(PXOS_OK)`. `pxos_listener_run` blocks: run it on a
`Thread` of its own, and stop it with `pxos_listener_stop`.

## Running it

```sh
./scripts/sync_test.sh            # builds both, runs the Rust tests and every session script
cd desktop && cargo test          # the desktop's tests alone
./scripts/host_test.sh            # includes test_sync, the device's side
```

By hand, in two terminals (the simulator pairs with the code it is given,
and keeps the pairing in NVS beside its flash with `--keep-nvs`; the
desktop asks for the code on its standard input, or takes `--pair-code`):

```sh
desktop/target/debug/pxos-desktop --data /tmp/desk listen --port 7820 --pair-code 123456
.pio/sim/x4sim --flash-dir /tmp/flash --keep-nvs --pair-code 123456 --script '0:WAIT:^ui: shown;100:SERIAL:sync 127.0.0.1:7820;0:WAIT:^ui: sync (done|failed);0:QUIT'
desktop/target/debug/pxos-desktop --data /tmp/desk list
```

The desktop's commands: `list` (each memo's id, `category="..."` and
`text="..."`), `add TEXT`, `edit ID TEXT`, `delete ID`, `file ID
CATEGORY` (or `Unfiled`), `categories`, `category add NAME`, `category
rename OLD NEW`, `category delete NAME` (its memos go to Unfiled, as on
the device), `pairs`, `pair keep ID`, `pair keep-both ID` (memos kept
twice, not pairing), `generation`, `status` (the agreed state and changes
waiting per store, what each device last said in its hello and when it
last synced, the library's and sync versions, and the pairing), and
`pairing` (`paired id=... store=... since=...` or `not paired`, never the
key) and `pairing forget`, and `outside` (what the Mac's calendars hold
for the device, counts and states only), `outside set FILE` (calendars from
a file of tab-separated lines, `calendar KEY NAME` then `event KEY START
END TITLE [LOCATION]`, as a front end that read them would keep them) and
`outside clear`. `listen` prints `pair requested ...` when a
device asks to pair and reads the code from standard input, then `pair
ended paired=1|0 reason=...`, and `refused store=... reason=not_paired`
for a device it is not paired with. Every command goes through the folder's lock, so it is safe
beside a listener on the same folder.

The firmware's serial commands, for scripts (the simulator's `SERIAL:`
step):

| Command | Does | Logs |
|---|---|---|
| `sync <host:port> [cut=N]` | radio on and joined, one session, radio off; `cut` stops the device after step N. A device not paired pairs first only in the simulator, with its `--pair-code`; on the device, pair from the Sync app, which shows the code (else `reason=not_paired`) | `ui: wifi join ...`, `ui: sync pair ok= reason= desktop_sync= ms=` (when it pairs), `ui: sync secure ok= reason= handshake_ms=`, `ui: wifi off ...`, then `ui: sync done ...` or `ui: sync failed step=N reason=...`, with `since top through records deletions writes applied refused category_writes category_applied desktop_sync sync join_ms connect_ms session_ms off_ms ms` |
| `sync forget` | the pairing forgotten: the next sync pairs again | `ui: sync pairing forgotten` |
| `wifi network <name>`, `wifi password <password>`, `wifi clear`, `wifi status`, `wifi probe` | see [Over Wi-Fi](#over-wi-fi) | `ui: wifi ...` |
| `store compact` | the memos' file compacted now, as before sleep | `ui: command store compact ... deleted_before=N deleted_after=N hold=N` |
| `memo add <text>` | a new memo; `\n` is a line break | `ui: command memo add id=... rev=... stored=1` |
| `memo edit <id> <text>` | its text, its category kept | `ui: command memo edit ...` |
| `memo delete <id>` | | `ui: command memo delete ...` |
| `memo file <id> <name>` | memo `<id>` filed under a name, or `Unfiled` | `ui: command memo file id=... rev=... category=<number> stored=1` |
| `memo list` | | `ui: memo id=... rev=... category="..." text="..."` per memo (`Unfiled` for none), then `ui: memo list end` |
| `category add <name>`, `category rename <old> = <new>`, `category delete <name>`, `category list` | Memos' names, as Memos > Category… edits them (a delete moves its memos to Unfiled first) | `ui: command category ...`; `ui: category number=... name="..."` per name |

In the simulator the radio is a model (`--wifi joins`, the default, or
`--wifi no-network`): see [Over Wi-Fi](#over-wi-fi).
`pxos-desktop listen --cut-after N` stops the desktop after step N (1: no
answer to the hello; 4: results read, nothing saved; 5: saved, no ack).

## Over Wi-Fi

A session is started from the Sync app ([sync-app.md](sync-app.md)), or by
serial command for the tests, which give the address themselves; the
network can be set by serial or in Preferences > Wi-Fi ([wifi.md](wifi.md)),
which keeps it under the same NVS keys. The radio is off unless a probe, a session, the
Wi-Fi panel or a web fetch ([web.md](web.md)) has it on, and every path
turns it off again, a failed join included (the simulator exits 6 at QUIT
if the radio was left on). A session asked for while a web fetch runs
fails at once with `reason=radio_busy`.

| Command | Does | Logs |
|---|---|---|
| `wifi network <name>` | the network to join, 1 to 32 bytes, kept in NVS (`wifi-network`) | `ui: wifi network set=1 bytes=N` |
| `wifi password <password>` | its password, up to 64 bytes, kept in NVS (`wifi-password`); nothing after it for an open network | `ui: wifi password set=1` |
| `wifi clear` | both forgotten | `ui: wifi cleared` |
| `wifi status` | | `ui: wifi status network=set\|unset password=set\|unset radio=off` |
| `wifi probe` | battery read, radio on, join, signal, radio off, battery read | `ui: battery ... why=wifi_before`, `ui: heap when=wifi_before`, `ui: wifi probe ok= reason= radio_ms= joined_ms= address_ms= rssi= disconnect_reason=`, `ui: heap when=wifi_joined`, `ui: wifi off ms=`, `ui: battery ... why=wifi_after`, `ui: wifi probe done ok= total_ms= off_ms= battery_before= battery_after=` |

Neither the network's name nor its password is ever printed, logged or
echoed: the lines give only whether each is set and the name's length.
Any line starting `wifi` that is not one of these logs `ui: command wifi
refused reason=unknown` without the line, so a mistyped password command
does not print the password. The driver keeps no copy of its own
(`WiFi.persistent(false)`). The serial terminal does show what is typed
into it.

**The times.** `radio_ms` is the radio started in station mode;
`joined_ms` (associated with the access point) and `address_ms` (an IP
address from DHCP) count from then. `rssi` is in dBm once joined.
`disconnect_reason` is the driver's last disconnect reason (201: no access
point found; 2, 15 or 202: usually the password), 0 for none. `reason` is
`none`, `no_credentials`, `radio`, `timeout` (no address in 20 s) or
`refused` (turned away before joining, given 3 s for the driver's retry).

**A sync** (`sync <host:port>`) saves the memo being typed
(below), joins, connects to the desktop, runs the session, closes, and
turns the radio off, logging `join_ms`, `connect_ms`, `session_ms` and
`off_ms` on its `ui: sync` line. A join that fails ends it as
`reason=join`, a connection that does not open as `reason=connect`, both
at step 0 with nothing changed.

**Timeouts.** Join: 20 s to an address. Connect: 5 s. Each read in a
session: 10 s, the same as the desktop's. While pairing, the read that
waits for a person to type the code on the Mac: 130 s (the Mac gives them
120 s and says so), with Stop read throughout. A dropped connection or a
desktop that stops answering ends the session at the step it reached,
exactly as a session cut off there (the cut tests above): nothing is
acknowledged, so the device's mark does not move, and writes it already
applied go back to the desktop as the device's changes next time, where
they settle by content.

**On the main loop, not a task.** The radio and the session run on the
main loop, like Import's apply step and the bench: the screen waits
(seconds: a join is expected to take one to a few). A task would let the
screen answer meanwhile, but then a person could edit a memo while the
session writes the store, which only the main loop touches today; the
editor guard below would need locks. With serial commands only, nobody
is typing on the device while it syncs.

**The editor guard.** A memo open in the editor during a session must
neither overwrite what the desktop wrote nor lose what was typed.
`App::beforeSync` saves the memo being typed, as Done saves it, before the
session starts: what was typed becomes an ordinary device change, so the
model's rules apply (if the desktop changed it too, both are kept). An
emptied memo is left unsaved, since Done would delete it. `App::afterSync`
then shows what the store holds: the desktop's text if its write applied
(typing goes on from it), the list if the desktop deleted the memo and it
was not changed here. This is the simplest thing that holds because the
store's revisions already decide everything once the typing is in the
store; the editor only has to start from the store again. Tasks' editors
are not touched: sync does not change tasks.

**What it costs** (`./scripts/build.sh`, the organizer's build):

| | Before | With Wi-Fi | |
|---|---|---|---|
| Flash used of the 2 MB app slot | 1,043,719 B (49.8%) | 1,629,242 B (77.7%) | +585,523 B |
| `firmware.bin` | 1,083,520 B | 1,673,232 B | +589,712 B |
| Static RAM (`.data` and `.bss`) | 45,132 B | 68,564 B | +23,432 B |

It fits: the image leaves about 420 KB of the 2 MB slot free. What the radio takes from the
heap while it is on is not known until the device runs it: the
`ui: heap when=wifi_before` and `when=wifi_joined` lines will say.

**Pairing and sealed sessions** (sync version 3) added, against the build
before them (the same commit's main): `firmware.bin` 1,780,544 B to
1,803,312 B (+22,768 B; about 290 KB of the slot left), code +20,216 B,
static RAM +2,600 B. ESP-IDF's mbedTLS was linked already for Wi-Fi; the
new code is EC J-PAKE, GCM and HKDF from it, and the Noise and pairing
code here. Time on the device is not measured yet; the log says it
(`ui: sync pair ... ms=`, `ui: sync secure ... handshake_ms=`). Estimates:
a sealed session's handshake is two X25519 multiplications and a few
hashes (tens of ms with the S3's hardware bignum, against a join of
seconds); its frames are AES-256-GCM, AES in hardware and GHASH in
software (several MB/s, so neither memos nor a whole-device backup are
held back by it). Pairing, once, is about fifteen P-256 multiplications
on each side: on this computer both sides take 9 ms together; on the S3,
perhaps 0.3 to 1 s. Memory: a frame's buffer (16 KB at most, 4 KB as
sent) and mbedTLS's contexts, freed when the session ends.

### Trying it on the device

For the owner, with the device on USB and the Mac on the same Wi-Fi
network. The memos on the device are real: the procedure starts with a
copy of them.

1. **A copy of the memos first.** With the card in and the build that is
   on the device now, open Preferences > Storage and check the Snapshot
   row shows one taken today (a restart takes one when the store changed).
   Then take the card to the Mac and copy its whole `/pxos/` folder off it,
   and put the card back. The snapshot folders hold every memo as text.
2. **Build and flash** this branch's firmware as usual
   ([build.md](build.md), [x4-pro-bringup.md](x4-pro-bringup.md)). At
   boot the log shows the memos loaded (`ui: store load app=memos
   records=N`, the number you had).
3. **Open the serial monitor** at 115200 and type:

   ```
   wifi status
   ```

   `ui: wifi status network=unset password=unset radio=off`.
4. **Give it the network**, one line each (the terminal shows what you
   type; nothing the device prints contains either):

   ```
   wifi network <your network's name>
   wifi password <its password>
   wifi status
   ```

   `ui: wifi network set=1 bytes=N`, `ui: wifi password set=1`, then
   `network=set password=set radio=off`.
5. **Probe the join,** three times, a few seconds apart:

   ```
   wifi probe
   ```

   Note from each: `ui: wifi probe ok=1 ... radio_ms= joined_ms=
   address_ms= rssi=`, the two `ui: heap` lines' `free` and `min_free`,
   `ui: wifi off ms=`, and the battery before and after. Expect `ok=1`, an
   address within a few seconds, and the screen as it was (no redraw).
   `ok=0 reason=refused` usually means the password; `reason=timeout` with
   `disconnect_reason=201` that the network was not found (2.4 GHz only:
   the ESP32-S3 has no 5 GHz radio).
6. **Start the desktop on the Mac**, in the repo:

   ```sh
   cd desktop && cargo build --release
   ./target/release/pxos-desktop --data ~/pxos-desktop-test listen --port 7820 --all-interfaces
   ```

   It prints `listening port=7820`. macOS may ask whether to accept
   incoming connections: allow it while testing. The Mac's address on the
   network: `ipconfig getifaddr en0` (or System Settings > Wi-Fi >
   Details). (PxOS Sync does all of this by itself, and opens a window for
   the code: [sync-app.md](sync-app.md).)
7. **Pair, from the Sync app** (the serial `sync` command does not pair on
   the device, since only the screen shows the code): open Sync, press
   Sync. The device shows six digits; the desktop prints `pair requested
   ...`. Type the digits into the desktop's terminal and press Return:
   `pair ended paired=1 reason=paired`, then the first session, which
   brings every memo: on the device `ui: sync pair ok=1 ... ms=`,
   `ui: sync secure ok=1 ... handshake_ms=` and `ui: sync done step=5
   reason=none ... since=0 records=N ... join_ms= connect_ms= session_ms=
   off_ms= ms=`, N being every memo; on the Mac `session done ...
   received=N taken=N`. In another terminal, `./target/release/pxos-desktop
   --data ~/pxos-desktop-test list` shows every memo.
8. **Sync again, by serial,** with the Mac's address:

   ```
   sync <the Mac's address>:7820
   ```

   No pairing this time (no `ui: sync pair` line): `ui: sync secure ok=1`,
   then `records=0 deletions=0 writes=0`.
9. **A change each way.** In the Mac's other terminal,
   `./target/release/pxos-desktop --data ~/pxos-desktop-test add "From the Mac"`
   (the listener reads the folder again for each session), and on the
   device edit a memo on screen and press Done.
   `sync` again: `records=1 writes=1 applied=1`, the new memo in Memos on
   the device, the edit in the Mac's `list`.
10. **The editor guard.** Open a memo on the device, type a word without
    pressing Done, and type `sync ...` in the serial monitor. Expect
    `ui: sync guard memo=... saved=1` and the word on the Mac after. Then,
    with the same memo open and nothing typed, edit it on the Mac
    (`pxos-desktop ... edit <id> "Changed on the Mac"`, ids from `list`),
    sync, and the screen shows the Mac's text (`ui: sync guard ...
    reloaded=1`).
11. **Failures.** Stop the listener and `sync`: `ui: sync failed step=0
    reason=connect`, after about 5 s. `wifi password wrong-one`, then
    `wifi probe`: `ok=0`; set the right password again after.
12. **After.** Stop the listener. `wifi clear` if you do not want the
    network kept. The test folder `~/pxos-desktop-test` can be deleted.

What to bring back: the lines from steps 5, 7, 8 and 11, with pairing's
`ms=` and the handshake's `handshake_ms=` (without the network's name or
the Mac's address, if they are to be published), how
long the screen stayed still during a sync, and anything that did not
match. If the memos ever look wrong, the copy from step 1 has them.

## Testing: the shared suite

`sync-tests/sessions/*.txt` are session scripts, run by
`sync-tests/run_sessions.py` (its header lists the steps): changes on
either side, `sync` with or without a cut, and expectations on what each
side holds. Each device step is one run of the simulator over the same
flash folder; each desktop step one run of `pxos-desktop`. They cover new,
edit and delete each way, an edit on both sides, a deletion against an
edit both ways, a sync with nothing to do and a second right after one,
a session cut off after each step by either side and then retried, a
device whose flash was erased and got a new store id, category names
added, renamed and deleted on each side and against each other
(`categories.txt`, `category-deleted-against-filed.txt`, and a new name
and a rename in every cut-off script), and a deletion held through
compaction until the desktop has had it (`held-through-compaction.txt`;
with the hold or the seq mark taken out, it fails), and memos kept twice
as pairs: kept one way, the other, both, and ending by themselves
(`kept-twice-pairs.txt`), and the backup: sent at the first sync, one
line when nothing changed, sent again after a change on either side
(`backup-sent-and-unchanged.txt`), cut off by either side with the
previous one kept (`backup-cut-off.txt`), and kept apart per store
(`store-id-changed.txt`); and a restore: offered, cut off mid-transfer,
refused with the battery low, applied, and carried to the Mac after
(`restore-from-the-mac.txt`), and onto an erased device with the settings
(`restore-onto-an-erased-device.txt`), and the Mac's own calendars: none,
two kept in flash, the same again in one line, one changed (only it sent),
then none (`outside-calendars.txt`, the placeholder files in
`sync-tests/outside/`). `desktop/pxos-desktop-sync/tests/whole_device_backups.rs`
refuses damaged backups (a body against its hash, a wrong state, a file
not named, another store's manifest) and keeps nothing of them, and
`backups.rs`'s unit tests the retention rule and the folder names. Two processes on one folder are tested in
`desktop/pxos-desktop/tests/two_processes.rs`: three processes adding at
once lose nothing (without the lock they do), an edit from another
process waits for a session and lands after it, and the generation moves.
`desktop/pxos-desktop-c/check/check.sh` calls the C interface from C (the
listener turning away a device that is not paired, and a pairing request
cancelled from C, with a device played by the C program) and from Swift
(through an XCFramework, as the Mac programs will).

**Pairing and sealed sessions.** Every script pairs at its first sync: the
runner gives the simulator and the desktop the same code (`PAIR_CODE`),
keeps the simulator's NVS beside its flash, and so runs the device's Noise
and J-PAKE, built on this computer from the same source as the firmware,
live against the desktop's (snow, and mbedTLS through Rust) in every
session. `pairing.txt`: pairing, then sessions on the pairing kept.
`pairing-wrong-code.txt`: another code, nothing kept or synced, then a
pairing. `pairing-forgotten.txt`: forgotten on the desktop (turned away,
nothing synced, paired again) and on the device (paired again).
`sealed-tampered-and-replayed.txt`: a proxy in the runner flips a bit in
the device's first sealed frame (the desktop refuses it, nothing changes),
and replays a whole recorded session to the desktop (refused at its first
frame). The Rust tests (`pairing_and_sealed_sessions.rs`) run the
listener over TCP with the library's own device halves: pairing and the
pairing file's permissions, a wrong code and the pause after it, a request
while one waits, cancel, a tampered frame, a replay, another key, another
version, forgetting, and `noise-session.txt`, the shared format file snow
writes. The device's host test (`test_sync_secure`) sends that file's bytes
exactly, refuses tampered, repeated, cut and oversized frames, reads the
Mac's error lines, and pairs over a socket pair with a Mac played by
mbedTLS's J-PAKE server: the same code, another code, and a Mac whose
confirmation is wrong. The sync version
check is in both sides' unit tests (`test_versions` in test_sync,
`another_sync_version_stops_the_session` in the Rust tests): the suite
runs one version of each.

## Limits

- Paired, sealed memo sync has run on the device both ways (2026-12-05);
  the backup has not. Nor have the Mac's own calendars (step 8): their
  time and memory on the device, and a calendar of thousands of events, are
  unmeasured; the host tests and the simulator run the same code. The session blocks the main loop while it runs: the
  screen waits.
- **Categories** sync for Memos only; Tasks are not synced. The desktop's
  names carry the device's numbers for one device store; a second device
  would have numbers of its own, and the desktop keeps only one number per
  name (a second device's sync would treat the first's numbers as names
  it has not had, and add them there by name). A rename on both sides
  loses the desktop's name, which the session line counts.
- **Store id changed:** the desktop treats the erased device as a new
  store: it takes everything the device holds and writes back everything
  it has. Placeholder memos the new store seeds come over as new memos,
  unless their ids and content match what the desktop has (the simulator's
  do, as its ids count from 1).
- A desktop that has synced once holds deletions on the device until it
  syncs again; one that never comes back holds them for good. Forget This
  Mac forgets the pairing, not the desktop's mark.
- The desktop reads records as UTF-8 text: a record from the device that
  is not fails the session.
- No timing on the device has been measured, pairing's, the handshake's
  and a backup's included.
- A backup whose save fails on the Mac (a full disk) keeps nothing, and
  the next sync sends it again. A restore has not run on the device: its
  time, and its memory for a large store (every file is held at once while
  it is checked, in PSRAM), are unmeasured.
- **What someone on the network can and cannot do now.** They can see
  that a device and a Mac sync, when, and roughly how much; the cleartext
  hello (the device's store id, its firmware build, the pairing's id) and
  the Mac's DNS-SD name. They can stop a sync (drop or corrupt the
  traffic), make PxOS Sync's pairing window open (any host can ask to
  pair; it is refused for 10 s after one fails, and while one waits), and
  guess a pairing code once per pairing a person starts (one in a
  million). They cannot read or change memos in a session, replay a
  session or any part of one, sync with a Mac as a device it is not paired
  with, pose as the paired Mac to the device, or test codes offline from a
  recorded pairing. A person typing the code into the wrong prompt (one an
  attacker raised at the same moment) still gives nothing away: the
  attacker would have to have guessed the code.
- **Someone holding the device** can read the pairing key from NVS over
  USB (NVS and flash are not encrypted in this build), and with it sync
  with the Mac as the device, until the Mac forgets it. They can read the
  memos on its card already. A key taken this way does not open sessions
  recorded before (forward secrecy).
- **Someone who can read the Mac's data folder** can read the pairing key
  as well as the memos beside it.
