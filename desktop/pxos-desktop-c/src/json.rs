//! Just enough JSON to write: objects of strings, numbers and booleans.

/// `s` as a JSON string, quotes included.
pub fn quote(s: &str) -> String {
    let mut out = String::with_capacity(s.len() + 2);
    out.push('"');
    for c in s.chars() {
        match c {
            '"' => out.push_str("\\\""),
            '\\' => out.push_str("\\\\"),
            '\n' => out.push_str("\\n"),
            '\r' => out.push_str("\\r"),
            '\t' => out.push_str("\\t"),
            c if (c as u32) < 0x20 => out.push_str(&format!("\\u{:04x}", c as u32)),
            c => out.push(c),
        }
    }
    out.push('"');
    out
}

/// An object, built field by field.
pub struct Obj(String);

impl Obj {
    pub fn new() -> Obj {
        Obj(String::from("{"))
    }
    fn key(mut self, k: &str) -> Obj {
        if self.0.len() > 1 {
            self.0.push(',');
        }
        self.0.push_str(&quote(k));
        self.0.push(':');
        self
    }
    pub fn str(self, k: &str, v: &str) -> Obj {
        let mut o = self.key(k);
        o.0.push_str(&quote(v));
        o
    }
    pub fn num(self, k: &str, v: u64) -> Obj {
        let mut o = self.key(k);
        o.0.push_str(&v.to_string());
        o
    }
    pub fn bool(self, k: &str, v: bool) -> Obj {
        let mut o = self.key(k);
        o.0.push_str(if v { "true" } else { "false" });
        o
    }
    /// A value already JSON.
    pub fn raw(self, k: &str, v: &str) -> Obj {
        let mut o = self.key(k);
        o.0.push_str(v);
        o
    }
    pub fn done(mut self) -> String {
        self.0.push('}');
        self.0
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn escapes() {
        assert_eq!(quote("a\"b\\c\nd\u{1}é"), "\"a\\\"b\\\\c\\nd\\u0001é\"");
        assert_eq!(Obj::new().str("a", "x").num("n", 3).bool("b", true).done(), r#"{"a":"x","n":3,"b":true}"#);
    }
}
