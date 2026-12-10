//! Whole-device backups: what a device sends after its memos in every
//! session whose state changed (sync version 4, docs/sync.md "The
//! backup"), kept in the data folder by store and date, with older ones
//! thinned out.
//!
//! A backup is a card snapshot's files (docs/storage.md, "Snapshots"):
//! each app's records (`memos.txt`, `tasks.txt`, `events.txt`, and a file
//! for each card app that has any, `card-contacts.txt`),
//! `settings.txt`, `categories.txt` and `snapshot.txt`, whose `state:` is a
//! hash of all of them. The desktop checks every file before it keeps any:
//! each record's hash against its text, the counts against the manifest,
//! and the state hash recomputed from the files.
//!
//! ```text
//! backups/5eed0001/2026-12-05-183000Z/   one backup, named for when this
//!     memos.txt tasks.txt events.txt     computer received it (UTC)
//!     settings.txt categories.txt
//!     snapshot.txt
//! backups/5eed0001/.incoming/            a backup being received; cleared
//!                                        at the next, so a cut leaves the
//!                                        others as they were
//! ```
//!
//! Kept: every backup received in the last 7 days, and before that the
//! oldest of each calendar week (Monday to Sunday, UTC), with no limit on
//! weeks. The newest is always kept, and so is one chosen to restore.
//!
//! A restore (sync version 5): a person picks a backup on the Mac, which
//! writes `restore.txt` (which backup, and its state). The paired device's
//! next sync is offered it, whatever its store id; the person confirms on
//! the device, and the sync after that sends the files. Once the device
//! says it applied them, `restore.txt` goes.

use std::fs;
use std::io;
use std::path::{Path, PathBuf};

use crate::record::{format_id, parse_id, Record};

pub const BACKUPS_DIR: &str = "backups";
const INCOMING: &str = ".incoming";
const MANIFEST: &str = "snapshot.txt";
const SETTINGS: &str = "settings.txt";
const CATEGORIES: &str = "categories.txt";
/// At most this many files in a backup, and bytes in one file. Each card
/// app that has records is a file (`card-contacts.txt`).
pub const MAX_FILES: usize = 128;
pub const MAX_FILE_BYTES: usize = 16 * 1024 * 1024;
/// Every backup from this many days is kept.
pub const KEEP_ALL_DAYS: u64 = 7;

fn invalid(why: impl Into<String>) -> io::Error {
    io::Error::new(io::ErrorKind::InvalidData, why.into())
}

/// A file's name in a backup: 1 to 32 of a-z, 0-9 and '-', then ".txt".
pub fn valid_file_name(name: &str) -> bool {
    name.strip_suffix(".txt").is_some_and(|stem| {
        !stem.is_empty() && stem.len() <= 32 && stem.bytes().all(|c| c.is_ascii_lowercase() || c.is_ascii_digit() || c == b'-')
    })
}

/// Whether an app in a backup is one on the device's card
/// (src/store/card_records.h).
pub fn is_card_app(app: &str) -> bool {
    app.starts_with("card-")
}

/// snapshot.txt: what the backup holds.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Manifest {
    /// The device's clock when it was made, as the device wrote it.
    pub taken: Option<String>,
    pub store: u32,
    pub state: u64,
    /// Each app and its record count, in the device's order.
    pub apps: Vec<(String, usize)>,
    pub settings: bool,
    pub categories: bool,
}

