/*
 * pxos_desktop.h: a C interface to the PxOS desktop library
 * (desktop/pxos-desktop-sync), for front ends in other languages. Written
 * by hand, and kept in step with src/lib.rs in the same crate. Plain C:
 * nothing in it is Mac-only.
 *
 * Conventions:
 *   - Text in and out is UTF-8, NUL-terminated.
 *   - A function returning char* gives JSON the caller owns: free it with
 *     pxos_string_free. NULL means it failed: pxos_last_error says why.
 *   - A function returning int gives one of the PXOS_ codes below.
 *   - Ids are memo ids as 8 lowercase hex digits, "0000000a".
 *   - Every change goes through the shared folder's lock, so two processes
 *     (PxOS Sync and PxOS Desktop) may use one folder at once. A change
 *     waits for a sync session in progress, up to the store's wait
 *     (pxos_store_set_wait, 2000 ms by default), then gives PXOS_BUSY.
 *   - A store handle may be used from one thread at a time. A listener's
 *     pxos_listener_stop may be called from any thread.
 */
#ifndef PXOS_DESKTOP_H
#define PXOS_DESKTOP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
  PXOS_OK = 0,
  PXOS_NOT_FOUND = 1, /* no such memo, category or pair */
  PXOS_REFUSED = 2,   /* a name not valid, taken, or past 15 */
  PXOS_BUSY = 3,      /* a sync session held the folder past the wait */
  PXOS_ERROR = -1     /* anything else: pxos_last_error */
};

/* Why the last call on this thread failed. Valid until the next call. */
const char* pxos_last_error(void);
void pxos_string_free(char* s);

/* This library's version ("0.3.0") and the sync version it speaks. */
const char* pxos_library_version(void);
uint32_t pxos_sync_version(void);

/* --- The store: a folder of plain text --- */

typedef struct PxosStore PxosStore;

/* Opens the folder, making it on first use. NULL when it cannot, such as a
 * folder of another format: pxos_last_error says which is newer. */
PxosStore* pxos_store_open(const char* dir);
void pxos_store_close(PxosStore* store);
/* How long a change waits for a sync session before PXOS_BUSY. */
void pxos_store_set_wait(PxosStore* store, uint32_t ms);

/* Every memo, in list order:
 *   [{"id":"0000000a","rev":3,"category":"Work","text":"..."}, ...]
 * "category" is "" for Unfiled. */
char* pxos_memos_json(PxosStore* store);
/* A new memo; its id goes in out_id (9 bytes). */
int pxos_memo_add(PxosStore* store, const char* text, char out_id[9]);
int pxos_memo_edit(PxosStore* store, const char* id, const char* text);
int pxos_memo_delete(PxosStore* store, const char* id);
/* Files a memo under a category's name, or Unfiled for "" or "Unfiled". */
int pxos_memo_file(PxosStore* store, const char* id, const char* category);

/* The category names, A to Z:
 *   [{"name":"Work","on_device":true}, ...]
 * "on_device" is false for a name the device has not had yet. */
char* pxos_categories_json(PxosStore* store);
int pxos_category_add(PxosStore* store, const char* name);
/* Renames, carrying its memos. A change of case alone is a rename. */
int pxos_category_rename(PxosStore* store, const char* old_name, const char* new_name);
/* Moves every memo of `from` into `into` and deletes `from`, as the
 * device's Rename onto a name that exists does. */
int pxos_category_merge(PxosStore* store, const char* from, const char* into);
/* Deletes, moving its memos to Unfiled first, as the device does. */
int pxos_category_delete(PxosStore* store, const char* name);

/* Memos kept twice (both sides changed one in a sync), not yet resolved:
 *   [{"device":"0000000a","desktop":"1b2c3d4e"}, ...]
 * "device" holds the device's version, "desktop" the desktop's. */
char* pxos_pairs_json(PxosStore* store);
/* Keeps memo `id`, deleting the other of its pair; the next sync deletes
 * it on the device too. */
int pxos_pair_keep(PxosStore* store, const char* id);
/* Keeps both memos of the pair `id` is in: the pair is forgotten. */
int pxos_pair_keep_both(PxosStore* store, const char* id);

/* The desktop and what each device last said:
 *   {"desktop":"0d0d0d0d","paired":{"store":"5eed0001","since":1764590000},
 *    "library":"0.3.0","sync":3,"generation":12,
 *    "memos":10,"pairs":0,
 *    "devices":[{"store":"5eed0001","sync":2,"firmware":"b58_0dde9f2",
 *                "last_sync":1764590000,"since":22,"pending":1}]}
 * "last_sync" is seconds since 1970 by this computer's clock, or null;
 * "pending" counts changes waiting for that device's next sync; "sync" is
 * the version the device said, which may differ from this library's;
 * "paired" is the device this desktop is paired with (its store when it
 * paired, and when, by this computer's clock), or null. */
char* pxos_status_json(PxosStore* store);

/* Every backup of the whole device this desktop keeps (docs/sync.md, "The
 * backup"), newest first, as JSON:
 *   [{"store":"5eed0001","folder":"2026-12-05-183000Z","received":1796495400,
 *     "taken":"2026-12-05T10:30:00","state":"299b8b23c525fc19",
 *     "apps":[{"name":"memos","records":11},{"name":"tasks","records":3}],
 *     "settings":true,"categories":true,"bytes":4096,"path":"/…/backups/5eed0001/2026-12-05-183000Z"}]
 * "received" is seconds since 1970 by this computer's clock; "taken" the
 * device's clock as it wrote it, or "" when it had no good time. A new
 * backup moves the generation, as any save does. */
