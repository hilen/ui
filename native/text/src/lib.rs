#[cfg(target_os = "linux")]
mod animation;
mod system;
mod color;
mod effects;
mod runs;
mod svg;
mod pictures;
mod video;
mod syntax;
mod editor;
mod markdown;
mod math;

use runs::Runs;

use rustybuzz::ttf_parser::GlyphId as ColorId;

use std::{
    ffi::{CStr, c_char, c_void},
    slice::{from_raw_parts, from_raw_parts_mut},
};

use ab_glyph::{Font, GlyphId, Point, PxScale, ScaleFont, point};
use rustybuzz::{Face, UnicodeBuffer, shape};
use unicode_linebreak::{BreakClass, break_property, linebreaks};

const REGULAR: &[u8] = include_bytes!("../Roboto-Regular.ttf");

#[repr(C)]
pub struct Surface {
    pixels: *mut u8,
    len: usize,
    stride: usize,
    x: f32,
    y: f32,
    left: i32,
    top: i32,
    right: i32,
    bottom: i32,
    context: *mut c_void,
    picture: unsafe extern "C" fn(*mut c_void, *const u8, u32, u32, f32, f32, f32),
}

#[repr(C)]
pub struct Style {
    width: f32,
    height: f32,
    size: f32,
    inset: f32,
    tracking: f32,
    pitch: f32,
    align: i32,
    color: i32,
    top: bool,
    wrap: bool,
    break_words: bool,
    weight: f32,
    start: usize,
    end: usize,
    runs: *const Runs,
    pass: i32,
    spread: f32,
}

struct Letter {
    source: usize,
    id: GlyphId,
    start: usize,
    advance: f32,
    dx: f32,
    dy: f32,
}

fn lines<'a>(chars: &'a [Letter], text: &str, style: &Style) -> Vec<&'a [Letter]> {
    if !style.wrap || chars.is_empty() {
        return vec![chars];
    }
    let breaks: Vec<_> = linebreaks(text).map(|(at, _)| at).collect();
    let mut result = Vec::new();
    let mut start = 0;
    let mut last = 0;
    let mut width = 0.0;
    for (i, glyph) in chars.iter().enumerate() {
        let boundary = i > 0 && chars[i - 1].start != glyph.start;
        if boundary && breaks.binary_search(&glyph.start).is_ok() {
            last = i;
        }
        if width + glyph.advance > style.width - style.inset && i > start {
            let complex = text[glyph.start..].chars().next()
                .is_some_and(|c| break_property(u32::from(c)) == BreakClass::ComplexContext);
            if last <= start && boundary && (style.break_words || complex) {
                last = i;
            }
            if last > start {
                let mut end = last;
                while end > start && text.as_bytes()[chars[end - 1].start] == b' ' {
                    end -= 1;
                }
                result.push(&chars[start..end]);
                start = last;
                width = chars[start..i].iter().map(|g| g.advance).sum();
            }
        }
        width += glyph.advance;
    }
    result.push(&chars[start..]);
    result
}

fn shape_line(face: &Face, text: &str, style: &Style) -> Vec<Letter> {
    let factor = style.size / face.units_per_em() as f32;
    let mut buffer = UnicodeBuffer::new();
    buffer.push_str(text);
    let output = shape(face, &[], buffer);
    let mut x = 0.0;
    let mut chars = Vec::new();
    for (info, pos) in output.glyph_infos().iter().zip(output.glyph_positions()) {
        let mut letter = Letter {
            source: 0,
            id: GlyphId(info.glyph_id as u16),
            start: info.cluster as usize,
            advance: pos.x_advance as f32 * factor + style.tracking,
            dx: pos.x_offset as f32 * factor,
            dy: pos.y_offset as f32 * factor,
        };
        if text.as_bytes().get(letter.start) == Some(&b'\t')
            && let Some(space) = face.glyph_index(' ')
        {
            let stop = (f32::from(face.glyph_hor_advance(space).unwrap_or_default()) * factor + style.tracking) * 4.0;
            if stop > 0.0 {
                letter.id = GlyphId(space.0);
                letter.advance = stop - x % stop;
                if letter.advance < 0.5 {
                    letter.advance += stop;
                }
            }
        }
        x += letter.advance;
        chars.push(letter);
    }
    chars
}

fn box_cell(source: &runs::Source, x: f32, y: f32, width: f32, pitch: f32) -> Option<(PxScale, Point)> {
    let face = &source.face;
    let across = face.glyph_bounding_box(face.glyph_index('─')?)?;
    let down = face.glyph_bounding_box(face.glyph_index('│')?)?;
    let left = x.round();
    let top = y.round();
    let w = f32::from(across.x_max) - f32::from(across.x_min);
    let h = f32::from(down.y_max) - f32::from(down.y_min);
    if w <= 0.0 || h <= 0.0 { return None }
    let sx = ((x + width).round() - left + 0.5) / w;
    let sy = ((y + pitch).round() - top + 0.5) / h;
    let units = source.font.height_unscaled();
    Some((
        PxScale { x: sx * units, y: sy * units },
        point(left - 0.25 - f32::from(across.x_min) * sx, top - 0.25 + f32::from(down.y_max) * sy),
    ))
}

