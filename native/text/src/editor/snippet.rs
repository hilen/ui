use std::{collections::BTreeMap, iter::Peekable, ops::Range, str::Chars};

use super::{
    edit::{LinesChanged, StepKind},
    pairs::moved,
    text::{CodePos, CodeText},
};

#[derive(Debug, Default, PartialEq, Eq)]
pub(super) struct Parsed {
    pub text:  String,
    pub stops: Vec<Vec<Range<usize>>>,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub(super) struct SnippetSession {
    stops:  Vec<Vec<(CodePos, CodePos)>>,
    active: usize,
}

struct Parser<'a> {
    chars:  Peekable<Chars<'a>>,
    indent: &'a str,
    text:   String,
    stops:  BTreeMap<u32, Vec<Range<usize>>>,
}

impl Parser<'_> {
    fn content(&mut self, nested: bool) {
        while let Some(ch) = self.chars.next() {
            match ch {
                '\\' => match self.chars.peek() {
                    Some(&next @ ('$' | '}' | '\\' | ',' | '|')) => {
                        self.chars.next();
                        self.text.push(next);
                    }
                    _ => self.text.push('\\'),
                },
                '}' if nested => return,
                '$' => self.dollar(),
                '\n' => {
                    self.text.push('\n');
                    self.text.push_str(self.indent);
                }
                ch => self.text.push(ch),
            }
        }
    }

    fn number(&mut self) -> Option<u32> {
        let mut digits = String::new();
        while let Some(ch) = self.chars.peek().filter(|ch| ch.is_ascii_digit()) {
            digits.push(*ch);
            self.chars.next();
        }
        digits.parse().ok()
    }

    fn name(&mut self) -> String {
        let mut name = String::new();
        while let Some(ch) = self.chars.peek().filter(|ch| ch.is_alphanumeric() || **ch == '_') {
            name.push(*ch);
            self.chars.next();
        }
        name
    }

    fn stop(&mut self, index: u32, range: Range<usize>) {
        self.stops.entry(index).or_default().push(range);
    }

    fn dollar(&mut self) {
        let at = self.text.len();
        match self.chars.peek() {
            Some(ch) if ch.is_ascii_digit() => {
                if let Some(index) = self.number() {
                    self.stop(index, at..at);
                }
            }
            Some('{') => {
                self.chars.next();
                let Some(index) = self.number() else {
                    self.name();
                    if self.chars.next_if_eq(&':').is_some() {
                        self.content(true);
                    } else {
                        self.chars.next_if_eq(&'}');
                    }
                    return;
                };
                match self.chars.next() {
                    Some(':') => {
                        self.content(true);
                        let end = self.text.len();
                        self.stop(index, at..end);
                    }
                    Some('|') => {
                        let mut choice = String::new();
                        let mut first = true;
                        while let Some(ch) = self.chars.next() {
                            match ch {
                                '|' if self.chars.next_if_eq(&'}').is_some() => break,
                                ',' => first = false,
                                '\\' => {
                                    if let Some(next) = self.chars.next()
                                        && first
                                    {
                                        choice.push(next);
                                    }
                                }
                                ch if first => choice.push(ch),
                                _ => {}
                            }
                        }
                        self.text.push_str(&choice);
                        let end = self.text.len();
                        self.stop(index, at..end);
                    }
                    _ => self.stop(index, at..at),
                }
            }
            Some(ch) if ch.is_alphabetic() || *ch == '_' => {
                self.name();
            }
            _ => self.text.push('$'),
        }
    }
}

pub(super) fn parse(snippet: &str, indent: &str) -> Parsed {
    let mut parser = Parser {
        chars: snippet.chars().peekable(),
        indent,
        text: String::new(),
        stops: BTreeMap::new(),
    };
    parser.content(false);
    let end = parser.stops.remove(&0);
    let mut stops: Vec<Vec<Range<usize>>> = parser.stops.into_values().collect();
    let len = parser.text.len();
    stops.push(end.unwrap_or_else(|| {
        vec![Range {
            start: len,
            end:   len,
        }]
    }));
    Parsed {
        text: parser.text,
        stops,
    }
}

fn pos_in(from: CodePos, text: &str, offset: usize) -> CodePos {
    let before = &text[..offset];
    match before.rfind('\n') {
        Some(at) => CodePos::new(from.line + before.matches('\n').count(), offset - at - 1),
        None => CodePos::new(from.line, from.byte + offset),
    }
}

