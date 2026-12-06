//! The C interface to the PxOS desktop library: include/pxos_desktop.h
//! says it for callers. Written by hand, not generated: a few dozen
//! functions of strings, numbers and JSON, which any language with a C
//! foreign function interface can call (Swift through a module map), with
//! no dependency and no build-time tool. Lists come back as JSON, which
//! Swift's Codable reads in a line, rather than as C structs whose memory
//! each language would have to manage.

use std::cell::RefCell;
use std::ffi::{c_char, c_int, c_void, CStr, CString};
use std::path::Path;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Arc;
use std::time::Duration;

use pxos_desktop_sync::desktop_store::DesktopStore;
use pxos_desktop_sync::listener::{Event, Listener, PairingDesk};
use pxos_desktop_sync::protocol::{Progress, LIBRARY_VERSION, SYNC_VERSION};
use pxos_desktop_sync::record::{format_id, parse_id};
use pxos_desktop_sync::shared_store::SharedStore;

mod json;
use json::Obj;

pub const PXOS_OK: c_int = 0;
pub const PXOS_NOT_FOUND: c_int = 1;
pub const PXOS_REFUSED: c_int = 2;
pub const PXOS_BUSY: c_int = 3;
pub const PXOS_ERROR: c_int = -1;

thread_local! {
    static LAST_ERROR: RefCell<CString> = RefCell::new(CString::default());
}

fn set_error(msg: impl Into<String>) {
    let msg = msg.into().replace('\0', " ");
    LAST_ERROR.with(|e| *e.borrow_mut() = CString::new(msg).unwrap_or_default());
}

fn io_code(e: &std::io::Error) -> c_int {
    set_error(e.to_string());
    if e.kind() == std::io::ErrorKind::WouldBlock {
        PXOS_BUSY
    } else {
        PXOS_ERROR
    }
}

/// A string from C, or None (with the error set).
fn text(p: *const c_char) -> Option<String> {
    if p.is_null() {
        set_error("a null string");
        return None;
    }
    match unsafe { CStr::from_ptr(p) }.to_str() {
        Ok(s) => Some(s.to_string()),
        Err(_) => {
            set_error("a string that is not UTF-8");
            None
        }
    }
}

fn owned(s: String) -> *mut c_char {
    CString::new(s.replace('\0', " ")).map(CString::into_raw).unwrap_or(std::ptr::null_mut())
}

#[no_mangle]
pub extern "C" fn pxos_last_error() -> *const c_char {
    LAST_ERROR.with(|e| e.borrow().as_ptr())
}

/// # Safety
/// `s` must come from this library, freed once.
#[no_mangle]
pub unsafe extern "C" fn pxos_string_free(s: *mut c_char) {
    if !s.is_null() {
        drop(CString::from_raw(s));
    }
}

static VERSION: &str = concat!(env!("CARGO_PKG_VERSION"), "\0");

#[no_mangle]
pub extern "C" fn pxos_library_version() -> *const c_char {
    VERSION.as_ptr().cast()
}

#[no_mangle]
pub extern "C" fn pxos_sync_version() -> u32 {
    SYNC_VERSION
}

// --- The store -----------------------------------------------------------------

pub struct PxosStore {
    shared: SharedStore,
    wait: Duration,
}

fn store<'a>(p: *mut PxosStore) -> Option<&'a mut PxosStore> {
    if p.is_null() {
        set_error("a null store");
    }
    unsafe { p.as_mut() }
}

#[no_mangle]
pub extern "C" fn pxos_store_open(dir: *const c_char) -> *mut PxosStore {
    let Some(dir) = text(dir) else { return std::ptr::null_mut() };
    match SharedStore::open(Path::new(&dir)) {
        Ok(shared) => Box::into_raw(Box::new(PxosStore { shared, wait: Duration::from_millis(2000) })),
        Err(e) => {
            set_error(e.to_string());
            std::ptr::null_mut()
        }
    }
}

