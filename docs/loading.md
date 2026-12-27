# Loading data in a view

Call `load(net.friends, show_friends)` from a view method on the main thread.
This also works as `self.load(net.friends, show_friends)`.
Pass the async call before awaiting it. `load` starts it on the worker pool
and returns a `DispatchToken`. The window wakes when the result is ready
and calls `show_friends` on the main thread. The view requests no frames
while it waits.

The method takes one argument with the result type of the async call. For
example, if `net.friends` returns `Result<Friends>`, `show_friends` receives
that result and handles success or failure.

Call `cancel` on the token to skip delivery, even if the result is already
queued. Work may continue after cancellation. Delivery is also skipped
when the view is removed or destroyed. Each call has its own token.