/// Reads snapshot.txt, as the device's snapshot.cpp writes it.
pub fn parse_manifest(text: &str) -> io::Result<Manifest> {
    let mut lines = text.lines();
    let first = lines.next().unwrap_or("");
    let num = first
        .strip_prefix("pxos snapshot ")
        .or_else(|| first.strip_prefix("x4-pro-organizer snapshot "))
        .ok_or_else(|| invalid("snapshot.txt is not a snapshot's manifest"))?;
    if num.is_empty() || !num.bytes().all(|c| c.is_ascii_digit()) {
        return Err(invalid("snapshot.txt has a bad first line"));
    }
    let mut m = Manifest::default();
    let (mut have_store, mut have_state) = (false, false);
    for line in lines {
        let Some((k, v)) = line.split_once(": ") else { continue };
        match k {
            "taken" => m.taken = Some(v.to_string()),
            "store" => {
                m.store = parse_id(v).ok_or_else(|| invalid("snapshot.txt has a bad store"))?;
                have_store = true;
            }
            "state" => {
                m.state = parse_hex64(v).ok_or_else(|| invalid("snapshot.txt has a bad state"))?;
                have_state = true;
            }
            "settings" => m.settings = v == "yes",
            "categories" => m.categories = v == "yes",
            _ => {
                let (count, word) = v.split_once(' ').unwrap_or((v, ""));
                if word.starts_with("record") && !count.is_empty() && count.bytes().all(|c| c.is_ascii_digit()) {
                    m.apps.push((k.to_string(), count.parse().map_err(|_| invalid("snapshot.txt has a bad count"))?));
                }
            }
        }
    }
    if !have_store || !have_state {
        return Err(invalid("snapshot.txt has no store or no state"));
    }
    Ok(m)
}

/// 16 lowercase hex digits.
pub fn parse_hex64(s: &str) -> Option<u64> {
    if s.len() != 16 || !s.bytes().all(|c| c.is_ascii_digit() || (b'a'..=b'f').contains(&c)) {
        return None;
    }
    u64::from_str_radix(s, 16).ok()
}

/// One app's file: its records, each checked against its own hash line.
pub fn parse_snapshot_app(text: &str, app: &str) -> io::Result<Vec<Record>> {
    let head = format!("pxos snapshot: {app}, ");
    let rest = text.strip_prefix(&head).ok_or_else(|| invalid(format!("{app}.txt is not {app}'s snapshot file")))?;
    let mut pos = rest.find("\n\n").ok_or_else(|| invalid(format!("{app}.txt has no blank line")))? + 2;
    let mut out = Vec::new();
    loop {
        let line_end = rest[pos..].find('\n').ok_or_else(|| invalid(format!("{app}.txt is cut off")))? + pos;
        let line = &rest[pos..line_end];
        if line == "--- end ---" {
            return Ok(out);
        }
        let n: usize = line
            .strip_prefix("--- ")
            .and_then(|l| l.strip_suffix(" bytes ---"))
            .and_then(|l| l.split_once(", "))
            .and_then(|(_, n)| n.parse().ok())
            .ok_or_else(|| invalid(format!("{app}.txt has a bad separator")))?;
        let start = line_end + 1;
        let card = rest.get(start..start + n).ok_or_else(|| invalid(format!("{app}.txt is cut off")))?;
        let parsed = Record::parse_card_text(card).map_err(|e| invalid(format!("{app}.txt: {}", e.0)))?;
        if parsed.hash != parsed.record.hash() {
            return Err(invalid(format!("{app}.txt: record {} does not match its hash", format_id(parsed.record.id))));
        }
        out.push(parsed.record);
        if rest.as_bytes().get(start + n) != Some(&b'\n') {
            return Err(invalid(format!("{app}.txt: no line break after record {}", format_id(out.last().unwrap().id))));
        }
        pos = start + n + 1;
    }
}

/// The device's StateHash (snapshot.h): each app's name, then its records'
/// ids and hashes in id order; then the settings and categories texts.
pub fn state_of(apps: &[(String, Vec<(u32, u64)>)], settings: Option<&str>, categories: Option<&str>) -> u64 {
    let mut h: u64 = 0xcbf29ce484222325;
    let mut bytes = |b: &[u8]| {
        for &x in b {
            h ^= x as u64;
            h = h.wrapping_mul(0x100000001b3);
        }
    };
    for (name, records) in apps {
        bytes(&[1]);
        bytes(name.as_bytes());
        let mut sorted = records.clone();
        sorted.sort();
        for (id, hash) in sorted {
            bytes(&id.to_le_bytes());
            bytes(&hash.to_le_bytes());
        }
    }
    for text in [settings, categories].into_iter().flatten() {
        bytes(&[2]);
        bytes(text.as_bytes());
    }
    h
}

