//! The desktop's side of one session (docs/sync.md). The device starts it;
//! the desktop listens, answers, decides, and saves before it acknowledges.
//!
//! Every message is lines of words ending in LF; a record is a line
//! `record bytes=<n>` or `write bytes=<n>`, then exactly n bytes of card
//! text, then a LF.

use std::collections::BTreeMap;
use std::io::{self, BufRead, Write as IoWrite};

use crate::backups;
use crate::desktop_store::{DesktopStore, DeviceInfo};
use crate::outside::{self, Outside};
use crate::reconcile::{finish, reconcile, Counts, DeviceChange, Write, WriteResult};
use crate::record::{format_id, parse_id, Record};

/// The sync version: what the two sides must share to sync. Both say it
/// first in every session; a session between two versions stops before
/// anything changes (docs/sync.md, "Versions"). 2: memos carry their
/// category by name, and the category names sync. 3: a device pairs once,
/// and every session is sealed (pairing.rs, secure.rs); this module's
/// session runs inside. 4: after the acknowledgement the device sends a
/// backup of the whole device when it changed (backups.rs). 5: a backup a
/// person chose on the Mac is offered to the device, and restored on it
/// once confirmed there (step 7). 6: the events of the Mac's own calendars
/// the person chose go to the device, read-only (step 8, outside.rs).
pub const SYNC_VERSION: u32 = 6;
/// This library's own version, said in the hello for display only.
pub const LIBRARY_VERSION: &str = env!("CARGO_PKG_VERSION");
const MAX_LINE: usize = 200;
const MAX_RECORD_BYTES: usize = 64 * 1024;
const MAX_CHANGES: u32 = 100_000;

fn protocol(why: impl Into<String>) -> io::Error {
    io::Error::new(io::ErrorKind::InvalidData, why.into())
}

/// One line's words: a verb, then key=value pairs.
#[derive(Debug)]
pub struct Line {
    pub words: Vec<String>,
    pub raw: String,
}

impl Line {
    pub fn parse(s: &str) -> Line {
        Line { words: s.split(' ').filter(|w| !w.is_empty()).map(String::from).collect(), raw: s.to_string() }
    }
    pub fn is(&self, verb: &str) -> bool {
        self.words.first().map(String::as_str) == Some(verb)
    }
    pub fn value(&self, key: &str) -> Option<&str> {
        self.words.iter().skip(1).find_map(|w| w.strip_prefix(key).and_then(|r| r.strip_prefix('=')))
    }
    /// A category's name: the rest of the line after " name=", since it
    /// may hold spaces.
    pub fn name(&self) -> io::Result<String> {
        self.raw
            .find(" name=")
            .map(|i| self.raw[i + 6..].to_string())
            .ok_or_else(|| protocol(format!("no name= in \"{}\"", self.raw)))
    }
    pub fn number(&self, key: &str) -> io::Result<u32> {
        self.value(key)
            .and_then(|v| v.parse().ok())
            .ok_or_else(|| protocol(format!("no {key}= in \"{}\"", self.words.join(" "))))
    }
    pub fn id(&self, key: &str) -> io::Result<u32> {
        self.value(key)
            .and_then(parse_id)
            .ok_or_else(|| protocol(format!("no {key}= id in \"{}\"", self.words.join(" "))))
    }
}

pub fn read_line(r: &mut impl BufRead) -> io::Result<Line> {
    let mut buf = Vec::new();
    let mut limited = io::Read::take(&mut *r, MAX_LINE as u64 + 1);
    let n = limited.read_until(b'\n', &mut buf)?;
    if n == 0 {
        return Err(io::Error::new(io::ErrorKind::UnexpectedEof, "the device closed the session"));
    }
    if buf.last() != Some(&b'\n') {
        return Err(protocol("a line too long, or cut off"));
    }
    buf.pop();
    let s = String::from_utf8(buf).map_err(|_| protocol("a line that is not UTF-8"))?;
    Ok(Line::parse(&s))
}

fn read_record(r: &mut impl BufRead, n: usize) -> io::Result<Record> {
    if n > MAX_RECORD_BYTES {
        return Err(protocol("a record over 64 KB"));
    }
    let mut buf = vec![0u8; n + 1];
    r.read_exact(&mut buf)?;
    if buf.pop() != Some(b'\n') {
        return Err(protocol("a record not followed by a line break"));
    }
    let text = String::from_utf8(buf).map_err(|_| protocol("a record that is not UTF-8"))?;
    let card = Record::parse_card_text(&text).map_err(|e| protocol(e.0))?;
    if card.hash != card.record.hash() {
        return Err(protocol(format!("record {}: its hash does not match its text", format_id(card.record.id))));
    }
    Ok(card.record)
}

