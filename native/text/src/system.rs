use std::{
    collections::HashMap,
    ffi::{CStr, CString, c_char},
    fs::File,
    path::PathBuf,
    slice::from_raw_parts,
    sync::{OnceLock, atomic::{AtomicBool, Ordering}},
};

use fontdb::{Database, Source, Style};
use memmap2::Mmap;
use rustybuzz::ttf_parser::Face;

use crate::REGULAR;

static ENABLED: AtomicBool = AtomicBool::new(false);
static EMOJI: AtomicBool = AtomicBool::new(false);
static FONTS: OnceLock<Vec<Installed>> = OnceLock::new();

pub struct Installed {
    pub data: &'static [u8],
    pub index: u32,
    name: CString,
    family: CString,
    face: Face<'static>,
}

fn installed() -> &'static [Installed] {
    FONTS.get_or_init(|| {
        let mut db = Database::new();
        db.load_system_fonts();
        let families = [
            "Helvetica Neue", "Helvetica", "Lucida Grande", "Geneva", "PingFang SC",
            "Hiragino Sans", "Apple SD Gothic Neo", "Arial Unicode MS",
        ];
        let mut list: Vec<_> = db.faces().filter(|info| info.post_script_name != "LastResort").collect();
        list.sort_by_cached_key(|info| {
            let family = info.families.first().map_or_else(String::new, |entry| entry.0.clone());
            let priority = families.iter().position(|name| *name == family).unwrap_or(families.len());
            (priority, info.style != Style::Normal, info.weight.0.abs_diff(400), family)
        });
        let mut files: HashMap<PathBuf, Option<&'static [u8]>> = HashMap::new();
        list.into_iter().filter_map(|info| {
            let path = match &info.source {
                Source::File(path) | Source::SharedFile(path, _) => path,
                Source::Binary(_) => return None,
            };
            let data = (*files.entry(path.clone()).or_insert_with(|| {
                let file = File::open(path).ok()?;
                // Font faces borrow the map for the lifetime of the font registry.
                let map = unsafe { Mmap::map(&file) }.ok()?;
                let stored: &'static Mmap = Box::leak(Box::new(map));
                Some(&stored[..])
            }))?;
            Some(Installed {
                data,
                index: info.index,
                name: CString::new(format!("system {}", info.post_script_name)).ok()?,
                family: CString::new(info.families.first()?.0.clone()).ok()?,
                face: Face::parse(data, info.index).ok()?,
            })
        }).collect()
    })
}

pub fn emoji() -> Option<&'static Installed> {
    installed().iter().find(|font| font.family.as_bytes() == b"Apple Color Emoji")
}

pub fn fallback(ch: char) -> Option<&'static Installed> {
    if EMOJI.load(Ordering::Relaxed) && let Some(font) = emoji() && font.face.glyph_index(ch).is_some() {
        return Some(font);
    }
    if !ENABLED.load(Ordering::Relaxed) {
        return None;
    }
    installed().iter().find(|font| font.face.glyph_index(ch).is_some())
}

#[unsafe(no_mangle)]
extern "C" fn hl_system_fallback(enabled: bool) {
    ENABLED.store(enabled, Ordering::Relaxed);
}

#[unsafe(no_mangle)]
extern "C" fn hl_emoji_fallback(enabled: bool) -> bool {
    if enabled && emoji().is_none() {
        return false;
    }
    EMOJI.store(enabled, Ordering::Relaxed);
    true
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_font_info(
    bytes: *const u8, count: usize, value: *const c_char, byte: usize, field: i32,
) -> *const c_char {
    let source = if count == 0 { REGULAR } else { unsafe { from_raw_parts(bytes, count) } };
    let text = unsafe { CStr::from_ptr(value) };
    let Some(ch) = text.to_str().ok().and_then(|s| s.get(byte..)).and_then(|s| s.chars().next()) else {
        return c"".as_ptr();
    };
    if Face::parse(source, 0).is_ok_and(|face| face.glyph_index(ch).is_some()) {
        return if field == 0 { c"base".as_ptr() } else { c"".as_ptr() };
    }
    let Some(font) = fallback(ch) else { return c"".as_ptr() };
    match field {
        1 => font.name.as_ptr(),
        2 => font.family.as_ptr(),
        3 if font.face.glyph_index(ch).is_some() => c"covered".as_ptr(),
        _ => c"".as_ptr(),
    }
}