/// # Safety
/// `s` must come from pxos_store_open, closed once.
#[no_mangle]
pub unsafe extern "C" fn pxos_store_close(s: *mut PxosStore) {
    if !s.is_null() {
        drop(Box::from_raw(s));
    }
}

#[no_mangle]
pub extern "C" fn pxos_store_set_wait(s: *mut PxosStore, ms: u32) {
    if let Some(s) = store(s) {
        s.wait = Duration::from_millis(ms as u64);
    }
}

/// Reads the folder, then `f` makes JSON of it.
fn read_json(s: *mut PxosStore, f: impl FnOnce(&DesktopStore, &SharedStore) -> String) -> *mut c_char {
    let Some(s) = store(s) else { return std::ptr::null_mut() };
    match s.shared.read() {
        Ok(d) => owned(f(&d, &s.shared)),
        Err(e) => {
            set_error(e.to_string());
            std::ptr::null_mut()
        }
    }
}

/// A change under the folder's lock; `f` gives a PXOS_ code.
fn change(s: *mut PxosStore, f: impl FnOnce(&mut DesktopStore) -> c_int) -> c_int {
    let Some(s) = store(s) else { return PXOS_ERROR };
    match s.shared.update_within(s.wait, f) {
        Ok(code) => code,
        Err(e) => io_code(&e),
    }
}

fn found(ok: bool, what: &str) -> c_int {
    if ok {
        PXOS_OK
    } else {
        set_error(format!("{what}: not found"));
        PXOS_NOT_FOUND
    }
}

fn refused(ok: bool, what: &str) -> c_int {
    if ok {
        PXOS_OK
    } else {
        set_error(format!("{what}: refused (not a valid name, taken, past 15, or not found)"));
        PXOS_REFUSED
    }
}

fn id_of(p: *const c_char) -> Option<u32> {
    let s = text(p)?;
    let id = parse_id(&s);
    if id.is_none() {
        set_error(format!("{s} is not a memo id"));
    }
    id
}

#[no_mangle]
pub extern "C" fn pxos_memos_json(s: *mut PxosStore) -> *mut c_char {
    read_json(s, |d, _| {
        let items: Vec<String> = d
            .records
            .iter()
            .map(|r| {
                Obj::new()
                    .str("id", &format_id(r.id))
                    .num("rev", r.rev as u64)
                    .str("category", r.category())
                    .str("text", &r.body)
                    .done()
            })
            .collect();
        format!("[{}]", items.join(","))
    })
}

/// # Safety
/// `out_id` must hold 9 bytes.
#[no_mangle]
pub unsafe extern "C" fn pxos_memo_add(s: *mut PxosStore, body: *const c_char, out_id: *mut c_char) -> c_int {
    let Some(body) = text(body) else { return PXOS_ERROR };
    let mut id = 0;
    let code = change(s, |d| {
        id = d.add(&body);
        PXOS_OK
    });
    if code == PXOS_OK && !out_id.is_null() {
        let t = format_id(id);
        std::ptr::copy_nonoverlapping(t.as_ptr(), out_id.cast::<u8>(), 8);
        *out_id.add(8) = 0;
    }
    code
}

#[no_mangle]
pub extern "C" fn pxos_memo_edit(s: *mut PxosStore, id: *const c_char, body: *const c_char) -> c_int {
    let (Some(id), Some(body)) = (id_of(id), text(body)) else { return PXOS_ERROR };
    change(s, |d| found(d.edit(id, &body), "memo"))
}

#[no_mangle]
pub extern "C" fn pxos_memo_delete(s: *mut PxosStore, id: *const c_char) -> c_int {
    let Some(id) = id_of(id) else { return PXOS_ERROR };
    change(s, |d| found(d.delete(id), "memo"))
}

#[no_mangle]
pub extern "C" fn pxos_memo_file(s: *mut PxosStore, id: *const c_char, category: *const c_char) -> c_int {
    let (Some(id), Some(cat)) = (id_of(id), text(category)) else { return PXOS_ERROR };
    change(s, |d| found(d.file(id, &cat), "memo or category"))
}

