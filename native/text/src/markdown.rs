mod box_table;
mod link_host;
mod model;
mod parse;

use std::ffi::{CStr, CString, c_char};

use model::{Block, Marker, Styled};
use parse::{Reading, read};

const SAFE_SCHEMES: [&str; 4] = ["http", "https", "mailto", "tel"];

pub fn is_safe_link(url: &str) -> bool {
    scheme_of(url).is_some_and(|scheme| SAFE_SCHEMES.contains(&scheme.as_str()))
}

fn scheme_of(url: &str) -> Option<String> {
    let mut scheme = String::new();
    for c in url.trim_start_matches(|c: char| c <= ' ').chars() {
        match c {
            '\t' | '\n' | '\r' => {}
            ':' => return (!scheme.is_empty()).then_some(scheme),
            c if c.is_ascii_alphabetic() => scheme.push(c.to_ascii_lowercase()),
            c if !scheme.is_empty() && (c.is_ascii_digit() || matches!(c, '+' | '-' | '.')) => scheme.push(c),
            _ => return None,
        }
    }
    None
}

struct Entry {
    kind: i64,
    level: i64,
    next: usize,
    text: CString,
    aux: CString,
    spans: Vec<[i64; 3]>,
    urls: Vec<CString>,
}

fn string(value: String) -> CString {
    CString::new(value.replace('\0', "�")).unwrap_or_default()
}

impl Entry {
    fn new(kind: i64, level: i64, text: Styled) -> Self {
        let mut spans = Vec::new();
        for span in text.spans {
            let style = span.style;
            let flags = (style.kind as i64)
                | (i64::from(style.face.is_bold()) << 2)
                | (i64::from(style.face.is_italic()) << 3)
                | (i64::from(style.strike) << 4)
                | (i64::from(style.link) << 5);
            spans.push([span.range.start as i64, span.range.end as i64, flags]);
        }
        let mut urls = Vec::new();
        for link in text.links {
            urls.push(string(link.url));
            spans.push([link.range.start as i64, link.range.end as i64, -(urls.len() as i64)]);
        }
        Self { kind, level, next: 0, text: string(text.text), aux: CString::default(), spans, urls }
    }
}

struct Document(Vec<Entry>);

impl Document {
    fn add(&mut self, kind: i64, level: i64, text: Styled) -> usize {
        let id = self.0.len();
        self.0.push(Entry::new(kind, level, text));
        self.0[id].next = id + 1;
        id
    }

    fn extend(&mut self, blocks: Vec<Block>) {
        for block in blocks {
            let id = self.0.len();
            match block {
                Block::Paragraph(text) => { self.add(0, 0, text); }
                Block::Heading { level, text } => { self.add(1, i64::from(level), text); }
                Block::Code { language, text } => {
                    self.add(2, 0, Styled::plain(&text));
                    self.0[id].aux = string(language);
                }
                Block::Rule => { self.add(3, 0, Styled::default()); }
                Block::Quote(inner) => {
                    self.add(4, 0, Styled::default());
                    self.extend(inner);
                }
                Block::List(items) => {
                    self.add(5, 0, Styled::default());
                    for item in items {
                        let (marker, task) = match item.marker {
                            Marker::Bullet => ("•".to_string(), 0),
                            Marker::Number(n) => (format!("{n}."), 0),
                            Marker::Task(done) => (String::new(), if done { 2 } else { 1 }),
                        };
                        let child = self.add(6, task, Styled::plain(&marker));
                        self.extend(item.blocks);
                        self.0[child].next = self.0.len();
                    }
                }
                Block::Table { head, rows } => {
                    self.add(7, head.len() as i64, Styled::default());
                    for text in head { self.add(8, 1, text); }
                    for text in rows.into_iter().flatten() { self.add(8, 0, text); }
                }
                Block::Math(text) => { self.add(9, 0, Styled::plain(&text)); }
            }
            self.0[id].next = self.0.len();
        }
    }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_md_new(text: *const c_char, breaks: bool, copy: bool, hosts: bool, own: *const c_char, boxes: bool) -> *mut Document {
    let source = unsafe { CStr::from_ptr(text) }.to_string_lossy();
    let host = unsafe { CStr::from_ptr(own) }.to_string_lossy();
    let mut doc = Document(Vec::new());
    doc.extend(read(&source, Reading {
        keeps_line_breaks: breaks,
        copy_rooms: copy,
        hosts_but: hosts.then_some(host.as_ref()),
        box_tables: boxes,
    }));
    Box::into_raw(Box::new(doc))
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_md_size(doc: *const Document) -> i64 {
    let doc = unsafe { &*doc };
    doc.0.len() as i64
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_md_field(doc: *const Document, row: i64, part: i64, field: i32) -> i64 {
    let doc = unsafe { &*doc };
    let Some(entry) = doc.0.get(row as usize) else { return -1 };
    match field {
        0 => entry.kind,
        1 => entry.level,
        2 => entry.next as i64,
        3 => entry.spans.len() as i64,
        4..=6 => entry.spans.get(part as usize).map_or(-1, |span| span[(field - 4) as usize]),
        _ => -1,
    }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_md_text(doc: *const Document, row: i64, part: i64) -> *const c_char {
    let doc = unsafe { &*doc };
    let Some(entry) = doc.0.get(row as usize) else { return c"".as_ptr() };
    match part {
        0 => entry.text.as_ptr(),
        -1 => entry.aux.as_ptr(),
        n if n > 0 => entry.urls.get(n as usize - 1).map_or(c"".as_ptr(), |url| url.as_ptr()),
        _ => c"".as_ptr(),
    }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_md_drop(doc: *mut Document) {
    drop(unsafe { Box::from_raw(doc) });
}