fn text_of<'a>(files: &'a [(String, Vec<u8>)], name: &str) -> io::Result<Option<&'a str>> {
    match files.iter().find(|(n, _)| n == name) {
        None => Ok(None),
        Some((_, b)) => std::str::from_utf8(b).map(Some).map_err(|_| invalid(format!("{name} is not UTF-8"))),
    }
}

/// Checks a backup's files: the manifest names this store and `state`,
/// every app's file reads whole with its count, every record matches its
/// hash, and the state recomputed from the files is the manifest's. Any
/// file the manifest does not name is refused too.
pub fn verify(files: &[(String, Vec<u8>)], store: u32, state: u64) -> io::Result<Manifest> {
    let m = parse_manifest(text_of(files, MANIFEST)?.ok_or_else(|| invalid("no snapshot.txt"))?)?;
    if m.store != store {
        return Err(invalid(format!("snapshot.txt names store {}, not {}", format_id(m.store), format_id(store))));
    }
    if m.state != state {
        return Err(invalid("snapshot.txt's state is not the one announced"));
    }
    let mut apps = Vec::new();
    let mut named = vec![MANIFEST.to_string()];
    for (app, count) in &m.apps {
        let name = format!("{app}.txt");
        let text = text_of(files, &name)?.ok_or_else(|| invalid(format!("no {name}")))?;
        let records = parse_snapshot_app(text, app)?;
        if records.len() != *count {
            return Err(invalid(format!("{name} holds {} records, snapshot.txt says {count}", records.len())));
        }
        apps.push((app.clone(), records.iter().map(|r| (r.id, r.hash())).collect()));
        named.push(name);
    }
    let settings = if m.settings { Some(text_of(files, SETTINGS)?.ok_or_else(|| invalid("no settings.txt"))?) } else { None };
    let categories =
        if m.categories { Some(text_of(files, CATEGORIES)?.ok_or_else(|| invalid("no categories.txt"))?) } else { None };
    if m.settings {
        named.push(SETTINGS.into());
    }
    if m.categories {
        named.push(CATEGORIES.into());
    }
    if let Some((n, _)) = files.iter().find(|(n, _)| !named.contains(n)) {
        return Err(invalid(format!("{n} is not named in snapshot.txt")));
    }
    if state_of(&apps, settings, categories) != m.state {
        return Err(invalid("the files do not hash to snapshot.txt's state"));
    }
    Ok(m)
}

/// One backup kept, as a front end lists it.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct BackupInfo {
    pub store: u32,
    /// Its folder's name in `backups/<store>/`.
    pub folder: String,
    /// When this computer received it, seconds since 1970 (from the name).
    pub received: u64,
    pub manifest: Manifest,
    /// The bytes of its files.
    pub bytes: u64,
}

/// "2026-12-05-183000Z" for a time in seconds since 1970, UTC.
pub fn folder_name(secs: u64) -> String {
    let (y, mo, d) = civil_from_days((secs / 86400) as i64);
    let t = secs % 86400;
    format!("{y:04}-{mo:02}-{d:02}-{:02}{:02}{:02}Z", t / 3600, t / 60 % 60, t % 60)
}

/// The time a folder name says, or None for a name not of that form.
pub fn parse_folder_name(name: &str) -> Option<u64> {
    let b = name.as_bytes();
    if b.len() != 18 || b[4] != b'-' || b[7] != b'-' || b[10] != b'-' || b[17] != b'Z' {
        return None;
    }
    let num = |r: std::ops::Range<usize>| name.get(r).filter(|s| s.bytes().all(|c| c.is_ascii_digit()))?.parse::<u64>().ok();
    let (y, mo, d) = (num(0..4)?, num(5..7)?, num(8..10)?);
    let (h, mi, s) = (num(11..13)?, num(13..15)?, num(15..17)?);
    if !(1..=12).contains(&mo) || !(1..=31).contains(&d) || h > 23 || mi > 59 || s > 59 || y < 1970 {
        return None;
    }
    let days = days_from_civil(y as i64, mo as u32, d as u32);
    Some(days as u64 * 86400 + h * 3600 + mi * 60 + s)
}

