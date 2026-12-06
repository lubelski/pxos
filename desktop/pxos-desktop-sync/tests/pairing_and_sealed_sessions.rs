//! Pairing and sealed sessions through a real listener on this computer
//! (docs/sync.md, "Pairing and sealed sessions"), with the device played by
//! this test through the library's own device halves (pairing::pair_as_device,
//! secure::connect): pairing, a wrong code, the pause after it, a request
//! while one waits, cancelling, a sealed session, a tampered frame, a
//! replayed session, a wrong key, and forgetting. And the shared format file
//! sync-tests/formats/noise-session.txt, which pins the device's Noise
//! (src/store/sync_secure.cpp) to snow's byte for byte.

use std::fs;
use std::io::{BufRead, BufReader, Read, Write};
use std::net::TcpStream;
use std::path::PathBuf;
use std::sync::mpsc;
use std::sync::Arc;
use std::thread;
use std::time::Duration;

use pxos_desktop_sync::listener::{Event, Listener, PairingDesk};
use pxos_desktop_sync::pairing::{counted, hex, pair_as_device, unhex, Pairing};
use pxos_desktop_sync::protocol::read_line;
use pxos_desktop_sync::secure::{self, seal_frame, FRAME_PLAIN, NOISE_PATTERN};
use pxos_desktop_sync::shared_store::SharedStore;

const STORE: &str = "5eed0001";

fn hello(pair: &str) -> String {
    format!("pxos-sync 6 hello store={STORE} app=memos firmware=b80 pair={pair}")
}

/// A listener on a thread, its events on a channel, its pairing desk at hand.
struct Mac {
    shared: SharedStore,
    port: u16,
    events: mpsc::Receiver<String>,
    desk: Arc<PairingDesk>,
    stop: Arc<std::sync::atomic::AtomicBool>,
    dir: PathBuf,
}

impl Mac {
    fn start(name: &str) -> Mac {
        let dir = std::env::temp_dir().join(format!("pxos-pairing-{name}-{}", std::process::id()));
        let _ = fs::remove_dir_all(&dir);
        let shared = SharedStore::open(&dir).unwrap();
        let listener = Listener::bind(shared.clone(), 0, false).unwrap();
        let (port, desk, stop) = (listener.port(), listener.pairing(), listener.stopper());
        let (tx, events) = mpsc::channel();
        thread::spawn(move || {
            listener
                .run(0, &mut |e| {
                    let s = match e {
                        Event::PairRequested { replaces, .. } => format!("pair_requested replaces={replaces}"),
                        Event::PairEnded { paired, reason } => format!("pair_ended paired={paired} reason={reason}"),
                        Event::Refused { reason, .. } => format!("refused {reason}"),
                        Event::Done(r) => format!("done received={} applied={}", r.received, r.applied),
                        Event::Failed(why) => format!("failed {why}"),
                        _ => return,
                    };
                    let _ = tx.send(s);
                })
                .unwrap();
        });
        Mac { shared, port, events, desk, stop, dir }
    }

    fn connect(&self) -> (BufReader<TcpStream>, TcpStream) {
        let c = TcpStream::connect(("127.0.0.1", self.port)).unwrap();
        c.set_read_timeout(Some(Duration::from_secs(10))).unwrap();
        (BufReader::new(c.try_clone().unwrap()), c)
    }

    fn event(&self) -> String {
        self.events.recv_timeout(Duration::from_secs(10)).expect("an event")
    }

    /// Waits for the event that starts with `what`, skipping others.
    fn expect(&self, what: &str) -> String {
        loop {
            let e = self.event();
            if e.starts_with(what) {
                return e;
            }
        }
    }

    /// Answers the next pairing request with `code`, from another thread, as a person would.
    fn will_type(&self, code: &'static str) {
        let desk = self.desk.clone();
        thread::spawn(move || {
            for _ in 0..500 {
                if desk.answer(code) {
                    return;
                }
                thread::sleep(Duration::from_millis(10));
            }
        });
    }

    fn pairing(&self) -> Option<Pairing> {
        self.shared.read().unwrap().pairing
    }
}

impl Drop for Mac {
    fn drop(&mut self) {
        self.stop.store(true, std::sync::atomic::Ordering::Relaxed);
        let _ = fs::remove_dir_all(&self.dir);
    }
}

