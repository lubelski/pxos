//! Listening for a device: one connection at a time, on the shared folder,
//! until a number of connections or a stop. What PxOS Sync runs; no UI here.
//!
//! Each connection starts with the device's cleartext hello line
//! (docs/sync.md, "Pairing and sealed sessions"):
//!
//! - another sync version: answered with this one's, and closed;
//! - `pair=new`: a pairing (pairing.rs). The front end is asked for the code
//!   a person reads off the device ([`Event::PairRequested`], then
//!   [`Listener::pairing`]'s `answer` or `cancel`), unless one was given in
//!   advance ([`Listener::pair_code`]). After it the device may go on, on the
//!   same connection, with a sealed session;
//! - `pair=<id>`: a sealed session (secure.rs) with the pairing by that id,
//!   the session of protocol.rs inside it. Another id, or none:
//!   `error reason=not_paired`.

use std::io::{self, BufReader, Write};
use std::net::{TcpListener, TcpStream};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Condvar, Mutex};
use std::time::{Duration, Instant};

use crate::pairing::{normalize_code, pair_as_mac, read_counted, PairEnd, PAIR_PAUSE, PAIR_WAIT};
use crate::protocol::{
    note_hello, parse_hello, read_line, refuse_version, run_session_with_progress, Progress, SessionOptions,
    SessionReport, SYNC_VERSION,
};
use crate::record::format_id;
use crate::secure;
use crate::shared_store::SharedStore;

pub struct Listener {
    listener: TcpListener,
    store: SharedStore,
    stop: Arc<AtomicBool>,
    desk: Arc<PairingDesk>,
    paused_until: Mutex<Option<Instant>>,
    pub options: SessionOptions,
    /// A code given in advance (the command line's `--pair-code`, the tests): every pairing
    /// uses it at once, and nobody is asked.
    pub pair_code: Option<String>,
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
    /// A device asks to pair: a person should type the code it shows. `replaces`: this Mac
    /// is paired with a device already, which a new pairing replaces.
    PairRequested { store: u32, firmware: String, replaces: bool },
    /// A pairing ended: "paired", "code" (did not match), "cancelled", "timeout" (nobody
    /// typed it in PAIR_WAIT), "device_closed" (the device stopped), "stopped", "error".
    PairEnded { paired: bool, reason: String },
    /// A device turned away at its hello: "not_paired", or "busy" (pairing paused for a
    /// few seconds after one that did not finish).
    Refused { store: u32, reason: String },
}

/// Where a front end answers a pairing request, from any thread.
#[derive(Default)]
pub struct PairingDesk {
    state: Mutex<DeskState>,
    changed: Condvar,
}

#[derive(Default)]
struct DeskState {
    waiting: bool,
    /// Some(Some(code)): typed; Some(None): cancelled.
    answer: Option<Option<String>>,
}

impl PairingDesk {
    /// The code a person typed. False when no device is waiting, or it is not six digits.
    pub fn answer(&self, code: &str) -> bool {
        let Some(code) = normalize_code(code) else { return false };
        let mut s = self.state.lock().unwrap();
        if !s.waiting {
            return false;
        }
        s.answer = Some(Some(code));
        self.changed.notify_all();
        true
    }

    /// The person cancelled.
    pub fn cancel(&self) {
        let mut s = self.state.lock().unwrap();
        if s.waiting {
            s.answer = Some(None);
            self.changed.notify_all();
        }
    }

    pub fn waiting(&self) -> bool {
        self.state.lock().unwrap().waiting
    }

    fn begin(&self) {
        let mut s = self.state.lock().unwrap();
        s.waiting = true;
        s.answer = None;
    }

    fn end(&self) {
        let mut s = self.state.lock().unwrap();
        s.waiting = false;
        s.answer = None;
    }

    fn wait(&self, timeout: Duration) -> Option<Option<String>> {
        let s = self.state.lock().unwrap();
        let (mut s, _) = self.changed.wait_timeout_while(s, timeout, |s| s.answer.is_none()).unwrap();
        s.answer.take()
    }
}

fn refused(why: impl Into<String>) -> io::Error {
    io::Error::new(io::ErrorKind::PermissionDenied, why.into())
}