fn snap(value: f32) -> f32 {
    (value * 10.0).round() / 10.0
}

fn layout(text: &str, data: &[u8], style: &Style, surface: Option<&Surface>) -> Option<[f32; 15]> {
    if text.is_empty() || style.size <= 0.0 {
        return Some([0.0; 15]);
    }
    let runs = unsafe { style.runs.as_ref() }?;
    let sources = runs.sources(data, style, text)?;
    let base = &sources[0];
    let face = &base.face;
    let scaled = base.font.as_scaled(base.scale);
    let factor = style.size / face.units_per_em() as f32;
    let cell = face.glyph_index(' ').and_then(|id| face.glyph_hor_advance(id))
        .map_or(0.0, |advance| (f32::from(advance) * factor).round());
    let height = scaled.ascent() - scaled.descent();
    let custom = style.pitch > 0.0 || runs.grid;
    let natural = height + scaled.line_gap();
    let pitch = if style.pitch > 0.0 { style.pitch } else if runs.grid { natural.round() } else { natural };
    let mut offset = 0;
    let shaped: Vec<_> = text.split('\n').map(|s| {
        let start = offset;
        offset += s.len() + 1;
        (start, s, runs.shape(&sources, s, start, style, cell))
    }).collect();
    let rows: Vec<_> = shaped.iter().flat_map(|(start, s, chars)| {
        lines(chars, s, style).into_iter().map(move |line| (*start, line))
    }).collect();
    let rise = scaled.ascent() + if custom { (pitch - height) / 2.0 } else { 0.0 };
    let mut extra = 0.0;
    let mut growth = Vec::new();
    if !runs.rooms.is_empty() {
        for (index, (offset, row)) in rows.iter().enumerate() {
            let below = if !custom && index + 1 == rows.len() { -scaled.descent() } else { pitch - rise };
            let mut up = 0.0_f32;
            let mut down = 0.0_f32;
            for room in &runs.rooms {
                if row.iter().any(|letter| letter.start + offset == room.start) {
                    up = up.max(room.above - rise);
                    down = down.max(room.below - below);
                }
            }
            growth.push((up, down, extra + up));
            extra += up + down;
        }
    }
    let total = extra + rows.len() as f32 * pitch - if custom { 0.0 } else { scaled.line_gap() };
    let count = rows.len() as f32;
    let Some(target) = surface else {
        let mut longest = 0.0_f32;
        let mut left = f32::INFINITY;
        let mut right = f32::NEG_INFINITY;
        for (_, row) in &rows {
            let mut x = 0.0;
            for glyph in *row {
                if glyph.source != 0 {
                    x += glyph.advance;
                    continue;
                }
                let source = &sources[glyph.source];
                let scaled = source.font.as_scaled(source.scale);
                let origin = snap(x + glyph.dx);
                left = left.min(origin - scaled.h_side_bearing(glyph.id));
                right = right.max(origin + scaled.h_advance(glyph.id));
                x += glyph.advance;
            }
            longest = longest.max(x);
        }
        let width = if style.wrap { right.min(style.width - style.inset) } else { right };
        let first = scaled.ascent() - total / 2.0 + if custom { (pitch - height) / 2.0 } else { 0.0 };
        let last = first + (rows.len() - 1) as f32 * pitch;
        let measured = extra + snap(last) - snap(first) + if custom { pitch } else { height };
        let bounds = (width - left.max(0.0)).max(0.0);
        let width = if rows.iter().any(|(_, row)| row.iter().any(|g| g.source != 0)) { bounds.max(longest) } else { bounds };
        let line = rows.get(style.start);
        let row_width = line.map_or(0.0, |(_, row)| row.iter().map(|g| g.advance).sum());
        let start = line.and_then(|(offset, row)| row.first().map(|g| offset + g.start)).unwrap_or(0);
        let end = line.and_then(|(offset, row)| row.last().map(|g| {
            let byte = offset + g.start;
            byte + text[byte..].chars().next().map_or(0, char::len_utf8)
        })).unwrap_or(0);
        let (up, down, shift) = growth.get(style.start).copied().unwrap_or_default();
        let top = style.start as f32 * pitch + shift;
        let x = rows.iter().find_map(|(offset, row)| {
            row.iter().position(|g| g.start + offset == style.start)
                .map(|index| row[..index].iter().map(|g| g.advance).sum::<f32>())
        }).unwrap_or(0.0);
        return Some([width + style.inset, measured, count, pitch, cell,
            rows.first().map_or(0.0, |(_, row)| row.iter().filter(|g| g.start < style.start).map(|g| g.advance).sum()), row_width, start as f32, end as f32, top, rise, top - up, pitch + up + down, x, height]);
    };
    let mut baseline = target.y + scaled.ascent() + if custom { (pitch - height) / 2.0 } else { 0.0 };
    if !style.top {
        baseline += (style.height - total) / 2.0;
    }
    let ink = style.color.to_le_bytes();
    // The bitmap belongs to Core Graphics for the duration of this call.
    let pixels = unsafe { from_raw_parts_mut(target.pixels, target.len) };
    for (index, (offset, row)) in rows.into_iter().enumerate() {
        let (up, down, _) = growth.get(index).copied().unwrap_or_default();
        baseline += up;
        let width: f32 = row.iter().map(|c| c.advance).sum();
        let mut x = target.x + match style.align {
            0 => style.inset,
            1 => (style.width - width) / 2.0,
            _ => style.width - style.inset - width,
        };
        if style.pass != 0 {
            let x0 = x + row.iter().filter(|g| g.start + offset < style.start).map(|g| g.advance).sum::<f32>();
            let x1 = x + row.iter().filter(|g| g.start + offset < style.end).map(|g| g.advance).sum::<f32>();
            let (top, bottom) = if style.pass == 1 {
                let y = baseline - scaled.ascent() - if custom { (pitch - height) / 2.0 } else { 0.0 };
                (y, y + pitch)
            } else {
                let metrics = if style.pass == 2 { face.underline_metrics() } else { face.strikeout_metrics() };
                let pos = metrics.map_or(0.0, |m| f32::from(m.position) * factor);
                let thick = metrics.map_or(1.0, |m| f32::from(m.thickness) * factor);
                let y = (baseline - pos).round();
                (y, y + thick.round().max(1.0))
            };
            for py in (top.floor() as i32).max(target.top)..(bottom.ceil() as i32).min(target.bottom) {
                for px in (x0.floor() as i32).max(target.left)..(x1.ceil() as i32).min(target.right) {
                    let dx = x1.min(px as f32 + 1.0) - x0.max(px as f32);
                    let dy = bottom.min(py as f32 + 1.0) - top.max(py as f32);
                    pixels[py as usize * target.stride + px as usize * 4] = (255.0 * dx * dy).round() as u8;
                }
            }
            baseline += pitch + down;
            continue;
        }
        for letter in row {
            let source = &sources[letter.source];
            let font = &source.font;
            let mut scale = PxScale::from(source.scale);
            let mut position = point(x + letter.dx, baseline - letter.dy);
            let fitted = runs.boxes && text[offset + letter.start..].chars().next().is_some_and(|c| ('─'..='╿').contains(&c));
            if fitted && let Some(fit) = box_cell(source, x, baseline - rise, letter.advance, pitch)
            {
                (scale, position) = fit;
            }
            let origin = point(snap(position.x.fract()), snap(position.y.fract()));
            x += letter.advance;
            if !(style.start..style.end).contains(&(letter.start + offset)) {
                continue;
            }
            let tables = source.face.tables();
            if style.spread == 0.0 && (tables.colr.is_some() || tables.cbdt.is_some() || tables.sbix.is_some())
                && let Some(glyph) = color::raster(&source.face, ColorId(letter.id.0), style.size)
            {
                unsafe {
                    (target.picture)(
                        target.context, glyph.image.data().as_ptr(), glyph.image.width(), glyph.image.height(),
                        (position.x + glyph.left).round(), (position.y + glyph.top).round(), glyph.scale,
                    );
                }
                continue;
            }
            let Some(outline) = font.outline_glyph(letter.id.with_scale_and_position(scale, origin)) else {
                continue;
            };
            let min = outline.px_bounds().min;
            outline.draw(|u, v, coverage| {
                let px = position.x as i32 + min.x as i32 + u as i32;
                let py = position.y as i32 + min.y as i32 + v as i32;
                if px < target.left || py < target.top || px >= target.right || py >= target.bottom {
                    return;
                }
                let index = py as usize * target.stride + px as usize * 4;
                // Equal-depth glyphs keep the first glyph box, even over its transparent pixels.
                if !fitted && pixels[index + 3] != 0 { return }
                pixels[index + 3] = 1;
                for (channel, &source) in pixels[index..index + 3].iter_mut().zip(&ink) {
                    let before = f32::from(*channel);
                    *channel = (before + (f32::from(source) - before) * coverage.clamp(0.0, 1.0)).round() as u8;
                }
            });
        }
        baseline += pitch + down;
    }
    if style.spread != 0.0 {
        effects::spread(pixels, target.stride / 4, style.spread);
    }
    if runs.darkening > 0.0 && style.pass == 0 {
        effects::darken(pixels, target.stride / 4, runs.darkening);
    }
    Some([0.0, total, count, pitch, cell, 0.0, 0.0, 0.0, 0.0, 0.0, rise, 0.0, pitch, 0.0, height])
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_typeset(
    text: *const c_char, bytes: *const u8, count: usize, style: &Style, surface: *const Surface, metric: i32,
) -> f32 {
    let data = if count == 0 { REGULAR } else { unsafe { from_raw_parts(bytes, count) } };
    let Ok(value) = unsafe { CStr::from_ptr(text) }.to_str() else { return -1.0 };
    let Some(metrics) = layout(value, data, style, unsafe { surface.as_ref() }) else {
        return -1.0;
    };
    metrics.get(metric as usize).copied().unwrap_or(-1.0)
}
