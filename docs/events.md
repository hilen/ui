# View events

Register callbacks with the view's `on_...` methods. Use a method name or
a closure in braces. Register once in setup, or when you create a dynamic
view. A closure can follow the call when it is the last argument. Put an
earlier closure argument in braces inside the parentheses.

```hilen
setup {
    table.on_move(move_list)
    role.on_change { value in show_role(value) }
}
```

Callbacks receive the event value on the UI thread. A view can have several
callbacks for one event. They run in registration order. A method reference
or a closure that uses its view's fields keeps that view weakly. After the
view is removed and released, its callback is skipped.

The window delivers events such as a row move or a choice after input
handling releases the view. Some events, such as a text field's
`on_change`, run during the operation that emits them. Use
[view loading](loading.md) or a main-thread sender to deliver an async
task's result to the UI.

Use `TextField.on_edit` for persistence and other effects of a user edit.
It delivers committed changes after input handling releases the field.
Use `on_change` to observe all updates, including calls to `set_text`
and `replace_range`.

## Callbacks on child fields

Connect each child in the parent's `setup`. The callback can have any name.
The compiler checks its parameter types against the registration method.

```hilen
setup {
    volume.on_change(update_volume)
    title.on_touch_begin { touch in start_drag(touch.position) }
}
```

| Old method ending | Registration on the child | Callback arguments |
| --- | --- | --- |
| `_changed` | `child.on_change(callback)` | The control's value |
| `_pressed` | `child.on_touch_begin(callback)` | `TouchPoint` |
| `_moved` | `child.on_touch_move(callback)` | `TouchPoint` |
| `_released` | `child.on_touch_end(callback)` | `TouchPoint` |
| `_drag_began` | `child.on_drag_begin(callback)` | None |
| `_drag_ended` | `child.on_drag_end(callback)` | None |
| `_single` | `child.on_single_tap(callback)` | `TouchPoint` |
| `_double` | `child.on_double_tap(callback)` | `TouchPoint` |
| `_secondary` | `child.on_secondary(callback)` | `TouchPoint` |
| `_hovered` | `child.on_hover(callback)` | `Bool` |
| `_within` | `child.on_hover_within(callback)` | `Bool` |
| `_item_pressed` | `item.on_touch_begin(callback)` on each array item | `TouchPoint` |
| `_finished` | `child.on_animation_finish(callback)` | None |
| `_bind_cell` | `table.on_bind_cell("cells", callback)` | `I64` slot, `I64` row index |

`TouchPoint.position` is local to the child. Use `on_touch_cancel` when
a press also needs cleanup on cancellation. Single and double tap callbacks
share the same tap wait. A second tap can resolve a pending single tap as a
double tap.

For array children, register on each item when it is created. This also
applies to an array's `_hovered` callback. Capture a stable item identifier
or a weak view reference if rows can move. Capture an index when the array
order stays fixed.

Use the control's existing callback when it already publishes a choice.
For example, use the dropdown's `on_change` for the chosen text, or
`TabRow.on_event` for a tab action. `on_animation_finish` runs when a
view's motion or animated image finishes. Use `UIAnimation.on_finish` for
an animation registered through `add_animation`.

### Custom table cells

Register one binder per cell kind. The kind is the name of the table's
cell array and the value of `TableRow.cell`. The binder runs after layout
assigns the slot and before drawing. Fill the view at that slot with the
data for the row index. Recycled slots can later receive other rows.
For direct drawing calls, pass the owning heap to `paint`, `draw_window`
or `redraw`. This lets the drawing code release the layout borrow before
it calls the binder.

```hilen
setup {
    list.on_bind_cell("cells") { slot, index in
        list.cells[slot].set_text(messages[index].clone())
    }
}
```

## Event names

