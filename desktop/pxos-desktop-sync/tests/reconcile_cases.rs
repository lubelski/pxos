//! The reconciler's decisions, one case each (src/reconcile.rs's table).

use pxos_desktop_sync::desktop_store::{copy_id, Agreed, Agreement, DesktopCategory};
use pxos_desktop_sync::reconcile::{finish, reconcile as reconcile_all, DeviceChange, Plan, Write, WriteResult};
use pxos_desktop_sync::record::{content_hash, Record};

/// The memo cases, with no category names on either side.
fn reconcile(store: u32, records: &[Record], a: &Agreement, changes: &[DeviceChange], full: bool) -> Plan {
    reconcile_all(store, records, &[], a, changes, &[], full)
}
fn finish2(p: &Plan, r: &[WriteResult], through: u32) -> (Vec<Record>, Agreement) {
    let (records, _, a) = finish(p, r, through);
    (records, a)
}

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
        a.records.insert(id, Agreed { rev, hash: h(body), category: String::new() });
    }
    a
}
fn bodies(rs: &[Record]) -> Vec<&str> {
    rs.iter().map(|r| r.body.as_str()).collect()
}
fn applied(id: u32, rev: u32) -> WriteResult {
    WriteResult { id, applied: true, rev, number: 0, reason: String::new() }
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
    assert_eq!(p.agreement.records[&1], Agreed { rev: 2, hash: h("a2"), category: String::new() });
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
    let (_, after) = finish2(&p, &[applied(1, 2), applied(2, 2), applied(9, 1)], 13);
    assert_eq!(after.since, 13);
    assert_eq!(after.records.keys().copied().collect::<Vec<_>>(), [1, 9]);
}

#[test]
fn edited_on_both_sides_keeps_both() {
    let a = agreed(&[(1, 1, "a")]);
    let changes = [DeviceChange::Record(memo(1, 2, "device's"))];
    let p = reconcile(STORE, &[memo(1, 2, "desktop's")], &a, &changes, false);
    let copy = copy_id(STORE, 1, memo(1, 2, "desktop's").hash());
    assert_eq!(bodies(&p.records), ["device's", "desktop's"]);
    assert_eq!(p.records[1].id, copy);
    assert_eq!(p.writes, [Write::Put { record: memo(copy, 0, "desktop's"), expect: 0 }]);
    assert_eq!(p.counts.conflicts, 1);
    assert_eq!(p.pairs, [(1, copy)], "remembered as a pair: the device's, then the desktop's");
    // The same edit both sides is no conflict.
    let p = reconcile(STORE, &[memo(1, 2, "same")], &a, &[DeviceChange::Record(memo(1, 2, "same"))], false);
    assert!(p.writes.is_empty() && p.records.len() == 1 && p.counts.conflicts == 0);
}

#[test]
fn a_conflict_retried_makes_one_copy() {
    // The first try's copy reached the device, then the session was cut:
    // the device now sends the copy too, as a record new to the desktop.
    let a = agreed(&[(1, 1, "a")]);
    let copy = copy_id(STORE, 1, memo(1, 2, "desktop's").hash());
    let changes = [DeviceChange::Record(memo(1, 2, "device's")), DeviceChange::Record(memo(copy, 1, "desktop's"))];
    let p = reconcile(STORE, &[memo(1, 2, "desktop's")], &a, &changes, false);
    assert_eq!(bodies(&p.records), ["device's", "desktop's"]);
    assert!(p.writes.is_empty());
    assert_eq!(p.pairs, [(1, copy)], "the retry remembers the pair too");
}

#[test]
fn deleted_on_the_device_edited_on_the_desktop_comes_back() {
    let a = agreed(&[(1, 1, "a")]);
    let p = reconcile(STORE, &[memo(1, 2, "a2")], &a, &[DeviceChange::Deleted { id: 1, rev: 2 }], false);
    assert_eq!(p.writes, [Write::Put { record: memo(1, 2, "a2"), expect: 2 }]);
    let (_, after) = finish2(&p, &[applied(1, 3)], 12);
    assert_eq!(after.records[&1], Agreed { rev: 3, hash: h("a2"), category: String::new() });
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
    assert_eq!(p.agreement.records[&1], Agreed { rev: 2, hash: h("a2"), category: String::new() });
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
    let refused = WriteResult { id: 1, applied: false, rev: 4, number: 0, reason: "changed".into() };
    let (records, after) = finish2(&p, &[refused], 11);
    assert_eq!(after.records[&1], Agreed { rev: 4, hash: 0, category: String::new() });
    let p = reconcile(STORE, &records, &after, &[], false);
    assert_eq!(p.writes, [Write::Put { record: memo(1, 4, "a2"), expect: 4 }]);
}

