use std::{collections::BTreeMap, mem::take};

use super::text::{CodePos, CodeText, Spot, UNDO_STEPS, clean};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(crate) struct LinesChanged {
    pub start:    usize,
    pub removed:  usize,
    pub inserted: usize,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(super) enum StepKind {
    Typing,
    Deleting,
    Other,
}

#[derive(Debug, Clone)]
pub(crate) struct Step {
    start:  usize,
    old:    Vec<String>,
    new:    Vec<String>,
    before: Spot,
    after:  Spot,
    kind:   StepKind,
    joined: bool,
    linked: bool,
}

const OPENERS: [char; 3] = ['{', '(', '['];

impl CodeText {
    pub(crate) fn can_undo(&self) -> bool {
        !self.undo.is_empty()
    }

    pub(crate) fn can_redo(&self) -> bool {
        !self.redo.is_empty()
    }

    pub(super) fn apply(
        &mut self,
        start: usize,
        removed: usize,
        new: Vec<String>,
        after: Spot,
        kind: StepKind,
    ) -> LinesChanged {
        let before = self.spot();
        let old: Vec<String> = self.lines.splice(start..start + removed, new.iter().cloned()).collect();
        let changed = LinesChanged {
            start,
            removed,
            inserted: new.len(),
        };
        self.set_spot(after);
        let after = self.spot();
        self.goal = None;
        self.redo.clear();
        self.version += 1;

        let joins = self.open_step
            && kind != StepKind::Other
            && removed == 1
            && new.len() == 1
            && self.undo.last().is_some_and(|last| {
                let on_its_line = if last.linked {
                    (last.start..last.start + last.new.len()).contains(&start)
                } else {
                    last.start == start && last.new.len() == 1
                };
                last.kind == kind && on_its_line && last.after == before
            });

        if joins && let Some(last) = self.undo.last_mut() {
            last.new[start - last.start].clone_from(&new[0]);
            last.after = after;
        } else {
            self.undo.push(Step {
                start,
                old,
                new,
                before,
                after,
                kind,
                joined: false,
                linked: false,
            });
            if self.undo.len() > UNDO_STEPS {
                self.undo.remove(0);
                if let Some(first) = self.undo.first_mut() {
                    first.joined = false;
                }
            }
        }
        self.open_step = kind != StepKind::Other;
        changed
    }

    fn replace(&mut self, from: CodePos, to: CodePos, text: &str, kind: StepKind) -> LinesChanged {
        self.replace_to(from, to, text, kind, None)
    }

    pub(super) fn replace_to(
        &mut self,
        from: CodePos,
        to: CodePos,
        text: &str,
        kind: StepKind,
        cursor: Option<CodePos>,
    ) -> LinesChanged {
        let (from, to) = (self.clamp(from.min(to)), self.clamp(from.max(to)));
        let suffix = &self.lines[to.line][to.byte..];
        let joined = format!("{}{text}{suffix}", &self.lines[from.line][..from.byte]);
        let suffix_len = suffix.len();

        let new: Vec<String> = joined.split('\n').map(str::to_string).collect();
        let last = new.len() - 1;
        let end = CodePos::new(from.line + last, new[last].len() - suffix_len);
        self.follow_regions(from, to, end);
        self.follow_snippet(from, to, end);

        let after = Spot {
            cursor: cursor.unwrap_or(end),
            anchor: None,
        };
        self.mirrored.clear();
        let changed = self.apply(from.line, to.line - from.line + 1, new, after, kind);
        self.mirror_snippet(from, end);
        changed
    }

    pub(crate) fn take_mirrored(&mut self) -> Vec<usize> {
        take(&mut self.mirrored)
    }

    pub(super) fn link_lines(&mut self, before: &BTreeMap<usize, String>) {
        let after = self.spot();
        let (Some(&first), Some(&last)) = (before.keys().next(), before.keys().next_back()) else {
            return;
        };
        let lines = &self.lines;
        let Some(step) = self.undo.last_mut() else {
            return;
        };
        let end = step.start + step.new.len();
        let (low, high) = (first.min(step.start), (last + 1).max(end));
        let was = |line: usize| before.get(&line).unwrap_or(&lines[line]).clone();
        let mut old: Vec<String> = (low..step.start).map(was).collect();
        old.append(&mut step.old);
        old.extend((end..high).map(was));
        step.start = low;
        step.old = old;
        step.new = lines[low..high].to_vec();
        step.after = after;
        step.linked = true;
    }

    pub(crate) fn replace_range(&mut self, from: CodePos, to: CodePos, text: &str) -> LinesChanged {
        self.replace(from, to, &clean(text), StepKind::Other)
    }

    pub(crate) fn replace_kept(&mut self, from: CodePos, to: CodePos, text: &str) -> LinesChanged {
        let text = clean(text);
        let (from, to) = (self.clamp(from.min(to)), self.clamp(from.max(to)));
        let breaks = text.matches('\n').count();
        let tail = text.rsplit('\n').next().unwrap_or_default().len();
        let end = if breaks == 0 {
            CodePos::new(from.line, from.byte + tail)
        } else {
            CodePos::new(from.line + breaks, tail)
        };
        let moved = |pos: CodePos| {
            if pos <= from {
                pos
            } else if pos < to {
                end
            } else if pos.line == to.line {
                CodePos::new(end.line, end.byte + pos.byte - to.byte)
            } else {
                CodePos::new(pos.line - (to.line - from.line) + breaks, pos.byte)
            }
        };
        let after = Spot {
            cursor: moved(self.cursor),
            anchor: self.anchor.map(moved),
        };
        self.follow_regions(from, to, end);
        self.follow_snippet(from, to, end);
        let suffix = &self.lines[to.line][to.byte..];
        let joined = format!("{}{text}{suffix}", &self.lines[from.line][..from.byte]);
        let new: Vec<String> = joined.split('\n').map(str::to_string).collect();
        self.mirrored.clear();
        let changed = self.apply(from.line, to.line - from.line + 1, new, after, StepKind::Other);
        self.mirror_snippet(from, end);
        changed
    }

    pub(crate) fn replace_joined(
        &mut self,
        version: u64,
        from: CodePos,
        to: CodePos,
        text: &str,
    ) -> LinesChanged {
        let joins = version == self.version;
        let changed = self.replace_kept(from, to, text);
        if joins {
            self.join_newest();
        }
        changed
    }

    pub(super) fn join_newest(&mut self) {
        if self.undo.len() > 1
            && let Some(last) = self.undo.last_mut()
        {
            last.joined = true;
        }
    }

    pub(crate) fn replace_all(&mut self, edits: &[(CodePos, CodePos, String)]) -> Option<LinesChanged> {
        let (first, _, _) = edits.first()?;
        let (last, _, _) = edits.last()?;
        let (first, last) = (first.line, last.line);
        let mut lines = self.lines[first..=last].to_vec();
        for (from, to, text) in edits.iter().rev() {
            lines[from.line - first].replace_range(from.byte..to.byte, &clean(text));
        }
        let new: Vec<String> = lines.join("\n").split('\n').map(str::to_string).collect();
        self.regions.clear();
        self.snippet = None;
        let after = Spot {
            cursor: edits[0].0,
            anchor: None,
        };
        Some(self.apply(first, last - first + 1, new, after, StepKind::Other))
    }

    fn target(&self) -> (CodePos, CodePos) {
        self.selection().unwrap_or((self.cursor, self.cursor))
    }

    pub(crate) fn insert(&mut self, text: &str) -> LinesChanged {
        let (from, to) = self.target();
        self.replace(from, to, &clean(text), StepKind::Other)
    }

    pub(crate) fn type_char(&mut self, ch: char) -> LinesChanged {
        let (from, to) = self.target();
        let kind = if from == to {
            StepKind::Typing
        } else {
            StepKind::Other
        };
        self.replace(from, to, ch.encode_utf8(&mut [0; 4]), kind)
    }

    pub(crate) fn new_line(&mut self) -> LinesChanged {
        let (from, to) = self.target();
        let text = self.line(from.line);
        let before = &text[..from.byte];
        let indent = before.len() - before.trim_start().len();
        let mut spaces = indent;
        if before.trim_end().ends_with(OPENERS) {
            spaces += self.tab_width;
        }
        let inserted = format!("\n{}", " ".repeat(spaces));
        self.replace(from, to, &inserted, StepKind::Other)
    }

    pub(crate) fn delete_selection(&mut self) -> Option<LinesChanged> {
        let (from, to) = self.selection()?;
        Some(self.replace(from, to, "", StepKind::Other))
    }

    pub(crate) fn delete_backward(&mut self) -> Option<LinesChanged> {
        if self.selection().is_some() {
            return self.delete_selection();
        }
        let pos = self.cursor;
        if pos.byte == 0 {
            let line = pos.line.checked_sub(1)?;
            let end = CodePos::new(line, self.lines[line].len());
            return Some(self.replace(end, pos, "", StepKind::Deleting));
        }
        let before = &self.lines[pos.line][..pos.byte];
        let start = if before.chars().all(|ch| ch == ' ') {
            let back = (pos.byte - 1) % self.tab_width + 1;
            pos.byte - back
        } else {
            before.chars().last().map_or(0, |ch| pos.byte - ch.len_utf8())
        };
        Some(self.replace(CodePos::new(pos.line, start), pos, "", StepKind::Deleting))
    }

    pub(crate) fn delete_forward(&mut self) -> Option<LinesChanged> {
        if self.selection().is_some() {
            return self.delete_selection();
        }
        let pos = self.cursor;
        let text = &self.lines[pos.line];
        let end = match text[pos.byte..].chars().next() {
            Some(ch) => CodePos::new(pos.line, pos.byte + ch.len_utf8()),
            None if pos.line + 1 < self.lines.len() => CodePos::new(pos.line + 1, 0),
            None => return None,
        };
        Some(self.replace(pos, end, "", StepKind::Deleting))
    }

    pub(super) fn block(&self) -> (usize, usize) {
        match self.selection() {
            Some((start, end)) if end.line > start.line && end.byte == 0 => (start.line, end.line - 1),
            Some((start, end)) => (start.line, end.line),
            None => (self.cursor.line, self.cursor.line),
        }
    }

    pub(crate) fn indent(&mut self) -> LinesChanged {
        if self.selection().is_none() {
            let spaces = self.tab_width - self.column(self.cursor) % self.tab_width;
            return self.replace(self.cursor, self.cursor, &" ".repeat(spaces), StepKind::Other);
        }
        self.indent_lines()
    }

    pub(crate) fn indent_lines(&mut self) -> LinesChanged {
        let (first, last) = self.block();
        let width = self.tab_width;
        let pad = " ".repeat(width);
        let new: Vec<String> = self.lines[first..=last]
            .iter()
            .map(|line| {
                if line.is_empty() {
                    String::new()
                } else {
                    format!("{pad}{line}")
                }
            })
            .collect();

        let shift = |pos: CodePos| {
            let grows = pos.line >= first && pos.line <= last && !self.lines[pos.line].is_empty();
            CodePos::new(pos.line, if grows { pos.byte + width } else { pos.byte })
        };
        let after = Spot {
            cursor: shift(self.cursor),
            anchor: self.anchor.map(shift),
        };
        self.regions.clear();
        self.snippet = None;
        self.apply(first, last - first + 1, new, after, StepKind::Other)
    }

    pub(crate) fn outdent(&mut self) -> Option<LinesChanged> {
        let (first, last) = self.block();
        let width = self.tab_width;
        let cut = |line: &str| {
            if line.starts_with('\t') {
                1
            } else {
                line.chars().take(width).take_while(|ch| *ch == ' ').count()
            }
        };
        let cuts: Vec<usize> = self.lines[first..=last].iter().map(|line| cut(line)).collect();
        if cuts.iter().all(|cut| *cut == 0) {
            return None;
        }
        let new: Vec<String> = self.lines[first..=last]
            .iter()
            .zip(&cuts)
            .map(|(line, cut)| line[*cut..].to_string())
            .collect();

        let shift = |pos: CodePos| {
            if pos.line < first || pos.line > last {
                return pos;
            }
            CodePos::new(pos.line, pos.byte.saturating_sub(cuts[pos.line - first]))
        };
        let after = Spot {
            cursor: shift(self.cursor),
            anchor: self.anchor.map(shift),
        };
        self.regions.clear();
        self.snippet = None;
        Some(self.apply(first, last - first + 1, new, after, StepKind::Other))
    }

    pub(crate) fn undo(&mut self) -> Vec<LinesChanged> {
        let mut changes = Vec::new();
        while let Some(step) = self.undo.pop() {
            self.lines
                .splice(step.start..step.start + step.new.len(), step.old.iter().cloned());
            self.set_spot(step.before);
            changes.push(LinesChanged {
                start:    step.start,
                removed:  step.new.len(),
                inserted: step.old.len(),
            });
            let joined = step.joined;
            self.redo.push(step);
            if !joined {
                break;
            }
        }
        self.history_moved(&changes);
        changes
    }

    pub(crate) fn redo(&mut self) -> Vec<LinesChanged> {
        let mut changes = Vec::new();
        while let Some(step) = self.redo.pop() {
            self.lines
                .splice(step.start..step.start + step.old.len(), step.new.iter().cloned());
            self.set_spot(step.after);
            changes.push(LinesChanged {
                start:    step.start,
                removed:  step.old.len(),
                inserted: step.new.len(),
            });
            self.undo.push(step);
            if !self.redo.last().is_some_and(|next| next.joined) {
                break;
            }
        }
        self.history_moved(&changes);
        changes
    }

    fn history_moved(&mut self, changes: &[LinesChanged]) {
        if changes.is_empty() {
            return;
        }
        self.regions.clear();
        self.snippet = None;
        self.goal = None;
        self.open_step = false;
        self.version += 1;
    }
}