#[no_mangle]
pub extern "C" fn pxos_categories_json(s: *mut PxosStore) -> *mut c_char {
    read_json(s, |d, _| {
        let items: Vec<String> = d
            .categories
            .iter()
            .map(|c| Obj::new().str("name", &c.name).bool("on_device", c.number != 0).done())
            .collect();
        format!("[{}]", items.join(","))
    })
}

#[no_mangle]
pub extern "C" fn pxos_category_add(s: *mut PxosStore, name: *const c_char) -> c_int {
    let Some(name) = text(name) else { return PXOS_ERROR };
    change(s, |d| refused(d.add_category(&name), "category add"))
}

#[no_mangle]
pub extern "C" fn pxos_category_rename(s: *mut PxosStore, old: *const c_char, new: *const c_char) -> c_int {
    let (Some(old), Some(new)) = (text(old), text(new)) else { return PXOS_ERROR };
    change(s, |d| refused(d.rename_category(&old, &new), "category rename"))
}

#[no_mangle]
pub extern "C" fn pxos_category_merge(s: *mut PxosStore, from: *const c_char, into: *const c_char) -> c_int {
    let (Some(from), Some(into)) = (text(from), text(into)) else { return PXOS_ERROR };
    change(s, |d| found(d.merge_category(&from, &into), "category"))
}

#[no_mangle]
pub extern "C" fn pxos_category_delete(s: *mut PxosStore, name: *const c_char) -> c_int {
    let Some(name) = text(name) else { return PXOS_ERROR };
    change(s, |d| found(d.delete_category(&name), "category"))
}

#[no_mangle]
pub extern "C" fn pxos_pairs_json(s: *mut PxosStore) -> *mut c_char {
    read_json(s, |d, _| {
        let items: Vec<String> = d
            .pairs
            .iter()
            .map(|p| Obj::new().str("device", &format_id(p.device)).str("desktop", &format_id(p.desktop)).done())
            .collect();
        format!("[{}]", items.join(","))
    })
}

#[no_mangle]
pub extern "C" fn pxos_pair_keep(s: *mut PxosStore, id: *const c_char) -> c_int {
    let Some(id) = id_of(id) else { return PXOS_ERROR };
    change(s, |d| found(d.keep_one(id), "pair"))
}

#[no_mangle]
pub extern "C" fn pxos_pair_keep_both(s: *mut PxosStore, id: *const c_char) -> c_int {
    let Some(id) = id_of(id) else { return PXOS_ERROR };
    change(s, |d| found(d.keep_both(id), "pair"))
}

#[no_mangle]
pub extern "C" fn pxos_status_json(s: *mut PxosStore) -> *mut c_char {
    read_json(s, |d, shared| {
        let mut stores: Vec<u32> = d.devices.keys().chain(d.agreements.keys()).copied().collect();
        stores.sort();
        stores.dedup();
        let devices: Vec<String> = stores
            .iter()
            .map(|id| {
                let info = d.devices.get(id).cloned().unwrap_or_default();
                let mut o = Obj::new()
                    .str("store", &format_id(*id))
                    .num("sync", info.sync_version as u64)
                    .str("firmware", &info.firmware);
                o = match info.last_sync {
                    Some(t) => o.num("last_sync", t),
                    None => o.raw("last_sync", "null"),
                };
                o.num("since", d.agreements.get(id).map(|a| a.since).unwrap_or(0) as u64)
                    .num("pending", d.pending(*id) as u64)
                    .done()
            })
            .collect();
        let restore = match pxos_desktop_sync::backups::pending_restore(shared.dir()) {
            Some(r) => Obj::new()
                .str("store", &format_id(r.store))
                .str("folder", &r.folder)
                .str("state", &format!("{:016x}", r.state))
                .num("asked", r.asked)
                .done(),
            None => "null".to_string(),
        };
        let paired = match &d.pairing {
            Some(p) => Obj::new().str("store", &format_id(p.store)).num("since", p.paired).done(),
            None => "null".to_string(),
        };
        Obj::new()
            .str("desktop", &format_id(d.desktop_id))
            .raw("paired", &paired)
            .raw("restore", &restore)
            .str("library", LIBRARY_VERSION)
            .num("sync", SYNC_VERSION as u64)
            .num("generation", shared.generation())
            .num("memos", d.records.len() as u64)
            .num("pairs", d.pairs.len() as u64)
            .raw("devices", &format!("[{}]", devices.join(",")))
            .done()
    })
}

