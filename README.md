# Hilen views

The [ui package](https://libs.hilen.dev) runs on Apple silicon Macs.
Version 0.2.0 uses window 0.3.0 and gpu 0.3.0.
Use a [Hilen compiler](https://github.com/hilen/hilen) that supports
generic methods in binary packages and named tests.

The [counter](examples/counter/main.hl) shows how to place views and handle a tap.
Child views run their setup before their parent. A layout pass resolves their
frames before drawing and hit testing.

The Mac renderer draws into a bitmap. Rustybuzz positions glyphs and
ab_glyph draws their outlines. Core Text handles simple system labels.
The graphics package presents the finished bitmap.

## Run the tests

To build from source, keep [window](https://github.com/hilen/window) beside this repo.
Run commands from the root of this repo so the script wrapping test can read its fonts.

- `make check` runs the library tests, preview controls, screenshot tests and ports.
- `hl test tests/ports --list` lists the ported tests without running them.
- `make visible-ports` builds `target/visible-ports`. Run that executable to watch
  the tests advance in one window. The title shows progress. Closing the window stops the run.
- `make human TEST=outline` pauses at each check and at the end. Release Ctrl to advance.
- `make shots TEST=outline` saves numbered frames under `target/shots`.
  A failed pixel check still allows later frames to be saved. The run reports failure.

The [ports](tests/ports) use the original pixel and touch data from
[test-engine](https://github.com/hilen/test-engine/tree/cb205eb9434b2ec683b630c1bff14574e046f725).
Use recording only for new tests. Keep the original checks when a port fails.
