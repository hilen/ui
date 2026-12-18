use std::{
    error::Error,
    fmt::{self, Display, Formatter},
    ops::Range,
};

use regex::{Regex, RegexBuilder};

use super::{
    edit::LinesChanged,
    text::{CodePos, is_word},
};

#[derive(Debug, Default, Clone, Copy, PartialEq, Eq)]
pub struct FindOptions {
    pub case_sensitive: bool,
    pub whole_word:     bool,
    pub regex:          bool,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct FindError(String);

impl Display for FindError {
    fn fmt(&self, f: &mut Formatter<'_>) -> fmt::Result {
        f.write_str(&self.0)
    }
}

impl Error for FindError {}

#[derive(Debug)]
pub(crate) struct Finder {
    regex:      Regex,
    whole_word: bool,
    expands:    bool,
}

impl Finder {
    pub(crate) fn new(query: &str, options: FindOptions) -> Result<Option<Self>, FindError> {
        if query.is_empty() {
            return Ok(None);
        }
        let pattern = if options.regex {
            query.to_string()
        } else {
            regex::escape(query)
        };
        let regex = RegexBuilder::new(&pattern)
            .case_insensitive(!options.case_sensitive)
            .build()
            .map_err(|err| FindError(err.to_string()))?;
        Ok(Some(Self {
            regex,
            whole_word: options.whole_word,
            expands: options.regex,
        }))
    }

    pub(crate) fn line_matches(&self, line: &str) -> Vec<Range<usize>> {
        self.regex
            .find_iter(line)
            .map(|found| found.range())
            .filter(|range| !range.is_empty() && (!self.whole_word || stands_alone(line, range)))
            .collect()
    }

    pub(crate) fn matches(&self, lines: &[String], first: usize) -> Vec<(CodePos, CodePos)> {
        lines
            .iter()
            .enumerate()
            .flat_map(|(index, line)| {
                let line_index = first + index;
                self.line_matches(line).into_iter().map(move |range| {
                    (
                        CodePos::new(line_index, range.start),
                        CodePos::new(line_index, range.end),
                    )
                })
            })
            .collect()
    }

    pub(crate) fn replacement(&self, line: &str, range: Range<usize>, with: &str) -> String {
        if !self.expands {
            return with.to_string();
        }
        match self.regex.captures_at(line, range.start) {
            Some(groups) if groups.get(0).is_some_and(|found| found.range() == range) => {
                let mut replaced = String::new();
                groups.expand(with, &mut replaced);
                replaced
            }
            _ => with.to_string(),
        }
    }
}

fn stands_alone(line: &str, range: &Range<usize>) -> bool {
    let joins = |outside: Option<char>, inside: Option<char>| {
        outside.is_some_and(is_word) && inside.is_some_and(is_word)
    };
    let text = &line[range.clone()];
    !joins(line[..range.start].chars().next_back(), text.chars().next())
        && !joins(line[range.end..].chars().next(), text.chars().next_back())
}

#[derive(Debug, Default)]
pub(crate) struct FindState {
    pub(crate) open:    bool,
    pub(crate) query:   String,
    pub(crate) options: FindOptions,
    finder:             Option<Finder>,
    error:              Option<FindError>,
    matches:            Vec<(CodePos, CodePos)>,
    current:            Option<usize>,
}

impl FindState {
    pub(crate) fn search(&mut self, lines: &[String]) {
        self.matches.clear();
        self.current = None;
        match Finder::new(&self.query, self.options) {
            Ok(finder) => {
                self.finder = finder;
                self.error = None;
            }
            Err(err) => {
                self.finder = None;
                self.error = Some(err);
            }
        }
        if let Some(finder) = &self.finder {
            self.matches = finder.matches(lines, 0);
        }
    }

    pub(crate) fn close(&mut self) {
        self.finder = None;
        self.error = None;
        self.matches.clear();
        self.current = None;
    }

    pub(crate) fn lines_changed(&mut self, lines: &[String], changed: LinesChanged) {
        let Some(finder) = &self.finder else {
            return;
        };
        let LinesChanged {
            start,
            removed,
            inserted,
        } = changed;
        let first = self.matches.partition_point(|(from, _)| from.line < start);
        let after = self.matches.partition_point(|(from, _)| from.line < start + removed);
        let moved = |pos: CodePos| CodePos::new(pos.line - removed + inserted, pos.byte);
        let tail: Vec<_> = self.matches.drain(after..).map(|(from, to)| (moved(from), moved(to))).collect();
        self.matches.truncate(first);
        self.matches.extend(finder.matches(&lines[start..start + inserted], start));
        self.matches.extend(tail);
        self.current = None;
    }

    pub(crate) fn settle(&mut self, pos: CodePos) {
        if self.matches.is_empty() {
            self.current = None;
            return;
        }
        let index = self.matches.partition_point(|(from, _)| *from < pos);
        self.current = Some(if index < self.matches.len() { index } else { 0 });
    }

    pub(crate) fn step(&mut self, forward: bool) -> Option<(CodePos, CodePos)> {
        let count = self.matches.len();
        if count == 0 {
            self.current = None;
            return None;
        }
        let index = match (self.current, forward) {
            (Some(index), true) => (index + 1) % count,
            (Some(index), false) => (index + count - 1) % count,
            (None, true) => 0,
            (None, false) => count - 1,
        };
        self.current = Some(index);
        Some(self.matches[index])
    }

    pub(crate) fn matches(&self) -> &[(CodePos, CodePos)] {
        &self.matches
    }

    pub(crate) fn current(&self) -> Option<usize> {
        self.current
    }

    pub(crate) fn current_range(&self) -> Option<(CodePos, CodePos)> {
        self.matches.get(self.current?).copied()
    }

    pub(crate) fn on_line(&self, line: usize) -> Vec<(Range<usize>, bool)> {
        let first = self.matches.partition_point(|(from, _)| from.line < line);
        self.matches[first..]
            .iter()
            .take_while(|(from, _)| from.line == line)
            .enumerate()
            .map(|(offset, (from, to))| (from.byte..to.byte, self.current == Some(first + offset)))
            .collect()
    }

    pub(crate) fn status(&self) -> String {
        if self.error.is_some() {
            return "Bad regex".to_string();
        }
        if self.query.is_empty() {
            return String::new();
        }
        let count = self.matches.len();
        match self.current {
            _ if count == 0 => "No results".to_string(),
            Some(index) => format!("{} of {count}", index + 1),
            None => format!("{count} found"),
        }
    }

    pub(crate) fn error(&self) -> Option<&FindError> {
        self.error.as_ref()
    }

    pub(crate) fn current_replacement(
        &self,
        lines: &[String],
        with: &str,
    ) -> Option<(CodePos, CodePos, String)> {
        let (from, to) = self.current_range()?;
        let finder = self.finder.as_ref()?;
        let text = finder.replacement(&lines[from.line], from.byte..to.byte, with);
        Some((from, to, text))
    }

    pub(crate) fn replacements(&self, lines: &[String], with: &str) -> Vec<(CodePos, CodePos, String)> {
        let Some(finder) = &self.finder else {
            return Vec::new();
        };
        self.matches
            .iter()
            .map(|&(from, to)| {
                (
                    from,
                    to,
                    finder.replacement(&lines[from.line], from.byte..to.byte, with),
                )
            })
            .collect()
    }
}