/// The device's side of one quiet session (nothing to send) inside a sealed link: its
/// hello, no changes, the writes read, no results, the ack read, no backup.
fn quiet_session(r: &mut impl BufRead, w: &mut impl Write) -> String {
    w.write_all(format!("pxos-sync 6 hello store={STORE} app=memos firmware=b80\n").as_bytes()).unwrap();
    w.flush().unwrap();
    let answer = read_line(r).unwrap();
    assert!(answer.is("pxos-sync"), "{}", answer.raw);
    w.write_all(b"changes since=0 top=0 count=0\ncategories count=0\nend\n").unwrap();
    w.flush().unwrap();
    assert_eq!(read_line(r).unwrap().raw, "writes count=0");
    assert_eq!(read_line(r).unwrap().raw, "end");
    w.write_all(b"results count=0 through=0\nend\n").unwrap();
    w.flush().unwrap();
    let ack = read_line(r).unwrap().raw;
    w.write_all(b"backup none\noutside unchanged state=0000000000000000\n").unwrap();
    w.flush().unwrap();
    ack
}

/// Bytes written, kept as well as sent: to replay a session later.
struct Tee<W> {
    inner: W,
    kept: Vec<u8>,
}

impl<W: Write> Write for Tee<W> {
    fn write(&mut self, b: &[u8]) -> std::io::Result<usize> {
        self.kept.extend_from_slice(b);
        self.inner.write_all(b)?;
        Ok(b.len())
    }
    fn flush(&mut self) -> std::io::Result<()> {
        self.inner.flush()
    }
}

#[test]
fn pair_then_sync_sealed_then_forget() {
    let mac = Mac::start("happy");
    mac.will_type("482 913");
    let (mut r, mut w) = mac.connect();
    let paired = pair_as_device(&mut r, &mut w, &hello("new"), "482913").unwrap().unwrap();
    assert_eq!(mac.expect("pair_"), "pair_requested replaces=false");
    assert_eq!(mac.expect("pair_ended"), "pair_ended paired=true reason=paired");
    let kept = mac.pairing().expect("the Mac keeps the pairing");
    assert_eq!((kept.id.as_str(), kept.key, kept.store), (paired.id.as_str(), paired.key, 0x5eed0001));
    // Readable by its owner only.
    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        let mode = fs::metadata(mac.dir.join("pairing.txt")).unwrap().permissions().mode();
        assert_eq!(mode & 0o777, 0o600);
    }

    // The session after it, on the same connection.
    let t = secure::connect(&mut r, &mut w, &hello(&paired.id), &paired.key, None).unwrap().unwrap();
    let (sr, mut sw) = secure::split(t, &mut r, &mut w);
    assert_eq!(quiet_session(&mut BufReader::new(sr), &mut sw), "ack through=0");
    assert_eq!(mac.expect("done"), "done received=0 applied=0");

    // A new connection: a sealed session alone.
    let (mut r, mut w) = mac.connect();
    let t = secure::connect(&mut r, &mut w, &hello(&paired.id), &paired.key, None).unwrap().unwrap();
    let (sr, mut sw) = secure::split(t, &mut r, &mut w);
    assert_eq!(quiet_session(&mut BufReader::new(sr), &mut sw), "ack through=0");
    mac.expect("done");

    // Forgotten on the Mac: turned away at the hello.
    mac.shared.update(|d| d.set_pairing(None)).unwrap().unwrap();
    assert!(!mac.dir.join("pairing.txt").exists());
    let (mut r, mut w) = mac.connect();
    let e = secure::connect(&mut r, &mut w, &hello(&paired.id), &paired.key, None).unwrap().unwrap_err();
    assert_eq!(e, "error reason=not_paired");
    assert_eq!(mac.expect("refused"), "refused not_paired");
}

#[test]
fn a_wrong_code_keeps_nothing_and_pauses_pairing() {
    let mac = Mac::start("wrong");
    mac.will_type("111111");
    let (mut r, mut w) = mac.connect();
    let end = pair_as_device(&mut r, &mut w, &hello("new"), "222222").unwrap();
    assert_eq!(end.unwrap_err(), "error reason=code");
    assert_eq!(mac.expect("pair_ended"), "pair_ended paired=false reason=code");
    assert!(mac.pairing().is_none());
    // Straight after: refused for a few seconds, before anyone is asked.
    let (mut r, mut w) = mac.connect();
    let end = pair_as_device(&mut r, &mut w, &hello("new"), "111111").unwrap();
    assert_eq!(end.unwrap_err(), "error reason=busy");
    assert_eq!(mac.expect("refused"), "refused busy");
}

#[test]
fn a_request_while_one_waits_is_refused_and_cancel_ends_it() {
    let mac = Mac::start("busy");
    let (mut r, mut w) = mac.connect();
    let first = thread::spawn(move || pair_as_device(&mut r, &mut w, &hello("new"), "123456").unwrap());
    assert_eq!(mac.expect("pair_requested"), "pair_requested replaces=false");
    let (mut r2, mut w2) = mac.connect();
    w2.write_all(format!("{}\n", hello("new")).as_bytes()).unwrap();
    assert_eq!(read_line(&mut r2).unwrap().raw, "error reason=busy");
    mac.desk.cancel();
    assert_eq!(first.join().unwrap().unwrap_err(), "error reason=cancelled");
    assert_eq!(mac.expect("pair_ended"), "pair_ended paired=false reason=cancelled");
    assert!(mac.pairing().is_none());
}

