//! A command-line desktop for PxOS: keeps memos in a folder, and syncs them
//! with a device that connects to it. Every change goes through the shared
//! folder's lock (pxos_desktop_sync::shared_store), so it is safe beside
//! another process using the same folder, such as a listener.
//!
//! ```text
//! pxos-desktop --data DIR listen [--port 7820] [--once] [--cut-after N] [--all-interfaces] [--pair-code CODE]
//! pxos-desktop --data DIR list
//! pxos-desktop --data DIR add TEXT
//! pxos-desktop --data DIR edit ID TEXT
//! pxos-desktop --data DIR delete ID
//! pxos-desktop --data DIR file ID CATEGORY       (or Unfiled)
//! pxos-desktop --data DIR categories
//! pxos-desktop --data DIR category add NAME | rename OLD NEW | delete NAME
//! pxos-desktop --data DIR pairs
//! pxos-desktop --data DIR pair keep ID           (deletes the other memo of its pair)
//! pxos-desktop --data DIR pair keep-both ID
//! pxos-desktop --data DIR generation
//! pxos-desktop --data DIR status
//! pxos-desktop --data DIR pairing [forget]
//! pxos-desktop --data DIR backups
//! pxos-desktop --data DIR restore [STORE FOLDER | cancel]
//! pxos-desktop --data DIR outside [set FILE | clear]
//! ```
//!
//! `listen` takes connections from this computer only, unless given
//! `--all-interfaces`, which a device on Wi-Fi needs. A device syncs only
//! once paired (docs/sync.md, "Pairing and sealed sessions"): when one asks,
//! `listen` reads the code it shows from standard input, a line, or uses
//! `--pair-code` at once if given. `--once` ends after one connection (a
//! pairing and the session after it on the same connection count as one).
//! `pairing` says whether a device is paired; `pairing forget` forgets it.
//!
//! In TEXT, `\n` is a line break and `\\` a backslash. `list` prints one
//! line per memo: its id, `category="..."` ("" for Unfiled) and
//! `text="..."`, with line breaks, backslashes and quotes escaped the same
//! way. `pairs` prints one line per memo kept twice: the device's memo's
//! id, then the desktop's. `backups` prints one line per backup of the
//! whole device kept (docs/sync.md, "The backup"), newest first: its store,
//! its folder, `state=`, a count per app, `settings=`, `categories=` and
//! `bytes=`. `restore STORE FOLDER` chooses one of them to restore onto
//! the paired device at its next syncs; `restore cancel` takes the choice
//! back; `restore` says which waits.
//!
//! `outside` says what the Mac's own calendars hold for the device (docs/sync.md,
//! "Outside calendars"): `outside state= calendars= events= trimmed=`, then
//! `calendar id= events= state=` per calendar, never a name or a title.
//! `outside set FILE` keeps the calendars a file lists, as a front end that
//! read them would: a line `calendar KEY<TAB>NAME`, then its events, a line
//! each, `event KEY<TAB>START<TAB>END<TAB>TITLE[<TAB>LOCATION]`, the times as
//! Datebook's (`2026-12-08 09:30`, or a day alone for all day). `outside
//! clear` removes them, and the next sync removes them from the device.

use std::io::Write;
use std::path::PathBuf;
use std::process::ExitCode;

use pxos_desktop_sync::desktop_store::DesktopStore;
use pxos_desktop_sync::listener::{Event, Listener};
use pxos_desktop_sync::protocol::{agreements_summary, SessionOptions, LIBRARY_VERSION, SYNC_VERSION};
use pxos_desktop_sync::record::{format_id, parse_id};
use pxos_desktop_sync::shared_store::SharedStore;

fn unescape(s: &str) -> String {
    let mut out = String::new();
    let mut chars = s.chars();
    while let Some(c) = chars.next() {
        if c == '\\' {
            match chars.next() {
                Some('n') => out.push('\n'),
                Some(other) => out.push(other),
                None => out.push('\\'),
            }
        } else {
            out.push(c);
        }
    }
    out
}

fn escape(s: &str) -> String {
    let mut out = String::new();
    for c in s.chars() {
        match c {
            '\\' => out.push_str("\\\\"),
            '"' => out.push_str("\\\""),
            '\n' => out.push_str("\\n"),
            _ => out.push(c),
        }
    }
    out
}

