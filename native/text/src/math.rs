pub(crate) mod parse;
mod symbols;
mod layout;

use std::{ffi::{CStr, c_char}, ptr::null_mut};

use ab_glyph::{Font, FontRef, ScaleFont};
use rustybuzz::ttf_parser::{Face, GlyphId};

use crate::{REGULAR, Runs};
use std::slice::from_raw_parts;
use layout::{Item, MathBox, lay_out};

pub(crate) const MATH_FONT_DATA: &[u8] = include_bytes!("../LatinModernMath.otf");

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_math_ratio(data: *const u8, count: usize) -> f64 {
    fn x_height(data: &[u8]) -> Option<f32> {
        let face = Face::parse(data, 0).ok()?;
        Some(f32::from(face.x_height()?) / f32::from(face.units_per_em()))
    }
    let font = if count == 0 { REGULAR } else { unsafe { from_raw_parts(data, count) } };
    match (x_height(font), x_height(MATH_FONT_DATA)) {
        (Some(text), Some(math)) if math > 0.0 => f64::from((text / math).clamp(1.0, 1.3)),
        _ => 1.0,
    }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_runs_glyph(runs: *mut Runs, glyph: i32) {
    unsafe { &mut *runs }.glyph = u16::try_from(glyph).ok();
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_math_new(text: *const c_char, size: f64, display: bool) -> *mut MathBox {
    let source = unsafe { CStr::from_ptr(text) }.to_string_lossy();
    match parse::parse(&source).and_then(|nodes| lay_out(&nodes, size as f32, display)) {
        Ok(formula) => Box::into_raw(Box::new(formula)),
        Err(_) => null_mut(),
    }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_math_field(formula: *const MathBox, index: i64, field: i32) -> f64 {
    let formula = unsafe { &*formula };
    if index < 0 {
        return match field {
            0 => f64::from(formula.width),
            1 => f64::from(formula.ascent),
            2 => f64::from(formula.depth),
            _ => formula.items.len() as f64,
        };
    }
    let Some(item) = formula.items.get(index as usize) else { return 0.0 };
    f64::from(match *item {
        Item::Glyph { id, x, y, size, .. } => match field {
            0 => f32::from(id),
            1 => x,
            2 => formula.ascent - y,
            3 => size,
            4 => {
                let Ok(font) = FontRef::try_from_slice(MATH_FONT_DATA) else { return 0.0 };
                let scaled = font.as_scaled(size * font.height_unscaled() / font.units_per_em().unwrap_or(1000.0));
                f32::midpoint(scaled.ascent(), scaled.descent())
            }
            _ => {
                let Ok(face) = Face::parse(MATH_FONT_DATA, 0) else { return 0.0 };
                let unit = size / f32::from(face.units_per_em());
                if field == 5 {
                    face.glyph_hor_advance(GlyphId(id)).map_or(size * 0.6, |n| f32::from(n) * unit)
                } else {
                    face.glyph_bounding_box(GlyphId(id))
                        .map_or(size, |rect| f32::from(rect.y_max.max(-rect.y_min)) * unit)
                }
            }
        },
        Item::Rule { x, y, width, height } => match field {
            0 => -1.0,
            1 => x,
            2 => formula.ascent - y - height,
            3 => width,
            _ => height,
        },
    })
}
#[unsafe(no_mangle)]
unsafe extern "C" fn hl_math_drop(formula: *mut MathBox) {
    drop(unsafe { Box::from_raw(formula) });
}