fn paired_mac(name: &str) -> (Mac, Pairing) {
    let mac = Mac::start(name);
    mac.will_type("654321");
    let (mut r, mut w) = mac.connect();
    let p = pair_as_device(&mut r, &mut w, &hello("new"), "654321").unwrap().unwrap();
    drop((r, w));
    mac.expect("pair_ended");
    // Closed after pairing, before a session: said, nothing synced.
    assert!(mac.expect("failed").contains("closed before syncing"));
    (mac, p)
}

#[test]
fn a_tampered_frame_ends_the_session_with_nothing_changed() {
    let (mac, p) = paired_mac("tamper");
    let (mut r, mut w) = mac.connect();
    let mut t = secure::connect(&mut r, &mut w, &hello(&p.id), &p.key, None).unwrap().unwrap();
    let mut frame = seal_frame(&mut t, format!("pxos-sync 6 hello store={STORE} app=memos firmware=b80\n").as_bytes()).unwrap();
    let last = frame.len() - 1;
    frame[last] ^= 1;
    w.write_all(&frame).unwrap();
    let mut rest = Vec::new();
    let _ = r.read_to_end(&mut rest);
    assert!(rest.is_empty(), "the Mac answers a tampered frame with nothing");
    assert!(mac.expect("failed").contains("sealed session failed"));
    assert!(mac.shared.read().unwrap().agreements.is_empty());
}

#[test]
fn a_replayed_session_fails_at_its_first_frame() {
    let (mac, p) = paired_mac("replay");
    // One real session, its bytes from the device kept.
    let (mut r, w) = mac.connect();
    let mut tee = Tee { inner: w, kept: Vec::new() };
    let t = secure::connect(&mut r, &mut tee, &hello(&p.id), &p.key, None).unwrap().unwrap();
    let (sr, mut sw) = secure::split(t, &mut r, &mut tee);
    let mut sr = BufReader::new(sr);
    assert_eq!(quiet_session(&mut sr, &mut sw), "ack through=0");
    drop((sr, sw));
    mac.expect("done");
    let since = mac.shared.read().unwrap().agreements[&0x5eed0001].since;
    let kept = tee.kept;

    // Replayed whole on a new connection: the Mac's new ephemeral key makes new session
    // keys, so the first frame fails.
    let (mut r, mut w) = mac.connect();
    w.write_all(&kept).unwrap();
    let mut answer = Vec::new();
    let _ = r.read_to_end(&mut answer);
    assert!(answer.starts_with(b"noise bytes=48\n"), "the handshake's first message alone is replayable");
    assert!(mac.expect("failed").contains("sealed session failed"));
    assert_eq!(mac.shared.read().unwrap().agreements[&0x5eed0001].since, since);
}

#[test]
fn the_right_id_with_another_key_fails_the_handshake() {
    let (mac, p) = paired_mac("key");
    let (mut r, mut w) = mac.connect();
    let mut wrong = p.key;
    wrong[0] ^= 1;
    assert!(secure::connect(&mut r, &mut w, &hello(&p.id), &wrong, None).is_err());
    assert!(mac.expect("failed").contains("sealed session failed"));
}

#[test]
fn another_version_is_answered_with_ours_before_pairing() {
    let mac = Mac::start("version");
    let (mut r, mut w) = mac.connect();
    w.write_all(b"pxos-sync 2 hello store=5eed0001 app=memos firmware=b70\n").unwrap();
    assert_eq!(read_line(&mut r).unwrap().raw, "error reason=version sync=6");
    assert!(mac.expect("failed").contains("the device needs updating"));
}

// --- The shared format file ------------------------------------------------------------

fn formats() -> PathBuf {
    PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../sync-tests/formats")
}

fn bytes(seed: u8) -> [u8; 32] {
    std::array::from_fn(|i| seed.wrapping_mul(31).wrapping_add(i as u8 * 7))
}