fn usage() -> ExitCode {
    eprintln!(
        "usage: pxos-desktop --data DIR (listen [--port N] [--once] [--cut-after N] [--all-interfaces] \
         [--pair-code CODE] | list | add TEXT | edit ID TEXT | delete ID | file ID CATEGORY | categories \
         | category add NAME | category rename OLD NEW | category delete NAME | pairs | pair keep ID \
         | pair keep-both ID | generation | status | pairing | pairing forget)"
    );
    ExitCode::from(2)
}

fn fail(msg: String) -> ExitCode {
    eprintln!("pxos-desktop: {msg}");
    ExitCode::FAILURE
}

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let mut data: Option<PathBuf> = None;
    let mut rest = Vec::new();
    let mut i = 0;
    while i < args.len() {
        if args[i] == "--data" && i + 1 < args.len() {
            data = Some(PathBuf::from(&args[i + 1]));
            i += 2;
        } else {
            rest.push(args[i].clone());
            i += 1;
        }
    }
    let (Some(data), Some(command)) = (data, rest.first().cloned()) else {
        return usage();
    };
    let shared = match SharedStore::open(&data) {
        Ok(s) => s,
        Err(e) => return fail(format!("{}: {e}", data.display())),
    };
    // A change: applied to the folder as it is now, under its lock. `f`
    // says whether it found what it was asked to change.
    let change = |f: &dyn Fn(&mut DesktopStore) -> bool, what: &str| -> ExitCode {
        match shared.update(|s| f(s)) {
            Ok(true) => ExitCode::SUCCESS,
            Ok(false) => fail(format!("{what}: refused, or not found")),
            Err(e) => fail(e.to_string()),
        }
    };
    let read = || shared.read();
    match (command.as_str(), &rest[1..]) {
        ("list", []) => match read() {
            Ok(store) => {
                for r in &store.records {
                    println!("{} category=\"{}\" text=\"{}\"", format_id(r.id), escape(r.category()), escape(&r.body));
                }
                ExitCode::SUCCESS
            }
            Err(e) => fail(e.to_string()),
        },
        ("categories", []) => match read() {
            Ok(store) => {
                for c in &store.categories {
                    println!("{} {}", c.number, c.name);
                }
                ExitCode::SUCCESS
            }
            Err(e) => fail(e.to_string()),
        },
        ("pairs", []) => match read() {
            Ok(store) => {
                for p in &store.pairs {
                    println!("{} {}", format_id(p.device), format_id(p.desktop));
                }
                ExitCode::SUCCESS
            }
            Err(e) => fail(e.to_string()),
        },
        ("backups", []) => match pxos_desktop_sync::backups::list(shared.dir(), None) {
            Ok(list) => {
                for b in list {
                    let apps: Vec<String> = b.manifest.apps.iter().map(|(a, n)| format!("{a}={n}")).collect();
                    println!(
                        "{} {} state={:016x} {} settings={} categories={} bytes={}",
                        format_id(b.store),
                        b.folder,
                        b.manifest.state,
                        apps.join(" "),
                        if b.manifest.settings { "yes" } else { "no" },
                        if b.manifest.categories { "yes" } else { "no" },
                        b.bytes
                    );
                }
                ExitCode::SUCCESS
            }
            Err(e) => fail(e.to_string()),
        },
        ("outside", []) => match pxos_desktop_sync::outside::load(shared.dir()) {
            Ok(o) => {
                println!("outside state={:016x} calendars={} events={} trimmed={}", o.state(), o.calendars.len(), o.event_count(), o.trimmed);
                for c in &o.calendars {
                    println!("calendar id={} events={} state={:016x}", format_id(c.id), c.events.len(), c.state());
                }
                ExitCode::SUCCESS
            }
            Err(e) => fail(e.to_string()),
        },
        ("outside", [verb]) if verb == "clear" => {
            match shared.change_file_within(std::time::Duration::from_secs(30), |dir| {
                pxos_desktop_sync::outside::save(dir, &Default::default())
            }) {
                Ok(_) => ExitCode::SUCCESS,
                Err(e) => fail(e.to_string()),
            }
        }
        ("outside", [verb, file]) if verb == "set" => {
            let text = match std::fs::read_to_string(file) {
                Ok(t) => t,
                Err(e) => return fail(format!("{file}: {e}")),
            };
            let mut b = pxos_desktop_sync::outside::Builder::new();
            for line in text.lines().filter(|l| !l.trim().is_empty()) {
                let parts: Vec<&str> = line.split('\t').collect();
                let ok = match parts.as_slice() {
                    [c, key, name] if c.starts_with("calendar") => b.calendar(key, name),
                    [e, key, start, end, title] if e.starts_with("event") => b.event(key, start, end, title, ""),
                    [e, key, start, end, title, place] if e.starts_with("event") => b.event(key, start, end, title, place),
                    _ => false,
                };
                if !ok {
                    return fail(format!("{file}: a line not taken: {}", parts.first().unwrap_or(&"")));
                }
            }
            let o = b.finish();
            match shared.change_file_within(std::time::Duration::from_secs(30), |dir| pxos_desktop_sync::outside::save(dir, &o)) {
                Ok(_) => {
                    println!("outside state={:016x} calendars={} events={} trimmed={}", o.state(), o.calendars.len(), o.event_count(), o.trimmed);
                    ExitCode::SUCCESS
                }
                Err(e) => fail(e.to_string()),
            }
        }
        ("restore", []) => {
            match pxos_desktop_sync::backups::pending_restore(shared.dir()) {
                Some(r) => println!("{} {} state={:016x}", format_id(r.store), r.folder, r.state),
                None => println!("none"),
            }
            ExitCode::SUCCESS
        }
        ("restore", [verb]) if verb == "cancel" => {
            match shared.update(|d| pxos_desktop_sync::backups::clear_restore(d.dir())) {
                Ok(Ok(())) => ExitCode::SUCCESS,
                Ok(Err(e)) | Err(e) => fail(e.to_string()),
            }
        }
        ("restore", [s, folder]) => {
            let Some(id) = parse_id(s) else { return fail(format!("{s}: not a store id")) };
            let now = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0);
            match shared.update(|d| pxos_desktop_sync::backups::request_restore(d.dir(), id, folder, now)) {
                Ok(Ok(r)) => {
                    println!("restore {} {} state={:016x}", format_id(r.store), r.folder, r.state);
                    ExitCode::SUCCESS
                }
                Ok(Err(e)) | Err(e) => fail(e.to_string()),
            }
        }
        ("generation", []) => {
            println!("{}", shared.generation());
            ExitCode::SUCCESS
        }
        ("status", []) => match read() {
            Ok(store) => {
                println!("desktop {} memos {} pairs {}", format_id(store.desktop_id), store.records.len(), store.pairs.len());
                for (id, (since, n)) in agreements_summary(&store) {
                    let pending = parse_id(&id).map(|s| store.pending(s)).unwrap_or(0);
                    println!("store {id} since {since} agreed {n} pending {pending}");
                }
                for (id, d) in &store.devices {
                    println!(
                        "device {} sync {} firmware {} last-sync {}",
                        format_id(*id),
                        d.sync_version,
                        d.firmware,
                        d.last_sync.map(|t| t.to_string()).unwrap_or_else(|| "never".into())
                    );
                }
                println!("library {LIBRARY_VERSION} sync {SYNC_VERSION} generation {}", shared.generation());
                println!("{}", pairing_line(&store));
                ExitCode::SUCCESS
            }
            Err(e) => fail(e.to_string()),
        },
        ("pairing", []) => match read() {
            Ok(store) => {
                println!("{}", pairing_line(&store));
                ExitCode::SUCCESS
            }
            Err(e) => fail(e.to_string()),
        },
        ("pairing", [verb]) if verb == "forget" => match shared.update(|s| s.set_pairing(None)) {
            Ok(Ok(())) => {
                println!("pairing forgotten");
                ExitCode::SUCCESS
            }
            Ok(Err(e)) | Err(e) => fail(e.to_string()),
        },
        ("add", [text]) => match shared.update(|s| s.add(&unescape(text))) {
            Ok(id) => {
                println!("{}", format_id(id));
                ExitCode::SUCCESS
            }
            Err(e) => fail(e.to_string()),
        },
        ("edit", [id, text]) => {
            let Some(id) = parse_id(id) else { return usage() };
            change(&|s| s.edit(id, &unescape(text)), "edit")
        }
        ("delete", [id]) => {
            let Some(id) = parse_id(id) else { return usage() };
            change(&|s| s.delete(id), "delete")
        }
        ("file", [id, name]) => {
            let Some(id) = parse_id(id) else { return usage() };
            change(&|s| s.file(id, name), "file")
        }
        ("category", [verb, args @ ..]) => match (verb.as_str(), args) {
            ("add", [name]) => change(&|s| s.add_category(name), "category add"),
            ("rename", [old, new]) => change(&|s| s.rename_category(old, new), "category rename"),
            ("delete", [name]) => change(&|s| s.delete_category(name), "category delete"),
            _ => usage(),
        },
        ("pair", [verb, id]) => {
            let Some(id) = parse_id(id) else { return usage() };
            match verb.as_str() {
                "keep" => change(&|s| s.keep_one(id), "pair keep"),
                "keep-both" => change(&|s| s.keep_both(id), "pair keep-both"),
                _ => usage(),
            }
        }
        ("listen", opts) => match listen(shared.clone(), opts) {
            Ok(()) => ExitCode::SUCCESS,
            Err(e) => fail(e.to_string()),
        },
        _ => usage(),
    }
}

