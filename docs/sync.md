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
button and finds PxOS Sync on the network by itself (DNS-SD). There is no
pairing and no signing or encryption. Tasks are not synced.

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
| What the store gives it: changes after a sequence number, writes at a revision, deletions held, the seq mark | `src/store/collection.h` (`changedAfter`, `applySyncWrite`, `applySyncDelete`, `holdDeletionsAfter`) |
| The link: Wi-Fi and TCP on the device, a TCP socket and a model radio in the simulator | `src/net/wifi.h`, `src/net/wifi_esp32.cpp`, `sim/sync_link.cpp`, `sim/wifi_model.cpp` |
| The editor guard: the open memo saved before a session, reloaded after | `src/ui/app.h` (`App::beforeSync`, `afterSync`) |
| The serial commands that run a session and change memos | `src/main.cpp` (`syncCommand`, `memoCommand`) |
| The desktop: records, its store, the reconciler, the protocol | `desktop/pxos-desktop-sync/src/` |
| The desktop's command-line program | `desktop/pxos-desktop/src/main.rs` |
| The folder shared by two processes; listening with progress | `desktop/pxos-desktop-sync/src/shared_store.rs`, `listener.rs` |
| The C interface for front ends, and its C and Swift checks | `desktop/pxos-desktop-c/` (header in `include/`), `desktop/swift-check/` |
| Shared format files and session scripts | `sync-tests/` |
| Tests | `test/host/test_sync.cpp`, `desktop/pxos-desktop-sync/tests/`, `scripts/sync_test.sh` |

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

Every message is lines of space-separated words ending in LF: a verb, then
`key=value` words in any order. A line is at most 200 bytes. A record is a
line `record bytes=<n>` (from the device) or `write bytes=<n>` (from the
desktop), then exactly n bytes of card text, then a LF. Numbers are
decimal, ids 8 hex digits. Either side may send `error reason=<word>` in
place of a message and close. Records are at most 64 KB.

