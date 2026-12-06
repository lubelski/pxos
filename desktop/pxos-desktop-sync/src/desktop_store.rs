//! The desktop's own copy of the memos and their category names, and for
//! each device store the last agreed state: what both sides held after the
//! last sync. Kept as plain text in one folder:
//!
//! ```text
//! desktop.txt           pxos desktop / format: 2 / id: 0d0d0d0d
//! memos.txt             every memo, each as its card text (the desktop's
//!                       own revision in its rev line, its category by
//!                       name), in list order
//! categories.txt        the category names: "<number> <name>" each, the
//!                       device's number, or 0 for a name the device has
//!                       not had yet
//! agreed-5eed0001.txt   one per device store: how far the desktop has
//!                       caught up (since), "memo <id> <rev> <hash>
//!                       <category>" for each memo both sides held (rev the
//!                       device's, hash its content without the category),
//!                       and "category <number> <name>" for each name
//! device-5eed0001.txt   what that device said in its last hello: its sync
//!                       version and its firmware, kept even when the
//!                       versions differ, for a front end to show
//! ```
//!
//! Each file is written whole to a temp file and renamed over the old one.
//! A session saves memos.txt, categories.txt, then the store's agreed file;
//! a cut between them leaves records newer than the agreed state, which the
//! next session settles by comparing content (docs/sync.md).
//!
//! Keeping every past version of a record later would add a folder beside
//! these (one file per id and desktop revision) without changing them.

use std::collections::BTreeMap;
use std::fs;
use std::io;
use std::path::{Path, PathBuf};

use crate::pairing::Pairing;
use crate::record::{fnv64, format_id, parse_id, Record};

/// The folder's format. A folder of another format is refused, not read:
/// 1 was the first sync probe's, whose memos named categories by the
/// device's number.
pub const FOLDER_FORMAT: u32 = 2;

/// At most this many category names, as on the device.
pub const MAX_CATEGORIES: usize = 15;
/// Characters in a category's name.
pub const MAX_CATEGORY_NAME: usize = 15;

/// What both sides held for one memo after the last sync: the device's
/// revision, the hash of its content without the category, and the
/// category's name ("" for Unfiled). A hash of 0 means the desktop knows
/// the device's revision but not what it holds (a write it refused).
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Agreed {
    pub rev: u32,
    pub hash: u64,
    pub category: String,
}

/// The last agreed state with one device store.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Agreement {
    /// The device's sequence number the desktop has acknowledged.
    pub since: u32,
    pub records: BTreeMap<u32, Agreed>,
    /// The category names both sides held, by the device's number.
    pub categories: BTreeMap<u32, String>,
}

/// A category name on the desktop, with the device's number for it, or 0
/// for one the device has not had yet.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct DesktopCategory {
    pub number: u32,
    pub name: String,
}

/// What a device said of itself in its last hello.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct DeviceInfo {
    pub sync_version: u32,
    pub firmware: String,
    /// When a session with it last finished, by this computer's clock, in
    /// seconds since 1970. For display only: no clock is ever compared.
    pub last_sync: Option<u64>,
}

/// A memo kept twice: both sides changed it in one sync. The device's
/// version kept the id; the desktop's became a new memo. The device shows
/// two memos; the desktop remembers that they belong together until a
/// person resolves it, or either is deleted, or the two become the same.
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
pub struct Pair {
    /// The memo with the device's version.
    pub device: u32,
    /// The memo with the desktop's version.
    pub desktop: u32,
}

#[derive(Debug)]
pub struct DesktopStore {
    dir: PathBuf,
    pub desktop_id: u32,
    /// In list order: the order they were added here.
    pub records: Vec<Record>,
    /// A to Z, ignoring case.
    pub categories: Vec<DesktopCategory>,
    /// By device store id.
    pub agreements: BTreeMap<u32, Agreement>,
    /// By device store id.
    pub devices: BTreeMap<u32, DeviceInfo>,
    /// Memos kept twice, not yet resolved.
    pub pairs: Vec<Pair>,
    /// The device this desktop is paired with, if any (`pairing.txt`, its owner's only):
    /// the one device it syncs with (docs/sync.md, "Pairing and sealed sessions").
    pub pairing: Option<Pairing>,
}