char* pxos_backups_json(PxosStore* store);

/* Chooses a backup (its "store" and "folder" in pxos_backups_json) to
 * restore onto the paired device: its next sync asks the person there, and
 * the sync after a yes restores it. PXOS_NOT_FOUND when there is no such
 * backup. One at a time: a new choice replaces the last. pxos_status_json's
 * "restore" says which waits ({"store","folder","state","asked"} or null);
 * it goes once the device has applied it. */
int pxos_restore_request(PxosStore* store, const char* backup_store, const char* folder);
/* Cancels the restore chosen, if one waits. */
int pxos_restore_cancel(PxosStore* store);

/* Moves on every save, by either process. Read it cheaply and reload when
 * it moved, or wait for it to move (at most timeout_ms). */
uint64_t pxos_generation(PxosStore* store);

/* Forgets the paired device ("paired" in pxos_status_json): it syncs again
 * only after pairing again, with a new code. */
int pxos_forget_device(PxosStore* store);
uint64_t pxos_wait_for_change(PxosStore* store, uint64_t seen, uint32_t timeout_ms);

/* --- Outside calendars: the Mac's own, shown read-only on the device --- */

/* The front end reads the calendars the person chose (EventKit on the Mac)
 * and gives them here one at a time, then keeps them with
 * pxos_outside_save; each sync sends the device what changed (docs/sync.md,
 * "Outside calendars"). Nothing here logs a name, a title or a place. */
typedef struct PxosOutside PxosOutside;
PxosOutside* pxos_outside_new(void);
/* A calendar: `key` stays the same from one read to the next (EventKit's
 * calendarIdentifier); `name` is shown on the device. Its events follow.
 * PXOS_REFUSED past 32 calendars, or a key given twice. */
int pxos_outside_add_calendar(PxosOutside* outside, const char* key, const char* name);
/* An occurrence in the last calendar added. `key` stays the same from one
 * read to the next (the event's identifier and the occurrence's start).
 * `start` and `end` are the Mac's wall clock as Datebook writes them,
 * "2026-12-08 09:30"; or, for one all day, both a day alone, "2026-12-08",
 * the end its last day. `location` may be "". PXOS_REFUSED for times not in
 * that form or an end before the start. A title or place is cut to one line
 * of 200 bytes; past 4,000 events or 1 MB the farthest are left out. */
int pxos_outside_add_event(PxosOutside* outside, const char* key, const char* start, const char* end,
                           const char* title, const char* location);
/* Keeps them, and frees `outside` whatever happens. No calendar clears them
 * (from the device too, at its next sync). The generation moves only when
 * something changed. PXOS_BUSY while a session holds the folder. */
int pxos_outside_save(PxosStore* store, PxosOutside* outside);
/* Frees one not saved. */
void pxos_outside_free(PxosOutside* outside);
/* What is kept: {"state": "<16 hex>", "events": n, "trimmed": n,
 * "calendars": [{"id": "<8 hex>", "name": "...", "events": n}]}. */
char* pxos_outside_json(PxosStore* store);

/* --- Listening for a device --- */

typedef struct PxosListener PxosListener;

/* Listens on `port` (0: any free one), on this computer only unless
 * all_interfaces is nonzero. Only the paired device syncs, inside a sealed
 * session (docs/sync.md, "Pairing and sealed sessions"). NULL when it
 * cannot. */
PxosListener* pxos_listener_open(const char* dir, uint16_t port, int all_interfaces);
uint16_t pxos_listener_port(PxosListener* listener);
/* After {"event":"pair_requested"}: the six digits a person typed from the
 * device's screen (spaces ignored), or cancel. Any thread. PXOS_ERROR when
 * no device is waiting or the code is not six digits. A request waits 120 s
 * for one or the other. */
int pxos_listener_pair_code(PxosListener* listener, const char* code);
void pxos_listener_pair_cancel(PxosListener* listener);

/* Called on the listening thread with one event as JSON, owned by the
 * library (copy it to keep it):
 *   {"event":"listening","port":7820}
 *   {"event":"connected"}
 *   {"event":"pair_requested","store":"5eed0001","firmware":"b80","replaces":false}
 *   {"event":"pair_ended","paired":true,"reason":"paired"}
 *       (or false: "code", "cancelled", "timeout", "device_closed", "stopped", "error")
 *   {"event":"refused","store":"0a0a0a0a","reason":"not_paired"}   (or "busy")
 *   {"event":"hello","store":"5eed0001","sync":3,"firmware":"b58_0dde9f2"}
 *   {"event":"received","changes":3,"categories":2}
 *   {"event":"writes_sent","writes":4}
 *   {"event":"results","applied":4,"refused":0}
 *   {"event":"saved"}
 *   {"event":"acknowledged"}
 *   {"event":"done","store":"5eed0001","received":3,"writes":4,"applied":4,
 *    "refused":0,"conflicts":0,"cut":false}
 *   {"event":"failed","reason":"..."} */
typedef void (*PxosEventFn)(void* context, const char* event_json);

/* Serves connections, one at a time, until max_sessions have ended (0: no
 * limit; a pairing and the session after it on one connection count as
 * one) or pxos_listener_stop. Blocks: call it on a thread of its own. */
int pxos_listener_run(PxosListener* listener, uint32_t max_sessions, PxosEventFn on_event, void* context);
/* Ends pxos_listener_run after the session in hand. Any thread. */
void pxos_listener_stop(PxosListener* listener);
/* After pxos_listener_run has returned. */
void pxos_listener_free(PxosListener* listener);

#ifdef __cplusplus
}
#endif

#endif /* PXOS_DESKTOP_H */
