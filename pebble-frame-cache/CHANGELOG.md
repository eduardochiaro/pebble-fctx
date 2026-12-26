# Changelog

## v1.0.0
First release: `frame_cache_create`, `frame_cache_draw` and `frame_cache_destroy`.  From the Ultra watchface, plus a plain copy when the picture would not compress.

The examples in the README and the documentation use the copy only when the window is at rest (`at_rest`).  While an animated `window_stack_push` or pop slides the window, a new copy would hold the shifted screen, and an old one would make the dial jump in.  Keep the check in apps with more than one window.