/// Every backup of the whole device kept (docs/sync.md, "The backup"), newest first.
#[no_mangle]
pub extern "C" fn pxos_backups_json(s: *mut PxosStore) -> *mut c_char {
    let Some(st) = store(s) else { return std::ptr::null_mut() };
    match pxos_desktop_sync::backups::list(st.shared.dir(), None) {
        Ok(list) => {
            let items: Vec<String> = list
                .iter()
                .map(|b| {
                    let apps: Vec<String> = b
                        .manifest
                        .apps
                        .iter()
                        .map(|(name, n)| Obj::new().str("name", name).num("records", *n as u64).done())
                        .collect();
                    let path = pxos_desktop_sync::backups::path_of(st.shared.dir(), b.store, &b.folder);
                    Obj::new()
                        .str("store", &format_id(b.store))
                        .str("folder", &b.folder)
                        .num("received", b.received)
                        .str("taken", b.manifest.taken.as_deref().unwrap_or(""))
                        .str("state", &format!("{:016x}", b.manifest.state))
                        .raw("apps", &format!("[{}]", apps.join(",")))
                        .bool("settings", b.manifest.settings)
                        .bool("categories", b.manifest.categories)
                        .num("bytes", b.bytes)
                        .str("path", &path.to_string_lossy())
                        .done()
                })
                .collect();
            owned(format!("[{}]", items.join(",")))
        }
        Err(e) => {
            set_error(e.to_string());
            std::ptr::null_mut()
        }
    }
}

/// Chooses a backup (its store and folder, as pxos_backups_json lists them) to restore onto
/// the paired device: its next sync asks there, and the sync after a yes restores it.
/// PXOS_NOT_FOUND when there is no such backup.
///
/// # Safety
/// `backup_store` and `folder` must be C strings or null.
#[no_mangle]
pub unsafe extern "C" fn pxos_restore_request(s: *mut PxosStore, backup_store: *const c_char, folder: *const c_char) -> c_int {
    let (Some(st), Some(b), Some(folder)) = (store(s), text(backup_store), text(folder)) else { return PXOS_ERROR };
    let Some(b) = parse_id(&b) else {
        set_error("not a store id");
        return PXOS_ERROR;
    };
    let now = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0);
    // Under the folder's lock, so a session sees the choice whole, and the generation moves.
    match st.shared.update_within(st.wait, |d| pxos_desktop_sync::backups::request_restore(d.dir(), b, &folder, now)) {
        Ok(Ok(_)) => PXOS_OK,
        Ok(Err(e)) if e.kind() == std::io::ErrorKind::NotFound => {
            set_error(e.to_string());
            PXOS_NOT_FOUND
        }
        Ok(Err(e)) | Err(e) => io_code(&e),
    }
}

/// Cancels the restore chosen, if one waits.
#[no_mangle]
pub extern "C" fn pxos_restore_cancel(s: *mut PxosStore) -> c_int {
    let Some(st) = store(s) else { return PXOS_ERROR };
    match st.shared.update_within(st.wait, |d| pxos_desktop_sync::backups::clear_restore(d.dir())) {
        Ok(Ok(())) => PXOS_OK,
        Ok(Err(e)) | Err(e) => io_code(&e),
    }
}

