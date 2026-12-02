//! Listening for a device: one session at a time, on the shared folder,
//! until a number of sessions or a stop. What PxOS Sync runs; no UI here.

use std::io::{self, BufReader, BufWriter};
use std::net::TcpListener;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Arc;
use std::time::Duration;

use crate::protocol::{run_session_with_progress, Progress, SessionOptions, SessionReport};
use crate::shared_store::SharedStore;

pub struct Listener {
    listener: TcpListener,
    store: SharedStore,
    stop: Arc<AtomicBool>,
    pub options: SessionOptions,
}

/// What a listener reports as it goes, for a front end to show.
#[derive(Clone, Debug)]
pub enum Event {
    Listening { port: u16 },
    Connected,
    /// A step of the session (protocol::Progress).
    Session(Progress),
    Done(SessionReport),
    Failed(String),
}

impl Listener {
    /// Listens on `port` (0: any free one), on this computer only unless
    /// `all_interfaces`: sessions are not authenticated.
    pub fn bind(store: SharedStore, port: u16, all_interfaces: bool) -> io::Result<Listener> {
        let listener = TcpListener::bind((if all_interfaces { "0.0.0.0" } else { "127.0.0.1" }, port))?;
        listener.set_nonblocking(true)?;
        Ok(Listener { listener, store, stop: Arc::new(AtomicBool::new(false)), options: SessionOptions::default() })
    }

    pub fn port(&self) -> u16 {
        self.listener.local_addr().map(|a| a.port()).unwrap_or(0)
    }

    /// Set it from any thread to end `run` after the session in hand.
    pub fn stopper(&self) -> Arc<AtomicBool> {
        self.stop.clone()
    }

    /// Runs sessions, one at a time, until `max_sessions` have ended (0:
    /// no limit) or the stopper is set. Returns how many ended.
    pub fn run(&self, max_sessions: u32, on_event: &mut dyn FnMut(&Event)) -> io::Result<u32> {
        on_event(&Event::Listening { port: self.port() });
        let mut sessions = 0;
        while !self.stop.load(Ordering::Relaxed) && (max_sessions == 0 || sessions < max_sessions) {
            let conn = match self.listener.accept() {
                Ok((conn, _)) => conn,
                Err(e) if e.kind() == io::ErrorKind::WouldBlock => {
                    std::thread::sleep(Duration::from_millis(50));
                    continue;
                }
                Err(e) => return Err(e),
            };
            on_event(&Event::Connected);
            conn.set_nonblocking(false)?;
            conn.set_read_timeout(Some(Duration::from_secs(10)))?;
            let mut r = BufReader::new(conn.try_clone()?);
            let mut w = BufWriter::new(conn);
            let options = self.options;
            let result = self.store.exclusive(|store| {
                run_session_with_progress(store, &mut r, &mut w, options, &mut |p| on_event(&Event::Session(p.clone())))
            });
            match result.and_then(|r| r) {
                Ok(rep) => on_event(&Event::Done(rep)),
                Err(e) => on_event(&Event::Failed(e.to_string())),
            }
            sessions += 1;
        }
        Ok(sessions)
    }
}
