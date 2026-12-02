//! A command-line desktop for PxOS: keeps memos in a folder, and syncs them
//! with a device that connects to it (the simulator, for now).
//!
//! ```text
//! pxos-desktop --data DIR listen [--port 7820] [--once] [--cut-after N] [--all-interfaces]
//! pxos-desktop --data DIR list
//! pxos-desktop --data DIR add TEXT
//! pxos-desktop --data DIR edit ID TEXT
//! pxos-desktop --data DIR delete ID
//! pxos-desktop --data DIR file ID CATEGORY       (or Unfiled)
//! pxos-desktop --data DIR categories
//! pxos-desktop --data DIR category add NAME | rename OLD NEW | delete NAME
//! pxos-desktop --data DIR status
//! ```
//!
//! `listen` takes connections from this computer only, unless given
//! `--all-interfaces`, which a device on Wi-Fi needs. A session is not
//! authenticated or encrypted: listen on all interfaces only while trying
//! it, on a network you trust.
//!
//! In TEXT, `\n` is a line break and `\\` a backslash. `list` prints one
//! line per memo: its id and its text, with line breaks, backslashes and
//! quotes escaped the same way.

use std::io::{BufReader, BufWriter};
use std::net::TcpListener;
use std::path::PathBuf;
use std::process::ExitCode;

use pxos_desktop_sync::desktop_store::DesktopStore;
use pxos_desktop_sync::protocol::{agreements_summary, run_session, SessionOptions, LIBRARY_VERSION, SYNC_VERSION};
use pxos_desktop_sync::record::{format_id, parse_id};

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
        "usage: pxos-desktop --data DIR (listen [--port N] [--once] [--cut-after N] [--all-interfaces] | list | add TEXT | edit ID TEXT | delete ID | file ID CATEGORY | categories | category add NAME | category rename OLD NEW | category delete NAME | status)"
    );
    ExitCode::from(2)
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
    let mut store = match DesktopStore::open(&data) {
        Ok(s) => s,
        Err(e) => {
            eprintln!("pxos-desktop: {}: {e}", data.display());
            return ExitCode::FAILURE;
        }
    };
    let result = match (command.as_str(), &rest[1..]) {
        ("list", []) => {
            for r in &store.records {
                println!("{} category=\"{}\" text=\"{}\"", format_id(r.id), escape(r.category()), escape(&r.body));
            }
            Ok(())
        }
        ("status", []) => {
            println!("desktop {} memos {}", format_id(store.desktop_id), store.records.len());
            for (id, (since, n)) in agreements_summary(&store) {
                println!("store {id} since {since} agreed {n}");
            }
            for (id, d) in &store.devices {
                println!("device {} sync {} firmware {}", format_id(*id), d.sync_version, d.firmware);
            }
            println!("library {LIBRARY_VERSION} sync {SYNC_VERSION}");
            Ok(())
        }
        ("categories", []) => {
            for c in &store.categories {
                println!("{} {}", c.number, c.name);
            }
            Ok(())
        }
        ("category", [verb, args @ ..]) => {
            let ok = match (verb.as_str(), args) {
                ("add", [name]) => store.add_category(name),
                ("rename", [old, new]) => store.rename_category(old, new),
                ("delete", [name]) => store.delete_category(name),
                _ => return usage(),
            };
            if !ok {
                eprintln!("pxos-desktop: category {verb} refused");
                return ExitCode::FAILURE;
            }
            store.save()
        }
        ("file", [id, name]) => match parse_id(id) {
            Some(id) if store.file(id, name) => store.save(),
            _ => {
                eprintln!("pxos-desktop: no memo {id}, or no category {name}");
                return ExitCode::FAILURE;
            }
        },
        ("add", [text]) => {
            let id = store.add(&unescape(text));
            println!("{}", format_id(id));
            store.save()
        }
        ("edit", [id, text]) => match parse_id(id) {
            Some(id) if store.edit(id, &unescape(text)) => store.save(),
            _ => {
                eprintln!("pxos-desktop: no memo {id}");
                return ExitCode::FAILURE;
            }
        },
        ("delete", [id]) => match parse_id(id) {
            Some(id) if store.delete(id) => store.save(),
            _ => {
                eprintln!("pxos-desktop: no memo {id}");
                return ExitCode::FAILURE;
            }
        },
        ("listen", opts) => listen(&mut store, opts),
        _ => return usage(),
    };
    match result {
        Ok(()) => ExitCode::SUCCESS,
        Err(e) => {
            eprintln!("pxos-desktop: {e}");
            ExitCode::FAILURE
        }
    }
}

fn listen(store: &mut DesktopStore, opts: &[String]) -> std::io::Result<()> {
    let mut port = 7820u16;
    let mut once = false;
    let mut all_interfaces = false;
    let mut options = SessionOptions::default();
    let mut it = opts.iter();
    while let Some(o) = it.next() {
        match o.as_str() {
            "--once" => once = true,
            "--all-interfaces" => all_interfaces = true,
            "--port" => port = it.next().and_then(|p| p.parse().ok()).unwrap_or(port),
            "--cut-after" => options.cut_after = it.next().and_then(|p| p.parse().ok()).unwrap_or(0),
            _ => {
                return Err(std::io::Error::new(std::io::ErrorKind::InvalidInput, format!("unknown option {o}")));
            }
        }
    }
    // This computer only, unless asked: sessions are not authenticated.
    let listener = TcpListener::bind((if all_interfaces { "0.0.0.0" } else { "127.0.0.1" }, port))?;
    println!("listening port={}", listener.local_addr()?.port());
    use std::io::Write;
    std::io::stdout().flush()?;
    for conn in listener.incoming() {
        let conn = conn?;
        // The folder is the truth: read it again, so a memo added with
        // another command while this one listened is not written over.
        *store = DesktopStore::open(store.dir())?;
        conn.set_read_timeout(Some(std::time::Duration::from_secs(10)))?;
        let mut r = BufReader::new(conn.try_clone()?);
        let mut w = BufWriter::new(conn);
        match run_session(store, &mut r, &mut w, options) {
            Ok(rep) => println!(
                "session {} store={} sync={} firmware={} since={} through={} received={} taken={} merged={} deleted_here={} conflicts={} agreed={} category_conflicts={} categories_kept={} unfiled_full={} writes={} applied={} refused={}",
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
                rep.refused
            ),
            Err(e) => println!("session failed reason=\"{e}\""),
        }
        std::io::stdout().flush()?;
        if once {
            break;
        }
    }
    Ok(())
}