/// Step 1, from the device: its sync version, store, app and firmware.
pub struct Hello {
    pub sync_version: u32,
    pub store: u32,
    pub app: String,
    pub firmware: String,
}

pub fn read_hello(r: &mut impl BufRead) -> io::Result<Hello> {
    parse_hello(&read_line(r)?)
}

/// A hello line already read.
pub fn parse_hello(l: &Line) -> io::Result<Hello> {
    let version = l.words.get(1).and_then(|v| v.parse::<u32>().ok());
    if !l.is("pxos-sync") || l.words.get(2).map(String::as_str) != Some("hello") || version.is_none() {
        return Err(protocol("not a PxOS sync hello"));
    }
    Ok(Hello {
        sync_version: version.unwrap(),
        store: l.id("store")?,
        app: l.value("app").unwrap_or("").to_string(),
        // Version 1 did not say it.
        firmware: l.value("firmware").unwrap_or("").to_string(),
    })
}

/// Step 2, from the device: its changes after `since`.
pub struct Changes {
    pub since: u32,
    pub top: u32,
    pub changes: Vec<DeviceChange>,
    /// Every category name the device holds, with its number.
    pub categories: Vec<(u32, String)>,
}

pub fn read_changes(r: &mut impl BufRead) -> io::Result<Changes> {
    let l = read_line(r)?;
    if !l.is("changes") {
        return Err(protocol("expected changes"));
    }
    let (since, top, count) = (l.number("since")?, l.number("top")?, l.number("count")?);
    if count > MAX_CHANGES {
        return Err(protocol("too many changes"));
    }
    let mut changes = Vec::with_capacity(count as usize);
    for _ in 0..count {
        let l = read_line(r)?;
        if l.is("record") {
            changes.push(DeviceChange::Record(read_record(r, l.number("bytes")? as usize)?));
        } else if l.is("deleted") {
            changes.push(DeviceChange::Deleted { id: l.id("id")?, rev: l.number("rev")? });
        } else {
            return Err(protocol("expected record or deleted"));
        }
    }
    let l = read_line(r)?;
    if !l.is("categories") {
        return Err(protocol("expected categories"));
    }
    let n = l.number("count")?;
    if n > 64 {
        return Err(protocol("too many categories"));
    }
    let mut categories = Vec::with_capacity(n as usize);
    for _ in 0..n {
        let l = read_line(r)?;
        if !l.is("category") {
            return Err(protocol("expected category"));
        }
        categories.push((l.number("number")?, l.name()?));
    }
    if !read_line(r)?.is("end") {
        return Err(protocol("expected end after the changes"));
    }
    Ok(Changes { since, top, changes, categories })
}

/// Step 3, to the device.
pub fn writes_text(writes: &[Write]) -> String {
    let mut out = format!("writes count={}\n", writes.len());
    for w in writes {
        match w {
            Write::Put { record, .. } => {
                let card = record.card_text();
                out.push_str(&format!("write bytes={}\n{}\n", card.len(), card));
            }
            Write::Delete { id, expect } => out.push_str(&format!("delete id={} rev={}\n", format_id(*id), expect)),
            Write::CategoryAdd { name } => out.push_str(&format!("category add name={name}\n")),
            Write::CategoryRename { number, name } => {
                out.push_str(&format!("category rename number={number} name={name}\n"))
            }
            Write::CategoryDelete { number } => out.push_str(&format!("category delete number={number}\n")),
        }
    }
    out.push_str("end\n");
    out
}