impl CodeText {
    pub(crate) fn insert_snippet(&mut self, from: CodePos, to: CodePos, snippet: &str) -> LinesChanged {
        let (from, to) = (self.clamp(from.min(to)), self.clamp(from.max(to)));
        let line = &self.lines[from.line];
        let indent = &line[..line.len() - line.trim_start_matches([' ', '\t']).len()];
        let Parsed { text, stops } = parse(snippet, indent);
        let stops: Vec<Vec<(CodePos, CodePos)>> = stops
            .iter()
            .map(|ranges| {
                ranges
                    .iter()
                    .map(|range| (pos_in(from, &text, range.start), pos_in(from, &text, range.end)))
                    .collect()
            })
            .collect();
        self.snippet = None;
        let changed = self.replace_to(from, to, &text, StepKind::Other, None);
        self.snippet = Some(SnippetSession { stops, active: 0 });
        self.go_to_stop();
        changed
    }

    pub(super) fn mirror_snippet(&mut self, from: CodePos, end: CodePos) {
        let Some(session) = &self.snippet else {
            return;
        };
        let copies = session.stops[session.active].len();
        let Some(&(start, place_end)) = session.stops[session.active].first() else {
            return;
        };
        if copies < 2 || start.line != place_end.line || from < start || end > place_end {
            return;
        }
        let text = self.lines[start.line][start.byte..place_end.byte].to_string();
        let mut before = BTreeMap::new();
        for copy in 1..copies {
            let Some(&(from, to)) = self
                .snippet
                .as_ref()
                .and_then(|session| session.stops[session.active].get(copy))
            else {
                continue;
            };
            if from.line != to.line || self.lines[from.line][from.byte..to.byte] == text {
                continue;
            }
            before.entry(from.line).or_insert_with(|| self.lines[from.line].clone());
            self.lines[from.line].replace_range(from.byte..to.byte, &text);
            let end = CodePos::new(from.line, from.byte + text.len());
            self.follow_regions(from, to, end);
            self.follow_snippet(from, to, end);
            self.cursor = moved(self.cursor, from, to, end, false);
            self.anchor = self.anchor.map(|anchor| moved(anchor, from, to, end, false));
        }
        if before.is_empty() {
            return;
        }
        self.link_lines(&before);
        self.mirrored.extend(before.into_keys());
    }

    pub(crate) fn insert_snippet_joined(
        &mut self,
        version: u64,
        from: CodePos,
        to: CodePos,
        snippet: &str,
    ) -> LinesChanged {
        let joins = version == self.version;
        let changed = self.insert_snippet(from, to, snippet);
        if joins {
            self.join_newest();
        }
        changed
    }

    pub(crate) fn snippet_active(&self) -> bool {
        self.snippet.is_some()
    }

    fn go_to_stop(&mut self) {
        let Some(session) = &self.snippet else {
            return;
        };
        let last = session.active + 1 >= session.stops.len();
        if let Some(&(start, end)) = session.stops[session.active].first() {
            if start == end {
                self.move_to(start, false);
            } else {
                self.select(start, end);
            }
        }
        if last {
            self.snippet = None;
        }
    }

    pub(crate) fn next_stop(&mut self) -> bool {
        let Some(session) = &mut self.snippet else {
            return false;
        };
        session.active += 1;
        self.go_to_stop();
        true
    }

    pub(crate) fn previous_stop(&mut self) -> bool {
        let Some(session) = self.snippet.as_mut().filter(|session| session.active > 0) else {
            return false;
        };
        session.active -= 1;
        self.go_to_stop();
        true
    }

    pub(crate) fn end_snippet(&mut self) {
        self.snippet = None;
    }

    pub(crate) fn drop_far_snippet(&mut self) {
        let cursor = self.cursor;
        let inside = self.snippet.as_ref().is_some_and(|session| {
            session.stops[session.active]
                .first()
                .is_some_and(|&(start, end)| start <= cursor && cursor <= end)
        });
        if !inside {
            self.snippet = None;
        }
    }

    pub(super) fn follow_snippet(&mut self, from: CodePos, to: CodePos, end: CodePos) {
        let Some(session) = &mut self.snippet else {
            return;
        };
        for range in session.stops.iter_mut().flatten() {
            range.0 = super::pairs::moved(range.0, from, to, end, false);
            range.1 = super::pairs::moved(range.1, from, to, end, true);
        }
    }
}
