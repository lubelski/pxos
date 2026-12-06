//! Outside calendars: events from the Mac's own calendars (iCloud, Google,
//! Exchange, subscribed: whatever its accounts hold), which a front end reads
//! (EventKit on the Mac) and hands over here, for the device to show in
//! Datebook, read-only (docs/sync.md, "Outside calendars").
//!
//! The front end gives each chosen calendar's occurrences in the window,
//! already as the Mac's wall-clock times ([`Builder`]); this module makes
//! them card texts, gives them ids that stay put from one read to the next,
//! hashes each calendar, and keeps the lot in `outside.txt` in the data
//! folder. A session's step 8 sends what the device does not hold yet
//! (protocol.rs). The desktop keeps no state about what the device holds:
//! the device says it at every session.
//!
//! Nothing here logs a calendar's name or an event's title or place.

use std::fs;
use std::io::{self, BufRead};
use std::path::Path;

use crate::desktop_store::write_private;
use crate::record::{content_hash, fnv64, format_id, parse_id, valid_field_value, Record};

/// The file in the data folder.
pub const OUTSIDE_FILE: &str = "outside.txt";
/// How far back and ahead of the Mac's day the front end reads (days).
pub const WINDOW_DAYS_BACK: u32 = 30;
pub const WINDOW_DAYS_AHEAD: u32 = 180;
/// What the device takes at most; past it, the farthest events are left out
/// (`trimmed`).
pub const MAX_CALENDARS: usize = 32;
pub const MAX_EVENTS: usize = 4000;
pub const MAX_BYTES: usize = 1024 * 1024;
/// The longest calendar name, title and place kept, in bytes; longer ones
/// are cut at a character's edge.
pub const MAX_NAME: usize = 64;
pub const MAX_TITLE: usize = 200;
pub const MAX_LOCATION: usize = 200;
/// The field that holds an event's place.
pub const LOCATION_KEY: &str = "location";

fn bad(why: impl Into<String>) -> io::Error {
    io::Error::new(io::ErrorKind::InvalidData, why.into())
}

/// One occurrence of an event, as the device's Datebook keeps an event
/// (docs/datebook.md, "An event"): `start` and `end` are "2026-12-08 09:30"
/// for a timed one, "2026-12-08" (the last day as `end`) for one all day.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct OutsideEvent {
    pub id: u32,
    pub start: String,
    pub end: String,
    pub title: String,
    pub location: String,
}

impl OutsideEvent {
    pub fn record(&self) -> Record {
        let mut fields = vec![("start".to_string(), self.start.clone()), ("end".to_string(), self.end.clone())];
        if !self.location.is_empty() {
            fields.push((LOCATION_KEY.to_string(), self.location.clone()));
        }
        Record { id: self.id, v: 1, rev: 1, created: None, modified: None, fields, body: self.title.clone() }
    }

    pub fn card_text(&self) -> String {
        self.record().card_text()
    }