fn invalid(why: &str) -> io::Error {
    io::Error::new(io::ErrorKind::InvalidData, why.to_string())
}

/// Equal ignoring ASCII case, as the device compares names.
pub fn same_name(a: &str, b: &str) -> bool {
    a.eq_ignore_ascii_case(b)
}

/// A name a person may give: not empty once trimmed, at most 15
/// characters, no control characters, not All or Unfiled.
pub fn valid_category_name(name: &str) -> bool {
    let n = name.trim();
    !n.is_empty()
        && n.chars().count() <= MAX_CATEGORY_NAME
        && !n.chars().any(|c| c.is_control())
        && !same_name(n, "All")
        && !same_name(n, "Unfiled")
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
    if v == 0 {
        1
    } else {
        v
    }
}

fn write_whole(path: &Path, text: &str) -> io::Result<()> {
    let tmp = path.with_extension("tmp");
    fs::write(&tmp, text)?;
    fs::rename(&tmp, path)
}

/// As write_whole, the file made readable and writable by its owner only before anything
/// is written to it (on Unix; elsewhere the folder's own permissions hold).
pub(crate) fn write_private(path: &Path, text: &str) -> io::Result<()> {
    let tmp = path.with_extension("tmp");
    let _ = fs::remove_file(&tmp);
    let mut o = fs::OpenOptions::new();
    o.write(true).create_new(true);
    #[cfg(unix)]
    std::os::unix::fs::OpenOptionsExt::mode(&mut o, 0o600);
    let mut f = o.open(&tmp)?;
    std::io::Write::write_all(&mut f, text.as_bytes())?;
    f.sync_all()?;
    fs::rename(&tmp, path)
}

const RECORDS_FILE: &str = "memos.txt";
const CATEGORIES_FILE: &str = "categories.txt";
const DESKTOP_FILE: &str = "desktop.txt";
const PAIRS_FILE: &str = "pairs.txt";
const PAIRING_FILE: &str = "pairing.txt";
/// Before pairing, PxOS Sync accepted the first device store it met, recorded here. A
/// pairing replaces it; forgetting removes it.
const ACCEPTED_FILE: &str = "accepted-device.txt";

