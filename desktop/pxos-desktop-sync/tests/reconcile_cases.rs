//! The reconciler's decisions, one case each (src/reconcile.rs's table).

use pxos_desktop_sync::desktop_store::{copy_id, Agreed, Agreement};
use pxos_desktop_sync::reconcile::{finish, reconcile, DeviceChange, Write, WriteResult};
use pxos_desktop_sync::record::{content_hash, Record};

const STORE: u32 = 0x5eed0001;

fn memo(id: u32, rev: u32, body: &str) -> Record {
    Record { id, v: 1, rev, created: None, modified: None, fields: Vec::new(), body: body.to_string() }
}
fn h(body: &str) -> u64 {
    content_hash(&[], body)
}
fn agreed(items: &[(u32, u32, &str)]) -> Agreement {
    let mut a = Agreement { since: 10, ..Default::default() };
    for &(id, rev, body) in items {
        a.records.insert(id, Agreed { rev, hash: h(body) });
    }
    a
}
fn bodies(rs: &[Record]) -> Vec<&str> {
    rs.iter().map(|r| r.body.as_str()).collect()
}
fn applied(id: u32, rev: u32) -> WriteResult {
    WriteResult { id, applied: true, rev, reason: String::new() }
}

#[test]
fn nothing_to_do() {
    let a = agreed(&[(1, 1, "a")]);
    let p = reconcile(STORE, &[memo(1, 1, "a")], &a, &[], false);
    assert!(p.writes.is_empty());
    assert_eq!(p.agreement, a);
}

#[test]
fn new_edit_and_delete_from_the_device() {
    let a = agreed(&[(1, 1, "a"), (2, 1, "b")]);
    let changes = [
        DeviceChange::Record(memo(1, 2, "a2")),
        DeviceChange::Deleted { id: 2, rev: 2 },
        DeviceChange::Record(memo(3, 1, "c")),
    ];
    let p = reconcile(STORE, &[memo(1, 1, "a"), memo(2, 1, "b")], &a, &changes, false);
    assert!(p.writes.is_empty());
    assert_eq!(bodies(&p.records), ["a2", "c"]);
    assert_eq!(p.agreement.records.len(), 2);
    assert_eq!(p.agreement.records[&1], Agreed { rev: 2, hash: h("a2") });
}

#[test]
fn new_edit_and_delete_from_the_desktop() {
    let a = agreed(&[(1, 1, "a"), (2, 1, "b")]);
    let p = reconcile(STORE, &[memo(1, 2, "a2"), memo(9, 1, "new")], &a, &[], false);
    assert_eq!(
        p.writes,
        [
            Write::Put { record: memo(1, 1, "a2"), expect: 1 },
            Write::Delete { id: 2, expect: 1 },
            Write::Put { record: memo(9, 0, "new"), expect: 0 },
        ]
    );
    let (_, after) = finish(&p, &[applied(1, 2), applied(2, 2), applied(9, 1)], 13);
    assert_eq!(after.since, 13);
    assert_eq!(after.records.keys().copied().collect::<Vec<_>>(), [1, 9]);
}

#[test]
fn edited_on_both_sides_keeps_both() {
    let a = agreed(&[(1, 1, "a")]);
    let changes = [DeviceChange::Record(memo(1, 2, "device's"))];
    let p = reconcile(STORE, &[memo(1, 2, "desktop's")], &a, &changes, false);
    let copy = copy_id(STORE, 1, h("desktop's"));
    assert_eq!(bodies(&p.records), ["device's", "desktop's"]);
    assert_eq!(p.records[1].id, copy);
    assert_eq!(p.writes, [Write::Put { record: memo(copy, 0, "desktop's"), expect: 0 }]);
    assert_eq!(p.counts.conflicts, 1);
    // The same edit both sides is no conflict.
    let p = reconcile(STORE, &[memo(1, 2, "same")], &a, &[DeviceChange::Record(memo(1, 2, "same"))], false);
    assert!(p.writes.is_empty() && p.records.len() == 1 && p.counts.conflicts == 0);
}