// Howard Hinnant's civil calendar algorithms.
fn days_from_civil(y: i64, m: u32, d: u32) -> i64 {
    let y = if m <= 2 { y - 1 } else { y };
    let era = y.div_euclid(400);
    let yoe = y - era * 400;
    let mp = (m as i64 + 9) % 12;
    let doy = (153 * mp + 2) / 5 + d as i64 - 1;
    let doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    era * 146097 + doe - 719468
}

fn civil_from_days(z: i64) -> (i64, u32, u32) {
    let z = z + 719468;
    let era = z.div_euclid(146097);
    let doe = z - era * 146097;
    let yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    let doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    let mp = (5 * doy + 2) / 153;
    let d = (doy - (153 * mp + 2) / 5 + 1) as u32;
    let m = if mp < 10 { mp + 3 } else { mp - 9 } as u32;
    (if m <= 2 { yoe + era * 400 + 1 } else { yoe + era * 400 }, m, d)
}

/// The calendar week (Monday to Sunday, UTC) holding `secs`: 1970-01-01 was
/// a Thursday.
pub fn week_of(secs: u64) -> u64 {
    (secs / 86400 + 3) / 7
}

/// Which backups to keep, by index, given when each was received: every
/// one from the last KEEP_ALL_DAYS days before `now`, the oldest of each
/// week before that, and the newest whatever its age.
pub fn keep(received: &[u64], now: u64) -> Vec<bool> {
    let recent = now.saturating_sub(KEEP_ALL_DAYS * 86400);
    let newest = received.iter().copied().max();
    received
        .iter()
        .map(|&t| {
            t >= recent
                || Some(t) == newest
                || !received.iter().any(|&o| o < recent && week_of(o) == week_of(t) && o < t)
        })
        .collect()
}

fn store_dir(data: &Path, store: u32) -> PathBuf {
    data.join(BACKUPS_DIR).join(format_id(store))
}

fn read_info(dir: &Path, store: u32, folder: &str) -> Option<BackupInfo> {
    let received = parse_folder_name(folder)?;
    let path = dir.join(folder);
    let manifest = parse_manifest(&fs::read_to_string(path.join(MANIFEST)).ok()?).ok()?;
    let bytes = fs::read_dir(&path).ok()?.filter_map(|e| e.ok()?.metadata().ok()).map(|m| m.len()).sum();
    Some(BackupInfo { store, folder: folder.to_string(), received, manifest, bytes })
}

/// Every whole backup kept, of one store or of all, newest first.
pub fn list(data: &Path, store: Option<u32>) -> io::Result<Vec<BackupInfo>> {
    let root = data.join(BACKUPS_DIR);
    let mut out = Vec::new();
    let stores: Vec<u32> = match store {
        Some(s) => vec![s],
        None => match fs::read_dir(&root) {
            Ok(entries) => entries.filter_map(|e| parse_id(&e.ok()?.file_name().to_string_lossy())).collect(),
            Err(e) if e.kind() == io::ErrorKind::NotFound => Vec::new(),
            Err(e) => return Err(e),
        },
    };
    for s in stores {
        let dir = store_dir(data, s);
        let entries = match fs::read_dir(&dir) {
            Ok(e) => e,
            Err(e) if e.kind() == io::ErrorKind::NotFound => continue,
            Err(e) => return Err(e),
        };
        for e in entries {
            let name = e?.file_name().to_string_lossy().to_string();
            if let Some(info) = read_info(&dir, s, &name) {
                out.push(info);
            }
        }
    }
    out.sort_by(|a, b| b.received.cmp(&a.received).then(a.store.cmp(&b.store)));
    Ok(out)
}

/// The state of the newest backup of `store`, 0 when there is none: what
/// the desktop tells the device in its hello answer.
pub fn newest_state(data: &Path, store: u32) -> u64 {
    list(data, Some(store)).ok().and_then(|l| l.first().map(|b| b.manifest.state)).unwrap_or(0)
}