impl DesktopStore {
    /// Opens the folder, making it and a desktop id on first use. A folder
    /// of another format is refused with an error that says so.
    pub fn open(dir: &Path) -> io::Result<DesktopStore> {
        fs::create_dir_all(dir)?;
        let mut store = DesktopStore {
            dir: dir.to_path_buf(),
            desktop_id: 0,
            records: Vec::new(),
            categories: Vec::new(),
            agreements: BTreeMap::new(),
            devices: BTreeMap::new(),
            pairs: Vec::new(),
            pairing: None,
        };
        let desktop = dir.join(DESKTOP_FILE);
        if desktop.exists() {
            let text = fs::read_to_string(&desktop)?;
            let mut lines = text.lines();
            if lines.next() != Some("pxos desktop") {
                return Err(invalid("desktop.txt is not ours"));
            }
            let mut format = 1;
            for line in lines {
                if let Some(f) = line.strip_prefix("format: ") {
                    format = f.parse().map_err(|_| invalid("desktop.txt has a bad format line"))?;
                } else if let Some(id) = line.strip_prefix("id: ") {
                    store.desktop_id = parse_id(id).ok_or_else(|| invalid("desktop.txt has a bad id"))?;
                }
            }
            if format != FOLDER_FORMAT {
                return Err(invalid(&format!(
                    "this folder is format {format}, made by {} pxos-desktop; this one reads format {FOLDER_FORMAT}. \
                     Move the folder aside and sync again: the device holds every memo",
                    if format < FOLDER_FORMAT { "an older" } else { "a newer" }
                )));
            }
            if store.desktop_id == 0 {
                return Err(invalid("desktop.txt has no id"));
            }
        } else {
            store.desktop_id = random_id(|_| false);
            write_whole(
                &desktop,
                &format!("pxos desktop\nformat: {FOLDER_FORMAT}\nid: {}\n", format_id(store.desktop_id)),
            )?;
        }
        let records = dir.join(RECORDS_FILE);
        if records.exists() {
            store.records = parse_records(&fs::read_to_string(&records)?)?;
        }
        let cats = dir.join(CATEGORIES_FILE);
        if cats.exists() {
            store.categories = parse_categories(&fs::read_to_string(&cats)?)?;
        }
        let pairing = dir.join(PAIRING_FILE);
        if pairing.exists() {
            store.pairing = Some(Pairing::parse(&fs::read_to_string(&pairing)?)?);
        }
        let pairs = dir.join(PAIRS_FILE);
        if pairs.exists() {
            store.pairs = parse_pairs(&fs::read_to_string(&pairs)?)?;
        }
        for entry in fs::read_dir(dir)? {
            let name = entry?.file_name().to_string_lossy().to_string();
            if let Some(id) = name.strip_prefix("agreed-").and_then(|n| n.strip_suffix(".txt")).and_then(parse_id) {
                let text = fs::read_to_string(dir.join(&name))?;
                store.agreements.insert(id, parse_agreement(&text, id)?);
            } else if let Some(id) = name.strip_prefix("device-").and_then(|n| n.strip_suffix(".txt")).and_then(parse_id)
            {
                let text = fs::read_to_string(dir.join(&name))?;
                store.devices.insert(id, parse_device(&text));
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

    // --- Categories ---

    pub fn find_category(&self, name: &str) -> Option<&DesktopCategory> {
        self.categories.iter().find(|c| same_name(&c.name, name.trim()))
    }

    fn sort_categories(&mut self) {
        self.categories.sort_by_key(|c| c.name.to_ascii_lowercase());
    }

    /// A new name. False when it is not valid, is held already (ignoring
    /// case), or there are 15.
    pub fn add_category(&mut self, name: &str) -> bool {
        if !valid_category_name(name) || self.find_category(name).is_some() || self.categories.len() >= MAX_CATEGORIES {
            return false;
        }
        self.categories.push(DesktopCategory { number: 0, name: name.trim().to_string() });
        self.sort_categories();
        true
    }

    /// Renames `old` to `new`, and the memos filed under it with it. A
    /// change of case alone is a rename.
    pub fn rename_category(&mut self, old: &str, new: &str) -> bool {
        let new = new.trim();
        let Some(i) = self.categories.iter().position(|c| same_name(&c.name, old.trim())) else {
            return false;
        };
        if !valid_category_name(new) || self.categories.iter().enumerate().any(|(j, c)| j != i && same_name(&c.name, new)) {
            return false;
        }
        let from = std::mem::replace(&mut self.categories[i].name, new.to_string());
        for r in self.records.iter_mut().filter(|r| r.category() == from) {
            r.set_category(new);
        }
        self.sort_categories();
        true
    }

    /// Deletes a name, as the device does: its memos move to Unfiled first
    /// (a change to each, which the next sync sends).
    pub fn delete_category(&mut self, name: &str) -> bool {
        let Some(i) = self.categories.iter().position(|c| same_name(&c.name, name.trim())) else {
            return false;
        };
        let gone = self.categories.remove(i).name;
        for r in self.records.iter_mut().filter(|r| r.category() == gone) {
            r.set_category("");
            r.rev += 1;
        }
        true
    }

    /// Moves every memo filed under `from` into `into` and deletes `from`,
    /// as the device's Rename onto a name that exists does. False when
    /// either is not held, or they are the same.
    pub fn merge_category(&mut self, from: &str, into: &str) -> bool {
        let (Some(f), Some(t)) = (self.find_category(from).cloned(), self.find_category(into).cloned()) else {
            return false;
        };
        if f.name == t.name {
            return false;
        }
        for r in self.records.iter_mut().filter(|r| r.category() == f.name) {
            r.set_category(&t.name);
            r.rev += 1;
        }
        self.categories.retain(|c| c.name != f.name);
        true
    }

    /// Files memo `id` under `name`, or Unfiled for "" or "Unfiled". False
    /// when there is no such memo or name.
    pub fn file(&mut self, id: u32, name: &str) -> bool {
        let to = if name.trim().is_empty() || same_name(name.trim(), "Unfiled") {
            String::new()
        } else {
            match self.find_category(name) {
                Some(c) => c.name.clone(),
                None => return false,
            }
        };
        match self.records.iter_mut().find(|r| r.id == id) {
            Some(r) => {
                if r.category() != to {
                    r.set_category(&to);
                    r.rev += 1;
                }
                true
            }
            None => false,
        }
    }

    /// How many changes wait for device store `store`'s next sync: memos
    /// new or changed here since the last agreed state, memos deleted here,
    /// and names the device has not had or holds under another name.
    pub fn pending(&self, store: u32) -> usize {
        let a = self.agreements.get(&store).cloned().unwrap_or_default();
        let memos = self
            .records
            .iter()
            .filter(|r| a.records.get(&r.id).map(|x| (x.hash, x.category.as_str())) != Some((r.content_hash(), r.category())))
            // A new memo still empty does not go (reconcile.rs).
            .filter(|r| !(r.body.is_empty() && !a.records.contains_key(&r.id)))
            .count();
        let deleted = a.records.keys().filter(|id| self.find(**id).is_none()).count();
        let names = self
            .categories
            .iter()
            .filter(|c| c.number == 0 || a.categories.get(&c.number) != Some(&c.name))
            .count();
        let names_deleted = a.categories.keys().filter(|n| !self.categories.iter().any(|c| c.number == **n)).count();
        memos + deleted + names + names_deleted
    }

    // --- Pairs ---

    /// Ends the pairs that ended by themselves: either memo deleted, or the
    /// two the same again (content and category).
    pub fn prune_pairs(&mut self) {
        let records = &self.records;
        let same = |a: &Record, b: &Record| a.content_hash() == b.content_hash() && a.category() == b.category();
        self.pairs.retain(|p| match (records.iter().find(|r| r.id == p.device), records.iter().find(|r| r.id == p.desktop)) {
            (Some(a), Some(b)) => !same(a, b),
            _ => false,
        });
    }

    /// Records pairs made by a session, once each.
    pub fn add_pairs(&mut self, pairs: &[(u32, u32)]) {
        for &(device, desktop) in pairs {
            let p = Pair { device, desktop };
            if !self.pairs.contains(&p) {
                self.pairs.push(p);
            }
        }
    }

    /// The pair `id` is in (either memo's id).
    pub fn find_pair(&self, id: u32) -> Option<Pair> {
        self.pairs.iter().copied().find(|p| p.device == id || p.desktop == id)
    }

    /// Resolves a pair by keeping memo `keep` (either of the two): the
    /// other is deleted, which the next sync carries to the device. False
    /// when `keep` is in no pair.
    pub fn keep_one(&mut self, keep: u32) -> bool {
        let Some(p) = self.find_pair(keep) else {
            return false;
        };
        let other = if p.device == keep { p.desktop } else { p.device };
        self.delete(other);
        self.pairs.retain(|x| *x != p);
        true
    }

    /// Resolves a pair by keeping both memos: the pair is forgotten.
    pub fn keep_both(&mut self, id: u32) -> bool {
        let Some(p) = self.find_pair(id) else {
            return false;
        };
        self.pairs.retain(|x| *x != p);
        true
    }

    pub fn records_text(&self) -> String {
        records_text(&self.records)
    }

    /// Keeps `pairing` as the one device this desktop syncs with, replacing any other, or
    /// forgets it (`None`). Written at once, readable by this computer's user only.
    pub fn set_pairing(&mut self, pairing: Option<Pairing>) -> io::Result<()> {
        let path = self.dir.join(PAIRING_FILE);
        match &pairing {
            Some(p) => write_private(&path, &p.text())?,
            None => {
                if path.exists() {
                    fs::remove_file(&path)?;
                }
            }
        }
        let accepted = self.dir.join(ACCEPTED_FILE);
        if accepted.exists() {
            fs::remove_file(&accepted)?;
        }
        self.pairing = pairing;
        Ok(())
    }

    /// Records what a device said in its hello.
    pub fn save_device(&mut self, store: u32, info: DeviceInfo) -> io::Result<()> {
        write_whole(&self.dir.join(format!("device-{}.txt", format_id(store))), &device_text(store, &info))?;
        self.devices.insert(store, info);
        Ok(())
    }

    /// Writes the memos, the names, then every store's agreed state.
    pub fn save(&self) -> io::Result<()> {
        write_whole(&self.dir.join(RECORDS_FILE), &self.records_text())?;
        write_whole(&self.dir.join(CATEGORIES_FILE), &categories_text(&self.categories))?;
        write_whole(&self.dir.join(PAIRS_FILE), &pairs_text(&self.pairs))?;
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

pub fn categories_text(cats: &[DesktopCategory]) -> String {
    let mut out = String::from("pxos desktop categories\n");
    for c in cats {
        out.push_str(&format!("{} {}\n", c.number, c.name));
    }
    out
}

pub fn parse_categories(text: &str) -> io::Result<Vec<DesktopCategory>> {
    let mut lines = text.lines();
    if lines.next() != Some("pxos desktop categories") {
        return Err(invalid("categories.txt is not ours"));
    }
    lines
        .map(|l| {
            let (n, name) = l.split_once(' ').ok_or_else(|| invalid("a categories.txt line"))?;
            Ok(DesktopCategory { number: n.parse().map_err(|_| invalid("a category's number"))?, name: name.to_string() })
        })
        .collect()
}

pub fn pairs_text(pairs: &[Pair]) -> String {
    let mut out = String::from("pxos desktop pairs\n");
    for p in pairs {
        out.push_str(&format!("{} {}\n", format_id(p.device), format_id(p.desktop)));
    }
    out
}

pub fn parse_pairs(text: &str) -> io::Result<Vec<Pair>> {
    let mut lines = text.lines();
    if lines.next() != Some("pxos desktop pairs") {
        return Err(invalid("pairs.txt is not ours"));
    }
    lines
        .map(|l| {
            let (a, b) = l.split_once(' ').ok_or_else(|| invalid("a pairs.txt line"))?;
            Ok(Pair {
                device: parse_id(a).ok_or_else(|| invalid("a pair's id"))?,
                desktop: parse_id(b).ok_or_else(|| invalid("a pair's id"))?,
            })
        })
        .collect()
}

pub fn agreement_text(store: u32, a: &Agreement) -> String {
    let mut out = format!("pxos agreed 2\nstore: {}\nsince: {}\n", format_id(store), a.since);
    for (id, s) in &a.records {
        out.push_str(&format!("memo {} {} {:016x} {}\n", format_id(*id), s.rev, s.hash, s.category));
    }
    for (n, name) in &a.categories {
        out.push_str(&format!("category {n} {name}\n"));
    }
    out
}

pub fn parse_agreement(text: &str, store: u32) -> io::Result<Agreement> {
    let mut lines = text.lines();
    if lines.next() != Some("pxos agreed 2") || lines.next() != Some(format!("store: {}", format_id(store)).as_str()) {
        return Err(invalid("an agreed file is not ours, or of another format"));
    }
    let since = lines
        .next()
        .and_then(|l| l.strip_prefix("since: "))
        .and_then(|n| n.parse().ok())
        .ok_or_else(|| invalid("an agreed file has no since line"))?;
    let mut a = Agreement { since, ..Default::default() };
    for line in lines {
        if let Some(rest) = line.strip_prefix("memo ") {
            let mut w = rest.splitn(4, ' ');
            let (Some(id), Some(rev), Some(hash)) = (w.next(), w.next(), w.next()) else {
                return Err(invalid("an agreed memo line"));
            };
            let category = w.next().unwrap_or("").to_string();
            let id = parse_id(id).ok_or_else(|| invalid("an agreed line's id"))?;
            let rev = rev.parse().map_err(|_| invalid("an agreed line's rev"))?;
            let hash = u64::from_str_radix(hash, 16).map_err(|_| invalid("an agreed line's hash"))?;
            a.records.insert(id, Agreed { rev, hash, category });
        } else if let Some(rest) = line.strip_prefix("category ") {
            let (n, name) = rest.split_once(' ').ok_or_else(|| invalid("an agreed category line"))?;
            a.categories.insert(n.parse().map_err(|_| invalid("an agreed category's number"))?, name.to_string());
        } else {
            return Err(invalid("an agreed line that is neither memo nor category"));
        }
    }
    Ok(a)
}

pub fn device_text(store: u32, d: &DeviceInfo) -> String {
    let mut out = format!("pxos device\nstore: {}\nsync: {}\nfirmware: {}\n", format_id(store), d.sync_version, d.firmware);
    if let Some(t) = d.last_sync {
        out.push_str(&format!("last-sync: {t}\n"));
    }
    out
}

fn parse_device(text: &str) -> DeviceInfo {
    let mut d = DeviceInfo::default();
    for line in text.lines() {
        if let Some(v) = line.strip_prefix("sync: ") {
            d.sync_version = v.parse().unwrap_or(0);
        } else if let Some(v) = line.strip_prefix("firmware: ") {
            d.firmware = v.to_string();
        } else if let Some(v) = line.strip_prefix("last-sync: ") {
            d.last_sync = v.parse().ok();
        }
    }
    d
}

#[cfg(test)]
mod tests {
    use super::*;

    fn temp(name: &str) -> PathBuf {
        let dir = std::env::temp_dir().join(format!("pxos-desktop-{name}-{}", std::process::id()));
        let _ = fs::remove_dir_all(&dir);
        dir
    }

    #[test]
    fn files_round_trip() {
        let dir = temp("round-trip");
        let mut s = DesktopStore::open(&dir).unwrap();
        let a = s.add("Alpha\n--- end ---\nmore");
        let b = s.add("");
        assert!(s.edit(a, "Alpha\n--- end ---\nmore, edited"));
        assert!(s.add_category("Garden plot"));
        assert!(!s.add_category("garden PLOT"));
        assert!(s.file(a, "Garden plot"));
        let mut ag = Agreement { since: 12, ..Default::default() };
        ag.records.insert(b, Agreed { rev: 3, hash: 0x1234, category: "Garden plot".into() });
        ag.categories.insert(3, "Garden plot".into());
        s.agreements.insert(0x5eed0001, ag.clone());
        s.save().unwrap();
        s.save_device(0x5eed0001, DeviceInfo { sync_version: 2, firmware: "b58_0dde9f2".into(), last_sync: Some(1) }).unwrap();
        let again = DesktopStore::open(&dir).unwrap();
        assert_eq!(again.desktop_id, s.desktop_id);
        assert_eq!(again.records, s.records);
        assert_eq!(again.categories, s.categories);
        assert_eq!(again.agreement(0x5eed0001), ag);
        assert_eq!(again.devices[&0x5eed0001].firmware, "b58_0dde9f2");
        assert_eq!(again.agreement(0x0000_0002), Agreement::default());
        fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn an_older_folder_is_refused() {
        let dir = temp("old");
        fs::create_dir_all(&dir).unwrap();
        fs::write(dir.join("desktop.txt"), "pxos desktop\nid: 0d0d0d0d\n").unwrap();
        let e = DesktopStore::open(&dir).unwrap_err();
        assert!(e.to_string().contains("format 1"), "{e}");
        fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn categories_rename_and_delete_carry_the_memos() {
        let dir = temp("categories");
        let mut s = DesktopStore::open(&dir).unwrap();
        let a = s.add("a");
        assert!(s.add_category("Work"));
        assert!(s.file(a, "work"));
        assert_eq!(s.find(a).unwrap().category(), "Work");
        assert!(s.rename_category("Work", "Job"));
        assert_eq!(s.find(a).unwrap().category(), "Job");
        assert!(s.add_category("Home"));
        assert!(s.merge_category("Job", "home"));
        assert_eq!(s.find(a).unwrap().category(), "Home");
        assert!(s.find_category("Job").is_none());
        assert!(!s.merge_category("Home", "Home"));
        assert!(s.delete_category("home"));
        assert_eq!(s.find(a).unwrap().category(), "");
        assert!(!s.file(a, "Nope"));
        fs::remove_dir_all(&dir).unwrap();
    }
}