// --- Outside calendars (docs/sync.md, "Outside calendars") ------------------------------

/// The calendars and events a front end read from the Mac's own calendars, given one at a
/// time, then kept with pxos_outside_save.
pub struct PxosOutside {
    builder: pxos_desktop_sync::outside::Builder,
}

#[no_mangle]
pub extern "C" fn pxos_outside_new() -> *mut PxosOutside {
    Box::into_raw(Box::new(PxosOutside { builder: pxos_desktop_sync::outside::Builder::new() }))
}

/// # Safety
/// `o` must come from pxos_outside_new, and not be used after pxos_outside_save or this.
#[no_mangle]
pub unsafe extern "C" fn pxos_outside_free(o: *mut PxosOutside) {
    if !o.is_null() {
        drop(Box::from_raw(o));
    }
}

/// A calendar: `key` stays the same from one read to the next (EventKit's calendar
/// identifier), `name` is shown on the device. Its events follow. PXOS_REFUSED past 32
/// calendars, or a key given twice.
///
/// # Safety
/// `o` must come from pxos_outside_new; the strings must be C strings or null.
#[no_mangle]
pub unsafe extern "C" fn pxos_outside_add_calendar(o: *mut PxosOutside, key: *const c_char, name: *const c_char) -> c_int {
    let (Some(o), Some(key), Some(name)) = (o.as_mut(), text(key), text(name)) else { return PXOS_ERROR };
    refused(o.builder.calendar(&key, &name), "calendar")
}

/// An occurrence in the last calendar added: `key` stays the same from one read to the next
/// (the event's identifier and the occurrence's start); `start` and `end` as Datebook's
/// ("2026-12-08 09:30", the Mac's wall clock; or both a day alone, "2026-12-08", the end
/// the last day, for one all day); `location` may be empty. PXOS_REFUSED for times not in
/// that form, or an end before the start.
///
/// # Safety
/// `o` must come from pxos_outside_new; the strings must be C strings or null.
#[no_mangle]
pub unsafe extern "C" fn pxos_outside_add_event(
    o: *mut PxosOutside,
    key: *const c_char,
    start: *const c_char,
    end: *const c_char,
    title: *const c_char,
    location: *const c_char,
) -> c_int {
    let (Some(o), Some(key), Some(start), Some(end), Some(title), Some(location)) =
        (o.as_mut(), text(key), text(start), text(end), text(title), text(location))
    else {
        return PXOS_ERROR;
    };
    refused(o.builder.event(&key, &start, &end, &title, &location), "event")
}

/// Keeps what `o` holds as the calendars the device shows, and frees `o`. Under the folder's
/// lock; the generation moves only when it changed something. PXOS_BUSY while a session
/// holds the folder (try again later). No calendars clears them, and the next sync clears
/// them from the device.
///
/// # Safety
/// `o` must come from pxos_outside_new; it is freed whatever happens.
#[no_mangle]
pub unsafe extern "C" fn pxos_outside_save(s: *mut PxosStore, o: *mut PxosOutside) -> c_int {
    if o.is_null() {
        set_error("a null outside");
        return PXOS_ERROR;
    }
    let built = Box::from_raw(o).builder.finish();
    let Some(st) = store(s) else { return PXOS_ERROR };
    match st.shared.change_file_within(st.wait, |dir| pxos_desktop_sync::outside::save(dir, &built)) {
        Ok(_) => PXOS_OK,
        Err(e) => io_code(&e),
    }
}