#[test]
fn a_new_id_the_device_holds_already_is_given_another() {
    let p = reconcile(STORE, &[memo(7, 1, "mine")], &Agreement::default(), &[], false);
    let refused = WriteResult { id: 7, applied: false, rev: 3, number: 0, reason: "changed".into() };
    let (records, after) = finish2(&p, &[refused], 0);
    assert!(records[0].id != 7 && !after.records.contains_key(&7));
}

// --- Categories ---------------------------------------------------------------------

fn filed(id: u32, rev: u32, body: &str, cat: &str) -> Record {
    let mut r = memo(id, rev, body);
    r.set_category(cat);
    r
}
fn cat(number: u32, name: &str) -> DesktopCategory {
    DesktopCategory { number, name: name.into() }
}
fn agreed_filed(items: &[(u32, u32, &str, &str)], names: &[(u32, &str)]) -> Agreement {
    let mut a = Agreement { since: 10, ..Default::default() };
    for &(id, rev, body, c) in items {
        a.records.insert(id, Agreed { rev, hash: h(body), category: c.into() });
    }
    for &(n, name) in names {
        a.categories.insert(n, name.into());
    }
    a
}
fn device(names: &[(u32, &str)]) -> Vec<(u32, String)> {
    names.iter().map(|&(n, s)| (n, s.to_string())).collect()
}

#[test]
fn a_rename_on_the_device_carries_the_desktops_memos() {
    let a = agreed_filed(&[(1, 1, "a", "Work")], &[(2, "Work")]);
    let p = reconcile_all(STORE, &[filed(1, 1, "a", "Work")], &[cat(2, "Work")], &a, &[], &device(&[(2, "Job")]), false);
    assert!(p.writes.is_empty(), "{:?}", p.writes);
    assert_eq!(p.records[0].category(), "Job");
    assert_eq!(p.categories, [cat(2, "Job")]);
    assert_eq!(p.agreement.records[&1].category, "Job");
}

#[test]
fn a_rename_on_the_desktop_goes_to_the_device() {
    let a = agreed_filed(&[(1, 1, "a", "Work")], &[(2, "Work")]);
    let p = reconcile_all(STORE, &[filed(1, 1, "a", "Job")], &[cat(2, "Job")], &a, &[], &device(&[(2, "Work")]), false);
    assert_eq!(p.writes, [Write::CategoryRename { number: 2, name: "Job".into() }]);
}

#[test]
fn renamed_on_both_sides_the_device_wins() {
    let a = agreed_filed(&[(1, 1, "a", "Work")], &[(2, "Work")]);
    let p =
        reconcile_all(STORE, &[filed(1, 1, "a", "Office")], &[cat(2, "Office")], &a, &[], &device(&[(2, "Job")]), false);
    assert!(p.writes.is_empty());
    assert_eq!(p.records[0].category(), "Job");
    assert_eq!(p.counts.category_conflicts, 1);
}

#[test]
fn a_name_added_here_is_added_there_before_its_memo() {
    let p = reconcile_all(
        STORE,
        &[filed(9, 1, "new", "Garden")],
        &[cat(0, "Garden")],
        &Agreement::default(),
        &[],
        &device(&[(1, "Personal")]),
        false,
    );
    assert_eq!(p.writes[0], Write::CategoryAdd { name: "Garden".into() });
    assert!(matches!(&p.writes[1], Write::Put { record, .. } if record.category() == "Garden"));
    let results = [
        WriteResult { id: 0, applied: true, rev: 0, number: 7, reason: String::new() },
        WriteResult { id: 9, applied: true, rev: 1, number: 0, reason: String::new() },
    ];
    let (_, cats, a) = finish(&p, &results, 11);
    assert!(cats.contains(&cat(7, "Garden")) && a.categories[&7] == "Garden");
}

#[test]
fn the_same_name_added_on_both_sides_is_one() {
    let p = reconcile_all(STORE, &[], &[cat(0, "garden")], &Agreement::default(), &[], &device(&[(4, "Garden")]), false);
    assert!(p.writes.is_empty());
    assert_eq!(p.categories, [cat(4, "Garden")]);
}

#[test]
fn deleted_on_the_device_while_filed_under_here_is_kept() {
    // The device deleted Work (its memo 1 went to Unfiled); the desktop
    // filed its own memo 2 under Work meanwhile.
    let a = agreed_filed(&[(1, 1, "a", "Work"), (2, 1, "b", "")], &[(2, "Work")]);
    let changes = [DeviceChange::Record(memo(1, 2, "a"))];
    let p = reconcile_all(
        STORE,
        &[filed(1, 1, "a", "Work"), filed(2, 2, "b", "Work")],
        &[cat(2, "Work")],
        &a,
        &changes,
        &device(&[]),
        false,
    );
    assert_eq!(p.records[0].category(), "", "the device's move to Unfiled is taken");
    assert_eq!(p.counts.categories_kept, 1);
    assert_eq!(p.writes[0], Write::CategoryAdd { name: "Work".into() });
    assert!(matches!(&p.writes[1], Write::Put { record, .. } if record.id == 2 && record.category() == "Work"));
}

