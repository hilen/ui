use std::{
    ffi::{CStr, c_char, c_void},
    ptr::{null, null_mut},
    slice::from_raw_parts,
};

use base64::{Engine, engine::general_purpose::STANDARD};
use qoi::{decode_to_vec, encode_to_vec};
use qrcode::{Color, QrCode};
use rqrr::PreparedImage;

type Handle = *mut c_void;
type Data = *const c_void;

unsafe extern "C" {
    fn CGBitmapContextGetWidth(canvas: Handle) -> usize;
    fn CGBitmapContextGetHeight(canvas: Handle) -> usize;
    fn CGBitmapContextGetBytesPerRow(canvas: Handle) -> usize;
    fn CGBitmapContextGetData(canvas: Handle) -> *const u8;
    fn CFDataCreate(allocator: Data, bytes: *const u8, count: isize) -> Data;
    fn CFDataGetLength(data: Data) -> isize;
    fn CFDataGetBytePtr(data: Data) -> *const u8;
    fn CFRelease(data: Data);
    fn hl_canvas_encode(canvas: Handle) -> Data;
    fn hl_image_new(bytes: *const u8, count: usize) -> Handle;
    fn hl_image_raw(bytes: *const u8, count: usize, width: i32, height: i32) -> Handle;
}

fn raw(pixels: &[u8], width: u32, height: u32) -> Handle {
    let (Ok(w), Ok(h)) = (i32::try_from(width), i32::try_from(height)) else {
        return null_mut();
    };
    unsafe { hl_image_raw(pixels.as_ptr(), pixels.len(), w, h) }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_picture_pack(canvas: Handle, qoi: bool) -> Data {
    let encoded = if qoi {
        let w = unsafe { CGBitmapContextGetWidth(canvas) };
        let h = unsafe { CGBitmapContextGetHeight(canvas) };
        let stride = unsafe { CGBitmapContextGetBytesPerRow(canvas) };
        let data = unsafe { from_raw_parts(CGBitmapContextGetData(canvas), stride * h) };
        let mut pixels = Vec::with_capacity(w * h * 4);
        for row in data.chunks_exact(stride) {
            for p in row[..w * 4].chunks_exact(4) {
                pixels.extend_from_slice(&[p[2], p[1], p[0], p[3]]);
            }
        }
        let (Ok(width), Ok(height)) = (u32::try_from(w), u32::try_from(h)) else {
            return null();
        };
        let Ok(bytes) = encode_to_vec(pixels, width, height) else {
            return null();
        };
        STANDARD.encode(bytes)
    } else {
        let data = unsafe { hl_canvas_encode(canvas) };
        if data.is_null() {
            return null();
        }
        let bytes = unsafe { from_raw_parts(CFDataGetBytePtr(data), CFDataGetLength(data).cast_unsigned()) };
        let result = STANDARD.encode(bytes);
        unsafe { CFRelease(data) };
        result
    };
    unsafe { CFDataCreate(null(), encoded.as_ptr(), encoded.len().cast_signed()) }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_picture_unpack(bytes: *const u8, count: usize, qoi: bool) -> Handle {
    let Ok(data) = STANDARD.decode(unsafe { from_raw_parts(bytes, count) }) else {
        return null_mut();
    };
    if !qoi {
        return unsafe { hl_image_new(data.as_ptr(), data.len()) };
    }
    let Ok((header, pixels)) = decode_to_vec(data) else {
        return null_mut();
    };
    raw(&pixels, header.width, header.height)
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_qr_image(text: *const c_char) -> Handle {
    let Ok(code) = QrCode::new(unsafe { CStr::from_ptr(text) }.to_bytes()) else {
        return null_mut();
    };
    let width = code.width();
    let side = width + 8;
    let mut pixels = vec![255; side * side * 4];
    for (i, module) in code.to_colors().iter().enumerate() {
        if *module == Color::Dark {
            let at = ((i / width + 4) * side + i % width + 4) * 4;
            pixels[at..at + 3].fill(0);
        }
    }
    let Ok(side) = u32::try_from(side) else { return null_mut() };
    raw(&pixels, side, side)
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_qr_matches(canvas: Handle, x: i32, y: i32, side: i32, text: *const c_char) -> bool {
    let (Ok(x), Ok(y), Ok(side)) = (usize::try_from(x), usize::try_from(y), usize::try_from(side)) else {
        return false;
    };
    let w = unsafe { CGBitmapContextGetWidth(canvas) };
    let h = unsafe { CGBitmapContextGetHeight(canvas) };
    if side < 21 || x + side > w || y + side > h {
        return false;
    }
    let stride = unsafe { CGBitmapContextGetBytesPerRow(canvas) };
    let data = unsafe { from_raw_parts(CGBitmapContextGetData(canvas), stride * h) };
    let expected = unsafe { CStr::from_ptr(text) }.to_bytes();
    let mut image = PreparedImage::prepare_from_greyscale(side, side, |dx, dy| {
        data[(y + dy) * stride + (x + dx) * 4]
    });
    image.detect_grids().iter().any(|grid| {
        grid.decode().is_ok_and(|(_, value)| value.as_bytes() == expected)
    })
}
