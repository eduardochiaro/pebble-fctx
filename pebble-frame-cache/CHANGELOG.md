# Changelog

## v1.0.0
First release: `frame_cache_create`, `frame_cache_draw` and `frame_cache_destroy`.  From the Ultra watchface, plus a plain copy when the picture would not compress.

* The README example and the documentation's recipes now use the copy only when the window is at rest (`at_rest`).  Without this check, an animated `window_stack_push` or pop takes a copy of the shifted screen, which stays wrong on every later tick, or puts a good copy back at once, so the dial jumps in instead of sliding.  **If you copied the earlier example into an app with more than one window, add the check.**  No change to the library code.