/// Step 4, from the device: one result per write, in order, and how far
/// the desktop will have caught up.
pub fn read_results(r: &mut impl BufRead, writes: &[Write]) -> io::Result<(Vec<WriteResult>, u32)> {
    let l = read_line(r)?;
    if !l.is("results") {
        return Err(protocol("expected results"));
    }
    if l.number("count")? as usize != writes.len() {
        return Err(protocol("results for another number of writes"));
    }
    let through = l.number("through")?;
    let mut out = Vec::with_capacity(writes.len());
    for w in writes {
        let l = read_line(r)?;
        if w.is_category() {
            if !l.is("category") {
                return Err(protocol("expected a category's result"));
            }
            let applied = match l.words.get(1).map(String::as_str) {
                Some("applied") => true,
                Some("refused") => false,
                _ => return Err(protocol("expected category applied or refused")),
            };
            out.push(WriteResult {
                id: 0,
                applied,
                rev: 0,
                number: l.number("number")?,
                reason: l.value("reason").unwrap_or("").to_string(),
            });
            continue;
        }
        let applied = if l.is("applied") {
            true
        } else if l.is("refused") {
            false
        } else {
            return Err(protocol("expected applied or refused"));
        };
        let id = l.id("id")?;
        if id != w.id() {
            return Err(protocol("results out of order"));
        }
        out.push(WriteResult {
            id,
            applied,
            rev: l.number("rev")?,
            number: 0,
            reason: l.value("reason").unwrap_or("").to_string(),
        });
    }
    if !read_line(r)?.is("end") {
        return Err(protocol("expected end after the results"));
    }
    Ok((out, through))
}

/// For tests: the desktop stops after this step (1 to 5), closing the
/// connection as a session cut off would. 1: after the hello, no answer.
/// 2: after the changes, no writes. 3: after the writes, before the
/// results. 4: after the results, nothing saved. 5: saved, no ack. 6:
/// the device's backup read whole, then closed without keeping it. 7: a
/// restore's first file sent, then closed.
#[derive(Clone, Copy, Debug, Default)]
pub struct SessionOptions {
    pub cut_after: u32,
    /// The device store the sealed session's cleartext hello named (0: any): the hello
    /// inside must name the same.
    pub expect_store: u32,
}

#[derive(Clone, Debug, Default)]
pub struct SessionReport {
    pub store: u32,
    /// The device's sync version and firmware, from its hello.
    pub device_sync_version: u32,
    pub firmware: String,
    pub since: u32,
    pub through: u32,
    pub received: usize,
    pub writes: usize,
    pub applied: usize,
    pub refused: usize,
    pub counts: Counts,
    pub cut: bool,
    /// Step 6, the device's backup: "none" (not reached, or the device had
    /// none to send), "unchanged" (the newest kept holds it), "saved",
    /// "failed" (`backup_error` says why: nothing of it was kept), "cut".
    pub backup: String,
    pub backup_error: String,
    pub backup_bytes: usize,
    /// The folder it was kept in, in `backups/<store>/`.
    pub backup_folder: String,
    /// Step 7: "none" (none waits), "offered" (the device asked what it
    /// is, for the person to confirm there), "applied", "refused"
    /// (`restore_reason` says why: "battery", "newer", ...), "gone" (the
    /// backup chosen is no longer here), "failed", "cut".
    pub restore: String,
    pub restore_reason: String,
    /// Step 8, the Mac's own calendars: "none" (not reached), "unchanged"
    /// (the device holds them as they are), "applied", "refused"
    /// (`outside_reason` says why), "failed".
    pub outside: String,
    pub outside_reason: String,
    /// The calendars and events sent whole (a calendar the device held as it
    /// is goes as one line).
    pub outside_calendars: usize,
    pub outside_events: usize,
    pub outside_bytes: usize,
}

/// A session's steps as they happen, for a front end to show.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Progress {
    /// Step 1: the device said which store, its sync version and firmware.
    Hello { store: u32, sync_version: u32, firmware: String },
    /// Step 2: its changes and category names arrived.
    Received { changes: usize, categories: usize },
    /// Step 3: the desktop's writes went.
    WritesSent { writes: usize },
    /// Step 4: the device said which applied.
    Results { applied: usize, refused: usize },
    /// The desktop saved; 5, the acknowledgement, follows.
    Saved,
    Acknowledged,
    /// Step 6: the device's backup kept (`saved`), or the newest kept
    /// holds the device as it is.
    Backup { saved: bool, bytes: usize },
    /// Step 7: the device restored the backup chosen (`applied`), or would
    /// not (`reason`).
    Restore { applied: bool, reason: String },
    /// Step 8: the device took the Mac's calendars (`applied`, `events` sent
    /// whole), or would not (`reason`), or held them already.
    Outside { applied: bool, events: usize, reason: String },
}

