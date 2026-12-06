//! The desktop's folder shared by two processes: PxOS Sync writes it during
//! a session while PxOS Desktop may be editing. Plain files, so the rule
//! is a lock and a reload:
//!
//! - **One writer at a time.** Every change takes an exclusive lock on the
//!   folder's `lock` file (an advisory lock, `File::lock`: flock on macOS
//!   and Linux, LockFileEx on Windows), reads the folder again, makes the
//!   change, saves, and lets go. A change is made to what is on disk now,
//!   never to a copy read earlier, so neither process's edit is lost.
//! - **Readers see whole saves.** Reading takes a shared lock, so it never
//!   sees one file of a save and not the next. Each file is also written to
//!   a temp file and renamed, so no file is ever seen torn.
//! - **A session holds the lock from its hello to its acknowledgement.** An
//!   edit made meanwhile waits for it (on this computer, a fraction of a
//!   second; at worst the session's read timeouts), or, through
//!   `update_within`, gives up with `ErrorKind::WouldBlock` for the front
//!   end to try again, its text still in hand.
//! - **Learning the other changed something:** every save writes the next
//!   number to `generation.txt`. A process reads that one small file (no
//!   lock needed: it is replaced whole) and reloads when the number moved.
//!   `wait_for_change` polls it. A front end may watch the folder with the
//!   platform's file events instead; the number is still the truth.

use std::fs::{self, File, OpenOptions};
use std::io;
use std::path::{Path, PathBuf};
use std::time::{Duration, Instant};

use crate::desktop_store::DesktopStore;

const LOCK_FILE: &str = "lock";
const GENERATION_FILE: &str = "generation.txt";

#[derive(Clone, Debug)]
pub struct SharedStore {
    dir: PathBuf,
}

impl SharedStore {
    /// Opens the folder, making it (and a desktop id) on first use. A
    /// folder of another format is refused, as DesktopStore::open says.
    pub fn open(dir: &Path) -> io::Result<SharedStore> {
        fs::create_dir_all(dir)?;
        let s = SharedStore { dir: dir.to_path_buf() };
        let lock = s.lock_file()?;
        lock.lock()?;
        DesktopStore::open(dir)?;
        Ok(s)
    }

    pub fn dir(&self) -> &Path {
        &self.dir
    }

    fn lock_file(&self) -> io::Result<File> {
        OpenOptions::new().read(true).write(true).create(true).truncate(false).open(self.dir.join(LOCK_FILE))
    }

    /// The folder as it is now, read under a shared lock.
    pub fn read(&self) -> io::Result<DesktopStore> {
        let lock = self.lock_file()?;
        lock.lock_shared()?;
        DesktopStore::open(&self.dir)
    }

    /// A change: the folder read again under the exclusive lock, `f`
    /// applied, pairs that ended pruned, saved, and the generation moved.
    /// Waits as long as the lock is held.
    pub fn update<R>(&self, f: impl FnOnce(&mut DesktopStore) -> R) -> io::Result<R> {
        let lock = self.lock_file()?;
        lock.lock()?;
        self.change_locked(f)
    }

    /// As `update`, giving up after `wait` with ErrorKind::WouldBlock when
    /// another process holds the lock (a session in progress).
    pub fn update_within<R>(&self, wait: Duration, f: impl FnOnce(&mut DesktopStore) -> R) -> io::Result<R> {
        let lock = self.lock_file()?;
        let start = Instant::now();
        loop {
            match lock.try_lock() {
                Ok(()) => return self.change_locked(f),
                Err(fs::TryLockError::WouldBlock) if start.elapsed() < wait => std::thread::sleep(Duration::from_millis(20)),
                Err(fs::TryLockError::WouldBlock) => {
                    return Err(io::Error::new(io::ErrorKind::WouldBlock, "the store is busy: a sync session is running"))
                }
                Err(fs::TryLockError::Error(e)) => return Err(e),
            }
        }
    }

    /// A file of its own in the folder (outside.txt) changed under the
    /// exclusive lock, without reading or saving the memos: `f` says whether
    /// it changed anything, and only then does the generation move. Gives up
    /// after `wait` as `update_within` does.
    pub fn change_file_within(&self, wait: Duration, f: impl FnOnce(&Path) -> io::Result<bool>) -> io::Result<bool> {
        let lock = self.lock_file()?;
        let start = Instant::now();
        loop {
            match lock.try_lock() {
                Ok(()) => break,
                Err(fs::TryLockError::WouldBlock) if start.elapsed() < wait => std::thread::sleep(Duration::from_millis(20)),
                Err(fs::TryLockError::WouldBlock) => {
                    return Err(io::Error::new(io::ErrorKind::WouldBlock, "the store is busy: a sync session is running"))
                }
                Err(fs::TryLockError::Error(e)) => return Err(e),
            }
        }
        let changed = f(&self.dir)?;
        if changed {
            self.bump()?;
        }
        Ok(changed)
    }

    fn change_locked<R>(&self, f: impl FnOnce(&mut DesktopStore) -> R) -> io::Result<R> {
        let mut store = DesktopStore::open(&self.dir)?;
        let r = f(&mut store);
        store.prune_pairs();
        store.save()?;
        self.bump()?;
        Ok(r)
    }

    /// Holds the exclusive lock while `f` works with the folder and saves
    /// what it chooses (a sync session, which saves only once it has the
    /// device's results). The generation moves after.
    pub fn exclusive<R>(&self, f: impl FnOnce(&mut DesktopStore) -> R) -> io::Result<R> {
        let lock = self.lock_file()?;
        lock.lock()?;
        let mut store = DesktopStore::open(&self.dir)?;
        let r = f(&mut store);
        self.bump()?;
        Ok(r)
    }

    /// The number of saves so far: when it moves, the other process changed
    /// something. 0 for a folder never saved.
    pub fn generation(&self) -> u64 {
        fs::read_to_string(self.dir.join(GENERATION_FILE)).ok().and_then(|s| s.trim().parse().ok()).unwrap_or(0)
    }

    /// Waits until the generation is past `seen`, at most `timeout`;
    /// returns the generation then.
    pub fn wait_for_change(&self, seen: u64, timeout: Duration) -> u64 {
        let start = Instant::now();
        loop {
            let g = self.generation();
            if g != seen || start.elapsed() >= timeout {
                return g;
            }
            std::thread::sleep(Duration::from_millis(50));
        }
    }

    fn bump(&self) -> io::Result<()> {
        let next = self.generation() + 1;
        let path = self.dir.join(GENERATION_FILE);
        let tmp = path.with_extension("tmp");
        fs::write(&tmp, format!("{next}\n"))?;
        fs::rename(&tmp, &path)
    }
}
