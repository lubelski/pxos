//! The reconciler: what the desktop decides from the device's changes, its
//! own records and names, and the last agreed state. Pure: no files, no
//! sockets.
//!
//! **Category names first.** The device sends every name with its number,
//! which never changes, so a rename is told from a new name:
//!
//! | Device since agreed | Desktop since agreed | Outcome |
//! |---|---|---|
//! | renamed | unchanged | the desktop takes the device's name |
//! | unchanged | renamed | the rename is written to the device |
//! | renamed | renamed, differently | the device's name wins (counted) |
//! | added | added the same name | one name: the device's number |
//! | deleted | any | gone here too, unless a desktop memo is still filed under it: then the name stays and the device makes it again when that memo is written |
//! | any | deleted | deleted on the device, unless a memo is still filed under it on either side: then the name comes back here |
//! | | added | added on the device, before the memos are written |
//!
//! A memo's category travels by name, and a rename carries every memo
//! filed under it on both sides, so a rename is never a change to a memo.
//!
//! **Then each memo.** Its content (fields but the category, and the body)
//! and its category are compared with the agreed state apart:
//!
//! | Device | Desktop | Outcome |
//! |---|---|---|
//! | the same content and category as the desktop | | agreed, nothing sent |
//! | content changed | content changed, differently | both kept: the device's under the id, the desktop's as a new memo written to the device |
//! | otherwise | | one memo: the content from the side that changed it, the category from the side that changed it; both categories changed: a named one beats Unfiled, else the device's |
//! | changed | deleted | the edit wins: the desktop takes the device's |
//! | deleted | unchanged | deleted on the desktop |
//! | deleted | changed | the edit wins: the desktop's written back |
//! | deleted | deleted | forgotten |
//! | not sent | changed, or new | written to the device |
//! | not sent | deleted | deleted on the device |
//!
//! A full listing (the device sent everything, since 0) also says what the
//! device does not hold: a memo agreed before and missing from it is one
//! the device lost, and is written back.

use std::collections::{BTreeMap, BTreeSet};

use crate::desktop_store::{copy_id, same_name, Agreed, Agreement, DesktopCategory, MAX_CATEGORIES};
use crate::record::Record;

/// One change the device sent: a memo as it holds it (its revision, its
/// content, its category by name), or a deletion at a revision.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum DeviceChange {
    Record(Record),
    Deleted { id: u32, rev: u32 },
}

impl DeviceChange {
    pub fn id(&self) -> u32 {
        match self {
            DeviceChange::Record(r) => r.id,
            DeviceChange::Deleted { id, .. } => *id,
        }
    }
}

/// One write for the device. A memo's names the revision it expects to
/// replace (0: the device must not know the id).
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Write {
    CategoryAdd { name: String },
    CategoryRename { number: u32, name: String },
    Put { record: Record, expect: u32 },
    Delete { id: u32, expect: u32 },
    CategoryDelete { number: u32 },
}

impl Write {
    /// The memo's id, 0 for a category's write.
    pub fn id(&self) -> u32 {
        match self {
            Write::Put { record, .. } => record.id,
            Write::Delete { id, .. } => *id,
            _ => 0,
        }
    }
    pub fn is_category(&self) -> bool {
        self.id() == 0
    }
}

/// What the device said of one write.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct WriteResult {
    /// The memo's id; 0 for a category's write.
    pub id: u32,
    pub applied: bool,
    /// A memo's: after an applied write, its revision (0 for a deletion of
    /// something the device did not hold); after a refusal, the revision
    /// the device holds (0: none).
    pub rev: u32,
    /// A category's: its number on the device (an added one's new number).
    pub number: u32,
    pub reason: String,
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Counts {
    pub taken: usize,
    pub deleted_here: usize,
    pub conflicts: usize,
    pub agreed: usize,
    pub merged: usize,
    /// Both sides renamed one category differently.
    pub category_conflicts: usize,
    /// A category deleted on one side kept, because a memo used it.
    pub categories_kept: usize,
    /// Memos filed Unfiled because the device holds 15 names already.
    pub unfiled_full: usize,
}