/// What the Mac's calendars hold for the device: `{"state", "events", "trimmed",
/// "calendars": [{"id", "name", "events"}]}`, or null with the error set when outside.txt
/// does not read.
#[no_mangle]
pub extern "C" fn pxos_outside_json(s: *mut PxosStore) -> *mut c_char {
    let Some(st) = store(s) else { return std::ptr::null_mut() };
    match pxos_desktop_sync::outside::load(st.shared.dir()) {
        Ok(o) => {
            let cals: Vec<String> = o
                .calendars
                .iter()
                .map(|c| Obj::new().str("id", &format_id(c.id)).str("name", &c.name).num("events", c.events.len() as u64).done())
                .collect();
            owned(
                Obj::new()
                    .str("state", &format!("{:016x}", o.state()))
                    .num("events", o.event_count() as u64)
                    .num("trimmed", o.trimmed as u64)
                    .raw("calendars", &format!("[{}]", cals.join(",")))
                    .done(),
            )
        }
        Err(e) => {
            set_error(e.to_string());
            std::ptr::null_mut()
        }
    }
}

/// Forgets the paired device: it syncs again only after pairing again.
#[no_mangle]
pub extern "C" fn pxos_forget_device(s: *mut PxosStore) -> c_int {
    let Some(s) = store(s) else { return PXOS_ERROR };
    match s.shared.update_within(s.wait, |d| d.set_pairing(None)) {
        Ok(Ok(())) => PXOS_OK,
        Ok(Err(e)) | Err(e) => io_code(&e),
    }
}

#[no_mangle]
pub extern "C" fn pxos_generation(s: *mut PxosStore) -> u64 {
    store(s).map(|s| s.shared.generation()).unwrap_or(0)
}

#[no_mangle]
pub extern "C" fn pxos_wait_for_change(s: *mut PxosStore, seen: u64, timeout_ms: u32) -> u64 {
    store(s).map(|s| s.shared.wait_for_change(seen, Duration::from_millis(timeout_ms as u64))).unwrap_or(0)
}

// --- Listening -------------------------------------------------------------------

pub struct PxosListener {
    listener: Listener,
    stop: Arc<AtomicBool>,
    pairing: Arc<PairingDesk>,
}

#[no_mangle]
pub extern "C" fn pxos_listener_open(dir: *const c_char, port: u16, all_interfaces: c_int) -> *mut PxosListener {
    let Some(dir) = text(dir) else { return std::ptr::null_mut() };
    let made = SharedStore::open(Path::new(&dir)).and_then(|s| Listener::bind(s, port, all_interfaces != 0));
    match made {
        Ok(listener) => {
            let stop = listener.stopper();
            let pairing = listener.pairing();
            Box::into_raw(Box::new(PxosListener { listener, stop, pairing }))
        }
        Err(e) => {
            set_error(e.to_string());
            std::ptr::null_mut()
        }
    }
}

/// The code a person typed for the device asking to pair. PXOS_ERROR when no device is
/// waiting, or the code is not six digits.
///
/// # Safety
/// `l` must come from pxos_listener_open, not yet freed. Any thread.
#[no_mangle]
pub unsafe extern "C" fn pxos_listener_pair_code(l: *mut PxosListener, code: *const c_char) -> c_int {
    let (Some(l), Some(code)) = (l.as_ref(), text(code)) else { return PXOS_ERROR };
    if l.pairing.answer(&code) {
        PXOS_OK
    } else {
        set_error("no device is waiting to pair, or the code is not six digits");
        PXOS_ERROR
    }
}

/// The person cancelled the pairing request.
///
/// # Safety
/// `l` must come from pxos_listener_open, not yet freed. Any thread.
#[no_mangle]
pub unsafe extern "C" fn pxos_listener_pair_cancel(l: *mut PxosListener) {
    if let Some(l) = l.as_ref() {
        l.pairing.cancel();
    }
}

/// # Safety
/// `l` must come from pxos_listener_open, not yet freed.
#[no_mangle]
pub unsafe extern "C" fn pxos_listener_port(l: *mut PxosListener) -> u16 {
    l.as_ref().map(|l| l.listener.port()).unwrap_or(0)
}