impl Listener {
    /// Listens on `port` (0: any free one), on this computer only unless `all_interfaces`.
    pub fn bind(store: SharedStore, port: u16, all_interfaces: bool) -> io::Result<Listener> {
        let listener = TcpListener::bind((if all_interfaces { "0.0.0.0" } else { "127.0.0.1" }, port))?;
        listener.set_nonblocking(true)?;
        Ok(Listener {
            listener,
            store,
            stop: Arc::new(AtomicBool::new(false)),
            desk: Arc::new(PairingDesk::default()),
            paused_until: Mutex::new(None),
            options: SessionOptions::default(),
            pair_code: None,
        })
    }

    pub fn port(&self) -> u16 {
        self.listener.local_addr().map(|a| a.port()).unwrap_or(0)
    }

    /// Set it from any thread to end `run` after the connection in hand.
    pub fn stopper(&self) -> Arc<AtomicBool> {
        self.stop.clone()
    }

    /// Where a front end answers a pairing request, from any thread.
    pub fn pairing(&self) -> Arc<PairingDesk> {
        self.desk.clone()
    }

    /// Serves connections, one at a time, until `max_connections` have ended (0: no limit)
    /// or the stopper is set. Returns how many ended. A pairing and the session after it on
    /// the same connection count as one.
    pub fn run(&self, max_connections: u32, on_event: &mut dyn FnMut(&Event)) -> io::Result<u32> {
        on_event(&Event::Listening { port: self.port() });
        let mut served = 0;
        while !self.stop.load(Ordering::Relaxed) && (max_connections == 0 || served < max_connections) {
            let conn = match self.listener.accept() {
                Ok((conn, _)) => conn,
                Err(e) if e.kind() == io::ErrorKind::WouldBlock => {
                    std::thread::sleep(Duration::from_millis(50));
                    continue;
                }
                Err(e) => return Err(e),
            };
            on_event(&Event::Connected);
            match self.serve(conn, on_event) {
                Ok(Some(rep)) => on_event(&Event::Done(rep)),
                // Paired, then closed before a session: nothing synced.
                Ok(None) => on_event(&Event::Failed("the device paired, then closed before syncing".into())),
                Err(e) => on_event(&Event::Failed(e.to_string())),
            }
            served += 1;
        }
        Ok(served)
    }

    fn serve(&self, conn: TcpStream, on_event: &mut dyn FnMut(&Event)) -> io::Result<Option<SessionReport>> {
        conn.set_nonblocking(false)?;
        conn.set_read_timeout(Some(Duration::from_secs(10)))?;
        let mut r = BufReader::new(conn.try_clone()?);
        let mut w = conn.try_clone()?;
        let mut paired = false;
        loop {
            let line = match read_line(&mut r) {
                // The device may close after pairing, without a session.
                Err(e) if paired && e.kind() == io::ErrorKind::UnexpectedEof => return Ok(None),
                other => other?,
            };
            let hello = parse_hello(&line)?;
            if hello.sync_version != SYNC_VERSION {
                self.store.update(|d| note_hello(d, &hello))??;
                on_event(&Event::Session(Progress::Hello {
                    store: hello.store,
                    sync_version: hello.sync_version,
                    firmware: hello.firmware.clone(),
                }));
                return Err(refuse_version(&mut w, hello.sync_version)?);
            }
            match line.value("pair") {
                Some("new") if !paired => {
                    self.pair(&mut r, &mut w, &conn, &line.raw, hello.store, &hello.firmware, on_event)?;
                    paired = true;
                }
                Some(id) if id != "new" => {
                    let pairing = self.store.read()?.pairing.filter(|p| p.id == id);
                    let Some(pairing) = pairing else {
                        w.write_all(b"error reason=not_paired\n")?;
                        on_event(&Event::Refused { store: hello.store, reason: "not_paired".into() });
                        return Err(refused(format!(
                            "store {} is not paired with this Mac: it pairs again at its next sync",
                            format_id(hello.store)
                        )));
                    };
                    let state = secure::accept(&mut r, &mut w, &line.raw, &pairing.key, None)?;
                    let (sr, mut sw) = secure::split(state, &mut r, &mut w);
                    let mut sr = BufReader::new(sr);
                    let options = SessionOptions { expect_store: hello.store, ..self.options };
                    let rep = self.store.exclusive(|store| {
                        run_session_with_progress(store, &mut sr, &mut sw, options, &mut |p| {
                            on_event(&Event::Session(p.clone()))
                        })
                    })??;
                    return Ok(Some(rep));
                }
                _ => {
                    w.write_all(b"error reason=not_paired\n")?;
                    on_event(&Event::Refused { store: hello.store, reason: "not_paired".into() });
                    return Err(refused("a hello with no pairing"));
                }
            }
        }
    }