#[test]
fn a_conflict_retried_makes_one_copy() {
    // The first try's copy reached the device, then the session was cut:
    // the device now sends the copy too, as a record new to the desktop.
    let a = agreed(&[(1, 1, "a")]);
    let copy = copy_id(STORE, 1, h("desktop's"));
    let changes = [DeviceChange::Record(memo(1, 2, "device's")), DeviceChange::Record(memo(copy, 1, "desktop's"))];
    let p = reconcile(STORE, &[memo(1, 2, "desktop's")], &a, &changes, false);
    assert_eq!(bodies(&p.records), ["device's", "desktop's"]);
    assert!(p.writes.is_empty());
}

#[test]
fn deleted_on_the_device_edited_on_the_desktop_comes_back() {
    let a = agreed(&[(1, 1, "a")]);
    let p = reconcile(STORE, &[memo(1, 2, "a2")], &a, &[DeviceChange::Deleted { id: 1, rev: 2 }], false);
    assert_eq!(p.writes, [Write::Put { record: memo(1, 2, "a2"), expect: 2 }]);
    let (_, after) = finish(&p, &[applied(1, 3)], 12);
    assert_eq!(after.records[&1], Agreed { rev: 3, hash: h("a2") });
}

#[test]
fn deleted_on_the_desktop_edited_on_the_device_comes_back() {
    let a = agreed(&[(1, 1, "a")]);
    let p = reconcile(STORE, &[], &a, &[DeviceChange::Record(memo(1, 2, "a2"))], false);
    assert!(p.writes.is_empty());
    assert_eq!(bodies(&p.records), ["a2"]);
}

#[test]
fn deleted_on_both_sides_is_forgotten() {
    let a = agreed(&[(1, 1, "a")]);
    let p = reconcile(STORE, &[], &a, &[DeviceChange::Deleted { id: 1, rev: 2 }], false);
    assert!(p.writes.is_empty() && p.records.is_empty() && p.agreement.records.is_empty());
}

#[test]
fn a_write_applied_then_cut_off_settles_by_content() {
    // The device applied the desktop's write and the session was cut
    // before its results: the device sends the write back as its change.
    let a = agreed(&[(1, 1, "a")]);
    let p = reconcile(STORE, &[memo(1, 2, "a2")], &a, &[DeviceChange::Record(memo(1, 2, "a2"))], false);
    assert!(p.writes.is_empty());
    assert_eq!(p.agreement.records[&1], Agreed { rev: 2, hash: h("a2") });
}

#[test]
fn a_full_listing_restores_what_the_device_lost() {
    let a = agreed(&[(1, 1, "a"), (2, 1, "b")]);
    // The device lists only 1: it no longer holds 2.
    let p = reconcile(STORE, &[memo(1, 1, "a"), memo(2, 1, "b")], &a, &[DeviceChange::Record(memo(1, 1, "a"))], true);
    assert_eq!(p.writes, [Write::Put { record: memo(2, 0, "b"), expect: 0 }]);
}

#[test]
fn a_refused_write_goes_again_at_the_revision_the_device_has() {
    let a = agreed(&[(1, 1, "a")]);
    let p = reconcile(STORE, &[memo(1, 2, "a2")], &a, &[], false);
    let refused = WriteResult { id: 1, applied: false, rev: 4, reason: "changed".into() };
    let (records, after) = finish(&p, &[refused], 11);
    assert_eq!(after.records[&1], Agreed { rev: 4, hash: 0 });
    let p = reconcile(STORE, &records, &after, &[], false);
    assert_eq!(p.writes, [Write::Put { record: memo(1, 4, "a2"), expect: 4 }]);
}

#[test]
fn a_new_id_the_device_holds_already_is_given_another() {
    let p = reconcile(STORE, &[memo(7, 1, "mine")], &Agreement::default(), &[], false);
    let refused = WriteResult { id: 7, applied: false, rev: 3, reason: "changed".into() };
    let (records, after) = finish(&p, &[refused], 0);
    assert!(records[0].id != 7 && !after.records.contains_key(&7));
}
