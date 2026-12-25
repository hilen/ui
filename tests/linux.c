#include "hilen_ui.h"
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void media(void) {
    HlWindow window = hl_window_open("Media", 320, 240, false);
    assert(window);
    hl_media_set("Track", "Artist", "Album", 100);
    hl_media_playback(true, 12);
    assert(hl_media_matches("Track", 100, 12, true));
    SDL_Event event;
    SDL_zero(event);
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.down = true;
    event.key.scancode = SDL_SCANCODE_MEDIA_NEXT_TRACK;
    assert(SDL_PushEvent(&event));
    hl_media_command(7, 42);
    assert(hl_media_next() == 5 && hl_media_take() == 0);
    assert(hl_media_next() == 7 && hl_media_take() == 42);
    hl_media_clear();
    assert(hl_media_empty() && hl_media_next() == 0);
    if (!strcmp(SDL_GetCurrentVideoDriver(), "dummy")) {
        assert(!hl_screen_acquire() && !hl_screen_acquire());
    } else {
        assert(hl_screen_acquire() && hl_screen_acquire());
        hl_screen_active(false);
        assert(!hl_screen_awake());
        hl_screen_active(true);
        hl_screen_release();
        assert(hl_screen_awake());
        hl_screen_release();
    }
    assert(!hl_screen_awake());
    hl_window_drop(window);
}

static void resize_input(void) {
    HlWindow window = hl_window_open("Resize", 320, 240, false);
    assert(window);
    hl_window_poll(window);
    if (strcmp(SDL_GetCurrentVideoDriver(), "dummy")) {
        hl_window_drop(window);
        return;
    }
    assert(!hl_ui_resize_preview(window, true));
    assert(hl_window_resize(window, 420, 300));
    hl_ui_wait_input(16);
    assert(hl_window_poll(window) == 2);
    int w, h;
    assert(hl_window_pixels(window, &w, &h) && w == 420 && h == 300);
    hl_window_drop(window);
}

static void scaled_text(float scale) {
    HlCanvas scaled = hl_canvas_new(240, 120, 240 / scale, 120 / scale);
    HlCanvas native = hl_canvas_new(240, 120, 240, 120);
    assert(scaled && native);
    hl_canvas_text(scaled, "Clutter", 16, 240 / scale, 120 / scale, false);
    hl_canvas_text(native, "Clutter", 16 * scale, 240, 120, false);
    int different = 0;
    for (int y = 0; y < 120; y++)
        for (int x = 0; x < 240; x++)
            different += hl_canvas_rgb(scaled, x, y) != hl_canvas_rgb(native, x, y);
    fprintf(stderr, "%gx text: %d pixels differ from native size\n", scale, different);
    assert(different == 0);
    hl_canvas_drop(native);
    hl_canvas_drop(scaled);
}

static void drawing(void) {
    scaled_text(2);
    scaled_text(1.5);
    HlCanvas label = hl_canvas_new(200, 80, 100, 40);
    assert(label);
    hl_canvas_fill(label, 100, 40, 1, 1, 1, 1, false);
    hl_canvas_text(label, "0", 20, 100, 40, false);
    assert(hl_color_difference(hl_canvas_rgb(label, 98, 54), 0x17142e) <= 45);
    hl_canvas_drop(label);
    HlCanvas canvas = hl_canvas_new(96, 64, 96, 64);
    assert(canvas);
    hl_canvas_fill(canvas, 96, 64, 1, 1, 1, 1, false);
    hl_canvas_text(canvas, "Hilen", 20, 96, 64, false);
    int changed = 0;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 96; x++) changed += hl_canvas_rgb(canvas, x, y) != 0xffffff;
    assert(changed > 30);
    hl_path_circle(canvas, 48, 32, 24);
    HlPathRamp ramp = hl_ramp_new(2);
    assert(ramp);
    hl_ramp_stop(ramp, 0, 1, 0, 0, 1);
    hl_ramp_stop(ramp, 1, 0, 0, 1, 1);
    hl_ramp_draw(canvas, ramp, 0, 24, 32, 72, 32, 0, 0, 0, 0, false);
    assert((hl_canvas_rgb(canvas, 30, 32) >> 16) > 200);
    assert((hl_canvas_rgb(canvas, 66, 32) & 255) > 200);
    const uint8_t clear[4] = {0};
    HlImage icon = hl_image_raw(clear, 4, 1, 1);
    const char *svg = "<svg xmlns='http://www.w3.org/2000/svg' width='8' height='8'><rect width='8' height='8' fill='lime'/></svg>";
    assert(icon && hl_image_set_svg(icon, (const uint8_t *)svg, strlen(svg)));
    int64_t frame = hl_render_frame(true);
    hl_canvas_image(canvas, icon, 16, 16, false, false, false, -1);
    assert(hl_image_cached(icon, 16, 16) && hl_image_drawn_at(icon) == frame);
    assert(hl_canvas_rgb(canvas, 8, 8) == 0x00ff00);
    hl_image_drop(icon);
    hl_canvas_drop(canvas);
    HlSurfaceScene scene = hl_surface_scene(64, 64, 4, 5, 6, 3, false);
    assert(scene);
    hl_surface_vertex(scene, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0);
    hl_surface_vertex(scene, 1, 0, 0, 1, 0, 1, 0, 0, 1, 0);
    hl_surface_vertex(scene, 2, 1, 0, 0, 0, 1, 0, 0, 0, 1);
    hl_surface_triangle(scene, 0, 1, 2);
    HlImage plot = hl_surface_finish(scene, false);
    assert(plot && hl_image_dimension(plot, false) == 64);
    hl_image_drop(plot);
}

int main(void) {
    resize_input();
    media();
    drawing();
    puts("media keys, display sleep handling, text, gradients, icons and surface passed");
}
