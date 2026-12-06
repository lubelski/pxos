//! The shared format files in sync-tests/formats/, which the firmware's
//! host tests read too (test/host/test_sync.cpp): every sample record's
//! hash and plain-text form, and one whole session's bytes both ways.

use std::fs;
use std::path::PathBuf;

use pxos_desktop_sync::desktop_store::{Agreed, Agreement, DesktopCategory, DesktopStore};
use pxos_desktop_sync::outside;
use pxos_desktop_sync::protocol::{run_session, SessionOptions};
use pxos_desktop_sync::record::{content_hash, Record};

fn formats() -> PathBuf {
    PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../sync-tests/formats")
}

#[test]
fn every_sample_record_has_its_hash_and_its_text() {
    let mut n = 0;
    for entry in fs::read_dir(formats().join("records")).unwrap() {
        let path = entry.unwrap().path();
        if path.extension().and_then(|e| e.to_str()) != Some("txt") {
            continue;
        }
        n += 1;
        let text = fs::read_to_string(&path).unwrap();
        let card = Record::parse_card_text(&text).unwrap_or_else(|e| panic!("{}: {e}", path.display()));
        assert_eq!(card.hash, card.record.hash(), "{}", path.display());
        assert_eq!(card.hash, content_hash(&card.record.fields, &card.record.body));
        assert_eq!(card.record.card_text(), text, "{}", path.display());
    }
    assert!(n >= 8);
}

fn memo(id: u32, rev: u32, body: &str, category: &str) -> Record {
    let mut r = Record { id, v: 1, rev, created: None, modified: None, fields: Vec::new(), body: body.to_string() };
    r.set_category(category);
    r
}

fn hash(body: &str) -> u64 {
    content_hash(&[], body)
}