/// One session with a device on `r` and `w`, saving into `store` before
/// the acknowledgement. On an error or a cut nothing is saved.
pub fn run_session(
    store: &mut DesktopStore,
    r: &mut impl BufRead,
    w: &mut impl IoWrite,
    options: SessionOptions,
) -> io::Result<SessionReport> {
    run_session_with_progress(store, r, w, options, &mut |_| {})
}

/// As `run_session`, telling `progress` of each step.
pub fn run_session_with_progress(
    store: &mut DesktopStore,
    r: &mut impl BufRead,
    w: &mut impl IoWrite,
    options: SessionOptions,
    progress: &mut dyn FnMut(&Progress),
) -> io::Result<SessionReport> {
    let mut rep = SessionReport {
        backup: "none".into(),
        restore: "none".into(),
        outside: "none".into(),
        ..SessionReport::default()
    };
    let cut = |rep: &mut SessionReport, step: u32| {
        rep.cut = options.cut_after == step;
        rep.cut
    };

    let hello = read_hello(r)?;
    let device_store = hello.store;
    rep.store = device_store;
    rep.device_sync_version = hello.sync_version;
    rep.firmware = hello.firmware.clone();
    note_hello(store, &hello)?;
    progress(&Progress::Hello { store: device_store, sync_version: rep.device_sync_version, firmware: rep.firmware.clone() });
    if cut(&mut rep, 1) {
        return Ok(rep);
    }
    if hello.sync_version != SYNC_VERSION {
        return Err(refuse_version(w, hello.sync_version)?);
    }
    if options.expect_store != 0 && options.expect_store != device_store {
        w.write_all(b"error reason=bad_hello\n")?;
        w.flush()?;
        return Err(protocol("the hello inside the sealed session names another store"));
    }
    if hello.app != "memos" {
        w.write_all(b"error reason=unknown_app\n")?;
        return Err(protocol(format!("app {} is not synced", hello.app)));
    }
    let agreement = store.agreement(device_store);
    // A restore waits for the device this Mac is paired with, whatever its
    // store id now: a session runs only with the paired device (sealed by
    // the pairing's key), and an erased device has a new store id.
    let restore = backups::pending_restore(store.dir());
    // The Mac's own calendars as the front end last read them (step 8). A
    // file that does not read leaves the device's as they are (send_outside).
    let outside = outside::load(store.dir()).ok();
    w.write_all(
        format!(
            "pxos-sync {SYNC_VERSION} desktop={} since={} library={LIBRARY_VERSION} backup={:016x} restore={:016x} outside={:016x}\n",
            format_id(store.desktop_id),
            agreement.since,
            backups::newest_state(store.dir(), device_store),
            restore.as_ref().map(|r| r.state).unwrap_or(0),
            outside.as_ref().map(Outside::state).unwrap_or(0)
        )
        .as_bytes(),
    )?;
    w.flush()?;

    let changes = read_changes(r)?;
    rep.since = changes.since;
    rep.received = changes.changes.len();
    progress(&Progress::Received { changes: changes.changes.len(), categories: changes.categories.len() });
    if cut(&mut rep, 2) {
        return Ok(rep);
    }
    let plan = reconcile(
        device_store,
        &store.records,
        &store.categories,
        &agreement,
        &changes.changes,
        &changes.categories,
        changes.since == 0,
    );
    rep.counts = plan.counts.clone();
    rep.writes = plan.writes.len();
    w.write_all(writes_text(&plan.writes).as_bytes())?;
    w.flush()?;
    progress(&Progress::WritesSent { writes: plan.writes.len() });
    if cut(&mut rep, 3) {
        return Ok(rep);
    }

    let (results, through) = read_results(r, &plan.writes)?;
    rep.applied = results.iter().filter(|x| x.applied).count();
    rep.refused = results.len() - rep.applied;
    rep.through = through;
    progress(&Progress::Results { applied: rep.applied, refused: rep.refused });
    if cut(&mut rep, 4) {
        return Ok(rep);
    }
    let (records, categories, agreement) = finish(&plan, &results, through);
    store.records = records;
    store.categories = categories;
    store.add_pairs(&plan.pairs);
    store.prune_pairs();
    store.agreements.insert(device_store, agreement);
    store.save()?;
    progress(&Progress::Saved);
    if cut(&mut rep, 5) {
        return Ok(rep);
    }
    let now = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs()).ok();
    let mut info = store.devices.get(&device_store).cloned().unwrap_or_default();
    info.last_sync = now;
    store.save_device(device_store, info)?;
    w.write_all(format!("ack through={through}\n").as_bytes())?;
    w.flush()?;
    progress(&Progress::Acknowledged);

    // 6. The device's backup. The memos are settled: whatever happens here
    // is reported in `backup`, and the session still succeeded.
    let goes_on = match receive_backup(store, r, w, device_store, options, now.unwrap_or(0), &mut rep) {
        Ok(()) => rep.backup != "cut",
        Err(e) => {
            rep.backup = "failed".into();
            rep.backup_error = e.to_string();
            // A backup that did not check is refused and the session goes
            // on; one cut off ends it.
            let refused = e.kind() == io::ErrorKind::InvalidData;
            if refused {
                let _ = w.write_all(b"error reason=backup\n");
                let _ = w.flush();
            }
            refused
        }
    };
    match rep.backup.as_str() {
        "saved" => progress(&Progress::Backup { saved: true, bytes: rep.backup_bytes }),
        "unchanged" => progress(&Progress::Backup { saved: false, bytes: 0 }),
        _ => {}
    }

    // 7. A restore, only when the answer offered one.
    let restoring = restore.is_some();
    if let (true, Some(req)) = (goes_on, restore) {
        if let Err(e) = offer_restore(store, r, w, &req, options, &mut rep) {
            rep.restore = "failed".into();
            rep.restore_reason = e.to_string();
        }
        match rep.restore.as_str() {
            "applied" => progress(&Progress::Restore { applied: true, reason: String::new() }),
            "refused" | "gone" => progress(&Progress::Restore { applied: false, reason: rep.restore_reason.clone() }),
            _ => {}
        }
    }

    // 8. The Mac's own calendars, read-only on the device. A restore that
    // failed or was cut off leaves the stream where nothing more can be read.
    if goes_on && !(restoring && matches!(rep.restore.as_str(), "failed" | "cut")) {
        if let Err(e) = send_outside(r, w, outside.as_ref(), &mut rep) {
            rep.outside = "failed".into();
            rep.outside_reason = e.to_string();
        }
        match rep.outside.as_str() {
            "applied" => progress(&Progress::Outside { applied: true, events: rep.outside_events, reason: String::new() }),
            "refused" => progress(&Progress::Outside { applied: false, events: 0, reason: rep.outside_reason.clone() }),
            _ => {}
        }
    }
    Ok(rep)
}