/// The desktop's decisions for one session, before the device answers.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Plan {
    /// The desktop's records once the device's changes are taken.
    pub records: Vec<Record>,
    pub categories: Vec<DesktopCategory>,
    /// The agreed state for what is settled already; the writes are settled
    /// by `finish` from the results.
    pub agreement: Agreement,
    /// Category adds and renames, then memos in id order, then category
    /// deletes: the order the device applies them in.
    pub writes: Vec<Write>,
    pub counts: Counts,
    /// Memos kept twice this session: the device's version's id, then the
    /// desktop's copy's.
    pub pairs: Vec<(u32, u32)>,
}

/// Decides a session. `device_categories` is every name the device holds,
/// with its number. `full` is true when the device sent every memo it holds
/// (since 0).
pub fn reconcile(
    store: u32,
    records: &[Record],
    categories: &[DesktopCategory],
    agreement: &Agreement,
    changes: &[DeviceChange],
    device_categories: &[(u32, String)],
    full: bool,
) -> Plan {
    let mut records: Vec<Record> = records.to_vec();
    let mut cats: Vec<DesktopCategory> = categories.to_vec();
    let mut agreed = agreement.records.clone();
    let mut agreed_cats = agreement.categories.clone();
    let mut changes: Vec<DeviceChange> = changes.to_vec();
    let mut counts = Counts::default();
    let device: BTreeMap<u32, String> = device_categories.iter().cloned().collect();

    // --- Category names: renames and adds ---------------------------------------
    let mut rename_k = BTreeMap::new(); // the desktop memos' names
    let mut rename_a = BTreeMap::new(); // the agreed memos' names
    let mut rename_d = BTreeMap::new(); // the device's changes' names
    let mut first_writes = Vec::new();
    let mut desktop_deleted: Vec<(u32, String)> = Vec::new();
    let mut device_deleted: Vec<String> = Vec::new();
    let numbers: BTreeSet<u32> = device
        .keys()
        .chain(agreed_cats.keys())
        .copied()
        .chain(cats.iter().map(|c| c.number).filter(|&n| n != 0))
        .collect();
    for n in numbers {
        let a = agreed_cats.get(&n).cloned();
        let d = device.get(&n).cloned();
        let k = cats.iter().position(|c| c.number == n);
        let kname = k.map(|i| cats[i].name.clone());
        match (a, d, kname) {
            (_, Some(d), Some(k)) if d == k => {
                agreed_cats.insert(n, d);
            }
            (None, Some(d), None) => {
                // New on the device, or both added it.
                if let Some(p) = cats.iter_mut().find(|c| c.number == 0 && same_name(&c.name, &d)) {
                    if p.name != d {
                        rename_k.insert(p.name.clone(), d.clone());
                    }
                    p.number = n;
                    p.name = d.clone();
                } else {
                    cats.push(DesktopCategory { number: n, name: d.clone() });
                }
                agreed_cats.insert(n, d);
            }
            (a, Some(d), Some(k)) => {
                let i = k_index(&cats, n);
                if a.as_deref() == Some(d.as_str()) {
                    // Renamed here only: the device takes it.
                    first_writes.push(Write::CategoryRename { number: n, name: k.clone() });
                    rename_a.insert(d.clone(), k.clone());
                    rename_d.insert(d, k);
                } else {
                    // Renamed on the device, or on both: the device's name.
                    if a.as_deref() != Some(k.as_str()) {
                        counts.category_conflicts += 1;
                    }
                    rename_k.insert(k, d.clone());
                    if let Some(a) = a {
                        rename_a.insert(a, d.clone());
                    }
                    cats[i].name = d.clone();
                    agreed_cats.insert(n, d);
                }
            }
            (Some(a), Some(d), None) => {
                // Deleted here: decided once the memos are known.
                if a != d {
                    rename_a.insert(a, d.clone());
                }
                desktop_deleted.push((n, d));
            }
            (Some(_), None, Some(k)) => {
                // Deleted on the device: kept only if a memo here uses it.
                agreed_cats.remove(&n);
                let i = k_index(&cats, n);
                cats[i].number = 0;
                device_deleted.push(k);
            }
            (Some(_), None, None) => {
                agreed_cats.remove(&n);
            }
            (None, None, Some(_)) => {
                // A number from elsewhere: a name the device has not had.
                let i = k_index(&cats, n);
                cats[i].number = 0;
            }
            (None, None, None) => {}
        }
    }
    for r in records.iter_mut() {
        if let Some(to) = rename_k.get(r.category()) {
            let to = to.clone();
            r.set_category(&to);
        }
    }
    for a in agreed.values_mut() {
        if let Some(to) = rename_a.get(&a.category) {
            a.category = to.clone();
        }
    }
    for c in changes.iter_mut() {
        if let DeviceChange::Record(r) = c {
            if let Some(to) = rename_d.get(r.category()) {
                let to = to.clone();
                r.set_category(&to);
            }
        }
    }

    // --- Memos: the device's changes ------------------------------------------------
    let mut device_rev: BTreeMap<u32, u32> = BTreeMap::new();
    let mut device_deleted_ids: BTreeSet<u32> = BTreeSet::new();
    let mut copies: Vec<Record> = Vec::new();
    let index = |records: &Vec<Record>, id: u32| records.iter().position(|r| r.id == id);

    if full {
        // Agreed records the device no longer lists are records it lost.
        let listed: BTreeSet<u32> = changes.iter().map(|c| c.id()).collect();
        agreed.retain(|id, _| listed.contains(id));
    }

    for change in &changes {
        match change {
            DeviceChange::Record(d) => {
                let (dh, dc) = (d.content_hash(), d.category().to_string());
                device_rev.insert(d.id, d.rev);
                let here = index(&records, d.id);
                let a = agreed.get(&d.id).cloned();
                let device_state = Agreed { rev: d.rev, hash: dh, category: dc.clone() };
                let Some(i) = here else {
                    // Deleted here, or never here. Changed there: the edit wins,
                    // and it is taken. Not changed: the delete is written below.
                    if a.as_ref().is_none_or(|a| a.hash != dh || a.category != dc) {
                        let mut taken = d.clone();
                        taken.rev = 1;
                        records.push(taken);
                        counts.taken += 1;
                    }
                    agreed.insert(d.id, device_state);
                    continue;
                };
                let (kh, kc) = (records[i].content_hash(), records[i].category().to_string());
                if kh == dh && kc == dc {
                    // The same both sides: agreed, whatever led here.
                    if a.as_ref() != Some(&device_state) {
                        counts.agreed += 1;
                    }
                    agreed.insert(d.id, device_state);
                    continue;
                }
                let ah = a.as_ref().map(|a| a.hash);
                let ac = a.as_ref().map(|a| a.category.clone());
                let device_content = ah != Some(dh);
                let desktop_content = ah != Some(kh);
                if device_content && desktop_content && dh != kh {
                    // Both changed the content: both kept.
                    counts.conflicts += 1;
                    copies.push(records[i].clone());
                    let mut taken = d.clone();
                    taken.rev = records[i].rev + 1;
                    records[i] = taken;
                    counts.taken += 1;
                    agreed.insert(d.id, device_state);
                    continue;
                }
                // One memo: each part from the side that changed it.
                let device_cat = ac.as_deref() != Some(dc.as_str());
                let desktop_cat = ac.as_deref() != Some(kc.as_str());
                let cat = if device_cat && desktop_cat {
                    if dc.is_empty() {
                        kc.clone()
                    } else {
                        dc.clone()
                    }
                } else if desktop_cat {
                    kc.clone()
                } else {
                    dc.clone()
                };
                let mut merged = if desktop_content { records[i].clone() } else { d.clone() };
                merged.set_category(&cat);
                merged.id = d.id;
                merged.rev = records[i].rev + 1;
                if desktop_content || (desktop_cat && cat == kc) {
                    counts.merged += 1;
                } else {
                    counts.taken += 1;
                }
                records[i] = merged;
                agreed.insert(d.id, device_state);
            }
            DeviceChange::Deleted { id, rev } => {
                device_rev.insert(*id, *rev);
                device_deleted_ids.insert(*id);
                let here = index(&records, *id);
                let a = agreed.remove(id);
                match (here, a) {
                    (None, _) => {}
                    (Some(i), Some(a)) if records[i].content_hash() == a.hash && records[i].category() == a.category => {
                        records.remove(i);
                        counts.deleted_here += 1;
                    }
                    // Changed here, or new here: the edit wins, written back below.
                    (Some(_), _) => {}
                }
            }
        }
    }

    // The desktop's side of each conflict, as a new memo, remembered as a
    // pair with the device's.
    let mut pairs = Vec::new();
    for mut copy in copies {
        let h = copy.hash();
        let original = copy.id;
        let mut id = copy_id(store, copy.id, h);
        loop {
            match index(&records, id) {
                Some(i) if records[i].hash() == h => {
                    // Made already: a retried session.
                    pairs.push((original, id));
                    break;
                }
                Some(_) => id = id.wrapping_add(1).max(1),
                None if agreed.contains_key(&id) => id = id.wrapping_add(1).max(1),
                None => {
                    copy.id = id;
                    copy.rev = 1;
                    copy.created = None;
                    copy.modified = None;
                    records.push(copy);
                    pairs.push((original, id));
                    break;
                }
            }
        }
    }

    // --- Category names: deletes, and what the device needs added --------------
    let used_here = |records: &Vec<Record>, name: &str| records.iter().any(|r| r.category() == name);
    for name in device_deleted {
        if used_here(&records, &name) {
            counts.categories_kept += 1; // the device makes it again when the memo is written
        } else {
            cats.retain(|c| c.name != name);
        }
    }
    let mut last_writes = Vec::new();
    for (n, d) in desktop_deleted {
        let used_there = changes.iter().any(|c| matches!(c, DeviceChange::Record(r) if r.category() == d));
        if used_there || used_here(&records, &d) {
            // A memo still filed under it: the name comes back here.
            counts.categories_kept += 1;
            cats.push(DesktopCategory { number: n, name: d.clone() });
            agreed_cats.insert(n, d);
        } else {
            last_writes.push(Write::CategoryDelete { number: n });
        }
    }
    // Names the device has not had: added first. Past its 15 they cannot
    // be: their memos go to Unfiled here, as the device would file them.
    let mut room = MAX_CATEGORIES.saturating_sub(device.len());
    let pending: Vec<String> = cats.iter().filter(|c| c.number == 0).map(|c| c.name.clone()).collect();
    for name in pending {
        if room > 0 {
            room -= 1;
            first_writes.push(Write::CategoryAdd { name });
        } else {
            cats.retain(|c| c.name != name);
            for r in records.iter_mut().filter(|r| r.category() == name) {
                r.set_category("");
                r.rev += 1;
                counts.unfiled_full += 1;
            }
        }
    }
    cats.sort_by_key(|c| c.name.to_ascii_lowercase());

    // --- Memos: what the device needs ----------------------------------------------
    let mut memo_writes = Vec::new();
    for r in &records {
        let a = agreed.get(&r.id);
        if a.map(|a| (a.hash, a.category.as_str())) == Some((r.content_hash(), r.category())) {
            continue;
        }
        // A memo made here and still empty (a New Memo not typed in yet) stays here: the
        // device throws away an empty memo, and would show one meanwhile.
        if r.body.is_empty() && a.is_none() && !device_rev.contains_key(&r.id) {
            continue;
        }
        let expect = device_rev.get(&r.id).copied().or(a.map(|a| a.rev)).unwrap_or(0);
        let mut record = r.clone();
        record.rev = expect;
        record.created = None;
        record.modified = None;
        memo_writes.push(Write::Put { record, expect });
    }
    for (id, a) in &agreed {
        if index(&records, *id).is_none() && !device_deleted_ids.contains(id) {
            memo_writes.push(Write::Delete { id: *id, expect: device_rev.get(id).copied().unwrap_or(a.rev) });
        }
    }
    memo_writes.sort_by_key(|w| w.id());
    let mut writes = first_writes;
    writes.extend(memo_writes);
    writes.extend(last_writes);

    Plan {
        records,
        categories: cats,
        agreement: Agreement { since: agreement.since, records: agreed, categories: agreed_cats },
        writes,
        counts,
        pairs,
    }
}