    pub fn all_day(&self) -> bool {
        self.start.len() == 10
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct OutsideCalendar {
    pub id: u32,
    pub name: String,
    pub events: Vec<OutsideEvent>,
}

impl OutsideCalendar {
    /// FNV-1a of the name, a LF, then each event's card text and a LF: what
    /// the device computes from what it holds.
    pub fn state(&self) -> u64 {
        let mut bytes = Vec::with_capacity(64 + self.events.len() * 128);
        bytes.extend_from_slice(self.name.as_bytes());
        bytes.push(b'\n');
        for e in &self.events {
            bytes.extend_from_slice(e.card_text().as_bytes());
            bytes.push(b'\n');
        }
        fnv64(&bytes)
    }
}

/// The state of a whole set: 0 for none, else FNV-1a of "<id> <state>\n"
/// per calendar, in order. The hello's answer says it (`outside=`).
pub fn state_of(calendars: &[OutsideCalendar]) -> u64 {
    state_of_states(calendars.iter().map(|c| (c.id, c.state())))
}

pub fn state_of_states(states: impl IntoIterator<Item = (u32, u64)>) -> u64 {
    let mut text = String::new();
    for (id, state) in states {
        text.push_str(&format!("{} {state:016x}\n", format_id(id)));
    }
    if text.is_empty() {
        0
    } else {
        fnv64(text.as_bytes())
    }
}

/// What `outside.txt` holds: the calendars, and how many events were left
/// out to stay under the device's limits.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Outside {
    pub calendars: Vec<OutsideCalendar>,
    pub trimmed: usize,
}

impl Outside {
    pub fn state(&self) -> u64 {
        state_of(&self.calendars)
    }
    pub fn event_count(&self) -> usize {
        self.calendars.iter().map(|c| c.events.len()).sum()
    }
}

// --- Built from what the front end read ------------------------------------------------------

/// `s` cut to at most `max` bytes at a character's edge, its first line only,
/// with tabs as spaces and the ends trimmed.
fn one_line(s: &str, max: usize) -> String {
    let line = s.split(['\n', '\r']).next().unwrap_or("").replace('\t', " ");
    let line = line.trim();
    let mut end = line.len().min(max);
    while !line.is_char_boundary(end) {
        end -= 1;
    }
    line[..end].trim_end().to_string()
}

/// "2026-12-08", a day from 2000 to 2099.
fn valid_day(s: &str) -> bool {
    let b = s.as_bytes();
    if b.len() != 10 || b[4] != b'-' || b[7] != b'-' {
        return false;
    }
    let num = |a: usize, z: usize| s[a..z].bytes().all(|c| c.is_ascii_digit()).then(|| s[a..z].parse::<u32>().ok()).flatten();
    match (num(0, 4), num(5, 7), num(8, 10)) {
        (Some(y), Some(m), Some(d)) => (2000..=2099).contains(&y) && (1..=12).contains(&m) && (1..=31).contains(&d),
        _ => false,
    }
}

/// "2026-12-08 09:30".
fn valid_time(s: &str) -> bool {
    let b = s.as_bytes();
    if b.len() != 16 || b[10] != b' ' || b[13] != b':' || !valid_day(&s[..10]) {
        return false;
    }
    let (h, m) = (&s[11..13], &s[14..16]);
    h.bytes().chain(m.bytes()).all(|c| c.is_ascii_digit())
        && h.parse::<u32>().map(|x| x < 24).unwrap_or(false)
        && m.parse::<u32>().map(|x| x < 60).unwrap_or(false)
}

/// An id from text: FNV-1a folded to 32 bits, never 0.
fn id_of(text: &str) -> u32 {
    let h = fnv64(text.as_bytes());
    match (h as u32) ^ ((h >> 32) as u32) {
        0 => 1,
        v => v,
    }
}

/// The calendars and events a front end read, given one at a time. Keys are
/// whatever stays the same from one read to the next (EventKit's calendar
/// identifier; an event's identifier and its occurrence's start), so the
/// ids made from them do too.
#[derive(Default)]
pub struct Builder {
    calendars: Vec<(String, OutsideCalendar)>,
    skipped: usize,
}

impl Builder {
    pub fn new() -> Builder {
        Builder::default()
    }

    /// A calendar; its events follow. False when there are as many as the
    /// device takes, or the key was given already.
    pub fn calendar(&mut self, key: &str, name: &str) -> bool {
        if self.calendars.len() >= MAX_CALENDARS || self.calendars.iter().any(|(k, _)| k == key) {
            return false;
        }
        let mut id = id_of(&format!("calendar\n{key}"));
        while self.calendars.iter().any(|(_, c)| c.id == id) {
            id = id_of(&format!("calendar\n{key}\n{id}"));
        }
        let name = match one_line(name, MAX_NAME) {
            n if n.is_empty() => "Calendar".to_string(),
            n => n,
        };
        self.calendars.push((key.to_string(), OutsideCalendar { id, name, events: Vec::new() }));
        true
    }