/// Step 8: the device says `outside unchanged state=<hash>` when it holds
/// the state the hello's answer named, and the session ends; otherwise
/// `outside have state=<hash> count=<n>`, a `calendar id= state=` line for
/// each calendar it holds, and `end`. The Mac answers `outside state=<hash>
/// count=<n>`, then for each of its calendars in order either `calendar same
/// id=<id>` (the device holds it as it is) or the calendar whole
/// (outside::calendar_text), then `end`; the device checks it all and
/// answers `outside applied calendars=<n> events=<n>` or `outside refused
/// reason=<word>`. `ours` is None when outside.txt did not read: the device
/// is then told the state it holds, so it keeps it.
fn send_outside(r: &mut impl BufRead, w: &mut impl IoWrite, ours: Option<&Outside>, rep: &mut SessionReport) -> io::Result<()> {
    let l = read_line(r)?;
    if !l.is("outside") {
        return Err(protocol("expected outside"));
    }
    match l.words.get(1).map(String::as_str) {
        Some("unchanged") => {
            rep.outside = "unchanged".into();
            return Ok(());
        }
        Some("have") => {}
        _ => return Err(protocol("expected outside unchanged or have")),
    }
    let count = l.number("count")? as usize;
    if count > outside::MAX_CALENDARS {
        return Err(protocol("the device holds too many calendars"));
    }
    let mut have = BTreeMap::new();
    let mut order = Vec::new();
    for _ in 0..count {
        let c = read_line(r)?;
        if !c.is("calendar") {
            return Err(protocol("expected a calendar the device holds"));
        }
        let state = c.value("state").and_then(backups::parse_hex64).ok_or_else(|| protocol("no state="))?;
        let id = c.id("id")?;
        have.insert(id, state);
        order.push((id, state));
    }
    if !read_line(r)?.is("end") {
        return Err(protocol("expected end after the calendars the device holds"));
    }
    let mut out = String::new();
    match ours {
        Some(o) => {
            out.push_str(&format!("outside state={:016x} count={}\n", o.state(), o.calendars.len()));
            for c in &o.calendars {
                if have.get(&c.id) == Some(&c.state()) {
                    out.push_str(&format!("calendar same id={}\n", format_id(c.id)));
                } else {
                    let text = outside::calendar_text(c);
                    rep.outside_calendars += 1;
                    rep.outside_events += c.events.len();
                    rep.outside_bytes += text.len();
                    out.push_str(&text);
                }
            }
        }
        None => {
            // outside.txt does not read here: the device keeps what it holds.
            out.push_str(&format!("outside state={:016x} count={}\n", outside::state_of_states(order.iter().copied()), order.len()));
            for (id, _) in &order {
                out.push_str(&format!("calendar same id={}\n", format_id(*id)));
            }
        }
    }
    out.push_str("end\n");
    w.write_all(out.as_bytes())?;
    w.flush()?;
    let l = read_line(r)?;
    match (l.is("outside"), l.words.get(1).map(String::as_str)) {
        (true, Some("applied")) => rep.outside = "applied".into(),
        (true, Some("refused")) => {
            rep.outside = "refused".into();
            rep.outside_reason = l.value("reason").unwrap_or("").to_string();
        }
        _ => return Err(protocol("expected outside applied or refused")),
    }
    Ok(())
}

