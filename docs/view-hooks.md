# View hooks

A type derived from `ui.View` can implement any of the methods below. Use
the listed parameter types in order and the listed result type. Parameter
names may differ. The compiler checks the signature. A descendant inherits
an implementation supplied by an intermediate parent. A method with
a different name is a regular method.

An omitted hook does nothing and gives the default for its result. For
example, `Bool` gives `false`, a type ending in `?` gives `None`, and
`Result` gives `Ok`. The package calls the hook on the concrete view.
The same defaults apply when the package calls a hook on a plain `View`.

## Setup, layout and frames

| Hook | Parameters | Result |
| --- | --- | --- |
| `setup` | None | `Void` |
| `apply_styles` | `styles: ui.Styles` | `Result` |
| `arrange` | None | `Void` |
| `child_layout_box` | None | `gm.Rect?` |
| `paint_cell_text` | None | `Void` |
| `after_layout` | None | `Void` |
| `size_changed` | None | `Void` |
| `wants_frames` | None | `Bool` |
| `loop_pose` | `phase: F32` | `Void` |
| `animation_finished` | None | `Void` |
| `update` | None | `Void` |
| `theme_changed` | None | `Void` |
| `window_opened` | None | `Void` |
| `window_active_changed` | `active: Bool` | `Void` |
| `cell_added` | None | `Void` |
| `cell_removed` | None | `Void` |

Children run setup before their parent. Each view runs `apply_styles` after
its own setup. Register [callbacks on child fields](events.md#callbacks-on-child-fields)
in setup. Layout resolves children marked
`geometry.full_parent_bounds` before calling `child_layout_box`. Return
`Some(box)` to lay out the remaining children in that box. Layout calls
`arrange`, then resolves the stack and calls `after_layout`. A changed size
calls `size_changed` after layout. A visible view can return `true` from
`wants_frames` while it needs frame updates. `window_opened` runs when the
native window and its input handlers are ready.

## Input and navigation

| Hook | Parameters | Result |
| --- | --- | --- |
| `selection_changed` | `active: Bool` | `Void` |
| `capture_changed` | `active: Bool` | `Void` |
| `touch_began` | `button: ui.MouseButton` | `Void` |
| `can_scroll` | None | `Bool` |
| `wheel_by` | `dx: F32, dy: F32` | `Bool` |
| `scroll_gesture` | `action: ui.PointerAction, point: gm.Point` | `Bool` |
| `press_at` | `action: ui.PointerAction, point: gm.Point` | `Void` |
| `focus_input` | `key: Text, reverse: Bool` | `Bool` |
| `clipboard_key` | `key: Text, clipboard: ui.TextClipboard` | `Bool` |
| `edit_key` | `key: Text, held: ui.Modifiers` | `Bool` |
| `stack_input_layer` | None | `Text?` |
| `key_action` | `action: Text` | `Bool?` |
| `key_input` | `key: Text` | `Bool` |
| `file_hovered` | `path: Text` | `Bool` |
| `file_hover_ended` | None | `Bool` |
| `file_dropped` | `path: Text` | `Bool` |
| `opened_link` | `link: ui.OpenedLink` | `Bool` |
| `link_clicked` | `link: Text` | `Bool` |
| `outside_tap` | None | `Bool` |
| `swipe_area` | None | `gm.Rect?` |
| `swiped` | `event: ui.SwipeEvent` | `Void` |
| `move_anchor` | `before: gm.Point, after: gm.Point, factor: F32` | `Bool` |
| `zoom_gesture` | `point: gm.Point, amount: F32, pinch: Bool` | `Bool` |
| `navigate` | `key: Text` | `Bool` |
| `can_navigate_back` | None | `Bool` |
| `drag_value` | `point: gm.Point` | `ui.DragValue?` |
| `drag_value_ended` | None | `ui.DragValue?` |
| `drag_source` | `point: gm.Point` | `ui.DragItem?` |
| `drag_scroll` | None | `Bool` |
| `drag_position_changed` | `point: gm.Point` | `Void` |
| `captures_table_row` | None | `Bool` |
| `capture_row` | `point: gm.Point, taps: ui.PointerTaps` | `Bool` |
| `pick_at` | `point: gm.Point` | `Bool?` |
| `toggle_on_press` | None | `Bool?` |
| `toggle_on_tap` | None | `ui.TapValue?` |

A `Bool` input handler returns `true` when it handles the event. Return
`Some(previous_result)` from `key_action` or `pick_at`. An omitted hook
gives `None`, while `Some(false)` preserves the old false result.
A press toggle returns `Some(new_state)`. A tap toggle returns
`Some(TapValue.State(new_state))` for a `Bool` or
`Some(TapValue.Number(value))` for an `F64`. Use `Some(layer)` from
`stack_input_layer` to select the layer. An empty layer returned inside
`Some` is an explicit choice.

A view that uses `swiped` returns its swipe rectangle inside `Some`.
A view using `zoom_gesture` sets `interaction.zoom_enabled` during setup.
A view that handles a drag value sets `interaction.drag_value_enabled`
during setup and returns `Some(DragValue.Number(value))` for an `F32`
or `Some(DragValue.Point(point))` for a `gm.Point`. Its `drag_value_ended`
clears the drag state and returns `Some` when it handles the release.
To publish changes from a custom control, expose an `on_change` method
and send the typed value from the hook that changes it.
When `clipboard.system` is set, a `clipboard_key` implementation can call
`ui.system_paste` to read the native clipboard before handling paste.

## Modal views, drawing and inspection

| Hook | Parameters | Result |
| --- | --- | --- |
| `modal_closed` | None | `Bool?` |
| `dismiss` | None | `Void` |
| `modal_blur` | None | `F32` |
| `modal_scrim_color` | None | `gm.Color` |
| `content_point` | `point: gm.Point` | `gm.Point?` |
| `screen_point` | `point: gm.Point` | `gm.Point?` |
| `transform_canvas` | `canvas: ui.Canvas` | `Bool` |
| `vertical_bar` | None | `Text` |
| `has_back_button` | None | `Bool` |
| `draw_back_button` | `canvas: ui.Canvas` | `Void` |
| `draw_scroll_bars` | `canvas: ui.Canvas` | `Void` |
| `inspect_content` | None | `Text` |

A modal view returns its closed state inside `Some`. Coordinate conversion
hooks return `Some(converted_point)`. Their default keeps the original
point. `transform_canvas` returns `true` when the canvas needs a matching
restore. `has_back_button` selects drawing that defers the back button to
`draw_back_button`.

## Updating an app

Check existing methods against the signatures above. A `Void` hook that
ends with a call returning a value can discard it with a trailing `;`.
For input handlers that previously took the event by being present, return
`true` when they handle it. Wrap an existing value in `Some` for option
results. Rename an unrelated method that uses a reserved hook name and
update its callers.