fn k_index(cats: &[DesktopCategory], n: u32) -> usize {
    cats.iter().position(|c| c.number == n).expect("a desktop name with this number")
}

/// The desktop's records, names and agreed state once the device has said
/// which writes applied. `through` is the device's sequence number the
/// desktop now has.
pub fn finish(plan: &Plan, results: &[WriteResult], through: u32) -> (Vec<Record>, Vec<DesktopCategory>, Agreement) {
    let mut records = plan.records.clone();
    let mut cats = plan.categories.clone();
    let mut agreement = plan.agreement.clone();
    agreement.since = through;
    for (w, r) in plan.writes.iter().zip(results) {
        match (w, r.applied) {
            (Write::CategoryAdd { name }, true) => {
                if let Some(c) = cats.iter_mut().find(|c| &c.name == name) {
                    c.number = r.number;
                }
                agreement.categories.insert(r.number, name.clone());
            }
            (Write::CategoryAdd { name }, false) => {
                // The device could not take it (full): its memos are Unfiled
                // there, and so here.
                cats.retain(|c| &c.name != name);
                for x in records.iter_mut().filter(|x| x.category() == name) {
                    x.set_category("");
                    x.rev += 1;
                }
                for a in agreement.records.values_mut().filter(|a| &a.category == name) {
                    a.category.clear();
                }
            }
            (Write::CategoryRename { number, name }, true) => {
                agreement.categories.insert(*number, name.clone());
            }
            (Write::CategoryRename { .. }, false) => {}
            (Write::CategoryDelete { number }, true) => {
                agreement.categories.remove(number);
            }
            (Write::CategoryDelete { number }, false) => {
                // Still in use there: the name comes back here.
                if let Some(name) = agreement.categories.get(number) {
                    cats.push(DesktopCategory { number: *number, name: name.clone() });
                    cats.sort_by_key(|c| c.name.to_ascii_lowercase());
                }
            }
            (Write::Put { record, .. }, true) => {
                agreement.records.insert(
                    record.id,
                    Agreed { rev: r.rev, hash: record.content_hash(), category: record.category().to_string() },
                );
            }
            (Write::Delete { id, .. }, true) => {
                agreement.records.remove(id);
            }
            (Write::Put { record, expect: 0 }, false) if r.rev > 0 => {
                // The device holds this id already, as another record: the
                // desktop's takes a new id and goes over next time.
                let taken: BTreeSet<u32> = records.iter().map(|x| x.id).collect();
                let mut id = record.id;
                while taken.contains(&id) || agreement.records.contains_key(&id) || id == record.id {
                    id = id.wrapping_mul(2654435761).wrapping_add(1).max(1);
                }
                if let Some(x) = records.iter_mut().find(|x| x.id == record.id) {
                    x.id = id;
                }
            }
            (_, false) => {
                // The device is at another revision than expected. Its content
                // there is not known: hash 0 matches nothing, so the desktop's
                // record goes over again, expecting that revision, unless the
                // device changes it first (then both are kept).
                agreement.records.insert(w.id(), Agreed { rev: r.rev, hash: 0, category: String::new() });
            }
        }
    }
    (records, cats, agreement)
}
