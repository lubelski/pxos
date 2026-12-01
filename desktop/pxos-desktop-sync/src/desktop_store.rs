//! The desktop's own copy of the memos, and for each device store the last
//! agreed state: what both sides held after the last sync. Kept as plain
//! text in one folder:
//!
//! ```text
//! desktop.txt           pxos desktop / id: 0d0d0d0d
//! memos.txt             every memo, each as its card text (the desktop's
//!                       own revision in its rev line), in list order
//! agreed-5eed0001.txt   one per device store: how far the desktop has
//!                       caught up (since), then "<id> <rev> <hash>" for each
//!                       record both sides held, rev being the device's
//! ```
//!
//! Each file is written whole to a temp file and renamed over the old one.
//! A session saves memos.txt first and the store's agreed file second;
//! a cut between the two leaves records newer than the agreed state, which
//! the next session settles by comparing content (docs/sync.md).
//!
//! Keeping every past version of a record later would add a folder beside
//! these (one file per id and desktop revision) without changing them.

use std::collections::BTreeMap;
use std::fs;
use std::io;
use std::path::{Path, PathBuf};

use crate::record::{fnv64, format_id, parse_id, Record};

/// What both sides held for one record after the last sync: the device's
/// revision and the content hash. A hash of 0 means the desktop knows the
/// device's revision but not what it holds (a write it refused).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Agreed {
    pub rev: u32,
    pub hash: u64,
}

/// The last agreed state with one device store.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Agreement {
    /// The device's sequence number the desktop has acknowledged.
    pub since: u32,
    pub records: BTreeMap<u32, Agreed>,
}

#[derive(Debug)]
pub struct DesktopStore {
    dir: PathBuf,
    pub desktop_id: u32,
    /// In list order: the order they were added here.
    pub records: Vec<Record>,
    /// By device store id.
    pub agreements: BTreeMap<u32, Agreement>,
}

fn invalid(why: &str) -> io::Error {
    io::Error::new(io::ErrorKind::InvalidData, why.to_string())
}

/// A new id that is none of `taken`, from the clock and the process's
/// random hash keys.
pub fn random_id(taken: impl Fn(u32) -> bool) -> u32 {
    use std::collections::hash_map::RandomState;
    use std::hash::{BuildHasher, Hasher};
    let nanos = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map(|d| d.as_nanos())
        .unwrap_or(0);
    let mut n = 0u64;
    loop {
        let mut h = RandomState::new().build_hasher();
        h.write_u128(nanos);
        h.write_u64(n);
        let id = h.finish() as u32;
        if id != 0 && !taken(id) {
            return id;
        }
        n += 1;
    }
}

/// The id for the desktop's side of a conflict, made from the store, the
/// record and the desktop's content, so a session cut off and retried picks
/// the same one and the copy is not made twice.
pub fn copy_id(store: u32, id: u32, hash: u64) -> u32 {
    let mut bytes = Vec::with_capacity(16);
    bytes.extend_from_slice(&store.to_le_bytes());
    bytes.extend_from_slice(&id.to_le_bytes());
    bytes.extend_from_slice(&hash.to_le_bytes());
    let h = fnv64(&bytes);
    let v = (h as u32) ^ ((h >> 32) as u32);
    if v == 0 { 1 } else { v }
}

fn write_whole(path: &Path, text: &str) -> io::Result<()> {
    let tmp = path.with_extension("tmp");
    fs::write(&tmp, text)?;
    fs::rename(&tmp, path)
}

const RECORDS_FILE: &str = "memos.txt";
const DESKTOP_FILE: &str = "desktop.txt";

impl DesktopStore {
    /// Opens the folder, making it and a desktop id on first use.
    pub fn open(dir: &Path) -> io::Result<DesktopStore> {
        fs::create_dir_all(dir)?;
        let mut store = DesktopStore {
            dir: dir.to_path_buf(),
            desktop_id: 0,
            records: Vec::new(),
            agreements: BTreeMap::new(),
        };
        let desktop = dir.join(DESKTOP_FILE);
        if desktop.exists() {
            let text = fs::read_to_string(&desktop)?;
            let mut lines = text.lines();
            if lines.next() != Some("pxos desktop") {
                return Err(invalid("desktop.txt is not ours"));
            }
            store.desktop_id = lines
                .next()
                .and_then(|l| l.strip_prefix("id: "))
                .and_then(parse_id)
                .ok_or_else(|| invalid("desktop.txt has no id"))?;
        } else {
            store.desktop_id = random_id(|_| false);
            write_whole(&desktop, &format!("pxos desktop\nid: {}\n", format_id(store.desktop_id)))?;
        }
        let records = dir.join(RECORDS_FILE);
        if records.exists() {
            store.records = parse_records(&fs::read_to_string(&records)?)?;
        }
        for entry in fs::read_dir(dir)? {
            let name = entry?.file_name().to_string_lossy().to_string();
            if let Some(id) = name.strip_prefix("agreed-").and_then(|n| n.strip_suffix(".txt")).and_then(parse_id) {
                let text = fs::read_to_string(dir.join(&name))?;
                store.agreements.insert(id, parse_agreement(&text, id)?);
            }
        }
        Ok(store)
    }

    pub fn dir(&self) -> &Path {
        &self.dir
    }

    pub fn find(&self, id: u32) -> Option<&Record> {
        self.records.iter().find(|r| r.id == id)
    }

    pub fn agreement(&self, store: u32) -> Agreement {
        self.agreements.get(&store).cloned().unwrap_or_default()
    }

    /// A new memo, with a new id, at the end of the list.
    pub fn add(&mut self, body: &str) -> u32 {
        let id = random_id(|id| self.known(id));
        self.records.push(Record {
            id,
            v: 1,
            rev: 1,
            created: None,
            modified: None,
            fields: Vec::new(),
            body: body.to_string(),
        });
        id
    }

