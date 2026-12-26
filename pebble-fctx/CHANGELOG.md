# Changelog

## v2.1.0 (not released)
* `fctx_draw_string_path`: text along any line of points, open or closed: a box, a wave, a spiral.  Kerning, letter spacing, alignment and anchors as in `fctx_draw_string`, one line of text.  Linked only into apps that use it.
* `fpoint_round_corners`: rounds the corners of a shape made of points, for text along it or for `fctx_draw_path`.

## v2.0.1
* The repository is now [eduardochiaro/pblkit](https://github.com/eduardochiaro/pblkit) and the documentation is at https://pblkit.com/: links updated.  No change to the drawing code; the package name stays the same.

## v2.0.0
Released together with `@pblkit/pebble-fctx-compiler` 2.0.0.  Documentation: https://pblkit.com/ (also in `docs/`).  Upgrading: [Migrating from 1.x](../docs/pebble-fctx/migrating.md).

### Breaking
* **Font format v2.**  Fonts must be compiled with `@pblkit/pebble-fctx-compiler` 2, or upgraded with `fctx-compiler old.ffont`.  The loaders return `NULL` for a 1.x font and log `fctx: font format v1, recompile it with fctx-compiler 2`.  The new format has a magic number and version, 32 bit glyph offsets (no 64 KB limit) and a kerning table.  `FFont` gains `magic`, `version` and `kern_table_length`; `FGlyph.path_data_offset` is 32 bit.  `.fpath` files are unchanged.
* `FContext` gains `text_letter_spacing`, `flag_origin` and `aa_shift`.
* The `FCTX_AA_8X8` build flag is gone: call `fctx_enable_aa_8x8(true)` instead.
* Black and white: `GColorLightGray` and `GColorDarkGray` now fill with 75 % and 25 % white dither patterns (they were both 50 %).  Other colors are still 50 %.
* `\n` in text now starts a new line.

### Added
* Shapes: `fctx_draw_line` (butt, round or square caps), `fctx_draw_arc` (ring sectors, pie slices, full rings) and `fctx_draw_round_rect`.  They follow the transform, so a rotated, round-capped line is a clock hand.
* `fctx_draw_arc_line`: a line bent along a circle, with butt, round or square caps, for progress rings and gauges.  Round caps that meet on a nearly full ring join without a hole.
* `fctx_draw_string_arc`: text along a circle, facing out, in, or whichever way reads upright, with kerning, letter spacing, alignment, anchors and line breaks.
* `fctx_init_context_layer`: a context in a layer's own coordinates, with a flag buffer the size of the layer's frame.
* `ffont_string_width` and `ffont_fit_cap_height`: measure text, or find the size that fits a width, without a context and its buffer.
* `fctx_enable_aa_8x8`: 8x8 anti-aliasing, as in 1.6, for the contexts initialized after it, for twice the buffer and 15 to 45 % more drawing time.  Falls back to 4x4 when the heap is short.  On random polygons 0.2 % of edge pixels are more than a shade off, against 3 % with 4x4.
* `fpoint_polar`: the point at an angle and distance from a center.
* Text: multiple lines (`\n`), each aligned on its own, anchored by the first line, the last, or the middle of the block; `fctx_string_width` returns the widest line.  `fctx_set_text_letter_spacing`.
* Kerning: `fctx_draw_string` and `fctx_string_width` apply the font's kerning pairs.  `ffont_kerning`.
* Documentation site (`docs/`, GitHub Pages): getting started, concepts, recipes, API reference, compiler guide, migration.  The README is now a summary.
* Host tests (`npm test`): the library compiled on the computer against a stand-in for the Pebble SDK, every scene compared with golden images on color, round, 8x8 and black and white screens; the docs checked against the headers and the recipe code.
* The compiler lives in this repository, in `pebble-fctx-compiler/`.  It reads TTF/OTF/WOFF directly, merges overlapping contours (which the even-odd fill turned into holes, seen as gray specks at stroke joins), selects glyphs with `--chars`, and compiles any `<path id>` in an SVG with its transforms.  See its [changelog](../pebble-fctx-compiler/CHANGELOG.md).

### Changed
* Faster fills: `fctx_end_fill` skips empty flag words and fills runs of pixels at once instead of testing every pixel.  On the host benchmark (200x228 screen) a large circle takes 12 us instead of 94 us with anti-aliasing and 6 us instead of 82 us in black and white; a 48 px "12:34" takes 20 us instead of 31 us (AA) and 10 us instead of 21 us (BW).  Output is pixel-identical.  In the emulators a whole watchface redraws 19-42% faster than with 1.6.5: see the [benchmarks](../docs/pebble-fctx/memory.md#benchmarks).
* Anti-aliased plotting reads the flag buffer's address once per edge instead of once per sub-pixel.
* 64 bit divisions go through a small helper instead of the compiler's library routine: about 1.4 KB less code in an app, and less work per point and edge.
* Curves are flattened to within 3/16 pixel instead of 1/8: about a quarter fewer edges in small text, a shade's difference on about 0.1 % of pixels.
* The sine and cosine of the rotation are looked up once, not for every command of a path.
* Curved text, streamed fonts and `fctx_keep_buffer` are linked only into apps that use them.  Against 1.7, an app that draws only a path is 590 (color) to 870 bytes (black and white) smaller, and one that draws plain text is the same size on color and 310 smaller on black and white.
* A streamed font keeps the last few outlines in the buffer it already had, and no longer reads flash for glyphs without one (`ffont_glyph_outline` returns `NULL` for a space).

* No dependencies: UTF-8 decoding is now part of the library instead of the `pebble-utf8` package.  An app that uses `pebble-utf8` itself must list it in its own `package.json`.

### Fixed
* Characters above U+FFFF (emoji) are skipped.  They used to draw the glyph 65536 or more code points below, if the font had it: U+1F600 drew U+F600.
* Malformed UTF-8 no longer swallows the characters after it.
* A positive color bias painted the whole bounding box of the fill, not only the shape.  Positive values now thicken the shape.
* `fctx_draw_string`, `fctx_string_width` and `fctx_set_text_*` do nothing (width 0) for a `NULL` font instead of crashing.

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
