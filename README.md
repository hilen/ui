# Hilen views

The binary package includes the default fonts. Clients use the font
functions from the package and do not need a copy of the source tree.
The exported helpers support page stores, events and generic views.

## Desktop compatibility

Escape goes to the active editor or popup before the surrounding
navigation stack. A field can take Escape with `take_keys`.
When a page closes, the previous page receives `on_return`.
Use `enable_touch_for_backdrop` for a modal background. It receives
presses left over after all the controls, including low priority rows.
When views overlap, a hovered view with high input priority keeps its cursor.
On macOS, view bindings get Command+W before the default window close action.
Build the native `window` package from source for this shortcut support.

Use the [Hilen compiler](https://github.com/hilen/hilen) with method references
and closures that capture a view weakly. The [view tests](tests/views)
include complete examples for [owned children](tests/views/ownership.hl),
[Placer](tests/views/placer.hl), [reusable cells](tests/views/data_table.hl),
[input](tests/views/input_compat.hl), [navigation](tests/views/navigation.hl),
[paging](tests/views/pager.hl) and [animation](tests/views/animation.hl).

Declare dynamic child types in the owning store and keep static children as
fields. Connect [view callbacks](docs/events.md) in setup. A recycled row keeps
its view identity, so check the current row key before applying a delayed update.
Retain the placer handle to change existing rules. Put a referenced sibling
first for same-pass layout. Use a window sender to deliver owned worker
results to the UI thread.
See [desktop interactions](tests/views/desktop.hl) and [dispatch](tests/dispatch).

Use [`View.load`](docs/loading.md) to start an async call and handle its result
in a view method on the main thread.

Use `center_y()` to center a view vertically. Pass an offset to move it
relative to the center.

On macOS, a bundle can register a URL scheme and receive links in an
`opened_link` view method. The UI holds a link until a view can handle it.
See the [link delivery test](tests/ui/links.hl).

Stored table rows keep their [custom cells](docs/events.md#custom-table-cells)
while they are dragged. Escape closes an open dropdown inside a dialog
before it closes the dialog. A label with a nonregular font weight uses
the bundled variable font when it has no custom font.

This checkout supports Apple silicon Macs, Linux arm64 and x86-64 and a subset of
view features in a [browser](https://github.com/hilen/hilen/blob/main/docs/browser.md).
The [graphics roadmap](https://github.com/hilen/hilen/blob/main/docs/roadmap/graphics.md)
lists the tested configurations and the remaining browser and device work.
Version 0.2.0 uses window 0.3.0 and gpu 0.3.0.
Use a [Hilen compiler](https://github.com/hilen/hilen) that supports
source folders under `src`, generic methods in binary packages, named tests
and return type inference for recursive visitors.

The [base view](src/view/view.hl) lives in [src/view](src/view) with setup,
layout and child management. [src/views](src/views) groups widgets by purpose.
For example, [buttons](src/views/basic/button.hl) and [labels](src/views/basic/label.hl)
are basic views. The [code editor](src/views/complex/code_editor) has its own folder.
Set `Button.icon_size` to give the icon a fixed size and `Button.icon_gap`
to set the space between the icon and the caption.
Use `set_semantic_color_runs` to replace the editor's semantic colors for the
current document. Syntax colors remain available for text outside those runs.

Use [Avatar](src/views/basic/avatar.hl) to show a profile picture or fall
back to an initial. Use [NotificationHost](src/views/basic/notification.hl)
to stack temporary messages. The caller supplies the text, accent color,
and how many seconds each notification stays visible.

Use `Alert.show` for a message and `Alert.ask` for a confirmation. The
window displays alerts in order. `AlertOptions.dim_background` controls
whether the content behind the alert is dimmed.
Use [ModalLayer](docs/dialogs.md) to lay out a custom dialog inside a card.

Every view inherits heap storage from `View in Heap`. A child field owns
its own view. Use `self.weak` for a weak reference to the current view.
The [counter](examples/counter/main.hl) links the button to a method with
`increment.on_tap(increment_count)` in setup. The method can have any name.
The callback holds a weak reference to the parent.
Child views run their setup before their parent. See the [view hook signatures](docs/view-hooks.md) for styling, layout, frame updates, and input.
Layout, drawing, selection and accessibility share [child traversal](src/view/view_subviews.hl).

Use `place` and `bounds` for layout, `geometry` for stacks and depth,
`appearance` for drawing and `interaction` for input. A window owns its
[clock, clipboard and input state](src/window/window_state.hl).
Use `input_enabled` to disable input while keeping a view visible.
`WindowState` holds focus, visibility and orientation. Register
`on_active_change` to receive changes to `window.active`.
Implement `window_opened` on the root to run once when the native window
and input handlers are ready. Headless view tests skip this hook.
For an app that changes root views, inherit `App` and call `run_app`.
Override `started` to choose the first root with `set_root<T>()`.
Call `set_root` again to replace that view in the same window. Override
`update`, `opened_link`, and `stopped` for app lifecycle work.
The desktop run loop requests its GPU surface on the calling thread and
keeps it alive for the life of the window. On macOS it also keeps the
shared GPU draw list for reuse across frames.
The [base view](src/view/view.hl) has methods to set the window clear color,
read the frame time and use the clipboard.
On iOS the clear color also covers the safe area around the content.
A full-width tab bar at the bottom of the safe area extends its background
to the screen edge while the tabs stay inside the safe area.
The iOS keyboard moves the view enough to show the full single-line text field.
Multiline editing keeps the cursor visible.
A multiline placeholder stays at the top of an empty field and does not scroll.
Use `open_sign_in_page` for browser sign-in. On iOS it presents Apple's
authentication session over the app with the system sign-in confirmation.
The app stays available for the loopback callback.
Use `sign_in_page_dismissed` to detect cancellation and
`close_sign_in_page` when sign-in finishes.
In a test, use `scene.host.clock` to control time and `scene.replace_root`
to keep the window state when changing the root view.

For horizontal reordering, set `DragSession.horizontal_threshold` to the
distance in points that starts a drag. The owner draws the moving item
and can implement `drag_position_changed` to follow the pointer.
Vertical movement and a long press leave this drag inactive.
Set `finger_scroll` to keep finger movement available for scrolling.

On a table with `set_text_selectable(true)`, the mouse selects text
across rows. Set `drag_enabled` to let a finger scroll the same table.
The wheel still scrolls while mouse selection is enabled.

Native copy and paste shortcuts use [clipboard](https://github.com/hilen/clipboard).
Text fields paste text first. If the clipboard has an image instead,
a nonsecure field with an `on_image_paste` callback receives the picture.
See the [native paste example](tests/clipboard/main.hl). Injected test
keys use the window's in-memory clipboard.

Wheel input uses 60 points per detected notch. On Wayland a fractional
delta starts a continuous gesture. Whole deltas within 150 ms of the
previous gesture event keep the same scale. Zoom also reaches views
inside arrays. Surface plots combine camera changes into one render per
frame. They restore full detail on release or after 100 ms without movement.

Use `ScrollView.set_horizontal_focus` to reveal a region in content coordinates.
The scroll view reveals it again when the viewport width changes. Manual scrolling
can move away from the region between those updates.

For long tables with variable heights, call `ui.reflow_visible(table)`
after setting the width. Implement `measure_visible(index)` on the table.
Update the row and return whether its height changed. Offscreen rows keep
their estimated heights. Set `keeps_end` to follow the last row.

To share one font across labels and Markdown, keep a `Heap<ui.FontData>`
on the owner and set each style's `shared_font` to its weak reference.
The owner must outlive the views. A style's own font takes priority.
See the [layout and font tests](tests/views/reflow.hl).
`MarkdownStyle.code_inset` sets the text inset inside fenced code blocks.

macOS windows submit the view draw list to the GPU. The
[text package](src/text) positions glyphs and caches their masks. The
GPU atlas holds masks and images for reuse. Offscreen bitmap canvases
are available for image output and pixel tests.
The macOS painter uses the window's smooth edges setting to choose its
sample count.

Backdrop blur, grouped opacity, path gradients, and custom rectangle
batches require a bitmap canvas.

The Linux renderer uses Cairo for the canvas and the shared text and image packages. It rasterizes text at the canvas pixel
scale and aligns the mask with the pixel grid. The [Linux drawing test](tests/linux.c)
compares text at 1.5 and 2 times scale against native-size rendering.
Linux rectangle batches support one sample.
On scaled Wayland displays with a viewport, rapid size changes use one
pixel per logical unit during the drag. The window returns to the display
resolution after 80 ms without another resize.
The Linux media service handles SDL media keys and keeps playback state
inside the app. A camera frame supplied by the app does not open a device.

## Inspect a running window

Set `HILEN_INSPECT_DIR` to an empty private directory for one app instance.
Use the [resize tool](tools/resize) with that directory, a width and a height
in logical units. Use `--steps`, `--dx` and `--dy` to repeat the resize with
an increment on each axis. The tool waits for each frame before asking for
the next size.

Each reply reports the logical size, buffer size, painting time and
presentation call time. The root can implement `inspect_content` to include
a short description of the current view. Test a real corner drag separately
to include the compositor and pointer events.

## Browser views

Use the matching compiler and a binary package built from this checkout.
The [browser tests](https://github.com/hilen/hilen/tree/main/tests/web)
use a local registry. A version number alone does not establish that the
public registry has these changes.

- Use `watch_input` and `Events.pump` to deliver pointer, keyboard, text,
  clipboard and file drop events. Only committed composition text reaches
  the field. Copy and cut use the selection. A refused write leaves it intact.
- Call `Events.choose_file` during a user action. The returned path and
  paths delivered to `file_dropped` are read-only and expire on window close.
  `Events.write_clipboard` accepts text or a PNG image. Check both results.
- `open_video` reads a selected MP4 with browser-supported codecs and a
  sample time table. Playback uses the default audio track.
- `open_camera` requests video only. Keep the returned `CameraStream` alive,
  pass its `camera` to `CameraView.set_camera` and call `next_frame` on the
  stream to refresh the image. Dropping the stream stops capture.
- `keep_awake` requests a screen wake lock. Keep the returned guard alive
  while you need the lock. Call `release()` to end that request explicitly.
  Other requests stay active.
  `screen_awake` reports whether the browser currently holds the lock.
  A hidden page can lose its lock. An active page requests it again on return.

The file picker, `Events.write_clipboard` and camera capture are browser
services. Native keyboard shortcuts use the desktop clipboard library.
The in-app clipboard and supplied camera frames work independently.

## Geometry and colors

The source package uses `gm` for geometry and colors. Projects that name
these types need a direct dependency on `gm`. A view's `bounds` is a
`gm.Rect` with a `gm.Point` origin and a `gm.Size` size. Read `bounds.x`,
`bounds.y`, `bounds.width` and `bounds.height`. Write through `bounds.origin`
and `bounds.size`. Use `gm.rect` to set all four values at once.

Layout and drawing use `F32`. Times and durations use `F64`.
Layout uses logical points from the top left. The renderer maps them to
the surface size in pixels.
Use `gm.hex_rgb(0xf2f2f6)` for a fixed RGB color and
`gm.hex("#f2f2f6")?` to parse a color from text.
`ui.theme_hex(0xf2f2f6, 0x111113)` takes the light color first and
the dark color second. It returns an opaque `ThemeColor` directly.
Each argument uses the low 24 bits, like `gm.hex_rgb`. For transparency,
build a `ThemeColor` with the alpha of each color set through `with_alpha`.
Use `ui.theme_pair` when the two colors come from text.

```hilen
Palette {
    background: ui.ThemeColor
    text: ui.ThemeColor
}

const PALETTE = Palette {
    background: ui.theme_hex(0xf2f2f6, 0x111113)
    text: ui.theme_hex(0x1c1c1e, 0xf2f2f5)
}
```

## Run the tests

The macOS trackpad input retains the gesture phases and keeps the glide
on the view where the gesture began. Scroll views, tables, and code
editors store edge stretch on the view, separate from its content offset. The
`tests/catalyst-scroll` fixture builds a Mac Catalyst app with a native
`UIScrollView`. Pass `--replay` to its bundle to log a scroll trace.

For a source build, keep [window](https://github.com/hilen/window),
[gpu](https://github.com/hilen/gpu), geometry, clipboard,
[images](https://github.com/hilen/images), [markdown](https://github.com/hilen/markdown),
[syntax](https://github.com/hilen/syntax), [typeset](https://github.com/hilen/typeset)
and [video](https://github.com/hilen/video) beside this repo in `dev/libs`.
Keep the [Hilen compiler](https://github.com/hilen/hilen) at `../../hilen`.
Keep [crypto](https://github.com/hilen/crypto) and [regex](https://github.com/hilen/regex) alongside the other libraries. Run `make crypto` and `make regex` in their respective folders before a clean source build.

On Linux, build the window package first, then the GPU package
and finally this package with `make package` in each folder. The Linux build
uses Clang for vector math, pkg-config and the development files for Cairo,
Fontconfig, FreeType, HarfBuzz, ICU and FFmpeg. A compiled app needs the Cairo
runtime and a graphics driver. The Hilen graphics toolchain supplies the
three native archives.

Build the Linux native test with `make target/test-linux`. Run
`target/test-linux` on an X11 display with screen saver support. Repeat with
`SDL_VIDEO_DRIVER=dummy` to check the unsupported display sleep request.
This test also covers media keys, text pixels, a gradient, SVG replacement
and a surface plot.

On Linux, the system emoji test needs `fc-match` and a color emoji font
visible to Fontconfig. It compares automatic font selection with the same
font loaded by path. On macOS it checks the Apple Color Emoji reference.
On a builder without a sound device, set `SDL_AUDIO_DRIVER=dummy` for the
playback tests. On a headless builder, set `SDL_VIDEO_DRIVER=dummy` for
the hidden-window tests in `make check`.

Image downloads and video streams need [curl](https://curl.se/) on `PATH`.
The video tests need `ffmpeg` and `ffprobe` from [FFmpeg](https://ffmpeg.org/).
Run commands from the root of this repo so the script wrapping test can read its fonts.

- `make fmt` runs `hl fmt` to format the project's `.hl` files in place.
- `make check` runs `make fmt` before the library tests, preview controls, screenshot tests and UI tests.
- `make ui-tests` runs the UI tests.
- `hl test tests/ui --list` lists the UI tests without running them.
- `UI_TEST_NETWORK=1 hl test tests/ui --test-name rest_request` sends the
  network request during a headless run.
- `make visible-ui-tests` builds the preview runner. Run `target/visible-ui-tests --human`
  to advance with Control or `target/visible-ui-tests` to advance automatically.
  The title shows progress. Closing the window stops the run.
- `make human TEST=outline` pauses at each check and at the end. Release Ctrl to advance.
- `make shots TEST=outline` saves numbered frames under `target/shots`.
  A failed pixel check still allows later frames to be saved. The run reports failure.

The preview draws the test canvas at the top left. Each canvas pixel occupies
one screen pixel. At a color check, the outline marks the sampled pixel and
the swatch shows its expected color. Set `UI_TEST_HUMAN_CLEAN=1` to hide the
markers. The checks read the same frame without the overlay.

After `make package`, run `hl run tests/memory` on macOS to measure the
memory used by 1,000 empty views.

The [UI tests](tests/ui) use pixel and touch fixtures from
[test-engine](https://github.com/hilen/test-engine/tree/19ce8f930c4a0ae1039a97890312c66bb6d8eac4).
The suite includes 532 matching tests and a date field test. Seven browser
tests and two iOS keyboard tests need other targets. Headless runs do not
check native window layers.

Use recording only for new tests. Keep the original checks when a UI test fails.