    /// An id this desktop holds, or has agreed with any store.
    pub fn known(&self, id: u32) -> bool {
        self.find(id).is_some() || self.agreements.values().any(|a| a.records.contains_key(&id))
    }

    /// Memo `id`'s text, its fields kept. False when there is no such memo.
    pub fn edit(&mut self, id: u32, body: &str) -> bool {
        match self.records.iter_mut().find(|r| r.id == id) {
            Some(r) => {
                if r.body != body {
                    r.body = body.to_string();
                    r.rev += 1;
                }
                true
            }
            None => false,
        }
    }

    /// Removes memo `id`. Its agreed state stays, which is how the next sync
    /// knows the desktop deleted it.
    pub fn delete(&mut self, id: u32) -> bool {
        let before = self.records.len();
        self.records.retain(|r| r.id != id);
        self.records.len() != before
    }

    pub fn records_text(&self) -> String {
        records_text(&self.records)
    }

    /// Writes the memos, then every store's agreed state.
    pub fn save(&self) -> io::Result<()> {
        write_whole(&self.dir.join(RECORDS_FILE), &self.records_text())?;
        for (store, a) in &self.agreements {
            write_whole(&self.dir.join(format!("agreed-{}.txt", format_id(*store))), &agreement_text(*store, a))?;
        }
        Ok(())
    }
}

/// The memos file: a first line, then each memo's card text after a line
/// naming it and its length in bytes, then an end line, as the device's
/// snapshot files are (docs/storage.md, "Snapshots").
pub fn records_text(records: &[Record]) -> String {
    let mut out = format!("pxos desktop memos, {} records\n\n", records.len());
    for r in records {
        let card = r.card_text();
        out.push_str(&format!("--- {}, {} bytes ---\n", format_id(r.id), card.len()));
        out.push_str(&card);
        out.push('\n');
    }
    out.push_str("--- end ---\n");
    out
}

pub fn parse_records(text: &str) -> io::Result<Vec<Record>> {
    let rest = text
        .strip_prefix("pxos desktop memos, ")
        .ok_or_else(|| invalid("memos.txt is not ours"))?;
    let mut pos = rest.find("\n\n").ok_or_else(|| invalid("memos.txt has no blank line"))? + 2;
    let mut out = Vec::new();
    loop {
        let line_end = rest[pos..].find('\n').ok_or_else(|| invalid("memos.txt is cut off"))? + pos;
        let line = &rest[pos..line_end];
        if line == "--- end ---" {
            return Ok(out);
        }
        let n: usize = line
            .strip_prefix("--- ")
            .and_then(|l| l.strip_suffix(" bytes ---"))
            .and_then(|l| l.split_once(", "))
            .and_then(|(_, n)| n.parse().ok())
            .ok_or_else(|| invalid("memos.txt has a bad separator"))?;
        let start = line_end + 1;
        let card = rest.get(start..start + n).ok_or_else(|| invalid("memos.txt is cut off"))?;
        let parsed = Record::parse_card_text(card).map_err(|e| invalid(&e.0))?;
        out.push(parsed.record);
        pos = start + n + 1;
    }
}

pub fn agreement_text(store: u32, a: &Agreement) -> String {
    let mut out = format!("pxos agreed\nstore: {}\nsince: {}\n", format_id(store), a.since);
    for (id, s) in &a.records {
        out.push_str(&format!("{} {} {:016x}\n", format_id(*id), s.rev, s.hash));
    }
    out
}

pub fn parse_agreement(text: &str, store: u32) -> io::Result<Agreement> {
    let mut lines = text.lines();
    if lines.next() != Some("pxos agreed") || lines.next() != Some(format!("store: {}", format_id(store)).as_str()) {
        return Err(invalid("an agreed file is not ours"));
    }
    let since = lines
        .next()
        .and_then(|l| l.strip_prefix("since: "))
        .and_then(|n| n.parse().ok())
        .ok_or_else(|| invalid("an agreed file has no since line"))?;
    let mut a = Agreement { since, records: BTreeMap::new() };
    for line in lines {
        let mut w = line.split(' ');
        let (Some(id), Some(rev), Some(hash), None) = (w.next(), w.next(), w.next(), w.next()) else {
            return Err(invalid("an agreed line is not \"id rev hash\""));
        };
        let id = parse_id(id).ok_or_else(|| invalid("an agreed line's id"))?;
        let rev = rev.parse().map_err(|_| invalid("an agreed line's rev"))?;
        let hash = u64::from_str_radix(hash, 16).map_err(|_| invalid("an agreed line's hash"))?;
        a.records.insert(id, Agreed { rev, hash });
    }
    Ok(a)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn files_round_trip() {
        let dir = std::env::temp_dir().join(format!("pxos-desktop-store-test-{}", std::process::id()));
        let _ = fs::remove_dir_all(&dir);
        let mut s = DesktopStore::open(&dir).unwrap();
        let a = s.add("Alpha\n--- end ---\nmore");
        let b = s.add("");
        assert!(s.edit(a, "Alpha\n--- end ---\nmore, edited"));
        let mut ag = Agreement { since: 12, ..Default::default() };
        ag.records.insert(b, Agreed { rev: 3, hash: 0x1234 });
        s.agreements.insert(0x5eed0001, ag.clone());
        s.save().unwrap();
        let again = DesktopStore::open(&dir).unwrap();
        assert_eq!(again.desktop_id, s.desktop_id);
        assert_eq!(again.records, s.records);
        assert_eq!(again.agreement(0x5eed0001), ag);
        assert_eq!(again.agreement(0x0000_0002), Agreement::default());
        fs::remove_dir_all(&dir).unwrap();
    }
}
