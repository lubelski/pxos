//! The desktop's side of PxOS record sync, for Memos. No UI: a command-line
//! program sits on it now (`pxos-desktop`), and desktop apps later.
//!
//! - [`record`]: a record and its plain-text form (the card text).
//! - [`desktop_store`]: the desktop's memos and the last agreed state with
//!   each device store, in plain-text files.
//! - [`reconcile`]: what the desktop decides from both sides' changes.
//! - [`protocol`]: one session with a device, over any byte stream.
//! - [`shared_store`]: the folder shared by two processes: a lock, a
//!   reload before every change, and a generation number to watch.
//! - [`listener`]: listening for a device, one session at a time, with
//!   progress, until a count or a stop.
//!
//! A C interface for front ends in other languages (Swift first) is the
//! `pxos-desktop-c` crate beside this one.
//!
//! The protocol and the formats are described for a person in docs/sync.md.

pub mod desktop_store;
pub mod listener;
pub mod protocol;
pub mod reconcile;
pub mod record;
pub mod shared_store;