/// Removes a backup's folder: only the files of ours (their first line
/// starts "pxos "), then the folder if nothing else is in it.
fn remove_backup(path: &Path) -> io::Result<()> {
    if let Ok(entries) = fs::read_dir(path) {
        for e in entries.flatten() {
            let p = e.path();
            let name = e.file_name().to_string_lossy().to_string();
            let ours = valid_file_name(&name)
                && fs::read(&p).map(|b| b.starts_with(b"pxos ") || b.starts_with(b"x4-pro-organizer ")).unwrap_or(false);
            if ours {
                fs::remove_file(&p)?;
            }
        }
    }
    // Something a person put there keeps the folder.
    let _ = fs::remove_dir(path);
    Ok(())
}

/// Keeps a verified backup of `store`, received at `now`: written into
/// `.incoming`, then renamed into place, so a backup cut off or a crash
/// leaves the others as they were. Then thins out the older ones. Returns
/// its folder's name and how many were removed.
pub fn save(data: &Path, store: u32, files: &[(String, Vec<u8>)], now: u64) -> io::Result<(String, usize)> {
    let dir = store_dir(data, store);
    fs::create_dir_all(&dir)?;
    let incoming = dir.join(INCOMING);
    if incoming.exists() {
        fs::remove_dir_all(&incoming)?;
    }
    fs::create_dir(&incoming)?;
    for (name, bytes) in files {
        if !valid_file_name(name) {
            return Err(invalid(format!("a backup file named {name:?}")));
        }
        let mut f = fs::File::create(incoming.join(name))?;
        io::Write::write_all(&mut f, bytes)?;
        f.sync_all()?;
    }
    // Two in the same second: the next free second.
    let mut t = now;
    while dir.join(folder_name(t)).exists() {
        t += 1;
    }
    let folder = folder_name(t);
    fs::rename(&incoming, dir.join(&folder))?;
    let removed = prune(data, store, now)?;
    Ok((folder, removed))
}

/// Thins out `store`'s backups by `keep`. Returns how many were removed.
pub fn prune(data: &Path, store: u32, now: u64) -> io::Result<usize> {
    let all = list(data, Some(store))?;
    let kept = keep(&all.iter().map(|b| b.received).collect::<Vec<_>>(), now);
    let dir = store_dir(data, store);
    let chosen = pending_restore(data).filter(|r| r.store == store).map(|r| r.folder);
    let mut removed = 0;
    for (b, k) in all.iter().zip(kept) {
        if !k && chosen.as_deref() != Some(b.folder.as_str()) {
            remove_backup(&dir.join(&b.folder))?;
            removed += 1;
        }
    }
    Ok(removed)
}

const RESTORE_FILE: &str = "restore.txt";

/// A backup a person chose on the Mac to restore onto the device.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct RestoreRequest {
    /// The store it came from, and its folder in `backups/<store>/`.
    pub store: u32,
    pub folder: String,
    pub state: u64,
    /// When it was chosen, seconds since 1970 by this computer's clock.
    pub asked: u64,
}

/// The restore waiting for the device, if one is.
pub fn pending_restore(data: &Path) -> Option<RestoreRequest> {
    let text = fs::read_to_string(data.join(RESTORE_FILE)).ok()?;
    let mut lines = text.lines();
    if lines.next() != Some("pxos restore") {
        return None;
    }
    let (mut store, mut folder, mut state, mut asked) = (None, None, None, 0);
    for l in lines {
        match l.split_once(": ") {
            Some(("store", v)) => store = parse_id(v),
            Some(("folder", v)) if parse_folder_name(v).is_some() => folder = Some(v.to_string()),
            Some(("state", v)) => state = parse_hex64(v),
            Some(("asked", v)) => asked = v.parse().unwrap_or(0),
            _ => {}
        }
    }
    Some(RestoreRequest { store: store?, folder: folder?, state: state?, asked })
}

/// Chooses a backup to restore onto the device at its next syncs: the
/// state its manifest names. Replaces one chosen before.
pub fn request_restore(data: &Path, store: u32, folder: &str, now: u64) -> io::Result<RestoreRequest> {
    let info = read_info(&store_dir(data, store), store, folder)
        .ok_or_else(|| io::Error::new(io::ErrorKind::NotFound, format!("no backup {folder} of store {}", format_id(store))))?;
    let r = RestoreRequest { store, folder: folder.to_string(), state: info.manifest.state, asked: now };
    let text = format!(
        "pxos restore\nstore: {}\nfolder: {}\nstate: {:016x}\nasked: {}\n",
        format_id(store),
        r.folder,
        r.state,
        r.asked
    );
    let tmp = data.join("restore.tmp");
    fs::write(&tmp, text)?;
    fs::rename(&tmp, data.join(RESTORE_FILE))?;
    Ok(r)
}