fn event_json(e: &Event) -> String {
    match e {
        Event::Listening { port } => Obj::new().str("event", "listening").num("port", *port as u64).done(),
        Event::Connected => Obj::new().str("event", "connected").done(),
        Event::Session(p) => match p {
            Progress::Hello { store, sync_version, firmware } => Obj::new()
                .str("event", "hello")
                .str("store", &format_id(*store))
                .num("sync", *sync_version as u64)
                .str("firmware", firmware)
                .done(),
            Progress::Received { changes, categories } => Obj::new()
                .str("event", "received")
                .num("changes", *changes as u64)
                .num("categories", *categories as u64)
                .done(),
            Progress::WritesSent { writes } => Obj::new().str("event", "writes_sent").num("writes", *writes as u64).done(),
            Progress::Results { applied, refused } => Obj::new()
                .str("event", "results")
                .num("applied", *applied as u64)
                .num("refused", *refused as u64)
                .done(),
            Progress::Saved => Obj::new().str("event", "saved").done(),
            Progress::Acknowledged => Obj::new().str("event", "acknowledged").done(),
            Progress::Backup { saved, bytes } => {
                Obj::new().str("event", "backup").bool("saved", *saved).num("bytes", *bytes as u64).done()
            }
            Progress::Restore { applied, reason } => {
                Obj::new().str("event", "restore").bool("applied", *applied).str("reason", reason).done()
            }
            Progress::Outside { applied, events, reason } => Obj::new()
                .str("event", "outside")
                .bool("applied", *applied)
                .num("events", *events as u64)
                .str("reason", reason)
                .done(),
        },
        Event::Done(r) => Obj::new()
            .str("event", "done")
            .str("store", &format_id(r.store))
            .num("received", r.received as u64)
            .num("writes", r.writes as u64)
            .num("applied", r.applied as u64)
            .num("refused", r.refused as u64)
            .num("conflicts", r.counts.conflicts as u64)
            .bool("cut", r.cut)
            .str("backup", &r.backup)
            .str("restore", &r.restore)
            .str("outside", &r.outside)
            .num("outside_events", r.outside_events as u64)
            .done(),
        Event::Failed(reason) => Obj::new().str("event", "failed").str("reason", reason).done(),
        Event::PairRequested { store, firmware, replaces } => Obj::new()
            .str("event", "pair_requested")
            .str("store", &format_id(*store))
            .str("firmware", firmware)
            .bool("replaces", *replaces)
            .done(),
        Event::PairEnded { paired, reason } => {
            Obj::new().str("event", "pair_ended").bool("paired", *paired).str("reason", reason).done()
        }
        Event::Refused { store, reason } => {
            Obj::new().str("event", "refused").str("store", &format_id(*store)).str("reason", reason).done()
        }
    }
}

/// # Safety
/// `l` must come from pxos_listener_open; `on_event` may be null.
#[no_mangle]
pub unsafe extern "C" fn pxos_listener_run(
    l: *mut PxosListener,
    max_sessions: u32,
    on_event: Option<extern "C" fn(*mut c_void, *const c_char)>,
    context: *mut c_void,
) -> c_int {
    let Some(l) = l.as_ref() else {
        set_error("a null listener");
        return PXOS_ERROR;
    };
    let mut emit = |e: &Event| {
        if let Some(f) = on_event {
            if let Ok(c) = CString::new(event_json(e).replace('\0', " ")) {
                f(context, c.as_ptr());
            }
        }
    };
    match l.listener.run(max_sessions, &mut emit) {
        Ok(_) => PXOS_OK,
        Err(e) => io_code(&e),
    }
}

/// # Safety
/// `l` must come from pxos_listener_open, not yet freed. Any thread.
#[no_mangle]
pub unsafe extern "C" fn pxos_listener_stop(l: *mut PxosListener) {
    if let Some(l) = l.as_ref() {
        l.stop.store(true, Ordering::Relaxed);
    }
}

/// # Safety
/// `l` must come from pxos_listener_open, after pxos_listener_run returned.
#[no_mangle]
pub unsafe extern "C" fn pxos_listener_free(l: *mut PxosListener) {
    if !l.is_null() {
        drop(Box::from_raw(l));
    }
}
