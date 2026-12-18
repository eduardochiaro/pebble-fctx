# pebble-fctx

Maintained fork of [jrmobley/pebble-fctx](https://github.com/jrmobley/pebble-fctx), published as `@pblkit/pebble-fctx`.

This is a graphics library for the Pebble smart watch.

Provides sub-pixel accurate, anti-aliased rendering of filled shapes.  Supports circles, line segments and bezier segments, SVG paths, and SVG fonts.

### Installation

    pebble package install @pblkit/pebble-fctx

Headers live under the scoped name:

    #include <@pblkit/pebble-fctx/fctx.h>
    #include <@pblkit/pebble-fctx/ffont.h>
    #include <@pblkit/pebble-fctx/fpath.h>

Moving from the original `pebble-fctx` package: replace the dependency in `package.json` and change the `#include <pebble-fctx/...>` lines as above; the API is the same.

### Release notes

See [CHANGELOG.md](CHANGELOG.md).

### Notes and caveats

The library uses an even-odd fill rule.

Only filled shapes are supported.  So, to create a line, you would need to draw a thin box.  And to draw a ring, you would plot a pair of concentric circles.
[TODO: include some code snippet examples of typical drawing operations.]

Clipping is supported for AA and BW rendering.

### Memory

The flag buffer is the main cost: 4 bits per pixel when anti-aliasing (4x4 sub-pixels), one bit per pixel otherwise, allocated by `fctx_init_context` and freed by `fctx_deinit_context`.  Measured in the emulator (bytes):

| | basalt | chalk | diorite / flint | emery | gabbro |
|---|---|---|---|---|---|
| AA, whole screen | 12,136 | 16,600 | n/a | 22,840 | 34,360 |
| AA with `FCTX_AA_8X8` | 24,232 | 25,984 | n/a | 45,640 | 67,640 |
| 1 bit, whole screen | 3,400 | 4,360 | 3,400 | 6,424 | 9,400 |
| Heap free in an empty app | ~56K | ~56K | ~57K | ~121K | ~121K |

To use less:
* Draw into a rectangle with `fctx_init_context_rect` when the drawing covers part of the screen.
* Load fonts with `ffont_create_from_resource_streamed` (about 1 KB for a 60 glyph font that takes 21 KB in full).
* Draw several shapes of one color in one fill, and all fills of a frame in one context.
* If other allocations come and go between frames, `fctx_keep_buffer(true)` avoids reallocating the buffer each frame.

If the anti-aliasing buffer does not fit, the context falls back to 1 bit (`fctx->aa` is false) rather than failing.

Stack: apps have 2 KB of stack on aplite, basalt, chalk, diorite and flint, and 4 KB on emery and gabbro.  fctx uses at most about 420 bytes of it (text drawing); keep your own update procedure's locals small.

Building the library with `FCTX_AA_8X8` defined samples 8x8 sub-pixels as fctx 1.6 did, for twice the buffer.  The npm package is built with the default 4x4.

### Coordinates

    typedef int32_t fixed_t;

    typedef struct FPoint {
        fixed_t x;
        fixed_t y;
    } FPoint;

    #define FIXED_POINT_SCALE 16
    #define INT_TO_FIXED(a) ((a) * FIXED_POINT_SCALE)
    #define FIXED_TO_INT(a) ((a) / FIXED_POINT_SCALE)
    #define FIXED_MULTIPLY(a, b) (((a) * (b)) / FIXED_POINT_SCALE)

    #define FPoint(x, y) ((FPoint){(x), (y)})
    #define FPointI(x, y) ((FPoint){INT_TO_FIXED(x), INT_TO_FIXED(y)})

The library works with fixed point coordinates with a scale factor of 16.  This means that `FPoint`s can address sub-pixels of 1/16th of a screen pixel.  The above declarations are just a subset of the available types, macros and functions.  Please see [`fctx.h`](include/fctx.h) for more.

### Mode selection (color platforms only)
    void fctx_enable_aa(bool enable);
    bool fctx_is_aa_enabled();

By default, color platforms will use the anti-aliased (AA) rendering path, but the 1-bit (BW) rendering path is available as an option.  Make this selection *before* calling `fctx_init_context`; each context keeps the mode it was created with.

### Initialization and cleanup
    bool fctx_init_context(FContext* fctx, GContext* gctx);
    bool fctx_init_context_rect(FContext* fctx, GContext* gctx, GRect rect);
    void fctx_deinit_context(FContext* fctx);
    void fctx_keep_buffer(bool keep);

Initialize an FContext for rendering by providing a GContext to render to.  An internal buffer will be allocated of the same dimensions as the GContext.  This buffer will be 4 bits per pixel on color devices with anti-aliasing enabled.  On monochrome devices, or with anti-aliasing disabled, the buffer will be just one bit per pixel.  If the anti-aliasing buffer does not fit in the heap, the context falls back to one bit per pixel (`fctx->aa` is false).  Returns false if no buffer could be allocated.

`fctx_init_context_rect` allocates the buffer for `rect` (screen coordinates) only, and clips drawing to it.  `fctx_keep_buffer(true)` keeps the buffer after `fctx_deinit_context` and reuses it for the next context of the same size; `fctx_keep_buffer(false)` frees it.

fctx draws in screen coordinates: it renders into the frame buffer and ignores the offset of the layer being drawn.  From a layer that is not at the screen origin, convert points with `layer_convert_point_to_screen`.  Draw several shapes of one color in a single begin/end fill rather than one context per shape.
Deinitialize the FContext when drawing is complete.

### Drawing procedure
    void fctx_begin_fill(FContext* fctx);
    void fctx_end_fill(FContext* fctx);

To draw a filled shape, call `fctx_begin_fill` then call any number of plotting or drawing functions.  Finally, call `fctx_end_fill`.  At this point, the accumulated shape will be rendered to the GContext.

### Color
    void fctx_set_fill_color(FContext* fctx, GColor c);
    void fctx_set_color_bias(FContext* fctx, int16_t bias);

The current color and bias are applied when `fctx_end_fill` is called.  The bias value is applied as an adjustment to the 'pixel coverage' value in the anti-aliasing calculations.  Meaningful values are -8 to +8.  Negative values are effectively an opacity setting: -8 would be completely transparent.  Positive values thicken the shape by darkening its partly covered edge pixels; pixels the shape does not touch are left alone.

On black and white watches there is no anti-aliasing and the bias is ignored.  `GColorWhite` and `GColorBlack` fill solid, `GColorLightGray` fills with a 75 % white dither pattern, `GColorDarkGray` with 25 %, and any other color with a 50 % checkerboard.  With the default 4x4 sampling there are 4 coverage steps, so the bias works in steps of 2 (-1 has no effect, -3 acts as -2).

### Transform
    void fctx_set_pivot(FContext* fctx, FPoint pivot);
    void fctx_set_scale(FContext* fctx, FPoint scale_from, FPoint scale_to);
    void fctx_set_rotation(FContext* fctx, uint32_t rotation);
    void fctx_set_offset(FContext* fctx, FPoint offset);

The current transform state is applied at the time a `draw` function is called.  Transform components are applied in the following order:  pivot, scale, rotation, then offset.

The pivot point is distinct from the offset in that it is subtracted from the incoming points (whereas the offset is added) and it is applied before the other transformations (whereas offset is applied last).  Setting the pivot point effectively redefines the zero point of the shapes that are drawn.

### Primitive plotting
    void fctx_plot_edge(FContext* fctx, FPoint* a, FPoint* b);
    void fctx_plot_circle(FContext* fctx, const FPoint* c, fixed_t r);

The plotting functions are the lowest level drawing functions.  They do not apply the current transform state to the coordinates.

### Path drawing
    void fctx_draw_path(FContext* fctx, FPoint* points, uint32_t num_points);

Path (i.e. polygon) drawing respects the current transform state.  It draws an array of points as a closed polygon, automatically connecting the last and first points.

### Shapes
    void fctx_draw_line(FContext* fctx, FPoint a, FPoint b, fixed_t width, FCap cap);
    void fctx_draw_arc(FContext* fctx, FPoint center, fixed_t r_inner, fixed_t r_outer, int32_t angle_start, int32_t angle_end);
    void fctx_draw_round_rect(FContext* fctx, FRect rect, fixed_t radius);

Shapes respect the current transform state, like paths.  `fctx_draw_line` strokes a segment `width` wide, with `FCapButt` (ends at a and b), `FCapRound` or `FCapSquare` ends.  A zero-length line with round or square caps is a dot.

`fctx_draw_arc` fills the part of a ring between two radii, clockwise from `angle_start` to `angle_end` (trig angles, 0 at 12 o'clock; an end before the start wraps past 12).  An inner radius of 0 makes a pie slice; a span of `TRIG_MAX_ANGLE` or more makes the whole ring.  A progress ring:

    fctx_set_fill_color(&f, GColorOrange);
    fctx_begin_fill(&f);
    fctx_draw_arc(&f, center, INT_TO_FIXED(50), INT_TO_FIXED(58), 0, TRIG_MAX_ANGLE * percent / 100);
    fctx_end_fill(&f);

`fctx_draw_round_rect` clamps the radius to half the shorter side, so a large radius makes a pill.

Fills use the even-odd rule: two shapes that overlap within one fill leave a hole where they overlap.  Draw overlapping shapes in separate fills.

### Stateful drawing
    void fctx_move_to(FContext* fctx, FPoint p);
    void fctx_line_to(FContext* fctx, FPoint p);
    void fctx_curve_to(FContext* fctx, FPoint cp0, FPoint cp1, FPoint p);
    void fctx_close_path(FContext* fctx);

The stateful draw commands respect the current transform state.  `fctx_curve_to` draws cubic spline (bezier) segments.  The shape is *not* automatically closed.

### Compiled SVG path drawing
    FPath* fpath_load_from_resource_into_buffer(uint32_t resource_id, void* buffer);
    FPath* fpath_create_from_resource(uint32_t resource_id);
    void fpath_destroy(FPath* fpath);
    void fctx_draw_commands(FContext* fctx, FPoint advance, void* path_data, uint16_t length);

The `advance` parameter is an offset that is applied before the regular transform state is applied.
Compiled path resources are built by the [fctx-compiler](#resource-compiler) tool.

### Text drawing
    void fctx_set_text_em_height(FContext* fctx, FFont* font, int16_t pixels);
    void fctx_set_text_cap_height(FContext* fctx, FFont* font, int16_t pixels);
    void fctx_set_text_letter_spacing(FContext* fctx, fixed_t pixels);
    fixed_t fctx_string_width(FContext* fctx, const char* text, FFont* font);
    void fctx_draw_string(FContext* fctx, const char* text, FFont* font, GTextAlignment alignment, FTextAnchor anchor);

The `fctx_set_text_em_height` function is a convenience method that calls `fctx_set_scale` with values to achieve a specific text em-height size (in pixels).  Similarly, the `fctx_set_text_cap_height` function achieves a specific cap-height.

A `\n` in the text starts a new line, `ascent - descent` below the last.  Each line is aligned on its own.  The anchor places the first line (`FTextAnchorBaseline`, `FTextAnchorTop`, `FTextAnchorCapTop`), the last one (`FTextAnchorBottom`) or the middle of the block (`FTextAnchorMiddle`, `FTextAnchorCapMiddle`).  `fctx_string_width` returns the width of the widest line.

`fctx_set_text_letter_spacing` adds space between glyphs, in pixels (fixed point, so `INT_TO_FIXED(2)` is 2 px; negative tightens).  It stays set on the context until changed.

`fctx_draw_string` and `fctx_string_width` apply the font's kerning pairs, if it has any.  With a `NULL` font they draw nothing and measure 0.

### Fonts
    FFont* ffont_load_from_resource_into_buffer(uint32_t resource_id, void* buffer);
    FFont* ffont_create_from_resource(uint32_t resource_id);
    FFont* ffont_create_from_resource_streamed(uint32_t resource_id);
    void ffont_destroy(FFont* font);
    fixed_t ffont_kerning(FFont* font, FGlyph* left, FGlyph* right);

The font resources are built by the [fctx-compiler](#resource-compiler) tool, version 2 or later.  The loaders return `NULL` when there is not enough memory, or when the font was made by fctx-compiler 1.x: recompile it, or upgrade the old file with `fctx-compiler old.ffont`.

`ffont_create_from_resource` loads the whole font into RAM.  `ffont_create_from_resource_streamed` loads only the header and glyph tables, plus one buffer the size of the largest glyph, and reads each outline from flash as it is drawn.  A font with a few hundred glyphs takes a few KB this way instead of tens of KB, leaving room for the anti-aliasing buffer on 64 KB watches.  Both are drawn with `fctx_draw_string` and freed with `ffont_destroy`.

## Resource Compiler

The [`@pblkit/pebble-fctx-compiler`](https://www.npmjs.com/package/@pblkit/pebble-fctx-compiler) package compiles fonts (TTF, OTF, WOFF or SVG fonts) and SVG paths into the binary resources this library draws.  It lives in this repository, in [`pebble-fctx-compiler/`](pebble-fctx-compiler).

Install it as a devDependency:

    npm install @pblkit/pebble-fctx-compiler --save-dev

Then, for example, to compile the digits and colon of a font:

    ./node_modules/.bin/fctx-compiler MyFont.ttf -c "0123456789:"

See its [README](pebble-fctx-compiler/README.md) for every option.
