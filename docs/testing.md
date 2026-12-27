# Tapping a view in a test

Use `scene.tap(scene.root.save.weak_view)?` to send a touch begin
and end at the center of the named view. The weak view reference lets the
scene update layout before it sends the events. The same call works for a
button inside a table cell, a zoomed canvas or an open dialog.

A hidden view, a view inside a hidden parent, or a center outside
the test window returns an error. The touch follows the normal
input rules, including clipping and modal input.

Register a [view callback](events.md) before sending input. Assert the
value recorded by the callback after the input completes.

Use `_ = scene.checkpoint(-1, -1)?` when a test only needs to show or
save the frame. The checkpoint still runs and its canvas is released
before the next statement. Keep the canvas when the test reads pixels
from that frame.
