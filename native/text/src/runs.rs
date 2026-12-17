use std::{slice::from_raw_parts, sync::{Arc, RwLock}};

use ab_glyph::{Font, FontRef, VariableFont};
use rustybuzz::{Face, ttf_parser::Tag};
use unicode_width::UnicodeWidthChar;

use crate::{Letter, REGULAR, Style, shape_line, system};

struct Run {
    start: usize,
    end: usize,
    bytes: Vec<u8>,
    weight: f32,
}

static FALLBACKS: RwLock<Vec<Arc<[u8]>>> = RwLock::new(Vec::new());
const SYMBOLS: &[u8] = include_bytes!("../NotoSansSymbols2-Subset.ttf");
const ARROWS: &[u8] = include_bytes!("../NotoSansMath-Arrows.ttf");

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_font_fallback(bytes: *const u8, count: usize) -> bool {
    let Ok(mut fonts) = FALLBACKS.write() else { return false };
    if count == 0 {
        fonts.clear();
        return true;
    }
    let bytes = unsafe { from_raw_parts(bytes, count) };
    if Source::new(bytes, 0.0, 16.0).is_none() {
        return false;
    }
    fonts.push(Arc::from(bytes));
    true
}

pub struct Runs {
    fallbacks: Vec<Arc<[u8]>>,
    pub darkening: f32,
    entries: Vec<Run>,
    pub grid: bool,
    emoji: bool,
}

#[unsafe(no_mangle)]
extern "C" fn hl_runs_new(grid: bool, darkening: f64, emoji: bool) -> *mut Runs {
    let fallbacks = FALLBACKS.read().expect("font registry").clone();
    Box::into_raw(Box::new(Runs { entries: Vec::new(), grid, fallbacks, emoji, darkening: darkening as f32 }))
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_runs_add(
    runs: *mut Runs, start: usize, end: usize, bytes: *const u8, count: usize, weight: f64,
) {
    let runs = unsafe { &mut *runs };
    let bytes = if count == 0 { Vec::new() } else { unsafe { from_raw_parts(bytes, count) }.to_vec() };
    runs.entries.push(Run { start, end, bytes, weight: weight as f32 });
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_runs_drop(runs: *mut Runs) {
    drop(unsafe { Box::from_raw(runs) });
}

pub struct Source<'a> {
    pub font: FontRef<'a>,
    pub face: Face<'a>,
    pub scale: f32,
}

impl<'a> Source<'a> {
    fn new(data: &'a [u8], weight: f32, size: f32) -> Option<Self> {
        Self::at_index(data, 0, weight, size)
    }

    fn at_index(data: &'a [u8], index: u32, weight: f32, size: f32) -> Option<Self> {
        let mut face = Face::from_slice(data, index)?;
        let mut font = FontRef::try_from_slice_and_index(data, index).ok()?;
        if weight > 0.0 {
            font.set_variation(b"wght", weight);
            face.set_variation(Tag::from_bytes(b"wght"), weight)?;
        }
        let scale = size * (font.height_unscaled() / font.units_per_em()?);
        Some(Self { font, face, scale })
    }
}

impl Runs {
    pub fn sources<'a>(&'a self, data: &'a [u8], style: &Style, text: &str) -> Option<Vec<Source<'a>>> {
        let base = if self.emoji {
            let font = system::emoji()?;
            Source::at_index(font.data, font.index, style.weight, style.size)?
        } else {
            Source::new(data, style.weight, style.size)?
        };
        let mut sources = vec![base];
        for run in &self.entries {
            let bytes = if run.bytes.is_empty() { REGULAR } else { &run.bytes };
            sources.push(Source::new(bytes, run.weight, style.size)?);
        }
        for data in self.fallbacks.iter().map(AsRef::as_ref).chain([SYMBOLS, ARROWS]) {
            sources.push(Source::new(data, 0.0, style.size)?);
        }
        for (byte, ch) in text.char_indices() {
            if ch.is_control() || ch.is_whitespace() {
                continue;
            }
            let assigned = self.entries.iter().position(|run| (run.start..run.end).contains(&byte)).map_or(0, |i| i + 1);
            if sources[assigned].face.glyph_index(ch).is_none()
                && !sources[self.entries.len() + 1..].iter().any(|source| source.face.glyph_index(ch).is_some())
                && let Some(font) = system::fallback(ch)
                && let Some(source) = Source::at_index(font.data, font.index, 0.0, style.size)
            {
                sources.push(source);
            }
        }
        Some(sources)
    }

    pub fn shape(&self, sources: &[Source], text: &str, offset: usize, style: &Style, cell: f32) -> Vec<Letter> {
        let mut result = Vec::new();
        let mut cursor = 0;
        let mut active = 0;
        let mut append = |start, stop, index: usize| {
            let Some(segment) = text.get(start..stop) else { return };
            if segment.is_empty() {
                return;
            }
            let mut letters = shape_line(&sources[index].face, segment, style);
            for letter in &mut letters {
                letter.start += start;
                letter.source = index;
            }
            result.extend(letters);
        };
        let fallback_start = self.entries.len() + 1;
        for (at, ch) in text.char_indices() {
            let assigned = self.entries.iter().position(|run| {
                let start = text.floor_char_boundary(run.start.saturating_sub(offset));
                let stop = text.floor_char_boundary(run.end.saturating_sub(offset));
                (start..stop).contains(&at)
            }).map_or(0, |index| index + 1);
            let chosen = if ch.is_control() || ch.is_whitespace() || sources[assigned].face.glyph_index(ch).is_some() {
                assigned
            } else {
                (fallback_start..sources.len()).find(|&index| sources[index].face.glyph_index(ch).is_some()).unwrap_or(assigned)
            };
            if chosen != active {
                append(cursor, at, active);
                active = chosen;
                cursor = at;
            }
        }
        append(cursor, text.len(), active);
        if self.grid {
            let mut first = 0;
            while first < result.len() {
                let start = result[first].start;
                let mut next = first + 1;
                while next < result.len() && result[next].start == start {
                    result[next].advance = 0.0;
                    next += 1;
                }
                let end = result.get(next).map_or(text.len(), |letter| letter.start);
                let width = text.get(start..end).map_or(1, |s| s.chars().filter_map(UnicodeWidthChar::width).sum());
                result[first].advance = cell * width as f32;
                first = next;
            }
        }
        result
    }
}
