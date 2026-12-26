---
title: fctx.h
parent: API reference
grand_parent: pebble-fctx
nav_order: 1
---

# fctx.h
{: .no_toc }

Contexts, fills, colors, transforms, shapes, paths and text.

1. TOC
{:toc}

## Types and macros

### fixed_t, FPoint, FSize, FRect

```c
typedef int32_t fixed_t;                       // 1/16 px
typedef struct FPoint { fixed_t x; fixed_t y; } FPoint;
typedef struct FSize  { fixed_t w; fixed_t h; } FSize;
typedef struct FRect  { FPoint origin; FSize size; } FRect;
```

| Macro | Value |
|---|---|
| `FIXED_POINT_SCALE`, `FIX1` | 16, one pixel |
| `FIXED_POINT_SHIFT` | 4 |
| `INT_TO_FIXED(a)` | `a * 16` |
| `FIXED_TO_INT(a)` | `a / 16` (rounds toward zero) |
| `FIXED_MULTIPLY(a, b)` | `a * b / 16` |
| `FPoint(x, y)` | point from fixed point values |
| `FPointI(x, y)` | point from whole pixels |
| `FPointZero`, `FPointOne` | (0, 0) and (1, 1) |

### fpoint_equal, fpoint_add, gpoint_add, g2fpoint, f2gpoint

```c
bool fpoint_equal(const FPoint* a, const FPoint* b);
FPoint fpoint_add(FPoint a, FPoint b);
GPoint gpoint_add(GPoint a, GPoint b);
FPoint g2fpoint(GPoint p);   // pixels to fixed point
GPoint f2gpoint(FPoint p);   // fixed point to pixels, truncated
```

### fpoint_polar

```c
FPoint fpoint_polar(FPoint center, int32_t angle, fixed_t r);
```

The point `r` away from `center` at a trig angle: 0 is 12 o'clock,
clockwise. Does not overflow, however large `r` is.

```c
FPoint tip = fpoint_polar(center, hour * TRIG_MAX_ANGLE / 12, INT_TO_FIXED(40));
```

### fpoint_round_corners

```c
#define FPOINTS_PER_CORNER 7
uint32_t fpoint_round_corners(FPoint* out, const FPoint* points, uint32_t num_points, bool closed, fixed_t radius);
```

