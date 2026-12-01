//! The desktop's side of PxOS record sync, for Memos. No UI: a command-line
//! program sits on it now (`pxos-desktop`), and desktop apps later.
//!
//! - [`record`]: a record and its plain-text form (the card text).
//! - [`desktop_store`]: the desktop's memos and the last agreed state with
//!   each device store, in plain-text files.
//! - [`reconcile`]: what the desktop decides from both sides' changes.
//! - [`protocol`]: one session with a device, over any byte stream.
//!
//! The protocol and the formats are described for a person in docs/sync.md.

pub mod desktop_store;
pub mod protocol;
pub mod reconcile;
pub mod record;