/// The desktop's half of the session whose device half test_sync.cpp runs:
/// given session-device.txt, the desktop must send session-desktop.txt.
#[test]
fn the_shared_session() {
    let dir = std::env::temp_dir().join(format!("pxos-shared-session-{}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    let mut store = DesktopStore::open(&dir).unwrap();
    store.desktop_id = 0x0d0d0d0d;
    // Agreed after a session through the device's seq 4: four memos, the
    // first under Personal, and the device's two names.
    let mut a = Agreement { since: 4, ..Default::default() };
    for (id, body, cat) in [(1, "Alpha\none", "Personal"), (2, "Beta", ""), (3, "Gamma", ""), (4, "Phi", "")] {
        a.records.insert(id, Agreed { rev: 1, hash: hash(body), category: cat.to_string() });
    }
    a.categories.insert(1, "Personal".into());
    a.categories.insert(2, "Work".into());
    store.agreements.insert(0x5eed0001, a);
    // Since then, here: Alpha edited, Phi deleted, Epsilon added under a
    // new name, Garden.
    store.categories = vec![
        DesktopCategory { number: 0, name: "Garden".into() },
        DesktopCategory { number: 1, name: "Personal".into() },
        DesktopCategory { number: 2, name: "Work".into() },
    ];
    store.records = vec![
        memo(1, 2, "Alpha\nedited on desktop", "Personal"),
        memo(2, 1, "Beta", ""),
        memo(3, 1, "Gamma", ""),
        memo(0x0e0e0e0e, 1, "Epsilon", "Garden"),
    ];
    // Step 8: one of the Mac's own calendars, placeholder events, which the
    // device does not hold yet.
    let mut b = outside::Builder::new();
    assert!(b.calendar("placeholder-work", "Work"));
    assert!(b.event("standup@2026-12-08", "2026-12-08 09:30", "2026-12-08 09:45", "Standup", "Room 4"));
    assert!(b.event("offsite@2026-12-10", "2026-12-10", "2026-12-11", "Offsite", ""));
    assert!(outside::save(&dir, &b.finish()).unwrap());
    let device = fs::read(formats().join("session-device.txt")).unwrap();
    let mut out = Vec::new();
    let rep = run_session(&mut store, &mut &device[..], &mut out, SessionOptions::default()).unwrap();
    let path = formats().join("session-desktop.txt");
    let out = String::from_utf8(out).unwrap();
    if std::env::var_os("PXOS_WRITE_FORMATS").is_some() {
        fs::write(&path, &out).unwrap();
    }
    assert_eq!(out, fs::read_to_string(&path).unwrap(), "run with PXOS_WRITE_FORMATS=1 after a deliberate change");
    assert_eq!((rep.since, rep.through, rep.received, rep.writes, rep.applied), (4, 10, 3, 4, 4));
    assert_eq!((rep.device_sync_version, rep.firmware.as_str()), (6, "b58_0dde9f2"));
    assert_eq!((rep.outside.as_str(), rep.outside_calendars, rep.outside_events), ("applied", 1, 2), "{}", rep.outside_reason);
    // Step 6: the whole device's backup, checked and kept by store and date.
    assert_eq!(rep.backup, "saved", "{}", rep.backup_error);
    let kept = pxos_desktop_sync::backups::list(&dir, Some(0x5eed0001)).unwrap();
    assert_eq!(kept.len(), 1);
    assert_eq!(kept[0].folder, rep.backup_folder);
    assert_eq!(kept[0].manifest.state, 0x299b8b23c525fc19);
    assert_eq!(kept[0].manifest.apps, [("memos".to_string(), 4)]);
    assert!(kept[0].manifest.settings && kept[0].manifest.categories);
    let folder = pxos_desktop_sync::backups::path_of(&dir, 0x5eed0001, &kept[0].folder);
    assert!(fs::read_to_string(folder.join("memos.txt")).unwrap().starts_with("pxos snapshot: memos, 4 records\n"));
    assert_eq!(pxos_desktop_sync::backups::newest_state(&dir, 0x5eed0001), 0x299b8b23c525fc19);
    // Beta taken from the device, Gamma deleted, Delta added under Work;
    // Personal is Home now, the device's rename, on the desktop's Alpha too.
    let got: Vec<(&str, &str)> = store.records.iter().map(|r| (r.body.as_str(), r.category())).collect();
    assert_eq!(
        got,
        [
            ("Alpha\nedited on desktop", "Home"),
            ("Beta\nedited on the device", ""),
            ("Epsilon", "Garden"),
            ("Delta", "Work")
        ]
    );
    let names: Vec<(u32, &str)> = store.categories.iter().map(|c| (c.number, c.name.as_str())).collect();
    assert_eq!(names, [(3, "Garden"), (1, "Home"), (2, "Work")]);
    let a = store.agreement(0x5eed0001);
    assert_eq!(a.since, 10);
    let ids: Vec<u32> = a.records.keys().copied().collect();
    assert_eq!(ids, [1, 2, 5, 0x0e0e0e0e]);
    assert_eq!(a.records[&1], Agreed { rev: 2, hash: hash("Alpha\nedited on desktop"), category: "Home".into() });
    assert_eq!(a.categories.values().map(String::as_str).collect::<Vec<_>>(), ["Home", "Work", "Garden"]);
    assert_eq!(store.devices[&0x5eed0001].firmware, "b58_0dde9f2");
    fs::remove_dir_all(&dir).unwrap();
}

/// A device of another sync version: the desktop answers with its own and
/// stops, changing nothing but what it keeps of the device's hello.
#[test]
fn another_sync_version_stops_the_session() {
    let dir = std::env::temp_dir().join(format!("pxos-version-{}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    let mut store = DesktopStore::open(&dir).unwrap();
    let id = store.add("kept");
    store.save().unwrap();
    for (hello, newer) in [
        ("pxos-sync 5 hello store=5eed0001 app=memos firmware=b70\n", "device"),
        ("pxos-sync 7 hello store=5eed0001 app=memos firmware=b99_1234567\n", "desktop"),
    ] {
        let mut out = Vec::new();
        let e = run_session(&mut store, &mut hello.as_bytes(), &mut out, SessionOptions::default()).unwrap_err();
        assert_eq!(String::from_utf8(out).unwrap(), "error reason=version sync=6\n");
        assert!(e.to_string().contains(&format!("the {newer} needs updating")), "{e}");
    }
    let again = DesktopStore::open(&dir).unwrap();
    assert_eq!(again.records.len(), 1);
    assert_eq!(again.find(id).unwrap().body, "kept");
    assert!(again.agreements.is_empty());
    assert_eq!(again.devices[&0x5eed0001].sync_version, 7);
    fs::remove_dir_all(&dir).unwrap();
}

/// Inside a sealed session the hello must name the store the cleartext hello named.
#[test]
fn the_hello_inside_names_the_same_store() {
    let dir = std::env::temp_dir().join(format!("pxos-expect-store-{}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    let mut store = DesktopStore::open(&dir).unwrap();
    let options = SessionOptions { expect_store: 0x5eed0001, ..Default::default() };
    let quiet = |store_id: &str| {
        format!("pxos-sync 6 hello store={store_id} app=memos firmware=x\nchanges since=0 top=0 count=0\ncategories count=0\nend\nresults count=0 through=0\nend\nbackup none\noutside unchanged state=0000000000000000\n")
    };
    let mut out = Vec::new();
    run_session(&mut store, &mut quiet("0a0a0a0a").as_bytes(), &mut out, options).unwrap_err();
    assert_eq!(String::from_utf8(out).unwrap(), "error reason=bad_hello\n");
    assert!(!store.agreements.contains_key(&0x0a0a0a0a));
    run_session(&mut store, &mut quiet("5eed0001").as_bytes(), &mut Vec::new(), options).unwrap();
    assert!(store.agreements.contains_key(&0x5eed0001));
    fs::remove_dir_all(&dir).unwrap();
}
