//! The desktop's side of one session (docs/sync.md). The device starts it;
//! the desktop listens, answers, decides, and saves before it acknowledges.
//!
//! Every message is lines of words ending in LF; a record is a line
//! `record bytes=<n>` or `write bytes=<n>`, then exactly n bytes of card
//! text, then a LF.

use std::collections::BTreeMap;
use std::io::{self, BufRead, Write as IoWrite};

use crate::desktop_store::DesktopStore;
use crate::reconcile::{finish, reconcile, Counts, DeviceChange, Write, WriteResult};
use crate::record::{format_id, parse_id, Record};

pub const PROTOCOL_VERSION: u32 = 1;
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
}

impl Line {
    pub fn parse(s: &str) -> Line {
        Line { words: s.split(' ').filter(|w| !w.is_empty()).map(String::from).collect() }
    }
    pub fn is(&self, verb: &str) -> bool {
        self.words.first().map(String::as_str) == Some(verb)
    }
    pub fn value(&self, key: &str) -> Option<&str> {
        self.words.iter().skip(1).find_map(|w| w.strip_prefix(key).and_then(|r| r.strip_prefix('=')))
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

/// Step 1, from the device: which store and app.
pub fn read_hello(r: &mut impl BufRead) -> io::Result<(u32, String)> {
    let l = read_line(r)?;
    if !l.is("pxos-sync") || l.words.get(1).map(String::as_str) != Some("1") || l.words.get(2).map(String::as_str) != Some("hello") {
        return Err(protocol("not a PxOS sync hello"));
    }
    Ok((l.id("store")?, l.value("app").unwrap_or("").to_string()))
}

/// Step 2, from the device: its changes after `since`.
pub struct Changes {
    pub since: u32,
    pub top: u32,
    pub changes: Vec<DeviceChange>,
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
    if !read_line(r)?.is("end") {
        return Err(protocol("expected end after the changes"));
    }
    Ok(Changes { since, top, changes })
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
        out.push(WriteResult { id, applied, rev: l.number("rev")?, reason: l.value("reason").unwrap_or("").to_string() });
    }
    if !read_line(r)?.is("end") {
        return Err(protocol("expected end after the results"));
    }
    Ok((out, through))
}

/// For tests: the desktop stops after this step (1 to 5), closing the
/// connection as a session cut off would. 1: after the hello, no answer.
/// 2: after the changes, no writes. 3: after the writes, before the
/// results. 4: after the results, nothing saved. 5: saved, no ack.
#[derive(Clone, Copy, Debug, Default)]
pub struct SessionOptions {
    pub cut_after: u32,
}

#[derive(Clone, Debug, Default)]
pub struct SessionReport {
    pub store: u32,
    pub since: u32,
    pub through: u32,
    pub received: usize,
    pub writes: usize,
    pub applied: usize,
    pub refused: usize,
    pub counts: Counts,
    pub cut: bool,
}

/// One session with a device on `r` and `w`, saving into `store` before
/// the acknowledgement. On an error or a cut nothing is saved.
pub fn run_session(
    store: &mut DesktopStore,
    r: &mut impl BufRead,
    w: &mut impl IoWrite,
    options: SessionOptions,
) -> io::Result<SessionReport> {
    let mut rep = SessionReport::default();
    let cut = |rep: &mut SessionReport, step: u32| {
        rep.cut = options.cut_after == step;
        rep.cut
    };

    let (device_store, app) = read_hello(r)?;
    rep.store = device_store;
    if cut(&mut rep, 1) {
        return Ok(rep);
    }
    if app != "memos" {
        w.write_all(b"error reason=unknown_app\n")?;
        return Err(protocol(format!("app {app} is not synced")));
    }
    let agreement = store.agreement(device_store);
    w.write_all(format!("pxos-sync {PROTOCOL_VERSION} desktop={} since={}\n", format_id(store.desktop_id), agreement.since).as_bytes())?;
    w.flush()?;

    let changes = read_changes(r)?;
    rep.since = changes.since;
    rep.received = changes.changes.len();
    if cut(&mut rep, 2) {
        return Ok(rep);
    }
    let plan = reconcile(device_store, &store.records, &agreement, &changes.changes, changes.since == 0);
    rep.counts = plan.counts.clone();
    rep.writes = plan.writes.len();
    w.write_all(writes_text(&plan.writes).as_bytes())?;
    w.flush()?;
    if cut(&mut rep, 3) {
        return Ok(rep);
    }

    let (results, through) = read_results(r, &plan.writes)?;
    rep.applied = results.iter().filter(|x| x.applied).count();
    rep.refused = results.len() - rep.applied;
    rep.through = through;
    if cut(&mut rep, 4) {
        return Ok(rep);
    }
    let (records, agreement) = finish(&plan, &results, through);
    store.records = records;
    store.agreements.insert(device_store, agreement);
    store.save()?;
    if cut(&mut rep, 5) {
        return Ok(rep);
    }
    w.write_all(format!("ack through={through}\n").as_bytes())?;
    w.flush()?;
    Ok(rep)
}

/// The agreed state of every store, by store id, as text: for listing.
pub fn agreements_summary(store: &DesktopStore) -> BTreeMap<String, (u32, usize)> {
    store
        .agreements
        .iter()
        .map(|(id, a)| (format_id(*id), (a.since, a.records.len())))
        .collect()
}
