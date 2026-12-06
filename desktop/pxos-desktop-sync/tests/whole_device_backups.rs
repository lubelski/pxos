//! Step 6, the whole device's backup, on the desktop's side: kept only when
//! every file checks, never half kept, and answered so the device knows.

use std::fs;
use std::path::PathBuf;

use pxos_desktop_sync::backups::{self, state_of};
use pxos_desktop_sync::desktop_store::DesktopStore;
use pxos_desktop_sync::protocol::{run_session, SessionOptions};
use pxos_desktop_sync::record::Record;

const STORE: u32 = 0x5eed0001;

fn temp(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("pxos-backups-{name}-{}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    dir
}

fn memo(id: u32, body: &str) -> Record {
    Record { id, v: 1, rev: 1, created: None, modified: None, fields: Vec::new(), body: body.into() }
}

/// A backup's files as the device makes them: memos, tasks, settings,
/// categories and snapshot.txt, and its state.
fn backup_files(memos: &[Record]) -> (Vec<(String, Vec<u8>)>, u64) {
    let app = |name: &str, recs: &[Record]| {
        let mut t = format!("pxos snapshot: {name}, {} record{}\n\n", recs.len(), if recs.len() == 1 { "" } else { "s" });
        for r in recs {
            let card = r.card_text();
            t.push_str(&format!("--- {:08x}, {} bytes ---\n{card}\n", r.id, card.len()));
        }
        t.push_str("--- end ---\n");
        t
    };
    let tasks = [Record { fields: vec![("priority".into(), "1".into())], ..memo(0x70000001, "Water the plants") }];
    let settings = "pxos settings\nauto-sleep: 2 minutes\n";
    let categories = "pxos categories\nmemos: Work\n";
    let hashes = |recs: &[Record]| recs.iter().map(|r| (r.id, r.hash())).collect::<Vec<_>>();
    let state = state_of(
        &[("memos".into(), hashes(memos)), ("tasks".into(), hashes(&tasks))],
        Some(settings),
        Some(categories),
    );
    let manifest = format!(
        "pxos snapshot 0\nstore: {STORE:08x}\nstate: {state:016x}\nmemos: {} records\ntasks: 1 record\nsettings: yes\ncategories: yes\n",
        memos.len()
    );
    let files = vec![
        ("memos.txt".into(), app("memos", memos).into_bytes()),
        ("tasks.txt".into(), app("tasks", &tasks).into_bytes()),
        ("settings.txt".into(), settings.as_bytes().to_vec()),
        ("categories.txt".into(), categories.as_bytes().to_vec()),
        ("snapshot.txt".into(), manifest.into_bytes()),
    ];
    (files, state)
}

/// What the device sends: a quiet session, then `tail` after the ack.
fn device_bytes(tail: &[u8]) -> Vec<u8> {
    let mut b = format!(
        "pxos-sync 6 hello store={STORE:08x} app=memos firmware=x\nchanges since=0 top=0 count=0\ncategories count=0\nend\n\
         results count=0 through=0\nend\n"
    )
    .into_bytes();
    b.extend_from_slice(tail);
    b
}

fn backup_message(files: &[(String, Vec<u8>)], state: u64) -> Vec<u8> {
    let mut b = format!("backup state={state:016x} files={}\n", files.len()).into_bytes();
    for (name, bytes) in files {
        b.extend(format!("file name={name} bytes={}\n", bytes.len()).bytes());
        b.extend_from_slice(bytes);
        b.push(b'\n');
    }
    b.extend_from_slice(b"end\n");
    b
}

fn session(dir: &PathBuf, tail: &[u8], options: SessionOptions) -> (pxos_desktop_sync::protocol::SessionReport, String) {
    let mut store = DesktopStore::open(dir).unwrap();
    let mut out = Vec::new();
    let rep = run_session(&mut store, &mut &device_bytes(tail)[..], &mut out, options).unwrap();
    (rep, String::from_utf8(out).unwrap())
}

#[test]
fn a_backup_is_kept_then_unchanged_is_one_line() {
    let dir = temp("kept");
    let (files, state) = backup_files(&[memo(1, "Alpha"), memo(2, "Beta")]);
    let (rep, out) = session(&dir, &backup_message(&files, state), SessionOptions::default());
    assert_eq!(rep.backup, "saved", "{}", rep.backup_error);
    assert!(out.starts_with("pxos-sync 6 desktop="));
    assert!(out.contains(" backup=0000000000000000 restore=0000000000000000 outside=0000000000000000\n"), "no backup held yet: {out}");
    assert!(out.ends_with(&format!("ack through=0\nbackup saved state={state:016x}\n")));
    let kept = backups::list(&dir, None).unwrap();
    assert_eq!(kept.len(), 1);
    assert_eq!(kept[0].manifest.apps, [("memos".to_string(), 2), ("tasks".to_string(), 1)]);
    let folder = backups::path_of(&dir, STORE, &kept[0].folder);
    for (name, bytes) in &files {
        assert_eq!(&fs::read(folder.join(name)).unwrap(), bytes, "{name} kept as sent");
    }
    // The next session's answer names it; the device says unchanged.
    let (rep, out) = session(&dir, format!("backup unchanged state={state:016x}\n").as_bytes(), SessionOptions::default());
    assert_eq!(rep.backup, "unchanged");
    assert!(out.contains(&format!(" backup={state:016x} restore=0000000000000000 outside=0000000000000000\n")));
    assert_eq!(backups::list(&dir, None).unwrap().len(), 1);
    fs::remove_dir_all(&dir).unwrap();
}

#[test]
fn a_damaged_backup_is_refused_and_nothing_is_kept() {
    let dir = temp("damaged");
    let (files, state) = backup_files(&[memo(1, "Alpha")]);
    session(&dir, &backup_message(&files, state), SessionOptions::default());
    let before = backups::list(&dir, None).unwrap();
    // A body changed under its hash; a state that is not the files'; a file
    // the manifest does not name; a manifest of another store.
    let mut bad_body = files.clone();
    let t = String::from_utf8(bad_body[0].1.clone()).unwrap().replace("Alpha", "Alpho");
    bad_body[0].1 = t.into_bytes();
    let mut extra = files.clone();
    extra.insert(0, ("notes.txt".into(), b"pxos notes\n".to_vec()));
    let mut other_store = files.clone();
    let m = String::from_utf8(other_store[4].1.clone()).unwrap().replace("store: 5eed0001", "store: 5eed0002");
    other_store[4].1 = m.into_bytes();
    for (case, (f, s)) in [
        ("body", (bad_body, state)),
        ("state", (files.clone(), state ^ 1)),
        ("extra", (extra, state)),
        ("store", (other_store, state)),
    ] {
        let (rep, out) = session(&dir, &backup_message(&f, s), SessionOptions::default());
        assert_eq!(rep.backup, "failed", "{case}");
        assert!(out.ends_with("ack through=0\nerror reason=backup\n"), "{case}: {out}");
        assert_eq!(backups::list(&dir, None).unwrap(), before, "{case}: nothing kept");
    }
    fs::remove_dir_all(&dir).unwrap();
}

#[test]
fn a_backup_cut_off_leaves_the_previous_one() {
    let dir = temp("cut");
    let (files, state) = backup_files(&[memo(1, "Alpha")]);
    session(&dir, &backup_message(&files, state), SessionOptions::default());
    let before = backups::list(&dir, None).unwrap();
    // The device stops partway through a file.
    let (files2, state2) = backup_files(&[memo(1, "Alpha"), memo(3, "Gamma")]);
    let whole = backup_message(&files2, state2);
    let (rep, _) = session(&dir, &whole[..whole.len() / 2], SessionOptions::default());
    assert_eq!(rep.backup, "failed");
    assert_eq!(backups::list(&dir, None).unwrap(), before);
    // The desktop stops after reading it all (cut after 6): nothing kept,
    // and no answer.
    let (rep, out) = session(&dir, &whole, SessionOptions { cut_after: 6, ..Default::default() });
    assert_eq!(rep.backup, "cut");
    assert!(out.ends_with("ack through=0\n"));
    assert_eq!(backups::list(&dir, None).unwrap(), before);
    // Then a whole one is kept beside it.
    let (rep, _) = session(&dir, &whole, SessionOptions::default());
    assert_eq!(rep.backup, "saved");
    assert_eq!(backups::list(&dir, None).unwrap().len(), 2);
    assert_eq!(backups::newest_state(&dir, STORE), state2);
    fs::remove_dir_all(&dir).unwrap();
}

#[test]
fn pruning_removes_only_our_files() {
    let dir = temp("prune");
    let (files, _) = backup_files(&[memo(1, "Alpha")]);
    let day = 86400;
    let now = 1_796_428_800;
    // Three in one week, a month ago, one with a person's own file in it.
    for i in 0..3 {
        backups::save(&dir, STORE, &files, now - 30 * day + i * 3600).unwrap();
    }
    let mine = backups::path_of(&dir, STORE, &backups::folder_name(now - 30 * day + 3600)).join("my-notes.rtf");
    fs::write(&mine, "kept").unwrap();
    // One today: pruning keeps it and the oldest of that week.
    let (_, removed) = backups::save(&dir, STORE, &files, now).unwrap();
    assert_eq!(removed, 2);
    let left: Vec<String> = backups::list(&dir, None).unwrap().into_iter().map(|b| b.folder).collect();
    assert_eq!(left, [backups::folder_name(now), backups::folder_name(now - 30 * day)]);
    assert!(mine.exists(), "a person's file keeps its folder");
    assert!(!mine.parent().unwrap().join("memos.txt").exists());
    fs::remove_dir_all(&dir).unwrap();
}

/// Step 7: a backup chosen on the Mac is offered, sent when the device asks
/// for it, and forgotten once the device says it applied it.
#[test]
fn a_backup_chosen_is_offered_then_sent() {
    let dir = temp("restore");
    let (files, state) = backup_files(&[memo(1, "Alpha"), memo(2, "Beta")]);
    session(&dir, &backup_message(&files, state), SessionOptions::default());
    let folder = backups::list(&dir, None).unwrap()[0].folder.clone();
    let unchanged = format!("backup unchanged state={state:016x}\n");
    // Nothing chosen: restore=0, and no step 7.
    let (rep, out) = session(&dir, unchanged.as_bytes(), SessionOptions::default());
    assert_eq!(rep.restore, "none");
    assert!(out.contains(" restore=0000000000000000 outside=0000000000000000\n"));

    let req = backups::request_restore(&dir, STORE, &folder, 1_796_500_000).unwrap();
    assert_eq!(req.state, state);
    assert_eq!(backups::pending_restore(&dir), Some(req.clone()));
    // The device asks what it is.
    let (rep, out) = session(&dir, format!("{unchanged}restore describe\n").as_bytes(), SessionOptions::default());
    assert_eq!(rep.restore, "offered");
    assert!(out.contains(&format!(" restore={state:016x} outside=0000000000000000\n")));
    let offer = out.lines().last().unwrap();
    assert!(offer.starts_with(&format!("restore offer state={state:016x} store=5eed0001 received=")), "{offer}");
    assert!(offer.ends_with(" settings=yes memos=2 tasks=1 taken=-"), "{offer}");

    // The device asks for it and would not apply it: still chosen.
    let want = format!("{unchanged}restore want state={state:016x}\n");
    let (rep, out) = session(&dir, format!("{want}restore refused reason=battery\n").as_bytes(), SessionOptions::default());
    assert_eq!((rep.restore.as_str(), rep.restore_reason.as_str()), ("refused", "battery"));
    // Every file, snapshot.txt last, as kept.
    let sent = out.split_once(&format!("restore state={state:016x} files=5\n")).unwrap().1;
    assert!(sent.starts_with("file name=categories.txt bytes="));
    assert!(sent.contains("file name=snapshot.txt bytes=") && sent.ends_with("end\n"));
    assert!(sent.find("file name=tasks.txt").unwrap() < sent.find("file name=snapshot.txt").unwrap());
    assert!(backups::pending_restore(&dir).is_some());

    // Cut after the first file: still chosen.
    let (rep, out) = session(&dir, want.as_bytes(), SessionOptions { cut_after: 7, ..Default::default() });
    assert_eq!(rep.restore, "cut");
    assert!(!out.ends_with("end\n"));
    assert!(backups::pending_restore(&dir).is_some());

    // Applied: forgotten.
    let (rep, _) = session(&dir, format!("{want}restore applied changed=1 added=0 removed=0 unchanged=1 settings=no\n").as_bytes(),
                           SessionOptions::default());
    assert_eq!(rep.restore, "applied");
    assert_eq!(backups::pending_restore(&dir), None);
    fs::remove_dir_all(&dir).unwrap();
}

#[test]
fn a_backup_chosen_and_gone_is_withdrawn() {
    let dir = temp("restore-gone");
    let (files, state) = backup_files(&[memo(1, "Alpha")]);
    session(&dir, &backup_message(&files, state), SessionOptions::default());
    let folder = backups::list(&dir, None).unwrap()[0].folder.clone();
    backups::request_restore(&dir, STORE, &folder, 0).unwrap();
    // A person removed the folder by hand.
    fs::remove_dir_all(backups::path_of(&dir, STORE, &folder)).unwrap();
    let (rep, out) = session(&dir, b"backup none\nrestore describe\n", SessionOptions::default());
    assert_eq!(rep.restore, "gone");
    assert!(out.ends_with("error reason=restore_gone\n"));
    assert_eq!(backups::pending_restore(&dir), None);
    // A backup that is not there cannot be chosen.
    assert!(backups::request_restore(&dir, STORE, "2026-01-01-000000Z", 0).is_err());
    fs::remove_dir_all(&dir).unwrap();
}

#[test]
fn pruning_keeps_the_backup_chosen() {
    let dir = temp("prune-chosen");
    let (files, _) = backup_files(&[memo(1, "Alpha")]);
    let day = 86400;
    let now = 1_796_428_800;
    let (old, _) = backups::save(&dir, STORE, &files, now - 30 * day + 3600).unwrap();
    backups::save(&dir, STORE, &files, now - 30 * day).unwrap();
    backups::request_restore(&dir, STORE, &old, now).unwrap();
    backups::save(&dir, STORE, &files, now).unwrap();
    let left: Vec<String> = backups::list(&dir, None).unwrap().into_iter().map(|b| b.folder).collect();
    assert_eq!(left.len(), 3, "the oldest of its week, the newest, and the one chosen: {left:?}");
    assert!(left.contains(&old));
    fs::remove_dir_all(&dir).unwrap();
}