/// "paired id=<id> store=<store> since=<seconds>", or "not paired". Never the key.
fn pairing_line(store: &pxos_desktop_sync::desktop_store::DesktopStore) -> String {
    match &store.pairing {
        Some(p) => format!("paired id={} store={} since={}", p.id, format_id(p.store), p.paired),
        None => "not paired".to_string(),
    }
}

fn listen(shared: SharedStore, opts: &[String]) -> std::io::Result<()> {
    let mut port = 7820u16;
    let mut once = false;
    let mut all_interfaces = false;
    let mut options = SessionOptions::default();
    let mut pair_code = None;
    let mut it = opts.iter();
    while let Some(o) = it.next() {
        match o.as_str() {
            "--once" => once = true,
            "--all-interfaces" => all_interfaces = true,
            "--port" => port = it.next().and_then(|p| p.parse().ok()).unwrap_or(port),
            "--cut-after" => options.cut_after = it.next().and_then(|p| p.parse().ok()).unwrap_or(0),
            "--pair-code" => pair_code = it.next().cloned(),
            _ => {
                return Err(std::io::Error::new(std::io::ErrorKind::InvalidInput, format!("unknown option {o}")));
            }
        }
    }
    let mut listener = Listener::bind(shared, port, all_interfaces)?;
    listener.options = options;
    listener.pair_code = pair_code;
    let desk = listener.pairing();
    listener.run(if once { 1 } else { 0 }, &mut |e| {
        match e {
            Event::Listening { port } => println!("listening port={port}"),
            Event::Done(rep) => println!(
                "session {} store={} sync={} firmware={} since={} through={} received={} taken={} merged={} deleted_here={} \
                 conflicts={} agreed={} category_conflicts={} categories_kept={} unfiled_full={} writes={} applied={} refused={} \
                 backup={} backup_bytes={}{} restore={}{} outside={} outside_events={}{}",
                if rep.cut { "cut" } else { "done" },
                format_id(rep.store),
                rep.device_sync_version,
                rep.firmware,
                rep.since,
                rep.through,
                rep.received,
                rep.counts.taken,
                rep.counts.merged,
                rep.counts.deleted_here,
                rep.counts.conflicts,
                rep.counts.agreed,
                rep.counts.category_conflicts,
                rep.counts.categories_kept,
                rep.counts.unfiled_full,
                rep.writes,
                rep.applied,
                rep.refused,
                rep.backup,
                rep.backup_bytes,
                if rep.backup_error.is_empty() { String::new() } else { format!(" backup_error=\"{}\"", rep.backup_error) },
                rep.restore,
                if rep.restore_reason.is_empty() { String::new() } else { format!(" restore_reason=\"{}\"", rep.restore_reason) },
                rep.outside,
                rep.outside_events,
                if rep.outside_reason.is_empty() { String::new() } else { format!(" outside_reason=\"{}\"", rep.outside_reason) }
            ),
            Event::Failed(reason) => println!("session failed reason=\"{reason}\""),
            Event::PairRequested { store, firmware, replaces } => {
                println!(
                    "pair requested store={} firmware={firmware} replaces={}: type the code the device shows",
                    format_id(*store),
                    *replaces as u8
                );
                let desk = desk.clone();
                std::thread::spawn(move || {
                    let mut line = String::new();
                    if std::io::stdin().read_line(&mut line).is_ok() && !desk.answer(line.trim()) {
                        desk.cancel();
                    }
                });
            }
            Event::PairEnded { paired, reason } => println!("pair ended paired={} reason={reason}", *paired as u8),
            Event::Refused { store, reason } => println!("refused store={} reason={reason}", format_id(*store)),
            Event::Connected | Event::Session(_) => {}
        }
        let _ = std::io::stdout().flush();
    })?;
    Ok(())
}
