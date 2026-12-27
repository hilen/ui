# Dialog layout

Extend `ModalLayer` for a dialog with a centered card. Call
`present(width, height, dim, cancel)` to size the card, set the dimming
and choose whether a tap outside the dialog dismisses it.

Set `place` rules on the dialog's children as you would in any other
view. Insets and fractions use the card frame. For a stack, set
`geometry.stack` on the dialog. Its padding starts at the card edge.
The card keeps the size set by `present`.

The layer covers the full window for dimming and input. Child bounds
are in layer coordinates, so a child's left inset is its x position
minus the card's x position.

A view can implement the [`child_layout_box` hook](view-hooks.md) to return
`Some(rectangle)` in its own coordinates. Its children's `place` rules
and stack use that rectangle. The stack keeps the size of the parent
and measures its content from the rectangle's top edge.

Set `geometry.full_parent_bounds` on a child to use the full parent
bounds for its `place` rules and keep it out of the stack. The layout
pass resolves these children before calling `child_layout_box`, so
the method can return one of their frames. `ModalLayer` sets this
option on its card and returns the card's frame.

Use `on_cancel` to receive a cancellation of the layer. Use
`FilePicker.on_result` to receive the chosen path.

A typed `ModalView` layer declares `modal_reply: ModalReply<Output>`.
Pass the callback to `show_modally_with_input`. When the layer closes,
the callback receives the output supplied to `hide_modal`.