    /// An occurrence in the last calendar given. False (and nothing kept)
    /// when there is no calendar yet, or the times are not the device's form:
    /// both a day, or both a day and a time, the end not before the start.
    pub fn event(&mut self, key: &str, start: &str, end: &str, title: &str, location: &str) -> bool {
        let Some((cal_key, cal)) = self.calendars.last_mut() else {
            return false;
        };
        let timed = valid_time(start) && valid_time(end);
        let all_day = valid_day(start) && valid_day(end);
        if !(timed || all_day) || end < start {
            self.skipped += 1;
            return false;
        }
        let mut id = id_of(&format!("{cal_key}\n{key}"));
        while cal.events.iter().any(|e| e.id == id) {
            id = id_of(&format!("{cal_key}\n{key}\n{id}"));
        }
        let title = match one_line(title, MAX_TITLE) {
            t if t.is_empty() => "Untitled".to_string(),
            t => t,
        };
        let location = one_line(location, MAX_LOCATION);
        debug_assert!(valid_field_value(&location));
        cal.events.push(OutsideEvent { id, start: start.to_string(), end: end.to_string(), title, location });
        true
    }

    /// The set, each calendar's events by start, then end, then id; the
    /// farthest ones left out when the whole passes the device's limits.
    pub fn finish(self) -> Outside {
        let mut calendars: Vec<OutsideCalendar> = self.calendars.into_iter().map(|(_, c)| c).collect();
        for c in &mut calendars {
            c.events.sort_by(|a, b| (&a.start, &a.end, a.id).cmp(&(&b.start, &b.end, b.id)));
        }
        // Every event by start, across calendars: what fits is kept.
        let mut all: Vec<(&str, usize, usize, usize)> = Vec::new();
        for (ci, c) in calendars.iter().enumerate() {
            for (ei, e) in c.events.iter().enumerate() {
                all.push((e.start.as_str(), ci, ei, e.card_text().len() + 16));
            }
        }
        all.sort();
        let mut bytes: usize = calendars.iter().map(|c| c.name.len() + 64).sum();
        let mut keep = vec![Vec::new(); calendars.len()];
        let mut kept = 0;
        for &(_, ci, ei, n) in &all {
            if kept >= MAX_EVENTS || bytes + n > MAX_BYTES {
                break;
            }
            bytes += n;
            kept += 1;
            keep[ci].push(ei);
        }
        let trimmed = all.len() - kept;
        let calendars = calendars
            .into_iter()
            .zip(keep)
            .map(|(mut c, mut k)| {
                k.sort();
                let events = std::mem::take(&mut c.events);
                c.events = k.into_iter().map(|i| events[i].clone()).collect();
                c
            })
            .collect();
        Outside { calendars, trimmed }
    }
}

// --- The text: in outside.txt and on the wire ---------------------------------------------------

/// A calendar's first line: `calendar id=<id> state=<hash> events=<n> name=<name>`,
/// the name last since it may hold spaces.
pub fn calendar_line(c: &OutsideCalendar) -> String {
    format!("calendar id={} state={:016x} events={} name={}\n", format_id(c.id), c.state(), c.events.len(), c.name)
}

/// A calendar whole: its line, then each event as `event bytes=<n>`, the
/// card text and a LF.
pub fn calendar_text(c: &OutsideCalendar) -> String {
    let mut out = calendar_line(c);
    for e in &c.events {
        let t = e.card_text();
        out.push_str(&format!("event bytes={}\n", t.len()));
        out.push_str(&t);
        out.push('\n');
    }
    out
}

fn words(line: &str) -> Vec<&str> {
    line.split(' ').filter(|w| !w.is_empty()).collect()
}

fn value<'a>(line: &'a str, key: &str) -> Option<&'a str> {
    words(line).into_iter().skip(1).find_map(|w| w.strip_prefix(key).and_then(|r| r.strip_prefix('=')))
}

