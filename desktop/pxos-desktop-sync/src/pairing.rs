//! Pairing with a device, the Mac's side (docs/sync.md, "Pairing and sealed
//! sessions"). The device shows a six-digit code; a person types it here;
//! the two run EC J-PAKE with it (jpake.rs, mbedTLS's), each proves it holds
//! the same secret, and both keep a 32-byte pairing key for the sealed
//! sessions after (secure.rs).
//!
//! The exchange, after the device's hello line (`pair=new`):
//!
//! ```text
//! device: pake bytes=<n>  <its round one>
//! mac:    pake bytes=<n>  <its round one>, pake bytes=<n> <its round two>
//! device: pake bytes=<n>  <its round two>, confirm hmac=<64 hex>
//! mac:    paired id=<16 hex> desktop=<8 hex> hmac=<64 hex>, or error reason=code
//! ```
//!
//! T is SHA-256 of every byte before the confirm line, both ways in order
//! (the hello line with its LF included). From the J-PAKE secret S,
//! HKDF-SHA256 with salt T gives three keys, by the info "pxos pairing
//! device", "pxos pairing mac" and "pxos pairing key". The device's confirm
//! is HMAC-SHA256(device key, T), the Mac's HMAC-SHA256(mac key, T ||
//! "id=<id> desktop=<desktop>"), and the pairing key is the third.

use std::io::{self, BufRead, Write};
use std::time::Duration;

use hkdf::Hkdf;
use hmac::{Hmac, KeyInit, Mac};
use sha2::{Digest, Sha256};

use crate::jpake::{Jpake, Role};
use crate::protocol::read_line;
use crate::record::{format_id, parse_id};

pub const PAIR_CODE_DIGITS: usize = 6;
/// How long a person has to type the code.
pub const PAIR_WAIT: Duration = Duration::from_secs(120);
/// After a pairing that failed, was cancelled or timed out, requests are
/// refused this long: a guess at the code costs a person's attention and
/// ten seconds.
pub const PAIR_PAUSE: Duration = Duration::from_secs(10);
const PAKE_MAX: usize = 1024;

/// A pairing as the Mac keeps it (`pairing.txt`, readable by its owner only).
#[derive(Clone, PartialEq, Eq)]
pub struct Pairing {
    /// The Mac's id for it, 16 hex digits; the device names it in each hello.
    pub id: String,
    /// The device store that paired, for display.
    pub store: u32,
    pub key: [u8; 32],
    /// When, in seconds since 1970 by this computer's clock.
    pub paired: u64,
}

impl std::fmt::Debug for Pairing {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        // Never the key.
        f.debug_struct("Pairing").field("id", &self.id).field("store", &format_id(self.store)).finish()
    }
}

pub fn hex(b: &[u8]) -> String {
    b.iter().map(|x| format!("{x:02x}")).collect()
}

pub fn unhex(s: &str) -> Option<Vec<u8>> {
    if !s.len().is_multiple_of(2) || !s.bytes().all(|c| c.is_ascii_digit() || (b'a'..=b'f').contains(&c)) {
        return None;
    }
    (0..s.len()).step_by(2).map(|i| u8::from_str_radix(&s[i..i + 2], 16).ok()).collect()
}

impl Pairing {
    pub fn text(&self) -> String {
        format!(
            "pxos pairing\nid: {}\nstore: {}\nkey: {}\npaired: {}\n",
            self.id,
            format_id(self.store),
            hex(&self.key),
            self.paired
        )
    }

