//! The shared format files in sync-tests/formats/, which the firmware's
//! host tests read too (test/host/test_sync.cpp): every sample record's
//! hash and plain-text form, and one whole session's bytes both ways.

use std::fs;
use std::path::PathBuf;

use pxos_desktop_sync::desktop_store::{Agreed, Agreement, DesktopStore};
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

fn memo(id: u32, rev: u32, body: &str) -> Record {
    Record { id, v: 1, rev, created: None, modified: None, fields: Vec::new(), body: body.to_string() }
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
    // Agreed after a session through the device's seq 4: four memos.
    let mut a = Agreement { since: 4, ..Default::default() };
    for (id, body) in [(1, "Alpha\none"), (2, "Beta"), (3, "Gamma"), (4, "Phi")] {
        a.records.insert(id, Agreed { rev: 1, hash: hash(body) });
    }
    store.agreements.insert(0x5eed0001, a);
    // Since then, here: Alpha edited, Phi deleted, Epsilon added.
    store.records = vec![
        memo(1, 2, "Alpha\nedited on desktop"),
        memo(2, 1, "Beta"),
        memo(3, 1, "Gamma"),
        memo(0x0e0e0e0e, 1, "Epsilon"),
    ];
    let device = fs::read(formats().join("session-device.txt")).unwrap();
    let mut out = Vec::new();
    let rep = run_session(&mut store, &mut &device[..], &mut out, SessionOptions::default()).unwrap();
    assert_eq!(String::from_utf8(out).unwrap(), fs::read_to_string(formats().join("session-desktop.txt")).unwrap());
    assert_eq!((rep.since, rep.through, rep.received, rep.writes, rep.applied), (4, 10, 3, 3, 3));
    // Beta taken from the device, Gamma deleted, Delta added.
    let bodies: Vec<&str> = store.records.iter().map(|r| r.body.as_str()).collect();
    assert_eq!(bodies, ["Alpha\nedited on desktop", "Beta\nedited on the device", "Epsilon", "Delta"]);
    let delta = store.records.iter().find(|r| r.id == 5).unwrap();
    assert_eq!(delta.fields, [("category-number".to_string(), "2".to_string())]);
    let a = store.agreement(0x5eed0001);
    assert_eq!(a.since, 10);
    let ids: Vec<u32> = a.records.keys().copied().collect();
    assert_eq!(ids, [1, 2, 5, 0x0e0e0e0e]);
    assert_eq!(a.records[&1], Agreed { rev: 2, hash: hash("Alpha\nedited on desktop") });
    fs::remove_dir_all(&dir).unwrap();
}
