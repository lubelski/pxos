//! The reconciler: what the desktop decides from the device's changes, its
//! own records and the last agreed state. Pure: no files, no sockets.
//!
//! For each record:
//!
//! | Device                     | Desktop since agreed | Outcome |
//! |----------------------------|----------------------|---------|
//! | same content as desktop    | any                  | agreed, nothing sent |
//! | changed                    | unchanged            | the desktop takes the device's |
//! | changed                    | changed              | both kept: the device's under the id, the desktop's as a new memo written to the device |
//! | changed                    | deleted              | the edit wins: the desktop takes the device's |
//! | deleted                    | unchanged            | deleted on the desktop |
//! | deleted                    | changed              | the edit wins: the desktop's is written back |
//! | deleted                    | deleted              | forgotten |
//! | unchanged (not sent)       | changed or new       | written to the device |
//! | unchanged (not sent)       | deleted              | deleted on the device |
//!
//! "Changed" is a content hash that differs from the agreed one; "new" is a
//! record with no agreed state. A full listing (the device sent everything,
//! since 0) also says what the device does not hold: a record agreed
//! before and missing from it is one the device lost, and is written back.

use std::collections::{BTreeMap, BTreeSet};

use crate::desktop_store::{copy_id, Agreed, Agreement};
use crate::record::Record;

/// One change the device sent: a record as it holds it (its revision and
/// its content), or a deletion at a revision.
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

/// One write for the device, naming the revision it expects to replace (0:
/// the device must not know the id).
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Write {
    Put { record: Record, expect: u32 },
    Delete { id: u32, expect: u32 },
}

impl Write {
    pub fn id(&self) -> u32 {
        match self {
            Write::Put { record, .. } => record.id,
            Write::Delete { id, .. } => *id,
        }
    }
}

/// What the device said of one write.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct WriteResult {
    pub id: u32,
    pub applied: bool,
    /// After an applied write, the record's revision (0 for a deletion of
    /// something the device did not hold); after a refusal, the revision
    /// the device holds (0: none).
    pub rev: u32,
    pub reason: String,
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Counts {
    pub taken: usize,
    pub deleted_here: usize,
    pub conflicts: usize,
    pub agreed: usize,
}

/// The desktop's decisions for one session, before the device answers.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Plan {
    /// The desktop's records once the device's changes are taken.
    pub records: Vec<Record>,
    /// The agreed state for what is settled already; the writes' records
    /// are settled by `finish` from the results.
    pub agreement: Agreement,
    /// In id order.
    pub writes: Vec<Write>,
    pub counts: Counts,
}

