//! A record and its plain-text form, the card file: the same text the
//! device writes to its microSD card, used here on the wire and in the
//! desktop's own files.
//!
//! ```text
//! id: 3f9a0c12
//! v: 1
//! rev: 4
//! hash: b6f883d0726262ab
//! created: 2026-11-29T22:32:05
//! modified: 2026-11-29T22:40:11
//! <the app's fields, one "key: value" line each>
//! <a blank line>
//! <the body, exactly as stored>
//! ```
//!
//! The hash is a 64-bit FNV-1a of the fields as `key: value\n` lines, a
//! `\n`, then the body: the bytes after the store's own lines. Times are
//! kept as the text the device wrote; the desktop never compares them.

use std::fmt;

/// The field that names a memo's category, by name, as the device's card
/// files and the wire carry it. None means Unfiled.
pub const CATEGORY_KEY: &str = "category";

/// The store's own header keys. An app's field may not use them.
const RESERVED: [&str; 6] = ["id", "v", "rev", "hash", "created", "modified"];

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Record {
    pub id: u32,
    /// The app's record version (memos are 1).
    pub v: u16,
    /// Whose revision this is depends on where the record is: the device's
    /// on the wire, the desktop's own counter in the desktop's files, the
    /// revision a write expects to replace in a write.
    pub rev: u32,
    pub created: Option<String>,
    pub modified: Option<String>,
    /// The app's fields, in its order. Memos have `category-number`.
    pub fields: Vec<(String, String)>,
    pub body: String,
}

#[derive(Debug, PartialEq, Eq)]
pub struct FormatError(pub String);

impl fmt::Display for FormatError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str(&self.0)
    }
}

impl std::error::Error for FormatError {}

fn bad(why: &str) -> FormatError {
    FormatError(why.to_string())
}

const FNV_OFFSET: u64 = 0xcbf29ce484222325;
const FNV_PRIME: u64 = 0x100000001b3;

fn fnv(mut h: u64, bytes: &[u8]) -> u64 {
    for &b in bytes {
        h ^= b as u64;
        h = h.wrapping_mul(FNV_PRIME);
    }
    h
}

/// The content hash of a record's fields and body, as the device computes it.
pub fn content_hash(fields: &[(String, String)], body: &str) -> u64 {
    let mut h = FNV_OFFSET;
    for (k, v) in fields {
        h = fnv(h, k.as_bytes());
        h = fnv(h, b": ");
        h = fnv(h, v.as_bytes());
        h = fnv(h, b"\n");
    }
    h = fnv(h, b"\n");
    fnv(h, body.as_bytes())
}

/// Any 64-bit FNV-1a, for the desktop's own ids.
pub fn fnv64(bytes: &[u8]) -> u64 {
    fnv(FNV_OFFSET, bytes)
}

/// "3f9a0c12".
pub fn format_id(id: u32) -> String {
    format!("{id:08x}")
}

/// Exactly 8 lowercase hex digits, not all zero.
pub fn parse_id(s: &str) -> Option<u32> {
    if s.len() != 8 || !s.bytes().all(|c| c.is_ascii_digit() || (b'a'..=b'f').contains(&c)) {
        return None;
    }
    u32::from_str_radix(s, 16).ok().filter(|&v| v != 0)
}

fn parse_dec(s: &str) -> Option<u32> {
    if s.is_empty() || s.len() > 10 || !s.bytes().all(|c| c.is_ascii_digit()) {
        return None;
    }
    s.parse::<u64>().ok().and_then(|v| u32::try_from(v).ok())
}

/// A field's key: 1 to 32 of a-z, 0-9 and '-', not one of the store's.
pub fn valid_field_key(k: &str) -> bool {
    !k.is_empty()
        && k.len() <= 32
        && !RESERVED.contains(&k)
        && k.bytes().all(|c| c.is_ascii_lowercase() || c.is_ascii_digit() || c == b'-')
}

/// A field's value is one line of at most 1000 bytes.
pub fn valid_field_value(v: &str) -> bool {
    v.len() <= 1000 && !v.contains('\n') && !v.contains('\r')
}

/// A card text read back: the record, and the hash its `hash:` line named.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct CardText {
    pub record: Record,
    pub hash: u64,
}

impl Record {
    pub fn hash(&self) -> u64 {
        content_hash(&self.fields, &self.body)
    }

    /// The hash of everything but the category: the fields other than
    /// `category`, and the body. The desktop tells a change of content
    /// from a change of category with it.
    pub fn content_hash(&self) -> u64 {
        let fields: Vec<(String, String)> = self.fields.iter().filter(|(k, _)| k != CATEGORY_KEY).cloned().collect();
        content_hash(&fields, &self.body)
    }

