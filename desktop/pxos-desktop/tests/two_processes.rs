//! The shared folder with two processes: this test's, and pxos-desktop
//! started as a child, as PxOS Sync and PxOS Desktop will be.

use std::path::{Path, PathBuf};
use std::process::Command;
use std::time::{Duration, Instant};

use pxos_desktop_sync::shared_store::SharedStore;

fn temp(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("pxos-two-processes-{name}-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&dir);
    dir
}

fn cli(dir: &Path) -> Command {
    let mut c = Command::new(env!("CARGO_BIN_EXE_pxos-desktop"));
    c.arg("--data").arg(dir);
    c
}

/// Many adds from three processes at once: none is lost, and every file
/// reads whole after.
#[test]
fn no_edit_is_lost_between_processes() {
    let dir = temp("race");
    let shared = SharedStore::open(&dir).unwrap();
    let script = format!(
        "for i in $(seq 1 25); do {} --data {} add \"child $1 $i\" >/dev/null || exit 1; done",
        env!("CARGO_BIN_EXE_pxos-desktop"),
        dir.display()
    );
    let children: Vec<_> = (0..2)
        .map(|n| Command::new("sh").arg("-c").arg(&script).arg("sh").arg(n.to_string()).spawn().unwrap())
        .collect();
    for i in 0..25 {
        shared.update(|s| s.add(&format!("parent {i}"))).unwrap();
    }
    for mut c in children {
        assert!(c.wait().unwrap().success());
    }
    let store = shared.read().unwrap();
    assert_eq!(store.records.len(), 75);
    assert_eq!(shared.generation(), 75);
    std::fs::remove_dir_all(&dir).unwrap();
}

/// A session holds the folder: an edit from the other process waits for it,
/// and lands after it, on what the session saved.
#[test]
fn an_edit_waits_for_a_session_and_the_generation_tells() {
    let dir = temp("session");
    let shared = SharedStore::open(&dir).unwrap();
    let seen = shared.generation();
    let hold = Duration::from_millis(600);
    let start = Instant::now();
    let session = {
        let shared = shared.clone();
        std::thread::spawn(move || {
            shared
                .exclusive(|s| {
                    s.add("saved by the session");
                    std::thread::sleep(hold);
                    s.save().unwrap();
                })
                .unwrap()
        })
    };
    std::thread::sleep(Duration::from_millis(100));
    let out = cli(&dir).args(["add", "typed meanwhile"]).output().unwrap();
    assert!(out.status.success());
    assert!(start.elapsed() >= hold, "the edit did not wait for the session");
    session.join().unwrap();
    let bodies: Vec<String> = shared.read().unwrap().records.iter().map(|r| r.body.clone()).collect();
    assert_eq!(bodies, ["saved by the session", "typed meanwhile"]);
    assert_eq!(shared.wait_for_change(seen, Duration::from_secs(1)), seen + 2);
    std::fs::remove_dir_all(&dir).unwrap();
}

/// A front end that must not wait gives up, its edit still in hand.
#[test]
fn update_within_gives_up_while_a_session_runs() {
    let dir = temp("busy");
    let shared = SharedStore::open(&dir).unwrap();
    let holder = {
        let shared = shared.clone();
        std::thread::spawn(move || shared.exclusive(|_| std::thread::sleep(Duration::from_millis(500))).unwrap())
    };
    std::thread::sleep(Duration::from_millis(100));
    let e = shared.update_within(Duration::from_millis(100), |s| s.add("later")).unwrap_err();
    assert_eq!(e.kind(), std::io::ErrorKind::WouldBlock);
    holder.join().unwrap();
    shared.update_within(Duration::from_millis(100), |s| s.add("later")).unwrap();
    assert_eq!(shared.read().unwrap().records.len(), 1);
    std::fs::remove_dir_all(&dir).unwrap();
}