/// Decides a session. `full` is true when the device sent every record it
/// holds (since 0).
pub fn reconcile(
    store: u32,
    records: &[Record],
    agreement: &Agreement,
    changes: &[DeviceChange],
    full: bool,
) -> Plan {
    let mut records: Vec<Record> = records.to_vec();
    let mut agreed = agreement.records.clone();
    let mut counts = Counts::default();
    // The device's revision now, for ids it sent: what a write must expect.
    let mut device_rev: BTreeMap<u32, u32> = BTreeMap::new();
    // Ids the device sent as deleted.
    let mut device_deleted: BTreeSet<u32> = BTreeSet::new();
    // The desktop's side of conflicts, made into new records at the end.
    let mut copies: Vec<Record> = Vec::new();

    let index = |records: &Vec<Record>, id: u32| records.iter().position(|r| r.id == id);

    if full {
        // Agreed records the device no longer lists are records it lost.
        let listed: BTreeSet<u32> = changes.iter().map(|c| c.id()).collect();
        agreed.retain(|id, _| listed.contains(id));
    }

    for change in changes {
        match change {
            DeviceChange::Record(d) => {
                let h = d.hash();
                device_rev.insert(d.id, d.rev);
                let here = index(&records, d.id);
                let a = agreed.get(&d.id).copied();
                if let Some(i) = here {
                    if records[i].hash() == h {
                        // The same content both sides: agreed, whatever led here.
                        if a != Some(Agreed { rev: d.rev, hash: h }) {
                            counts.agreed += 1;
                        }
                        agreed.insert(d.id, Agreed { rev: d.rev, hash: h });
                        continue;
                    }
                }
                let device_changed = match a {
                    None => true,
                    Some(a) => a.hash != h,
                };
                if !device_changed {
                    // The device's content is the agreed one; only the desktop may
                    // have changed it, which the writes below handle.
                    agreed.insert(d.id, Agreed { rev: d.rev, hash: h });
                    continue;
                }
                let desktop_changed = match (here, a) {
                    (None, _) => false, // deleted here, or never had: the device's is taken
                    (Some(_), None) => true,
                    (Some(i), Some(a)) => records[i].hash() != a.hash,
                };
                let mut taken = d.clone();
                if let Some(i) = here {
                    // Keep the desktop's own revision counting up.
                    taken.rev = records[i].rev + 1;
                    if desktop_changed {
                        counts.conflicts += 1;
                        copies.push(records[i].clone());
                    }
                    records[i] = taken;
                } else {
                    taken.rev = 1;
                    records.push(taken);
                }
                counts.taken += 1;
                agreed.insert(d.id, Agreed { rev: d.rev, hash: h });
            }
            DeviceChange::Deleted { id, rev } => {
                device_rev.insert(*id, *rev);
                device_deleted.insert(*id);
                let here = index(&records, *id);
                let a = agreed.remove(id);
                match (here, a) {
                    (None, _) => {} // deleted both sides, or never here
                    (Some(i), Some(a)) if records[i].hash() == a.hash => {
                        records.remove(i);
                        counts.deleted_here += 1;
                    }
                    // Changed here, or new here: the edit wins, written back below.
                    (Some(_), _) => {}
                }
            }
        }
    }

    // The desktop's side of each conflict, as a new memo.
    for mut copy in copies {
        let h = copy.hash();
        let mut id = copy_id(store, copy.id, h);
        loop {
            match index(&records, id) {
                Some(i) if records[i].hash() == h => break, // made already: a retried session
                Some(_) => id = id.wrapping_add(1).max(1),
                None if agreed.contains_key(&id) => id = id.wrapping_add(1).max(1),
                None => {
                    copy.id = id;
                    copy.rev = 1;
                    copy.created = None;
                    copy.modified = None;
                    records.push(copy);
                    break;
                }
            }
        }
    }

    // What the device needs: every record here it does not hold as agreed,
    // and a deletion for every agreed record no longer here.
    let mut writes = Vec::new();
    for r in &records {
        let a = agreed.get(&r.id);
        if a.map(|a| a.hash) == Some(r.hash()) {
            continue;
        }
        let expect = device_rev.get(&r.id).copied().or(a.map(|a| a.rev)).unwrap_or(0);
        let mut record = r.clone();
        record.rev = expect;
        record.created = None;
        record.modified = None;
        writes.push(Write::Put { record, expect });
    }
    for (id, a) in &agreed {
        if index(&records, *id).is_none() && !device_deleted.contains(id) {
            writes.push(Write::Delete { id: *id, expect: device_rev.get(id).copied().unwrap_or(a.rev) });
        }
    }
    writes.sort_by_key(|w| w.id());

    Plan {
        records,
        agreement: Agreement { since: agreement.since, records: agreed },
        writes,
        counts,
    }
}

/// The agreed state once the device has said which writes applied, and the
/// desktop's records with any id a refused new record must give up.
/// `through` is the device's sequence number the desktop now has.
pub fn finish(plan: &Plan, results: &[WriteResult], through: u32) -> (Vec<Record>, Agreement) {
    let mut records = plan.records.clone();
    let mut agreement = plan.agreement.clone();
    agreement.since = through;
    for (w, r) in plan.writes.iter().zip(results) {
        match (w, r.applied) {
            (Write::Put { record, .. }, true) => {
                agreement.records.insert(record.id, Agreed { rev: r.rev, hash: record.hash() });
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
                agreement.records.insert(w.id(), Agreed { rev: r.rev, hash: 0 });
            }
        }
    }
    (records, agreement)
}
