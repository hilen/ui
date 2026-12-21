use std::{io::Cursor, ptr::{null, null_mut}, slice::from_raw_parts};

use image::{
    AnimationDecoder, ExtendedColorType, Frame, ImageFormat,
    codecs::{gif::GifDecoder, jpeg::JpegEncoder}, load_from_memory_with_format,
};

use super::pictures::{Data, Handle, hl_image_raw, hl_pixels_data, hl_pixels_height, hl_pixels_stride,
    hl_pixels_width, hl_png_copy};

struct Animation(Vec<Frame>);

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_frames_new(bytes: *const u8, count: usize) -> *mut Animation {
    if count < 6 { return null_mut() }
    let input = Cursor::new(unsafe { from_raw_parts(bytes, count) });
    let Ok(decoder) = GifDecoder::new(input) else { return null_mut() };
    let mut frames = Vec::new();
    let mut remaining = 256 * 1024 * 1024_usize;
    for frame in decoder.into_frames() {
        let Ok(frame) = frame else { return null_mut() };
        let Some(left) = remaining.checked_sub(frame.buffer().as_raw().len()) else { return null_mut() };
        remaining = left;
        frames.push(frame);
    }
    if frames.is_empty() { return null_mut() }
    Box::into_raw(Box::new(Animation(frames)))
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_frames_drop(handle: *mut Animation) {
    drop(unsafe { Box::from_raw(handle) });
}

#[unsafe(no_mangle)]
extern "C" fn hl_frames_count(frames: &Animation) -> i64 {
    i64::try_from(frames.0.len()).unwrap_or_default()
}

#[unsafe(no_mangle)]
extern "C" fn hl_frame_delay(frames: &Animation, index: i64) -> f64 {
    let Some(frame) = usize::try_from(index).ok().and_then(|i| frames.0.get(i)) else { return 0.0 };
    let (n, d) = frame.delay().numer_denom_ms();
    (f64::from(n) / f64::from(d) / 1000.0).max(0.01)
}

#[unsafe(no_mangle)]
extern "C" fn hl_frame_image(frames: &Animation, index: i64) -> Handle {
    let Some(frame) = usize::try_from(index).ok().and_then(|i| frames.0.get(i)) else { return null_mut() };
    let image = frame.buffer();
    let (Ok(w), Ok(h)) = (i32::try_from(image.width()), i32::try_from(image.height())) else { return null_mut() };
    unsafe { hl_image_raw(image.as_ptr(), image.as_raw().len(), w, h) }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_jpeg_decode(bytes: *const u8, count: usize) -> Handle {
    let data = unsafe { from_raw_parts(bytes, count) };
    let Ok(image) = load_from_memory_with_format(data, ImageFormat::Jpeg) else { return null_mut() };
    let rgba = image.into_rgba8();
    let (Ok(w), Ok(h)) = (i32::try_from(rgba.width()), i32::try_from(rgba.height())) else { return null_mut() };
    unsafe { hl_image_raw(rgba.as_ptr(), rgba.as_raw().len(), w, h) }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_canvas_jpeg(canvas: Handle) -> Data {
    let w = unsafe { hl_pixels_width(canvas) };
    let h = unsafe { hl_pixels_height(canvas) };
    let stride = unsafe { hl_pixels_stride(canvas) };
    let pixels = unsafe { from_raw_parts(hl_pixels_data(canvas), h * stride) };
    let mut rgb = Vec::with_capacity(w * h * 3);
    for row in pixels.chunks_exact(stride) {
        for p in row[..w * 4].chunks_exact(4) {
            rgb.extend_from_slice(&[p[2], p[1], p[0]]);
        }
    }
    let (Ok(width), Ok(height)) = (u32::try_from(w), u32::try_from(h)) else { return null() };
    let mut encoded = Vec::new();
    if JpegEncoder::new_with_quality(&mut encoded, 90).encode(&rgb, width, height, ExtendedColorType::Rgb8).is_err() {
        return null();
    }
    unsafe { hl_png_copy(encoded.as_ptr(), encoded.len()) }
}
