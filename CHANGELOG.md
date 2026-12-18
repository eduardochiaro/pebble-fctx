# Changelog

## v1.7.0
* Published as `@pblkit/pebble-fctx`, a maintained fork.  Headers are now included as `#include <@pblkit/pebble-fctx/fctx.h>` (and `ffont.h`, `fpath.h`).
* Anti-aliasing now samples 4x4 sub-pixels instead of 8x8, which halves its buffer (12 KB instead of 24 KB on basalt, 34 KB instead of 68 KB on gabbro) with output that is hard to tell apart on the 64 color display.  Edge pixels can differ by one shade from 1.6.  Building the library with `FCTX_AA_8X8` defined restores 8x8.
* `fctx_init_context` now returns `bool`. When there is not enough heap for the anti-aliasing buffer it falls back to a 1 bit buffer instead of crashing (`fctx->aa` tells which one you got). It returns false, and drawing becomes a no-op, only if no buffer can be allocated.
* AA on/off is now a property of each context: `fctx_enable_aa` applies to contexts initialized afterwards.
* Added `ffont_create_from_resource_streamed`: keeps only the font header and glyph tables in RAM and reads each outline from the resource as it is drawn.
* Added `fctx_init_context_rect`: a flag buffer covering only part of the screen, with drawing clipped to it.  Heap use is proportional to the rectangle (a 96x48 strip takes 2.3 KB instead of 12 KB on basalt).
* Added `fctx_keep_buffer`: keeps the flag buffer between frames instead of freeing and reallocating 12-34 KB each time, which can fragment the heap.
* Bezier curves are flattened in a loop (Wang's formula) instead of by recursion: constant stack use, at most about 420 bytes for text.  Apps have only 2 KB of stack on the 64 KB watches.
* `fctx_draw_path` uses the stack for up to 8 points instead of allocating.
* Added `FCTX_VERSION` for feature detection.
* Fixed: circles crossing the top screen edge left row 0 unfilled in AA mode.
* Fixed: circles never filled the bottom screen row in BW mode.
* Fixed: SVG `S`/`T` commands reflected a stale control point when the previous command was not a curve of the same kind.
* Fixed: a flag left in the last column could corrupt the next fill.
* Fixed: shapes more than about 2000 px from the origin overflowed in the transform and edge setup (now 64 bit).
* `fctx_plot_edge` now grows the fill extent, like `fctx_plot_circle`.
* Internal helpers are `static`; removed the `CHECK`/`checkObject` macro and the `fctx_*_func` function pointer types. `fctx_plot_edge`, `fctx_plot_circle`, `fctx_init_context` and `fctx_end_fill` are plain functions.

## v1.6.4
* Fixed clipping bug in BW mode on circular displays.

## v1.6.3
* Flint platform support.

## v1.6.2
* Added `fctx_string_width` function.
* Fixed bug in the string width calculation in `fctx_draw_string`.

## v1.6.1
* Emery platform support.

## v1.6
* Renamed `fctx_set_text_size` to `fctx_set_text_em_height` and added `fctx_set_text_cap_height`.
* Added `FTextAnchorCapMiddle` and `FTextAnchorCapTop` for aligning text relative to the font cap-height.
* Requires [pebble-fctx-compiler](https://github.com/jrmobley/pebble-fctx-compiler) v1.2 font resources (for the cap-height metadata).
* The previously undocumented `decode_utf8_byte` function has been moved into a new [pebble-utf8](https://www.npmjs.com/package/pebble-utf8) package.
* Improvements to this README.