/// No restore waits any more: cancelled on the Mac, or done.
pub fn clear_restore(data: &Path) -> io::Result<()> {
    match fs::remove_file(data.join(RESTORE_FILE)) {
        Err(e) if e.kind() != io::ErrorKind::NotFound => Err(e),
        _ => Ok(()),
    }
}

/// A backup's files, `snapshot.txt` last, for a restore: only the files of
/// ours by name.
pub fn read_files(data: &Path, store: u32, folder: &str) -> io::Result<Vec<(String, Vec<u8>)>> {
    let dir = store_dir(data, store).join(folder);
    let mut out = Vec::new();
    for e in fs::read_dir(&dir)? {
        let name = e?.file_name().to_string_lossy().to_string();
        if valid_file_name(&name) && name != MANIFEST {
            out.push((name.clone(), fs::read(dir.join(&name))?));
        }
    }
    out.sort();
    out.push((MANIFEST.to_string(), fs::read(dir.join(MANIFEST))?));
    Ok(out)
}

/// The path of a backup's folder, for a front end to show in Finder.
pub fn path_of(data: &Path, store: u32, folder: &str) -> PathBuf {
    store_dir(data, store).join(folder)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn folder_names_round_trip() {
        // 2026-12-05 18:30:00 UTC.
        let t = 1_796_495_400;
        assert_eq!(folder_name(t), "2026-12-05-183000Z");
        assert_eq!(parse_folder_name("2026-12-05-183000Z"), Some(t));
        assert_eq!(parse_folder_name(".incoming"), None);
        assert_eq!(parse_folder_name("2026-13-05-183000Z"), None);
        assert_eq!(folder_name(0), "1970-01-01-000000Z");
        assert_eq!(folder_name(951_782_400), "2000-02-29-000000Z");
    }

    #[test]
    fn weeks_start_on_monday() {
        let day = |d: u64| 1_796_428_800 + d * 86400; // 2026-12-05, a Saturday, 00:00 UTC
        assert_eq!(week_of(day(0)), week_of(day(1))); // Sunday: the same week
        assert_eq!(week_of(day(2)), week_of(day(1)) + 1); // Monday: the next
    }

    #[test]
    fn the_last_seven_days_then_one_a_week() {
        let day = 86400;
        let now = 1_796_428_800 + 100 * day;
        // Two a day for 30 days.
        let received: Vec<u64> = (0..60).map(|i| now - i * day / 2).collect();
        let k = keep(&received, now);
        for (t, kept) in received.iter().zip(&k) {
            if *t >= now - 7 * day {
                assert!(kept, "a backup from the last 7 days is kept");
            }
        }
        let old_kept: Vec<u64> = received.iter().zip(&k).filter(|(t, k)| **k && **t < now - 7 * day).map(|(t, _)| *t).collect();
        let mut weeks: Vec<u64> = old_kept.iter().map(|&t| week_of(t)).collect();
        weeks.dedup();
        assert_eq!(weeks.len(), old_kept.len(), "one a week before that");
        // Each the oldest of its week.
        for t in &old_kept {
            assert!(!received.iter().any(|o| *o < *t && week_of(*o) == week_of(*t)));
        }
        // The newest is kept however old.
        assert_eq!(keep(&[1, 2, 3], now), vec![true, false, true]);
        // Pruning again keeps the same.
        let left: Vec<u64> = received.iter().zip(&k).filter(|(_, k)| **k).map(|(t, _)| *t).collect();
        assert!(keep(&left, now).iter().all(|k| *k));
    }

    #[test]
    fn state_matches_the_device() {
        // No apps, no texts: FNV-1a's offset basis.
        assert_eq!(state_of(&[], None, None), 0xcbf29ce484222325);
    }
}