    fn pause(&self) {
        *self.paused_until.lock().unwrap() = Some(Instant::now() + PAIR_PAUSE);
    }

    #[allow(clippy::too_many_arguments)]
    fn pair(
        &self,
        r: &mut BufReader<TcpStream>,
        w: &mut TcpStream,
        conn: &TcpStream,
        hello_line: &str,
        store: u32,
        firmware: &str,
        on_event: &mut dyn FnMut(&Event),
    ) -> io::Result<()> {
        let head = read_line(r)?;
        let round_one = read_counted(r, &head, "pake", 1024)?;
        if self.paused_until.lock().unwrap().is_some_and(|t| Instant::now() < t) {
            w.write_all(b"error reason=busy\n")?;
            on_event(&Event::Refused { store, reason: "busy".into() });
            return Err(refused("pairing is paused for a few seconds after one that did not finish"));
        }
        let folder = self.store.read()?;
        let code = match &self.pair_code {
            Some(c) => Ok(c.clone()),
            None => {
                // Ready for an answer before anyone is asked.
                self.desk.begin();
                on_event(&Event::PairRequested {
                    store,
                    firmware: firmware.to_string(),
                    replaces: folder.pairing.is_some(),
                });
                self.wait_for_code(conn)
            }
        };
        let ended = |on_event: &mut dyn FnMut(&Event), paired: bool, reason: &str| {
            on_event(&Event::PairEnded { paired, reason: reason.to_string() })
        };
        let code = match code {
            Ok(c) => c,
            Err(reason) => {
                if reason != "device_closed" {
                    let _ = w.write_all(format!("error reason={reason}\n").as_bytes());
                }
                if reason == "cancelled" || reason == "timeout" {
                    self.pause();
                }
                ended(on_event, false, reason);
                return Err(refused(format!("pairing ended: {reason}")));
            }
        };
        let end = pair_as_mac(r, w, hello_line, &round_one, &code, folder.desktop_id, store, |p| {
            self.store.update(|d| d.set_pairing(Some(p.clone())))?
        });
        match end {
            Ok(PairEnd::Paired(_)) => {
                ended(on_event, true, "paired");
                Ok(())
            }
            Ok(PairEnd::WrongCode) => {
                self.pause();
                ended(on_event, false, "code");
                Err(refused("the code did not match"))
            }
            Err(e) => {
                ended(on_event, false, "error");
                Err(e)
            }
        }
    }

    /// Waits for a person to type the code, at most PAIR_WAIT, the desk open. Meanwhile any
    /// other connection is answered `error reason=busy` and closed, and a device that hangs
    /// up ends the wait.
    fn wait_for_code(&self, conn: &TcpStream) -> Result<String, &'static str> {
        let deadline = Instant::now() + PAIR_WAIT;
        let result = loop {
            if let Some(answer) = self.desk.wait(Duration::from_millis(100)) {
                break answer.ok_or("cancelled");
            }
            if self.stop.load(Ordering::Relaxed) {
                break Err("stopped");
            }
            if Instant::now() >= deadline {
                break Err("timeout");
            }
            if let Ok((mut other, _)) = self.listener.accept() {
                let _ = other.set_nonblocking(false);
                let _ = other.write_all(b"error reason=busy\n");
            }
            let mut b = [0u8; 1];
            let _ = conn.set_nonblocking(true);
            let gone = matches!(conn.peek(&mut b), Ok(0));
            let _ = conn.set_nonblocking(false);
            if gone {
                break Err("device_closed");
            }
        };
        self.desk.end();
        result
    }
}