pub(crate) fn read_text_line(r: &mut impl BufRead) -> io::Result<String> {
    let mut buf = Vec::new();
    let mut limited = io::Read::take(&mut *r, 1024);
    let n = limited.read_until(b'\n', &mut buf)?;
    if n == 0 || buf.last() != Some(&b'\n') {
        return Err(io::Error::new(io::ErrorKind::UnexpectedEof, "the outside calendars ended early"));
    }
    buf.pop();
    String::from_utf8(buf).map_err(|_| bad("a line that is not UTF-8"))
}

/// Reads one calendar given its first line (calendar_text's form), checking
/// every event's hash and the calendar's state.
pub fn read_calendar(first: &str, r: &mut impl BufRead) -> io::Result<OutsideCalendar> {
    if !first.starts_with("calendar ") {
        return Err(bad("expected a calendar"));
    }
    let id = value(first, "id").and_then(parse_id).ok_or_else(|| bad("a calendar without an id"))?;
    let state = value(first, "state").and_then(|s| u64::from_str_radix(s, 16).ok()).ok_or_else(|| bad("no state"))?;
    let count: usize = value(first, "events").and_then(|s| s.parse().ok()).ok_or_else(|| bad("no events="))?;
    let name = first.find(" name=").map(|i| first[i + 6..].to_string()).ok_or_else(|| bad("no name="))?;
    if count > MAX_EVENTS {
        return Err(bad("too many events"));
    }
    let mut events = Vec::with_capacity(count);
    for _ in 0..count {
        let l = read_text_line(r)?;
        let n: usize = (l.starts_with("event ")).then(|| value(&l, "bytes")).flatten().and_then(|s| s.parse().ok()).ok_or_else(|| bad("expected an event"))?;
        if n > 64 * 1024 {
            return Err(bad("an event too large"));
        }
        let mut buf = vec![0; n + 1];
        r.read_exact(&mut buf)?;
        if buf.pop() != Some(b'\n') {
            return Err(bad("an event not followed by a line break"));
        }
        let text = String::from_utf8(buf).map_err(|_| bad("an event that is not UTF-8"))?;
        let card = Record::parse_card_text(&text).map_err(|e| bad(e.0))?;
        if card.hash != content_hash(&card.record.fields, &card.record.body) {
            return Err(bad("an event whose hash does not match"));
        }
        let field = |k: &str| card.record.fields.iter().find(|(key, _)| key == k).map(|(_, v)| v.clone());
        events.push(OutsideEvent {
            id: card.record.id,
            start: field("start").ok_or_else(|| bad("an event without a start"))?,
            end: field("end").ok_or_else(|| bad("an event without an end"))?,
            title: card.record.body.clone(),
            location: field(LOCATION_KEY).unwrap_or_default(),
        });
        let made = events.last().unwrap();
        if made.card_text() != text {
            return Err(bad("an event not in our form"));
        }
    }
    let c = OutsideCalendar { id, name, events };
    if c.state() != state {
        return Err(bad("a calendar whose state does not match"));
    }
    Ok(c)
}

const FIRST_LINE: &str = "pxos outside 1";

pub fn file_text(o: &Outside) -> String {
    let mut out = format!(
        "{FIRST_LINE}\nstate: {:016x}\ncalendars: {}\nevents: {}\ntrimmed: {}\n\n",
        o.state(),
        o.calendars.len(),
        o.event_count(),
        o.trimmed
    );
    for c in &o.calendars {
        out.push_str(&calendar_text(c));
    }
    out.push_str("end\n");
    out
}

