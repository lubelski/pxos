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
//! - [`pairing`]: pairing with a device once, by a code a person types
//!   ([`jpake`]: mbedTLS's EC J-PAKE, compiled from third_party/mbedtls).
//! - [`secure`]: the sealed session every sync runs inside (Noise, by snow).
//! - [`backups`]: the whole device's backups a session brings, kept by
//!   store and date, older ones thinned out.
//! - [`outside`]: events from the Mac's own calendars, read-only, kept for
//!   the device's Datebook and sent in a session's step 8.
//! - [`listener`]: listening for a device, one connection at a time, with
//!   progress, until a count or a stop.
//!
//! A C interface for front ends in other languages (Swift first) is the
//! `pxos-desktop-c` crate beside this one.
//!
//! The protocol and the formats are described for a person in docs/sync.md.

pub mod backups;
pub mod desktop_store;
pub mod jpake;
pub mod listener;
pub mod outside;
pub mod pairing;
pub mod protocol;
pub mod reconcile;
pub mod record;
pub mod secure;
pub mod shared_store;
