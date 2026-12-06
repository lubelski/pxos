//! Sealed sessions (docs/sync.md, "Pairing and sealed sessions"): Noise
//! `Noise_NNpsk0_25519_AESGCM_SHA256`, through the snow crate, with the
//! pairing key as the PSK and the device's cleartext hello line (with its LF)
//! as the prologue. The device is the initiator:
//!
//! ```text
//! device: <hello line> noise bytes=48  <e, and an empty payload's tag>
//! mac:    noise bytes=48  <e, and an empty payload's tag>   (or an error line)
//! ```
//!
//! Then both ways, frames: a 2-byte big-endian length, then a Noise
//! transport message (AES-256-GCM, nonces counting from 0 each way). The
//! session of protocol.rs runs inside, unchanged. Each frame carries at most
//! FRAME_PLAIN bytes of the session; a frame that does not authenticate ends
//! it.

use std::io::{self, BufRead, Read, Write};
use std::sync::{Arc, Mutex};

use crate::pairing::{counted, read_counted};
use crate::protocol::read_line;

pub const NOISE_PATTERN: &str = "Noise_NNpsk0_25519_AESGCM_SHA256";
/// The most of the session one frame carries.
pub const FRAME_PLAIN: usize = 4096;
const TAG: usize = 16;
const HANDSHAKE_BYTES: usize = 48;

fn noise(e: snow::Error) -> io::Error {
    io::Error::new(io::ErrorKind::InvalidData, format!("the sealed session failed: {e}"))
}

fn builder<'a>(prologue: &'a [u8], psk: &'a [u8; 32], fixed: Option<&'a [u8; 32]>) -> io::Result<snow::Builder<'a>> {
    let mut b = snow::Builder::new(NOISE_PATTERN.parse().map_err(noise)?)
        .prologue(prologue)
        .map_err(noise)?
        .psk(0, psk)
        .map_err(noise)?;
    if let Some(e) = fixed {
        b = b.fixed_ephemeral_key_for_testing_only(e);
    }
    Ok(b)
}

/// The Mac's side of the handshake, after the hello line was read: reads the
/// device's first message, answers with its own. `fixed`: an ephemeral key
/// for the shared format file only.
pub fn accept(
    r: &mut impl BufRead,
    w: &mut impl Write,
    hello_line: &str,
    psk: &[u8; 32],
    fixed: Option<&[u8; 32]>,
) -> io::Result<snow::TransportState> {
    let prologue = format!("{hello_line}\n");
    let mut hs = builder(prologue.as_bytes(), psk, fixed)?.build_responder().map_err(noise)?;
    let head = read_line(r)?;
    let first = read_counted(r, &head, "noise", HANDSHAKE_BYTES)?;
    let mut payload = [0u8; 64];
    // A device without the key fails here: it is told nothing more.
    hs.read_message(&first, &mut payload).map_err(noise)?;
    let mut msg = [0u8; 64];
    let n = hs.write_message(&[], &mut msg).map_err(noise)?;
    w.write_all(&counted("noise", &msg[..n]))?;
    w.flush()?;
    hs.into_transport_mode().map_err(noise)
}

/// The device's side, for tests: what src/store/sync_secure.cpp does.
pub fn connect(
    r: &mut impl BufRead,
    w: &mut impl Write,
    hello_line: &str,
    psk: &[u8; 32],
    fixed: Option<&[u8; 32]>,
) -> io::Result<Result<snow::TransportState, String>> {
    let prologue = format!("{hello_line}\n");
    let mut hs = builder(prologue.as_bytes(), psk, fixed)?.build_initiator().map_err(noise)?;
    let mut msg = [0u8; 64];
    let n = hs.write_message(&[], &mut msg).map_err(noise)?;
    let mut out = prologue.into_bytes();
    out.extend(counted("noise", &msg[..n]));
    w.write_all(&out)?;
    w.flush()?;
    let l = read_line(r)?;
    if l.is("error") {
        return Ok(Err(l.raw));
    }
    let second = read_counted(r, &l, "noise", HANDSHAKE_BYTES)?;
    let mut payload = [0u8; 64];
    hs.read_message(&second, &mut payload).map_err(noise)?;
    Ok(Ok(hs.into_transport_mode().map_err(noise)?))
}

/// One frame: the session's bytes sealed, with their length before them.
pub fn seal_frame(state: &mut snow::TransportState, plain: &[u8]) -> io::Result<Vec<u8>> {
    let mut out = vec![0u8; 2 + plain.len() + TAG];
    let n = state.write_message(plain, &mut out[2..]).map_err(noise)?;
    out[0] = (n >> 8) as u8;
    out[1] = n as u8;
    out.truncate(2 + n);
    Ok(out)
}

/// The two halves of a sealed connection share one transport state.
pub fn split<R: Read, W: Write>(state: snow::TransportState, r: R, w: W) -> (SecureReader<R>, SecureWriter<W>) {
    let state = Arc::new(Mutex::new(state));
    (
        SecureReader { inner: r, state: state.clone(), plain: Vec::new(), pos: 0 },
        SecureWriter { inner: w, state, pending: Vec::new() },
    )
}

pub struct SecureReader<R> {
    inner: R,
    state: Arc<Mutex<snow::TransportState>>,
    plain: Vec<u8>,
    pos: usize,
}

impl<R: Read> Read for SecureReader<R> {
    fn read(&mut self, buf: &mut [u8]) -> io::Result<usize> {
        while self.pos == self.plain.len() {
            let mut head = [0u8; 2];
            // A close between frames is the end; inside one, an error.
            match self.inner.read(&mut head[..1])? {
                0 => return Ok(0),
                _ => self.inner.read_exact(&mut head[1..])?,
            }
            let len = (head[0] as usize) << 8 | head[1] as usize;
            if len < TAG {
                return Err(io::Error::new(io::ErrorKind::InvalidData, "a sealed frame too short"));
            }
            let mut sealed = vec![0u8; len];
            self.inner.read_exact(&mut sealed)?;
            self.plain.resize(len, 0);
            let n = self.state.lock().unwrap().read_message(&sealed, &mut self.plain).map_err(noise)?;
            self.plain.truncate(n);
            self.pos = 0;
        }
        let n = buf.len().min(self.plain.len() - self.pos);
        buf[..n].copy_from_slice(&self.plain[self.pos..self.pos + n]);
        self.pos += n;
        Ok(n)
    }
}

/// Holds what is written until flush, then sends it as frames.
pub struct SecureWriter<W> {
    inner: W,
    state: Arc<Mutex<snow::TransportState>>,
    pending: Vec<u8>,
}

impl<W: Write> Write for SecureWriter<W> {
    fn write(&mut self, buf: &[u8]) -> io::Result<usize> {
        self.pending.extend_from_slice(buf);
        Ok(buf.len())
    }

    fn flush(&mut self) -> io::Result<()> {
        let mut state = self.state.lock().unwrap();
        for chunk in self.pending.chunks(FRAME_PLAIN) {
            self.inner.write_all(&seal_frame(&mut state, chunk)?)?;
        }
        self.pending.clear();
        self.inner.flush()
    }
}