pub fn parse_file(text: &str) -> io::Result<Outside> {
    let mut r = io::Cursor::new(text.as_bytes());
    if read_text_line(&mut r)? != FIRST_LINE {
        return Err(bad("not an outside calendars file"));
    }
    let mut trimmed = 0;
    loop {
        let l = read_text_line(&mut r)?;
        if l.is_empty() {
            break;
        }
        if let Some(v) = l.strip_prefix("trimmed: ") {
            trimmed = v.parse().map_err(|_| bad("trimmed is not a number"))?;
        }
    }
    let mut calendars = Vec::new();
    loop {
        let l = read_text_line(&mut r)?;
        if l == "end" {
            break;
        }
        calendars.push(read_calendar(&l, &mut r)?);
    }
    Ok(Outside { calendars, trimmed })
}

/// What `outside.txt` in `dir` holds; none when it is not there.
pub fn load(dir: &Path) -> io::Result<Outside> {
    match fs::read_to_string(dir.join(OUTSIDE_FILE)) {
        Ok(t) => parse_file(&t),
        Err(e) if e.kind() == io::ErrorKind::NotFound => Ok(Outside::default()),
        Err(e) => Err(e),
    }
}

/// Keeps `o` as `outside.txt` (its owner's only), or removes the file when
/// it holds no calendar. True when it changed what the file held.
pub fn save(dir: &Path, o: &Outside) -> io::Result<bool> {
    let path = dir.join(OUTSIDE_FILE);
    let before = fs::read_to_string(&path).ok();
    if o.calendars.is_empty() && o.trimmed == 0 {
        if before.is_some() {
            fs::remove_file(&path)?;
            return Ok(true);
        }
        return Ok(false);
    }
    let text = file_text(o);
    if before.as_deref() == Some(text.as_str()) {
        return Ok(false);
    }
    write_private(&path, &text)?;
    Ok(true)
}

/// The state the hello's answer names: 0 when none is kept, or the file does
/// not read (then the device is sent nothing, and keeps what it has).
pub fn state_in(dir: &Path) -> u64 {
    load(dir).map(|o| o.state()).unwrap_or(0)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn sample() -> Outside {
        let mut b = Builder::new();
        assert!(b.calendar("cal-work", "Work"));
        assert!(b.event("standup@2026-12-08 09:30", "2026-12-08 09:30", "2026-12-08 09:45", "Standup", "Room 4"));
        assert!(b.event("offsite@2026-12-10", "2026-12-10", "2026-12-11", "Offsite", ""));
        assert!(b.calendar("cal-home", "Home\nsecond line"));
        assert!(b.event("x@1", "2026-12-09 19:00", "2026-12-09 21:00", "  Dinner\nnote  ", ""));
        assert!(!b.event("bad", "2026-12-09 19:00", "2026-12-09", "Mixed", ""));
        assert!(!b.event("bad", "2026-12-09 19:00", "2026-12-09 18:00", "Backwards", ""));
        b.finish()
    }

    #[test]
    fn built_ids_and_states_stay_put() {
        let a = sample();
        let b = sample();
        assert_eq!(a, b);
        assert_eq!(a.calendars[1].name, "Home");
        assert_eq!(a.calendars[1].events[0].title, "Dinner");
        assert_ne!(a.state(), 0);
        assert_eq!(state_of(&[]), 0);
        assert_eq!(a.event_count(), 3);
    }

    #[test]
    fn the_file_reads_back_and_checks() {
        let a = sample();
        let text = file_text(&a);
        assert_eq!(parse_file(&text).unwrap(), a);
        // A title changed without its hash: refused.
        assert!(parse_file(&text.replacen("Standup", "Standuq", 1)).is_err());
    }

    #[test]
    fn the_farthest_are_left_out_past_the_limit() {
        let mut b = Builder::new();
        b.calendar("c", "C");
        for i in 0..(MAX_EVENTS + 5) {
            let day = 1 + i / 100;
            let minute = i % 100;
            b.event(&format!("e{i}"), &format!("2027-01-{:02} 10:{:02}", day.min(28), minute % 60), &format!("2027-01-{:02} 11:00", day.min(28)), "T", "");
        }
        let o = b.finish();
        assert_eq!(o.event_count(), MAX_EVENTS);
        assert_eq!(o.trimmed, 5);
    }
}