/// What snow sends both ways with fixed keys: the device's opening and three of its
/// session's messages (the last over FRAME_PLAIN, so two frames), the Mac's answer and
/// one message.
fn noise_session_text() -> String {
    let psk = bytes(1);
    let (de, me) = (bytes(2), bytes(3));
    let line = format!("pxos-sync 6 hello store={STORE} app=memos firmware=b58_0dde9f2 pair=00112233445566ff");
    let prologue = format!("{line}\n");
    let builder = |e: &'static [u8; 32]| {
        snow::Builder::new(NOISE_PATTERN.parse().unwrap())
            .prologue(prologue.as_bytes())
            .unwrap()
            .psk(0, &psk)
            .unwrap()
            .fixed_ephemeral_key_for_testing_only(e)
    };
    let de: &'static [u8; 32] = Box::leak(Box::new(de));
    let me: &'static [u8; 32] = Box::leak(Box::new(me));
    let mut device = builder(de).build_initiator().unwrap();
    let mut mac = builder(me).build_responder().unwrap();
    let mut m1 = [0u8; 64];
    let n1 = device.write_message(&[], &mut m1).unwrap();
    mac.read_message(&m1[..n1], &mut [0u8; 64]).unwrap();
    let mut m2 = [0u8; 64];
    let n2 = mac.write_message(&[], &mut m2).unwrap();
    device.read_message(&m2[..n2], &mut [0u8; 64]).unwrap();
    let mut device = device.into_transport_mode().unwrap();
    let mut mac = mac.into_transport_mode().unwrap();

    let device_1 = format!("pxos-sync 6 hello store={STORE} app=memos firmware=b58_0dde9f2\n").into_bytes();
    let mac_1 = b"pxos-sync 6 desktop=0d0d0d0d since=4 library=0.5.0 backup=0000000000000000 restore=0000000000000000 outside=0000000000000000\n".to_vec();
    let device_2: Vec<u8> = (0..FRAME_PLAIN + 904).map(|i| b'a' + (i % 26) as u8).collect();
    let frames = |state: &mut snow::TransportState, plain: &[u8]| -> Vec<u8> {
        plain.chunks(FRAME_PLAIN).flat_map(|c| seal_frame(state, c).unwrap()).collect()
    };
    let mut device_sends = prologue.clone().into_bytes();
    device_sends.extend(counted("noise", &m1[..n1]));
    device_sends.extend(frames(&mut device, &device_1));
    device_sends.extend(frames(&mut device, &device_2));
    let mut mac_sends = counted("noise", &m2[..n2]);
    mac_sends.extend(frames(&mut mac, &mac_1));

    format!(
        "# One sealed session's opening and first frames both ways, as snow writes them with\n\
         # fixed keys ({NOISE_PATTERN}). The device's code (src/store/sync_secure.cpp)\n\
         # must send device-sends byte for byte given the same keys and the Mac's bytes, and\n\
         # read the Mac's message from them (test/host/test_sync_secure.cpp). Written by\n\
         # desktop/pxos-desktop-sync/tests/pairing_and_sealed_sessions.rs; PXOS_WRITE_FORMATS=1\n\
         # writes it again. Hex unless said.\n\
         psk {}\nhello {line}\ndevice-ephemeral {}\nmac-ephemeral {}\n\
         device-plain-1 {}\nmac-plain-1 {}\ndevice-plain-2 {}\n\
         device-sends {}\nmac-sends {}\n",
        hex(&psk),
        hex(de),
        hex(me),
        hex(&device_1),
        hex(&mac_1),
        hex(&device_2),
        hex(&device_sends),
        hex(&mac_sends),
    )
}

#[test]
fn the_shared_noise_session() {
    let path = formats().join("noise-session.txt");
    let text = noise_session_text();
    if std::env::var_os("PXOS_WRITE_FORMATS").is_some() {
        fs::write(&path, &text).unwrap();
    }
    assert_eq!(fs::read_to_string(&path).unwrap(), text, "run with PXOS_WRITE_FORMATS=1 after a deliberate change");
    // The file's Mac half read back through the library's own responder.
    let field = |k: &str| {
        let line = text.lines().find(|l| l.starts_with(&format!("{k} "))).unwrap();
        line[k.len() + 1..].to_string()
    };
    let psk: [u8; 32] = unhex(&field("psk")).unwrap().try_into().unwrap();
    let me: [u8; 32] = unhex(&field("mac-ephemeral")).unwrap().try_into().unwrap();
    let device_sends = unhex(&field("device-sends")).unwrap();
    let mut r = BufReader::new(&device_sends[..]);
    let hello_line = read_line(&mut r).unwrap().raw;
    let mut out = Vec::new();
    let t = secure::accept(&mut r, &mut out, &hello_line, &psk, Some(&me)).unwrap();
    let (mut sr, mut sw) = secure::split(t, r, &mut out);
    sw.write_all(&unhex(&field("mac-plain-1")).unwrap()).unwrap();
    sw.flush().unwrap();
    let mut got = Vec::new();
    sr.read_to_end(&mut got).unwrap();
    let mut expect = unhex(&field("device-plain-1")).unwrap();
    expect.extend(unhex(&field("device-plain-2")).unwrap());
    assert_eq!(got, expect);
    assert_eq!(hex(&out), field("mac-sends"));
}
