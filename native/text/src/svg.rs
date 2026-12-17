use std::{ptr::null_mut, slice::{from_raw_parts, from_raw_parts_mut}};

use resvg::{
    render,
    tiny_skia::{PixmapMut, Transform},
    usvg::{Options, Resolvers, Tree},
};

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_svg_parse(bytes: *const u8, count: usize, width: *mut u32, height: *mut u32) -> *mut Tree {
    let source = unsafe { from_raw_parts(bytes, count) };
    let Ok(tree) = Tree::from_data(source, &Options::default(), &Resolvers::default()) else {
        return null_mut();
    };
    let size = tree.size().to_int_size();
    unsafe {
        width.write(size.width());
        height.write(size.height());
    }
    Box::into_raw(Box::new(tree))
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_svg_render(tree: *const Tree, pixels: *mut u8, len: usize, w: u32, h: u32) -> bool {
    let tree = unsafe { &*tree };
    let bytes = unsafe { from_raw_parts_mut(pixels, len) };
    let Some(mut target) = PixmapMut::from_bytes(bytes, w, h) else {
        return false;
    };
    let size = tree.size();
    let scale = Transform::from_scale(w as f32 / size.width(), h as f32 / size.height());
    render(tree, scale, &mut target);
    true
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_svg_drop(tree: *mut Tree) {
    drop(unsafe { Box::from_raw(tree) });
}