    /// The category's name, "" for Unfiled.
    pub fn category(&self) -> &str {
        self.fields.iter().find(|(k, _)| k == CATEGORY_KEY).map(|(_, v)| v.as_str()).unwrap_or("")
    }

    /// Files it under `name`, or Unfiled for "": the category line first, as
    /// a memo's card file has it.
    pub fn set_category(&mut self, name: &str) {
        self.fields.retain(|(k, _)| k != CATEGORY_KEY);
        if !name.is_empty() {
            self.fields.insert(0, (CATEGORY_KEY.to_string(), name.to_string()));
        }
    }

    /// A memo's title: its first line.
    pub fn title(&self) -> &str {
        self.body.split('\n').next().unwrap_or("")
    }

    /// The card text, with the hash of its fields and body.
    pub fn card_text(&self) -> String {
        let mut out = String::with_capacity(160 + self.body.len());
        out.push_str(&format!("id: {}\nv: {}\nrev: {}\nhash: {:016x}\n", format_id(self.id), self.v, self.rev, self.hash()));
        if let Some(t) = &self.created {
            out.push_str(&format!("created: {t}\n"));
        }
        if let Some(t) = &self.modified {
            out.push_str(&format!("modified: {t}\n"));
        }
        for (k, v) in &self.fields {
            out.push_str(k);
            out.push_str(": ");
            out.push_str(v);
            out.push('\n');
        }
        out.push('\n');
        out.push_str(&self.body);
        out
    }

    /// Reads a card text: an `id:` line first, `rev:` and `hash:` lines, any
    /// other header lines as the app's fields, a blank line, the body.
    pub fn parse_card_text(text: &str) -> Result<CardText, FormatError> {
        let blank = text.find("\n\n").map(|i| i + 1).or_else(|| text.strip_prefix('\n').map(|_| 0));
        let blank = blank.ok_or_else(|| bad("no blank line after the header"))?;
        let header = &text[..blank];
        let body = &text[blank + 1..];
        let mut record = Record {
            id: 0,
            v: 1,
            rev: 0,
            created: None,
            modified: None,
            fields: Vec::new(),
            body: body.to_string(),
        };
        let mut hash = None;
        let mut have_rev = false;
        for (n, line) in header.split_terminator('\n').enumerate() {
            let (k, v) = line.split_once(": ").ok_or_else(|| bad("a header line is not \"key: value\""))?;
            if n == 0 {
                if k != "id" {
                    return Err(bad("the first line is not an id"));
                }
                record.id = parse_id(v).ok_or_else(|| bad("the id is not 8 hex digits"))?;
                continue;
            }
            match k {
                "id" => return Err(bad("a second id line")),
                "v" => record.v = parse_dec(v).and_then(|x| u16::try_from(x).ok()).filter(|&x| x > 0).unwrap_or(1),
                "rev" => {
                    record.rev = parse_dec(v).ok_or_else(|| bad("rev is not a number"))?;
                    have_rev = true;
                }
                "hash" => {
                    if v.len() != 16 {
                        return Err(bad("hash is not 16 hex digits"));
                    }
                    hash = Some(u64::from_str_radix(v, 16).map_err(|_| bad("hash is not hex"))?);
                }
                "created" => record.created = Some(v.to_string()),
                "modified" => record.modified = Some(v.to_string()),
                _ => {
                    if !valid_field_key(k) || !valid_field_value(v) {
                        return Err(bad("a field that is not valid"));
                    }
                    record.fields.push((k.to_string(), v.to_string()));
                }
            }
        }
        if record.id == 0 {
            return Err(bad("no id"));
        }
        if !have_rev {
            return Err(bad("no rev line"));
        }
        let hash = hash.ok_or_else(|| bad("no hash line"))?;
        Ok(CardText { record, hash })
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn ids() {
        assert_eq!(format_id(0x0a), "0000000a");
        assert_eq!(parse_id("3f9a0c12"), Some(0x3f9a0c12));
        assert_eq!(parse_id("00000000"), None);
        assert_eq!(parse_id("3F9A0C12"), None);
        assert_eq!(parse_id("3f9a0c1"), None);
    }

    #[test]
    fn refuses_what_is_not_ours() {
        assert!(Record::parse_card_text("Grocery list\nMilk").is_err());
        assert!(Record::parse_card_text("id: 0000000a\nrev: 1\n\nno hash").is_err());
        assert!(Record::parse_card_text("id: 0000000a\nhash: 0000000000000000\n\nno rev").is_err());
        assert!(Record::parse_card_text("id: 0000000a\nrev: 1\nhash: 0000000000000000\nBad Key: x\n\nb").is_err());
    }
}