| View | Previous event member | Callback method | Value |
| --- | --- | --- | --- |
| View | `touch.all` Event | `on_touch` | `TouchPoint` |
| View | `touch.began` Event | `on_touch_begin` | `TouchPoint` |
| View | `touch.moved` Event | `on_touch_move` | `TouchPoint` |
| View | `touch.ended` Event | `on_touch_end` | `TouchPoint` |
| View | `touch.cancelled` Event | `on_touch_cancel` | `TouchPoint` |
| View | `touch.up_inside` UIEvent | `on_up_inside` | `TouchPoint` |
| View | `touch.secondary` UIEvent | `on_secondary` | `TouchPoint` |
| View | `touch.single_tap` UIEvent | `on_single_tap` | `TouchPoint` |
| View | `touch.double_tap` UIEvent | `on_double_tap` | `TouchPoint` |
| View | `touch.pinch` UIEvent | `on_pinch` | `Pinch` |
| View | `touch.hovered` UIEvent | `on_hover` | `Bool` |
| View | `touch.hover_within` UIEvent | `on_hover_within` | `Bool` |
| View | Drag value starts or ends | `on_drag_begin`, `on_drag_end` | None |
| View | View motion or animated image completes | `on_animation_finish` | None |
| View | `lifecycle.size_changed` UIEvent | `on_size_change` | `gm.Size` |
| View | `lifecycle.theme_changed` UIEvent | `on_theme_change` | `Bool` |
| View | `lifecycle.detached` Event | `on_detach` | None |
| View | `on_tap` | `on_tap` | `gm.Point` |
| Stack page | `popped` Event, `returned` Event | `on_pop`, `on_return` | None |
| WindowState | `active_changed` UIEvent | `on_active_change` | `Bool` |
| TextField | `changed` Event, `on_change` | `on_change` | `Text` |
| TextField | User edit | `on_edit` | `Text` |
| TextField | `submitted` Event, `on_submit` | `on_submit` | `Text` |
| TextField | `editing_ended` Event | `on_end` | `Text` |
| TextField | `editing_began` Event | `on_editing_begin` | None |
| TextField | `key_taken` Event, `handlers` callback list | `on_key_take` | `Text` |
| TextField | `image_pasted` callback list | `on_image_paste` | `ClipboardImage` |
| TableView | `moved` Channel | `on_move` | `RowMove` |
| TableView | `cell_added` callback list, `cell_removed` callback list | `on_cell_add`, `on_cell_remove` | `I64` |
| TableView | `bottom_reached` callback list | `on_bottom_reach` | `F32` |
| TreeTable | `folded` Channel | `on_fold` | `TreeFold` |
| TreeTable | `selected` Channel | `on_select` | `I64` |
| ContextMenu | `selection` OnceEvent, `picked` Channel, `on_pick` | `on_pick` | `Text` |
| CalendarPanel | `picks` Channel | `on_pick` | `I64` |
| DropDown, DateField, TimeField, NumberField, ColorPicker, SortHeader | `changes` Channel | `on_change` | `Text` |
| SplitView, VSplitView | `resized` callback list | `on_resize` | `F32` |
| NavigationPage | `pop_actions` callback list, `return_actions` callback list | `on_page_pop`, `on_page_return` | `Text` |
| NavigationPage | `key_actions` callback list | `on_key` | `Text` |
| PageView | `will_turn` callback list, `made` callback list, `dropped` callback list | `on_will_turn`, `on_make`, `on_drop` | `I64` |
| PageView | `turned` callback list | `on_turn` | `PageTurn` |
| PageSource | `will_turn` callback list | `on_will_turn` | `Text` |
| PageSource | `page_made` callback list, `page_dropped` callback list | `on_page_make`, `on_page_drop` | `Text`, `WeakView` |
| VideoView | `changes` Channel | `on_change` | `VideoState` |
| VideoView | `finishes` Channel | `on_finish` | `Bool` |
| ImageViewer | `closed` Channel | `on_close` | `Bool` |
| DrawerShell | `opened` Channel | `on_open` | `Bool` |
| FileBrowser | `paths` Channel, `selections` Channel, `chosen` Channel, `menu_action` Channel, `opened` Channel | `on_path`, `on_select`, `on_choose`, `on_menu_action`, `on_open` | `Text` |
| FileBrowser | `cancelled` Channel | `on_cancel` | `Bool` |
| FilePicker | `result` Channel | `on_result` | `Text` |
| FileNamePrompt | `answers` Channel | `on_answer` | `Text` |
| TabRow | `events` Channel | `on_event` | `TabEvent` |
| TabShell | `changed` Channel | `on_change` | `I64` |
| RingChart | `taps` Channel, `changes` Channel | `on_ring_tap`, `on_change` | `Text` |
| MarkdownView | `copied` Channel, `link_tapped` Channel | `on_copy`, `on_link_tap` | `Text` |
| DiffPanel | `requests` Channel | `on_request` | `DiffRequest` |
| CodeEditor | `changes` callback list, `icon_events` callback list, `marked` callback list, `picked` callback list | `on_change`, `on_gutter_icon`, `on_mark`, `on_pick` | `I64` |
| CodeEditor | `scrolled` callback list | `on_scroll` | `F32` |
| CodeEditor | `endings` callback list | `on_end` | `Text` |
| CodeEditor | `presses` callback list | `on_press` | `CodePress` |
| CodeEditor | `rest_events` callback list | `on_rest` | `CodePos` |
| CodeEditor | Cursor or selection moves | `on_cursor_moved` | `CodePos` |
| LoginButton | `failures` callback list | `on_failure` | `Text` |
| LoginButton | `cancellations` callback list | `on_cancel` | `LoginProvider` |
| PointView | `actions` callback list | `on_change` | `gm.Point` |
| WindowButtons | `actions` callback list | `on_action` | `WindowAction` |
| ScreenKeyboard | `changed` callback list | `on_change` | `F32` |
| Switch | User toggle | `on_change` | `Bool` |
| CheckBox | User toggle | `on_change` | `Bool` |
| Slider, SplitHandle | User drag | `on_change` | `F32` |
| StickView | User drag or release | `on_change` | `gm.Point` |
| NumberView | User step | `on_change` | `F64` |
| RadioGroup, Chips, SegmentedControl | User choice | `on_change` | `I64` |
| ModalView layer | `modal_event` OnceEvent | `modal_reply.on_result` | Modal output |
| ModalLayer and FilePicker | Cancellation state | `on_cancel` | None |
| UIAnimation and animation completion | `on_finish` field or completion subscription | `on_finish` | None |
| View | `repeat_animation` | `on_animation_frame` | `F64` |
| MediaSession | `on_command` callback list | `on_command` | `MediaCommand` |

A menu can be opened and dismissed many times. Its `on_pick` callbacks
stay registered and receive each chosen item's action identifier.

`CodeEditor.show_panel_view` and `show_note_view` anchor a caller-owned view
at a code position. Put the view in the editor's containing view tree and
pass its weak reference. The panel follows the line while scrolling.
`hide_panel` and `hide_note` dismiss the views.

The dropdown panel sends picks to its owning dropdown. Register the
callback on the dropdown. Use the child text field's `on_end` to read
the raw edit in a number field, time field, or color picker. For the file
browser path field, use `path_field.on_submit` to read the submitted text.