#[test]
fn deleted_on_the_device_and_unused_here_is_gone() {
    let a = agreed_filed(&[(1, 1, "a", "Work")], &[(2, "Work")]);
    let changes = [DeviceChange::Record(memo(1, 2, "a"))];
    let p =
        reconcile_all(STORE, &[filed(1, 1, "a", "Work")], &[cat(2, "Work")], &a, &changes, &device(&[]), false);
    assert!(p.writes.is_empty() && p.categories.is_empty());
    assert_eq!(p.records[0].category(), "");
}

#[test]
fn deleted_here_goes_to_the_device_after_the_memos() {
    // The desktop deleted Work, which moved its memo to Unfiled.
    let a = agreed_filed(&[(1, 1, "a", "Work")], &[(2, "Work")]);
    let p = reconcile_all(STORE, &[filed(1, 2, "a", "")], &[], &a, &[], &device(&[(2, "Work")]), false);
    assert!(matches!(&p.writes[0], Write::Put { record, expect: 1 } if record.category().is_empty()));
    assert_eq!(p.writes[1], Write::CategoryDelete { number: 2 });
}

#[test]
fn deleted_here_while_the_device_filed_a_memo_under_it_comes_back() {
    let a = agreed_filed(&[], &[(2, "Work")]);
    let changes = [DeviceChange::Record(filed(5, 1, "new there", "Work"))];
    let p = reconcile_all(STORE, &[], &[], &a, &changes, &device(&[(2, "Work")]), false);
    assert!(p.writes.is_empty());
    assert_eq!(p.categories, [cat(2, "Work")]);
    assert_eq!(p.counts.categories_kept, 1);
}

#[test]
fn content_and_category_changed_on_different_sides_merge() {
    let a = agreed_filed(&[(1, 1, "a", "")], &[(2, "Work")]);
    // The device edited the text; the desktop filed it under Work.
    let changes = [DeviceChange::Record(memo(1, 2, "a, edited there"))];
    let p = reconcile_all(STORE, &[filed(1, 2, "a", "Work")], &[cat(2, "Work")], &a, &changes, &device(&[(2, "Work")]), false);
    assert_eq!(p.counts.conflicts, 0);
    assert_eq!(p.records.len(), 1);
    assert!(matches!(&p.writes[0], Write::Put { record, expect: 2 } if record.body == "a, edited there" && record.category() == "Work"));
}

#[test]
fn past_fifteen_names_a_new_one_files_its_memos_unfiled() {
    let names: Vec<(u32, String)> = (1..=15).map(|n| (n, format!("C{n}"))).collect();
    let cats: Vec<DesktopCategory> = names.iter().map(|(n, s)| cat(*n, s)).chain([cat(0, "Sixteen")]).collect();
    let mut a = Agreement::default();
    for (n, s) in &names {
        a.categories.insert(*n, s.clone());
    }
    let p = reconcile_all(STORE, &[filed(9, 1, "x", "Sixteen")], &cats, &a, &[], &names, false);
    assert_eq!(p.counts.unfiled_full, 1);
    assert!(matches!(&p.writes[0], Write::Put { record, .. } if record.category().is_empty()));
}

#[test]
fn a_pair_ends_by_itself_or_when_resolved() {
    use pxos_desktop_sync::desktop_store::{DesktopStore, Pair};
    let dir = std::env::temp_dir().join(format!("pxos-pairs-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&dir);
    let mut s = DesktopStore::open(&dir).unwrap();
    s.records = vec![memo(1, 1, "device's"), memo(2, 1, "desktop's"), memo(3, 1, "x"), memo(4, 1, "y")];
    s.add_pairs(&[(1, 2), (3, 4), (1, 2)]);
    assert_eq!(s.pairs.len(), 2);
    // The two the same again: it ends.
    s.edit(4, "x");
    s.prune_pairs();
    assert_eq!(s.pairs, [Pair { device: 1, desktop: 2 }]);
    // Keep the desktop's: the device's memo goes.
    assert!(s.keep_one(2));
    assert!(s.find(1).is_none() && s.find(2).is_some() && s.pairs.is_empty());
    assert!(!s.keep_both(2));
    std::fs::remove_dir_all(&dir).unwrap();
}

#[test]
fn a_new_memo_still_empty_stays_here() {
    let p = reconcile(STORE, &[memo(9, 1, ""), memo(8, 1, "typed")], &Agreement::default(), &[], false);
    assert_eq!(p.writes, [Write::Put { record: memo(8, 0, "typed"), expect: 0 }]);
    // Emptied, a memo the device has goes as any edit does.
    let a = agreed(&[(1, 1, "a")]);
    let p = reconcile(STORE, &[memo(1, 2, "")], &a, &[], false);
    assert_eq!(p.writes, [Write::Put { record: memo(1, 1, ""), expect: 1 }]);
}