1. **Which store, and which version.** The device sends

   ```
   pxos-sync 2 hello store=5eed0001 app=memos firmware=b58_0dde9f2
   ```

   `2` is the sync version ([Versions](#versions)), `store` the device's
   store id (`/store/store.txt`,
   [storage.md](storage.md#whose-card-it-is-storetxt)), `firmware` its
   build with spaces as `_`, for display only. The desktop keeps what the
   hello said (`device-<store>.txt`), even when it goes no further. If the
   versions match it answers with its own id, how far it has caught up
   with that store (0 when it has no agreed state for it), and its
   library's version, for display only:

   ```
   pxos-sync 2 desktop=0d0d0d0d since=4 library=0.2.0
   ```

   If they do not, it answers `error reason=version sync=2` (its own
   version) and closes; the device, given a version that is not its own in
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

`sync-tests/formats/session-device.txt` and `session-desktop.txt` are one
whole session's bytes, each side's. The firmware's host test runs the
device against the desktop's file and must send the device's file byte for
byte; the desktop's Rust test does the reverse.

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

## Versions

**The sync version** is one number, what the two sides must share to sync:
2 since memos carry their category by name and the names sync, 1 for the
first probe. Each side says it first in every session (the device in its
hello, the desktop in its answer, or in its `error reason=version`), and a
session between two versions stops there, before step 2: nothing is sent,
applied, saved or acknowledged on either side. The side with the smaller
number needs updating. Both sides log it: the device's `ui: sync failed
step=1 reason=version ... desktop_sync=<n> sync=2`, the desktop's "the
device's sync version is 1, this desktop's 2: the device needs updating".

**With a build from before versions were checked** (sync version 1):

- A version-1 device meeting a version-2 desktop: the desktop answers
  `error reason=version sync=2`; the old device reads any `error` line as
  the end of the session (`ui: sync failed step=1 reason=error`). The
  desktop keeps the hello as version 1.
- A version-2 device meeting a version-1 desktop: the old desktop does not
  take the hello (its version is not 1) and closes without a word; the
  device logs `reason=closed` at step 1. That is the one case where the
  newer side cannot say which is newer: a close at step 1 from a desktop
  is what a version-1 desktop does.

Either way nothing changes before the session stops. A version-2 desktop
also refuses a format-1 folder (above), so an old desktop's files are
never read as new ones.

**One device.** A listener with the library's `one_device` option (PxOS Sync's) accepts
the first device store it meets and records it (`accepted-device.txt`). Any other is
answered `error reason=other_device` right after its hello, before anything is sent,
applied or saved on either side; the device ends with `reason=other_device`. Forgetting the
device (`pxos_forget_device`) lets the next one in. This is not authentication: the store
id crosses the network in the clear ([mac-programs.md](mac-programs.md#decisions)).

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
| `accepted-device.txt` | `pxos accepted device`, `store: <id>`: the one device store a one-device listener (PxOS Sync) accepts; absent before it met one, or after Forget |
| `pairs.txt` | `pxos desktop pairs`, then `<device memo id> <desktop memo id>` per memo kept twice and not yet resolved |
| `lock` | empty: the lock two processes take ([Two processes](#two-processes-one-folder)) |
| `generation.txt` | a number, the next at every save by either process |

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
by hand, not generated: about thirty functions of strings and numbers, no
dependency and no build-time tool, callable from any language with a C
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
| What the device last said: sync version, firmware, when it last synced, changes waiting for it | `pxos_status_json` |
| The other process changed the store | `pxos_generation`, `pxos_wait_for_change` |
| Listen for one session or until stopped, with progress | `pxos_listener_open`, `pxos_listener_port`, `pxos_listener_run` (events as JSON to a callback), `pxos_listener_stop` (any thread), `pxos_listener_free` |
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

By hand, in two terminals:

```sh
desktop/target/debug/pxos-desktop --data /tmp/desk listen --port 7820
.pio/sim/x4sim --flash-dir /tmp/flash --script '0:WAIT:^ui: shown;100:SERIAL:sync 127.0.0.1:7820;0:WAIT:^ui: sync;0:QUIT'
desktop/target/debug/pxos-desktop --data /tmp/desk list
```

The desktop's commands: `list` (each memo's id, `category="..."` and
`text="..."`), `add TEXT`, `edit ID TEXT`, `delete ID`, `file ID
CATEGORY` (or `Unfiled`), `categories`, `category add NAME`, `category
rename OLD NEW`, `category delete NAME` (its memos go to Unfiled, as on
the device), `pairs`, `pair keep ID`, `pair keep-both ID`, `generation`, and `status`
(the agreed state and changes waiting per store, what each device last
said in its hello and when it last synced, and the library's and sync
versions). Every command goes through the folder's lock, so it is safe
beside a listener on the same folder.

The firmware's serial commands, for scripts (the simulator's `SERIAL:`
step):

| Command | Does | Logs |
|---|---|---|
| `sync <host:port> [cut=N]` | radio on and joined, one session, radio off; `cut` stops the device after step N | `ui: wifi join ...`, `ui: wifi off ...`, then `ui: sync done ...` or `ui: sync failed step=N reason=...`, with `since top through records deletions writes applied refused category_writes category_applied desktop_sync sync join_ms connect_ms session_ms off_ms ms` |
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
which keeps it under the same NVS keys. The radio is off unless a probe, a session or the
Wi-Fi panel has it on, and every path turns it off again, a failed join
included (the simulator exits 6 at QUIT if the radio was left on).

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
session: 10 s, the same as the desktop's. A dropped connection or a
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
   Details).
7. **Sync,** with that address:

   ```
   sync <the Mac's address>:7820
   ```

   On the device: `ui: wifi join ok=1 ...`, `ui: wifi off ms=`, and
   `ui: sync done step=5 reason=none ... since=0 records=N ... join_ms=
   connect_ms= session_ms= off_ms= ms=`, N being every memo. On the Mac:
   `session done ... received=N taken=N`. In another terminal,
   `./target/release/pxos-desktop --data ~/pxos-desktop-test list` shows
   every memo.
8. **Sync again** right away: `records=0 deletions=0 writes=0`.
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

What to bring back: the lines from steps 5, 7 and 11 (without the
network's name or the Mac's address, if they are to be published), how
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
(`kept-twice-pairs.txt`). Two processes on one folder are tested in
`desktop/pxos-desktop/tests/two_processes.rs`: three processes adding at
once lose nothing (without the lock they do), an edit from another
process waits for a session and lands after it, and the generation moves.
`desktop/pxos-desktop-c/check/check.sh` calls the C interface from C (a
whole session through the listener, with a device played by the C
program) and from Swift (through an XCFramework, as the Mac programs
will). The sync version
check is in both sides' unit tests (`test_versions` in test_sync,
`another_sync_version_stops_the_session` in the Rust tests): the suite
runs one version of each.

## Limits

- Nothing has run on the device. The session blocks the main loop while
  it runs: the screen waits.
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
  syncs again; one that never comes back holds them for good. Forgetting a
  desktop is not built.
- The desktop reads records as UTF-8 text: a record from the device that
  is not fails the session.
- No timing on the device has been measured.
- A session is not authenticated or encrypted: anyone on the network who
  can reach the desktop's port can sync with it, and see the memos go by.
  Run the listener with `--all-interfaces` only while trying it, on a
  network you trust, and stop it after.