    pub fn parse(text: &str) -> io::Result<Pairing> {
        let bad = || io::Error::new(io::ErrorKind::InvalidData, "pairing.txt does not read");
        let mut lines = text.lines();
        if lines.next() != Some("pxos pairing") {
            return Err(bad());
        }
        let (mut id, mut store, mut key, mut paired) = (None, None, None, 0);
        for l in lines {
            if let Some(v) = l.strip_prefix("id: ") {
                id = Some(v.to_string()).filter(|v| v.len() == 16 && unhex(v).is_some());
            } else if let Some(v) = l.strip_prefix("store: ") {
                store = parse_id(v);
            } else if let Some(v) = l.strip_prefix("key: ") {
                key = unhex(v).and_then(|k| <[u8; 32]>::try_from(k).ok());
            } else if let Some(v) = l.strip_prefix("paired: ") {
                paired = v.parse().unwrap_or(0);
            }
        }
        Ok(Pairing { id: id.ok_or_else(bad)?, store: store.ok_or_else(bad)?, key: key.ok_or_else(bad)?, paired })
    }
}

/// Six digits, as a person types them; spaces are ignored.
pub fn normalize_code(code: &str) -> Option<String> {
    let digits: String = code.chars().filter(|c| !c.is_whitespace()).collect();
    (digits.len() == PAIR_CODE_DIGITS && digits.bytes().all(|c| c.is_ascii_digit())).then_some(digits)
}

/// A message of counted bytes: `<verb> bytes=<n>`, the bytes, a LF.
pub fn counted(verb: &str, bytes: &[u8]) -> Vec<u8> {
    let mut out = format!("{verb} bytes={}\n", bytes.len()).into_bytes();
    out.extend_from_slice(bytes);
    out.push(b'\n');
    out
}

/// Reads a counted message whose head line `line` was read already.
pub fn read_counted(r: &mut impl BufRead, line: &crate::protocol::Line, verb: &str, max: usize) -> io::Result<Vec<u8>> {
    let bad = |why: &str| io::Error::new(io::ErrorKind::InvalidData, why.to_string());
    if !line.is(verb) {
        return Err(bad(&format!("expected {verb}")));
    }
    let n = line.number("bytes")? as usize;
    if n == 0 || n > max {
        return Err(bad(&format!("a {verb} message of {n} bytes")));
    }
    let mut buf = vec![0u8; n + 1];
    r.read_exact(&mut buf)?;
    if buf.pop() != Some(b'\n') {
        return Err(bad(&format!("a {verb} message not followed by a line break")));
    }
    Ok(buf)
}

/// What a pairing ended with, the Mac's side.
#[derive(Debug, PartialEq, Eq)]
pub enum PairEnd {
    Paired(Pairing),
    /// The device's confirmation did not match: another code.
    WrongCode,
}

fn keys(secret: &[u8; 32], t: &[u8; 32]) -> [[u8; 32]; 3] {
    let h = Hkdf::<Sha256>::new(Some(t), secret);
    let mut out = [[0u8; 32]; 3];
    for (i, info) in ["pxos pairing device", "pxos pairing mac", "pxos pairing key"].iter().enumerate() {
        h.expand(info.as_bytes(), &mut out[i]).expect("32 bytes is a valid length");
    }
    out
}

fn hmac(key: &[u8; 32]) -> Hmac<Sha256> {
    <Hmac<Sha256> as KeyInit>::new_from_slice(key).expect("any key length")
}