/// Step 7: the device asks what the backup chosen is (`restore describe`),
/// answered `restore offer ...`; or asks for it (`restore want
/// state=<hash>`), answered with its files, `snapshot.txt` last, and says
/// whether it applied them. Once applied, the choice is forgotten.
fn offer_restore(
    store: &DesktopStore,
    r: &mut impl BufRead,
    w: &mut impl IoWrite,
    req: &backups::RestoreRequest,
    options: SessionOptions,
    rep: &mut SessionReport,
) -> io::Result<()> {
    let l = read_line(r)?;
    if !l.is("restore") {
        return Err(protocol("expected restore"));
    }
    let info = backups::list(store.dir(), Some(req.store))?.into_iter().find(|b| b.folder == req.folder);
    let Some(info) = info.filter(|b| b.manifest.state == req.state) else {
        // Gone since it was chosen (removed by hand): no longer offered.
        backups::clear_restore(store.dir())?;
        w.write_all(b"error reason=restore_gone\n")?;
        w.flush()?;
        rep.restore = "gone".into();
        return Ok(());
    };
    match l.words.get(1).map(String::as_str) {
        Some("describe") => {
            let mut line = format!(
                "restore offer state={:016x} store={} received={} settings={}",
                req.state,
                format_id(req.store),
                info.received,
                if info.manifest.settings { "yes" } else { "no" }
            );
            for (app, n) in &info.manifest.apps {
                if matches!(app.as_str(), "memos" | "tasks" | "events") {
                    line.push_str(&format!(" {app}={n}"));
                }
            }
            let of_card_apps = || info.manifest.apps.iter().filter(|(app, _)| backups::is_card_app(app));
            if of_card_apps().next().is_some() {
                line.push_str(&format!(" card-records={}", of_card_apps().map(|(_, n)| n).sum::<usize>()));
            }
            line.push_str(&format!(" taken={}\n", info.manifest.taken.as_deref().unwrap_or("-")));
            w.write_all(line.as_bytes())?;
            w.flush()?;
            rep.restore = "offered".into();
            Ok(())
        }
        Some("want") => {
            if l.value("state").and_then(backups::parse_hex64) != Some(req.state) {
                w.write_all(b"error reason=restore_gone\n")?;
                w.flush()?;
                rep.restore = "gone".into();
                return Ok(());
            }
            let files = backups::read_files(store.dir(), req.store, &req.folder)?;
            w.write_all(format!("restore state={:016x} files={}\n", req.state, files.len()).as_bytes())?;
            for (name, bytes) in &files {
                w.write_all(format!("file name={name} bytes={}\n", bytes.len()).as_bytes())?;
                w.write_all(bytes)?;
                w.write_all(b"\n")?;
                if options.cut_after == 7 {
                    w.flush()?;
                    rep.restore = "cut".into();
                    rep.cut = true;
                    return Ok(());
                }
            }
            w.write_all(b"end\n")?;
            w.flush()?;
            let l = read_line(r)?;
            match (l.is("restore"), l.words.get(1).map(String::as_str)) {
                (true, Some("applied")) => {
                    backups::clear_restore(store.dir())?;
                    rep.restore = "applied".into();
                }
                (true, Some("refused")) => {
                    rep.restore = "refused".into();
                    rep.restore_reason = l.value("reason").unwrap_or("").to_string();
                }
                _ => return Err(protocol("expected restore applied or refused")),
            }
            Ok(())
        }
        _ => Err(protocol("expected restore describe or want")),
    }
}

