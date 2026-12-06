//! EC J-PAKE (RFC 8236) for pairing: mbedTLS's own implementation, the one
//! the device runs, through the C shim in jpake_shim.c (built by build.rs).
//! P-256 and SHA-256; the password is the code a person types.

use std::io;
use std::os::raw::{c_int, c_uchar, c_void};

type Rng = extern "C" fn(*mut c_void, *mut c_uchar, usize) -> c_int;

extern "C" {
    fn pxos_jpake_new(server: c_int, secret: *const c_uchar, len: usize) -> *mut c_void;
    fn pxos_jpake_free(ctx: *mut c_void);
    fn pxos_jpake_write_round_one(ctx: *mut c_void, buf: *mut c_uchar, len: usize, olen: *mut usize, rng: Rng) -> c_int;
    fn pxos_jpake_read_round_one(ctx: *mut c_void, buf: *const c_uchar, len: usize) -> c_int;
    fn pxos_jpake_write_round_two(ctx: *mut c_void, buf: *mut c_uchar, len: usize, olen: *mut usize, rng: Rng) -> c_int;
    fn pxos_jpake_read_round_two(ctx: *mut c_void, buf: *const c_uchar, len: usize) -> c_int;
    fn pxos_jpake_derive_secret(ctx: *mut c_void, out: *mut c_uchar, len: usize, olen: *mut usize, rng: Rng) -> c_int;
}

extern "C" fn system_random(_: *mut c_void, out: *mut c_uchar, len: usize) -> c_int {
    // SAFETY: mbedTLS passes a buffer of `len` bytes.
    let buf = unsafe { std::slice::from_raw_parts_mut(out, len) };
    match getrandom::fill(buf) {
        Ok(()) => 0,
        Err(_) => -1,
    }
}

fn failed(what: &str, code: c_int) -> io::Error {
    io::Error::new(io::ErrorKind::InvalidData, format!("J-PAKE {what} failed ({code})"))
}

/// Which side: the device is the client, the Mac the server.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Role {
    Client,
    Server,
}

/// One J-PAKE exchange.
pub struct Jpake {
    ctx: *mut c_void,
}

// The context is used from one thread at a time; it holds no thread-bound state.
unsafe impl Send for Jpake {}

const ROUND_MAX: usize = 1024;

impl Jpake {
    pub fn new(role: Role, password: &[u8]) -> io::Result<Jpake> {
        // SAFETY: the shim copies the password.
        let ctx = unsafe { pxos_jpake_new((role == Role::Server) as c_int, password.as_ptr(), password.len()) };
        if ctx.is_null() {
            return Err(failed("setup", 0));
        }
        Ok(Jpake { ctx })
    }

    fn write(&mut self, two: bool) -> io::Result<Vec<u8>> {
        let mut buf = vec![0u8; ROUND_MAX];
        let mut olen = 0usize;
        // SAFETY: buf is ROUND_MAX bytes; olen is written by mbedTLS.
        let r = unsafe {
            if two {
                pxos_jpake_write_round_two(self.ctx, buf.as_mut_ptr(), buf.len(), &mut olen, system_random)
            } else {
                pxos_jpake_write_round_one(self.ctx, buf.as_mut_ptr(), buf.len(), &mut olen, system_random)
            }
        };
        if r != 0 {
            return Err(failed(if two { "round two" } else { "round one" }, r));
        }
        buf.truncate(olen);
        Ok(buf)
    }

    pub fn write_round_one(&mut self) -> io::Result<Vec<u8>> {
        self.write(false)
    }

    pub fn write_round_two(&mut self) -> io::Result<Vec<u8>> {
        self.write(true)
    }

    pub fn read_round_one(&mut self, msg: &[u8]) -> io::Result<()> {
        // SAFETY: mbedTLS reads msg.len() bytes.
        match unsafe { pxos_jpake_read_round_one(self.ctx, msg.as_ptr(), msg.len()) } {
            0 => Ok(()),
            r => Err(failed("reading round one", r)),
        }
    }

    pub fn read_round_two(&mut self, msg: &[u8]) -> io::Result<()> {
        // SAFETY: as above.
        match unsafe { pxos_jpake_read_round_two(self.ctx, msg.as_ptr(), msg.len()) } {
            0 => Ok(()),
            r => Err(failed("reading round two", r)),
        }
    }

    /// The shared secret: SHA-256 of the premaster point's x coordinate.
    pub fn derive_secret(&mut self) -> io::Result<[u8; 32]> {
        let mut out = [0u8; 32];
        let mut olen = 0usize;
        // SAFETY: out is 32 bytes.
        let r = unsafe { pxos_jpake_derive_secret(self.ctx, out.as_mut_ptr(), out.len(), &mut olen, system_random) };
        if r != 0 || olen != 32 {
            return Err(failed("deriving the secret", r));
        }
        Ok(out)
    }
}

impl Drop for Jpake {
    fn drop(&mut self) {
        // SAFETY: made by pxos_jpake_new, freed once.
        unsafe { pxos_jpake_free(self.ctx) }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn run(client_code: &[u8], server_code: &[u8]) -> ([u8; 32], [u8; 32]) {
        let mut c = Jpake::new(Role::Client, client_code).unwrap();
        let mut s = Jpake::new(Role::Server, server_code).unwrap();
        let c1 = c.write_round_one().unwrap();
        s.read_round_one(&c1).unwrap();
        let s1 = s.write_round_one().unwrap();
        let s2 = s.write_round_two().unwrap();
        c.read_round_one(&s1).unwrap();
        c.read_round_two(&s2).unwrap();
        let c2 = c.write_round_two().unwrap();
        s.read_round_two(&c2).unwrap();
        (c.derive_secret().unwrap(), s.derive_secret().unwrap())
    }

    #[test]
    fn the_same_code_gives_the_same_secret() {
        let (a, b) = run(b"482913", b"482913");
        assert_eq!(a, b);
    }

    #[test]
    fn another_code_gives_another_secret() {
        let (a, b) = run(b"482913", b"482914");
        assert_ne!(a, b);
    }
}