/// The Mac's side of a pairing, from just after the device's hello line
/// (`hello_line`, without its LF) and its round one (`device_round_one`)
/// were read, with the `code` a person typed. `keep` stores the pairing
/// before the device is told: if it fails, the device hears an error.
#[allow(clippy::too_many_arguments)]
pub fn pair_as_mac(
    r: &mut impl BufRead,
    w: &mut impl Write,
    hello_line: &str,
    device_round_one: &[u8],
    code: &str,
    desktop_id: u32,
    store: u32,
    keep: impl FnOnce(&Pairing) -> io::Result<()>,
) -> io::Result<PairEnd> {
    let mut t = Sha256::new();
    t.update(hello_line.as_bytes());
    t.update(b"\n");
    t.update(counted("pake", device_round_one));
    let mut j = Jpake::new(Role::Server, code.as_bytes())?;
    j.read_round_one(device_round_one)?;
    let ours = [counted("pake", &j.write_round_one()?), counted("pake", &j.write_round_two()?)];
    for m in &ours {
        t.update(m);
        w.write_all(m)?;
    }
    w.flush()?;
    let head = read_line(r)?;
    let theirs = read_counted(r, &head, "pake", PAKE_MAX)?;
    t.update(counted("pake", &theirs));
    j.read_round_two(&theirs)?;
    let secret = j.derive_secret()?;
    let th: [u8; 32] = t.finalize().into();
    let [device_key, mac_key, pairing_key] = keys(&secret, &th);

    let l = read_line(r)?;
    let confirm = l.value("hmac").and_then(unhex).filter(|_| l.is("confirm"));
    let mut check = hmac(&device_key);
    check.update(&th);
    if confirm.as_deref().is_none_or(|c| check.verify_slice(c).is_err()) {
        w.write_all(b"error reason=code\n")?;
        w.flush()?;
        return Ok(PairEnd::WrongCode);
    }
    let mut idb = [0u8; 8];
    getrandom::fill(&mut idb).map_err(|e| io::Error::other(e.to_string()))?;
    let id = hex(&idb);
    let desktop = format_id(desktop_id);
    let mut mine = hmac(&mac_key);
    mine.update(&th);
    mine.update(format!("id={id} desktop={desktop}").as_bytes());
    let mine = hex(&mine.finalize().into_bytes());
    let now = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0);
    let pairing = Pairing { id: id.clone(), store, key: pairing_key, paired: now };
    if let Err(e) = keep(&pairing) {
        w.write_all(b"error reason=not_stored\n")?;
        w.flush()?;
        return Err(e);
    }
    w.write_all(format!("paired id={id} desktop={desktop} hmac={mine}\n").as_bytes())?;
    w.flush()?;
    Ok(PairEnd::Paired(pairing))
}

/// The device's side, for tests and the command line's checks: what
/// src/store/sync_secure.cpp does. Sends `hello_line` (with `pair=new`)
/// and the exchange; returns the pairing the device would keep, or the
/// Mac's error line.
pub fn pair_as_device(
    r: &mut impl BufRead,
    w: &mut impl Write,
    hello_line: &str,
    code: &str,
) -> io::Result<Result<Pairing, String>> {
    let mut t = Sha256::new();
    let mut j = Jpake::new(Role::Client, code.as_bytes())?;
    let mut first = format!("{hello_line}\n").into_bytes();
    first.extend(counted("pake", &j.write_round_one()?));
    t.update(&first);
    w.write_all(&first)?;
    w.flush()?;
    let mut theirs = Vec::new();
    for _ in 0..2 {
        let l = read_line(r)?;
        if l.is("error") {
            return Ok(Err(l.raw));
        }
        let m = read_counted(r, &l, "pake", PAKE_MAX)?;
        t.update(counted("pake", &m));
        theirs.push(m);
    }
    j.read_round_one(&theirs[0])?;
    j.read_round_two(&theirs[1])?;
    let two = counted("pake", &j.write_round_two()?);
    t.update(&two);
    let secret = j.derive_secret()?;
    let th: [u8; 32] = t.finalize().into();
    let [device_key, mac_key, pairing_key] = keys(&secret, &th);
    let mut c = hmac(&device_key);
    c.update(&th);
    let mut out = two;
    out.extend(format!("confirm hmac={}\n", hex(&c.finalize().into_bytes())).into_bytes());
    w.write_all(&out)?;
    w.flush()?;
    let l = read_line(r)?;
    if l.is("error") {
        return Ok(Err(l.raw));
    }
    let (Some(id), Some(desktop), Some(theirs)) = (l.value("id"), l.value("desktop"), l.value("hmac").and_then(unhex))
    else {
        return Err(io::Error::new(io::ErrorKind::InvalidData, "expected paired"));
    };
    let mut m = hmac(&mac_key);
    m.update(&th);
    m.update(format!("id={id} desktop={desktop}").as_bytes());
    if m.verify_slice(&theirs).is_err() {
        return Ok(Err("confirm".to_string()));
    }
    Ok(Ok(Pairing { id: id.to_string(), store: 0, key: pairing_key, paired: 0 }))
}