Rounds the corners of a line through `points`, for
[`fctx_draw_string_path`](#fctx_draw_string_path) or
[`fctx_draw_path`](#fctx_draw_path). Each corner becomes an arc of `radius`,
as `FPOINTS_PER_CORNER` points. New in 2.1.

- `out` needs room for `FPOINTS_PER_CORNER` points for each of `points`, and
  must be another array. Returns how many were written.
- `closed` joins the last point to the first. On an open line the two ends
  stay as they are.
- A corner takes up at most half of each side beside it, so where the sides
  are short its radius is smaller.

```c
FPoint box[4] = { FPointI(-48, -48), FPointI(48, -48), FPointI(48, 48), FPointI(-48, 48) };
FPoint round[4 * FPOINTS_PER_CORNER];
uint32_t count = fpoint_round_corners(round, box, 4, true, INT_TO_FIXED(20));
fctx_draw_string_path(&f, "AROUND THE BOX", font, round, count, true,
                      GTextAlignmentLeft, FTextAnchorBaseline);
```

### FContext

The drawing state: the buffer, the fill color and bias, the transform and
the text letter spacing. Declare one on the stack in your update procedure;
set it up with `fctx_init_context` and its fields with the functions below.
`f.aa` tells whether the context anti-aliases, and `f.aa_shift` at which
quality: 2 for 4 x 4 sub-pixels, 3 for 8 x 8. The other fields are internal.

### FCap

```c
typedef enum { FCapButt, FCapRound, FCapSquare } FCap;
```

Line ends for [`fctx_draw_line`](#fctx_draw_line) and
[`fctx_draw_arc_line`](#fctx_draw_arc_line): ending at the end points, half circles past them, or half squares past them.

### FTextAnchor

```c
typedef enum {
    FTextAnchorBaseline, FTextAnchorCapMiddle, FTextAnchorMiddle,
    FTextAnchorTop, FTextAnchorCapTop, FTextAnchorBottom
} FTextAnchor;
```

Which part of the text lands on the offset. See
[`fctx_draw_string`](#fctx_draw_string).

### FTextFace

```c
typedef enum { FTextFaceOut, FTextFaceIn, FTextFaceUp } FTextFace;
```

Which way text on a circle faces, for
[`fctx_draw_string_arc`](#fctx_draw_string_arc):

- `FTextFaceOut`: tops away from the center, reading clockwise.
- `FTextFaceIn`: tops toward the center, reading counterclockwise.
- `FTextFaceUp`: the one that reads upright at the rotation, out in the top
  half of the circle and in in the bottom half.

## Context

### fctx_init_context

```c
bool fctx_init_context(FContext* fctx, GContext* gctx);
```

Sets up a context to draw into `gctx`'s frame buffer: allocates a buffer the
size of the screen (4 bits per pixel when anti-aliasing, 8 after
[`fctx_enable_aa_8x8`](#fctx_enable_aa_8x8), 1 bit otherwise) and resets the
state: fill color white, bias 0, no transform, no letter spacing. If the
buffer does not fit, it falls back from 8 bits to 4, then to 1. Returns `false` if no buffer
fits; drawing with the context then does nothing.

```c
FContext f;
if (!fctx_init_context(&f, ctx)) {
    return;
}
```

### fctx_init_context_rect

```c
bool fctx_init_context_rect(FContext* fctx, GContext* gctx, GRect rect);
```

Like `fctx_init_context`, with a buffer covering only `rect` (screen
coordinates). Drawing is clipped to `rect`. Uses memory in proportion to the
rectangle. See [Memory](../memory.md#draw-into-a-rectangle).

### fctx_init_context_layer

```c
bool fctx_init_context_layer(FContext* fctx, GContext* gctx, const Layer* layer);
```

Like `fctx_init_context`, for the layer whose update procedure is running.
Coordinates are the layer's, as in the `graphics_*` functions: (0, 0) is its
origin, wherever the layer is on the screen. The buffer covers only the
layer's frame, and drawing is clipped to it (but not to the frames of its
parents). Returns `false` too when the layer is entirely off the screen.

```c
static void update(Layer* layer, GContext* ctx) {
    GRect bounds = layer_get_bounds(layer);
    FContext f;
    if (!fctx_init_context_layer(&f, ctx, layer)) {
        return;
    }
    fctx_set_offset(&f, g2fpoint(grect_center_point(&bounds)));
    // ...
}
```

### fctx_deinit_context

```c
void fctx_deinit_context(FContext* fctx);
```

Frees the buffer (or keeps it, after `fctx_keep_buffer(true)`). Call it at
the end of every update procedure that initialized a context.

### fctx_keep_buffer

```c
void fctx_keep_buffer(bool keep);
```

With `true`, `fctx_deinit_context` keeps the buffer and the next context of
the same size reuses it, instead of allocating every frame. `false` frees a
kept buffer. Applies to all contexts.

### fctx_enable_aa, fctx_is_aa_enabled

```c
void fctx_enable_aa(bool enable);   // color watches only
bool fctx_is_aa_enabled(void);
```

Turns anti-aliasing on or off for contexts initialized afterwards. On by
default. Declared only on color platforms (`PBL_COLOR`).

### fctx_enable_aa_8x8

```c
void fctx_enable_aa_8x8(bool enable);   // color watches only
```

With `true`, contexts initialized afterwards anti-alias with 8 x 8 sub-pixels
instead of 4 x 4: cleaner edges, for twice the buffer and slower fills. Off by
default. When the larger buffer does not fit, the context uses 4 x 4;
`f.aa_shift` is 3 for 8 x 8 and 2 for 4 x 4. No effect while anti-aliasing is
off. Declared only on color platforms (`PBL_COLOR`). See
[Concepts](../concepts.md#anti-aliasing).

## Fills

### fctx_begin_fill

```c
void fctx_begin_fill(FContext* fctx);
```

Starts collecting outlines. Everything drawn until `fctx_end_fill` is
filled together, with the [even-odd rule](../concepts.md#the-even-odd-rule).

### fctx_end_fill

```c
void fctx_end_fill(FContext* fctx);
```

Paints the collected outlines with the current fill color and bias, and
clears them.

### fctx_set_fill_color

```c
void fctx_set_fill_color(FContext* fctx, GColor c);
```

The color the next `fctx_end_fill` paints with. On black and white watches,
grays and colors become [dither patterns](../concepts.md#black-and-white-watches).

### fctx_set_color_bias

```c
void fctx_set_color_bias(FContext* fctx, int16_t bias);
```

Shifts the coverage of anti-aliased pixels, -8 to +8: negative fades the
fill (-8 is invisible), positive thickens its edges. 0 by default. It moves in
steps of 2 with 4 x 4 anti-aliasing, so -1 and 1 do nothing there, and is
ignored without anti-aliasing.

## Transform

The transform applies to `fctx_draw_*`, the path functions and text: points
are moved by the pivot, scaled, rotated, then offset. See
[Transforms](../concepts.md#transforms). All four stay set until changed.

### fctx_set_pivot

```c
void fctx_set_pivot(FContext* fctx, FPoint pivot);
```

The point of the drawing that lands on the offset and that rotation turns
about, in path units. `FPointZero` by default.

### fctx_set_scale

```c
void fctx_set_scale(FContext* fctx, FPoint scale_from, FPoint scale_to);
```

Scales x by `scale_to.x / scale_from.x` and y by `scale_to.y / scale_from.y`.
Only the ratios matter: `fctx_set_scale(&f, FPoint(100, 100), FPoint(24, 24))`
draws a 100 unit icon 24 px wide. A negative ratio mirrors. The text size
functions set the scale too.

### fctx_set_rotation

```c
void fctx_set_rotation(FContext* fctx, uint32_t rotation);
```

Rotates clockwise by a trig angle about the pivot. `TRIG_MAX_ANGLE / 4` is a
quarter turn.

### fctx_set_offset

```c
void fctx_set_offset(FContext* fctx, FPoint offset);
```

Where the pivot lands on the screen, fixed point screen coordinates (the
layer's, with [`fctx_init_context_layer`](#fctx_init_context_layer)).

### fctx_transform_points

```c
void fctx_transform_points(FContext* fctx, uint16_t pcount, FPoint* ppoints,
                           FPoint* tpoints, FPoint advance);
```

Applies the transform to `pcount` points from `ppoints`, writing screen
points to `tpoints` (which may be the same array). `advance` is added to
each point before the transform, as text does to move from glyph to glyph.
Useful with `fctx_plot_edge` to build your own shapes.

## Shapes

Shapes add one closed outline to the current fill and follow the transform.

### fctx_draw_line

```c
void fctx_draw_line(FContext* fctx, FPoint a, FPoint b, fixed_t width, FCap cap);
```

A line from `a` to `b`, `width` wide, with the given ends. A line of zero
length draws a dot with `FCapRound` or `FCapSquare`, and nothing with
`FCapButt`.

```c
// A clock hand: drawn pointing up, rotated to the minute.
fctx_set_offset(&f, center);
fctx_set_rotation(&f, minute * TRIG_MAX_ANGLE / 60);
fctx_draw_line(&f, FPointI(0, 10), FPointI(0, -60), INT_TO_FIXED(4), FCapRound);
```

### fctx_draw_arc

```c
void fctx_draw_arc(FContext* fctx, FPoint center, fixed_t r_inner, fixed_t r_outer,
                   int32_t angle_start, int32_t angle_end);
```

The part of a ring between `r_inner` and `r_outer`, clockwise from
`angle_start` to `angle_end`. An end before the start wraps past 12
o'clock: `-TRIG_MAX_ANGLE / 8` to `TRIG_MAX_ANGLE / 8` is a quarter turn
centered on 12. `r_inner` 0 draws a pie slice; a span of `TRIG_MAX_ANGLE`
or more draws the whole ring, or a disc.

```c
fctx_draw_arc(&f, center, INT_TO_FIXED(50), INT_TO_FIXED(60), 0, TRIG_MAX_ANGLE * percent / 100);
```

### fctx_draw_arc_line

```c
void fctx_draw_arc_line(FContext* fctx, FPoint center, fixed_t r, fixed_t width,
                        int32_t angle_start, int32_t angle_end, FCap cap);
```

A line `width` wide bent along a circle, with the given ends: its middle runs
at radius `r`, clockwise from `angle_start` to `angle_end`, which wrap as in
[`fctx_draw_arc`](#fctx_draw_arc). Round and square caps reach half the width
past the angles; square ones follow the circle. Where round caps meet, on a
nearly full ring, they join without a hole. A span of zero draws a dot with
`FCapRound`, a small block with `FCapSquare`, and nothing with `FCapButt`;
`TRIG_MAX_ANGLE` or more draws the whole ring. The width is limited to `2 * r`.

```c
// A progress ring with round ends.
fctx_draw_arc_line(&f, center, INT_TO_FIXED(55), INT_TO_FIXED(10), 0, TRIG_MAX_ANGLE * percent / 100, FCapRound);
```

### fctx_draw_round_rect

```c
void fctx_draw_round_rect(FContext* fctx, FRect rect, fixed_t radius);
```

A rectangle with rounded corners. The radius is limited to half the shorter
side, so a large radius draws a pill; 0 draws square corners.

```c
FRect r = { FPointI(10, 10), { INT_TO_FIXED(60), INT_TO_FIXED(20) } };
fctx_draw_round_rect(&f, r, INT_TO_FIXED(10));
```

## Paths

### fctx_draw_path

```c
void fctx_draw_path(FContext* fctx, FPoint* points, uint32_t num_points);
```

A closed polygon through `points`: the last point connects back to the
first. Copies the transformed points to the stack (up to 8) or the heap.

### fctx_draw_path_with_buffer

```c
void fctx_draw_path_with_buffer(FContext* fctx, FPoint* points, FPoint* buffer,
                                uint32_t num_points);
```

The same, using `buffer` (room for `num_points` points) for the transformed
points instead of allocating.

### fctx_move_to, fctx_line_to, fctx_curve_to, fctx_close_path

```c
void fctx_move_to(FContext* fctx, FPoint p);
void fctx_line_to(FContext* fctx, FPoint p);
void fctx_curve_to(FContext* fctx, FPoint cp0, FPoint cp1, FPoint p);
void fctx_close_path(FContext* fctx);
```

Builds an outline step by step, like a pen: `fctx_move_to` starts a contour,
`fctx_line_to` draws a straight edge, `fctx_curve_to` a cubic Bézier with
control points `cp0` and `cp1`, and `fctx_close_path` draws the edge back to
the contour's start. Close every contour: an open one fills wrongly.

```c
fctx_move_to(&f, FPointI(0, 0));
fctx_curve_to(&f, FPointI(20, -30), FPointI(60, -30), FPointI(80, 0));
fctx_close_path(&f);
```

### fctx_draw_commands

```c
void fctx_draw_commands(FContext* fctx, FPoint advance, void* path_data, uint16_t length);
```

Draws a path compiled from SVG: `path_data` and `length` (bytes) come from
an [`FPath`](fpath.md) (`path->data`, `path->size`) or a font glyph.
`advance` is added before the transform. Supports the SVG commands M, L, H,
V, C, S, Q, T and Z; the compiler turns arcs into curves.

```c
fctx_draw_commands(&f, FPointZero, s_path->data, s_path->size);
```

## Plotting

Low-level: the context's coordinates, no transform.

### fctx_plot_edge

```c
void fctx_plot_edge(FContext* fctx, const FPoint* a, const FPoint* b);
```

Adds one edge from `a` to `b`. Edges must form closed outlines.

### fctx_plot_circle

```c
void fctx_plot_circle(FContext* fctx, const FPoint* c, fixed_t r);
```

Adds a circle of radius `r` around `c`. Prefer
[`fctx_draw_arc`](#fctx_draw_arc), which follows the transform.

## Text

### fctx_set_text_em_height, fctx_set_text_cap_height

```c
void fctx_set_text_em_height(FContext* fctx, FFont* font, int16_t pixels);
void fctx_set_text_cap_height(FContext* fctx, FFont* font, int16_t pixels);
```

Sizes text so the font's em, or its capital letters, are `pixels` tall. They
work by setting the scale, flipped vertically: before drawing shapes after
text, call `fctx_set_scale(&f, FPointOne, FPointOne)`.

### fctx_set_text_letter_spacing

```c
void fctx_set_text_letter_spacing(FContext* fctx, fixed_t pixels);
```

Extra space between glyphs, fixed point pixels: `INT_TO_FIXED(2)` adds 2 px,
negative values tighten. 0 by default; stays set until changed.

### fctx_string_width

```c
fixed_t fctx_string_width(FContext* fctx, const char* text, FFont* font);
```

The width of `text` at the current size, fixed point pixels, with kerning and
letter spacing. For text with line breaks, the widest line. 0 for a `NULL`
font. To measure without a context, use
[`ffont_string_width`](ffont.md#ffont_string_width).

### fctx_draw_string

```c
void fctx_draw_string(FContext* fctx, const char* text, FFont* font,
                      GTextAlignment alignment, FTextAnchor anchor);
```

Draws UTF-8 `text` at the offset, at the current size and rotation, kerned.
Characters the font lacks are skipped.

- `alignment`: the offset is the left end, center or right end of each line.
- `anchor`: the offset is on the first line's baseline
  (`FTextAnchorBaseline`), top (`FTextAnchorTop`, the font's ascent) or the
  top of its capitals (`FTextAnchorCapTop`); the last line's bottom
  (`FTextAnchorBottom`, the descent); or the middle of the whole text
  (`FTextAnchorMiddle`, `FTextAnchorCapMiddle`).
- `\n` starts a new line, `ascent - descent` lower.

```c
fctx_set_text_cap_height(&f, font, 30);
fctx_set_offset(&f, center);
fctx_draw_string(&f, "12:34", font, GTextAlignmentCenter, FTextAnchorCapMiddle);
```

### fctx_draw_string_arc

```c
void fctx_draw_string_arc(FContext* fctx, const char* text, FFont* font, fixed_t r, FTextFace face,
                          GTextAlignment alignment, FTextAnchor anchor);
```

Draws `text` along a circle, each character turned to follow it, at the
current size, with kerning and letter spacing.

- The offset is the center of the circle; `r` is its radius in fixed point
  pixels, whatever the text size.
- The rotation is the place on the circle, 0 at 12 o'clock, clockwise. The
  text starts there, is centered there or ends there, by `alignment`.
- `face`: which way the tops of the letters point. See
  [`FTextFace`](#ftextface).
- `anchor`: the height of the letters that lies on the circle, as in
  `fctx_draw_string`. Each line of text with line breaks gets its own circle.

```c
// The date under the bottom of the dial, reading left to right.
fctx_set_offset(&f, center);
fctx_set_rotation(&f, TRIG_MAX_ANGLE / 2);
fctx_draw_string_arc(&f, "18 DECEMBER", font, INT_TO_FIXED(70), FTextFaceUp,
                     GTextAlignmentCenter, FTextAnchorCapMiddle);
```

Characters are spaced as in straight text where the circle passes through
them, and closer together nearer the center. On a tight circle they could
touch there, and overlaps within one fill leave holes: put the circle at
their inner edge (`FTextAnchorBaseline` facing out, `FTextAnchorCapTop`
facing in) or add letter spacing.

The text covers an angle of `width * TRIG_MAX_ANGLE / (2 * pi * r)`, with
`width` from [`fctx_string_width`](#fctx_string_width). The other way round,
the arc's length is the `max_width` to pass to
[`ffont_fit_cap_height`](ffont.md#ffont_fit_cap_height).

### fctx_draw_string_path

```c
void fctx_draw_string_path(FContext* fctx, const char* text, FFont* font, const FPoint* points, uint32_t num_points,
                           bool closed, GTextAlignment alignment, FTextAnchor anchor);
```

Draws one line of `text` along the straight segments between `points`, each
character turned to follow them, at the current size, with kerning and letter
spacing. New in 2.1.

- `points` are fixed point pixels from the offset. The scale, which is the
  text's size, and the rotation do not apply to them.
- The tops of the letters are on the left of the way the points go: up for a
  line from left to right, outward for a shape drawn clockwise. Reverse the
  points to turn the text over.
- `closed` joins the last point to the first.
- `alignment`: on an open path the text is at its start, middle or end. On a
  closed one it starts at the first point, is centered on it or ends there.
- `anchor`: the height of the letters that lies on the path, as in
  `fctx_draw_string`. Text ends at a `\n`.
- Characters that do not fit are left out: past the ends of an open path, or
  over the text's own start on a closed one.

```c
// Once around a square, from its top left corner.
FPoint square[4] = { FPointI(-48, -48), FPointI(48, -48), FPointI(48, 48), FPointI(-48, 48) };
fctx_set_offset(&f, center);
fctx_draw_string_path(&f, "AROUND THE SQUARE", font, square, 4, true,
                      GTextAlignmentLeft, FTextAnchorBaseline);
```

Round the corners with [`fpoint_round_corners`](#fpoint_round_corners), as in
the [recipe](../recipes.md#text-along-a-path): at a sharp one the letters can touch, and overlaps within one fill leave holes. The
same goes for tight bends. Text that goes all the way round a shape is upside
down at the bottom.