/// Step 6: `backup none`, `backup unchanged state=<hash>`, or `backup
/// state=<hash> files=<n>`, each file (`file name=<name> bytes=<n>`, its
/// bytes, a LF), then `end`; checked whole, kept, and answered `backup
/// saved state=<hash>`. Nothing is kept unless every file checks.
fn receive_backup(
    store: &DesktopStore,
    r: &mut impl BufRead,
    w: &mut impl IoWrite,
    device_store: u32,
    options: SessionOptions,
    now: u64,
    rep: &mut SessionReport,
) -> io::Result<()> {
    let l = read_line(r)?;
    if !l.is("backup") {
        return Err(protocol("expected backup"));
    }
    match l.words.get(1).map(String::as_str) {
        Some("none") => return Ok(()),
        Some("unchanged") => {
            rep.backup = "unchanged".into();
            return Ok(());
        }
        _ => {}
    }
    let state = l.value("state").and_then(backups::parse_hex64).ok_or_else(|| protocol("no state= in the backup"))?;
    let count = l.number("files")? as usize;
    if count == 0 || count > backups::MAX_FILES {
        return Err(protocol("a backup of no files, or too many"));
    }
    let mut files: Vec<(String, Vec<u8>)> = Vec::with_capacity(count);
    for _ in 0..count {
        let l = read_line(r)?;
        if !l.is("file") {
            return Err(protocol("expected file"));
        }
        let name = l.value("name").unwrap_or("").to_string();
        let n = l.number("bytes")? as usize;
        if !backups::valid_file_name(&name) || files.iter().any(|(f, _)| *f == name) {
            return Err(protocol(format!("a backup file named {name:?}")));
        }
        if n > backups::MAX_FILE_BYTES {
            return Err(protocol(format!("{name} is over {} bytes", backups::MAX_FILE_BYTES)));
        }
        let mut buf = vec![0u8; n + 1];
        r.read_exact(&mut buf)?;
        if buf.pop() != Some(b'\n') {
            return Err(protocol("a backup file not followed by a line break"));
        }
        rep.backup_bytes += n;
        files.push((name, buf));
    }
    if !read_line(r)?.is("end") {
        return Err(protocol("expected end after the backup"));
    }
    if options.cut_after == 6 {
        rep.backup = "cut".into();
        rep.cut = true;
        return Ok(());
    }
    backups::verify(&files, device_store, state)?;
    let (folder, _removed) = backups::save(store.dir(), device_store, &files, now)?;
    rep.backup = "saved".into();
    rep.backup_folder = folder;
    w.write_all(format!("backup saved state={state:016x}\n").as_bytes())?;
    w.flush()?;
    Ok(())
}

/// Keeps what a device's hello said, for a front end, whatever comes next.
pub fn note_hello(store: &mut DesktopStore, hello: &Hello) -> io::Result<()> {
    let last_sync = store.devices.get(&hello.store).and_then(|d| d.last_sync);
    store.save_device(
        hello.store,
        DeviceInfo { sync_version: hello.sync_version, firmware: hello.firmware.clone(), last_sync },
    )
}

/// Answers a device of another sync version with this one's, before anything changes on
/// either side, and gives the error to report.
pub fn refuse_version(w: &mut impl IoWrite, device_version: u32) -> io::Result<io::Error> {
    w.write_all(format!("error reason=version sync={SYNC_VERSION}\n").as_bytes())?;
    w.flush()?;
    Ok(protocol(format!(
        "the device's sync version is {device_version}, this desktop's {SYNC_VERSION}: the {} needs updating",
        if device_version < SYNC_VERSION { "device" } else { "desktop" }
    )))
}

/// The agreed state of every store, by store id, as text: for listing.
pub fn agreements_summary(store: &DesktopStore) -> BTreeMap<String, (u32, usize)> {
    store
        .agreements
        .iter()
        .map(|(id, a)| (format_id(*id), (a.since, a.records.len())))
        .collect()
}
