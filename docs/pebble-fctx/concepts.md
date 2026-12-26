---
title: Concepts
parent: pebble-fctx
nav_order: 2
---

# Concepts
{: .no_toc }

1. TOC
{:toc}

## Fixed point coordinates

fctx coordinates are `fixed_t`, a 32 bit integer counting 1/16 pixels, so
shapes can sit between pixels and edges come out smooth.

| Write | Means |
|---|---|
| `INT_TO_FIXED(10)` | 10 px (160) |
| `FIX1` | 1 px (16) |
| `FIX1 / 2` | half a pixel (8) |
| `FPointI(10, 20)` | the point (10 px, 20 px) |
| `FPoint(x, y)` | a point from `fixed_t` values |
| `g2fpoint(gpoint)`, `f2gpoint(fpoint)` | convert to and from `GPoint` |
| `FIXED_TO_INT(a)` | back to whole pixels (truncates) |

Widths, radii and the letter spacing are `fixed_t` too. Angles are Pebble
trig angles: `TRIG_MAX_ANGLE` is a full turn, `0` is 12 o'clock, and angles
grow clockwise.

## Fills

Nothing is painted while you add shapes. A fill collects outlines and paints
them all at once, in one color:

```c
fctx_set_fill_color(&f, GColorRed);
fctx_begin_fill(&f);
fctx_draw_line(&f, a, b, INT_TO_FIXED(3), FCapRound);   // add outlines...
fctx_draw_arc(&f, c, 0, INT_TO_FIXED(5), 0, TRIG_MAX_ANGLE);
fctx_end_fill(&f);                                       // ...paint them
```

The color is the one set when `fctx_end_fill` runs. Each fill costs one pass
over the area it covers, so put all shapes of one color in one fill.

### The even-odd rule

A pixel is filled when a ray from it crosses the outlines an odd number of
times. That is what makes a hole in a ring (the inner circle cancels the
outer one), and it also means **two shapes that overlap within one fill
leave a hole where they overlap**.

When shapes of one color overlap, like the hands of a clock, give each its
own fill. Shapes that do not touch can
share one.

Fonts are designed for the other common rule, nonzero, under which overlaps
stay filled. The compiler merges overlapping contours in each glyph, so text
draws correctly (see [Fonts](fonts.md#overlapping-contours)).

## Transforms

The `draw` functions (paths, shapes, compiled SVG paths, text) transform
every point before it is plotted, in this order:

1. **Pivot** is subtracted: it is the point of the shape that ends up at
   the offset, and the point it rotates about.
2. **Scale** multiplies by `scale_to / scale_from`, per axis.
3. **Rotation** turns clockwise by a trig angle.
4. **Offset** is added: where the pivot lands on the screen.

```c
// Draw a shape defined around (50, 45) at half size, turned 90 degrees,
// centered on the screen.
fctx_set_pivot(&f, FPointI(50, 45));
fctx_set_scale(&f, FPoint(2, 2), FPoint(1, 1));
fctx_set_rotation(&f, TRIG_MAX_ANGLE / 4);
fctx_set_offset(&f, g2fpoint(grect_center_point(&bounds)));
```

The transform stays set on the context until changed. The text size
functions (`fctx_set_text_em_height`, `fctx_set_text_cap_height`) work by
setting the scale, flipped vertically because fonts are drawn y up: after
drawing text, reset it before drawing shapes:

```c
fctx_set_scale(&f, FPointOne, FPointOne);
```

`fctx_plot_edge` and `fctx_plot_circle` are the exception: they ignore the
transform.

## Screen coordinates

fctx draws straight into the frame buffer. A context from `fctx_init_context`
uses screen coordinates: it does not know which layer is being drawn, so a
layer's position and its clipping do not apply. In a layer that does not
cover the screen, use
[`fctx_init_context_layer`](api/fctx.md#fctx_init_context_layer) instead:
(0, 0) is then the layer's origin. To limit drawing to part of the screen, use
`fctx_init_context_rect` (see [Memory](memory.md#draw-into-a-rectangle)).

On round watches (chalk, and gabbro), the frame buffer is a circle: fctx
skips the pixels outside it. Lay out from `layer_get_bounds`, whose center is
the center of the screen.

## Anti-aliasing

On color watches each pixel is split into 4 x 4 sub-pixels and sampled at 4 of
them, one in each row and column. Its coverage (0 to 4 of them inside the
shape) blends the fill color into what is already on the screen.

- **Memory.** The buffer takes 4 bits per pixel. If it does not fit in the
  heap, the context falls back to 1 bit per pixel and draws without
  anti-aliasing: `f.aa` is then `false`.
- **Off.** `fctx_enable_aa(false)` before `fctx_init_context` makes the
  next contexts 1 bit: sharper, smaller, faster.
- **8 x 8.** `fctx_enable_aa_8x8(true)` before `fctx_init_context` samples the
  next contexts at 8 points per pixel, as fctx 1.6 did: cleaner slanted edges
  for twice the buffer and 15 to 45% more time. If that does not fit, the context falls back to 4 x 4.
  It suits a few large shapes, such as clock hands, or a context that covers
  only [part of the screen](memory.md#draw-into-a-rectangle):

```c
#ifdef PBL_COLOR
fctx_enable_aa_8x8(true);   // false again before a context that should be 4 x 4
#endif
fctx_init_context_rect(&f, ctx, dial);
```

### Color bias

`fctx_set_color_bias(&f, bias)` shifts the coverage of every edge pixel,
from -8 to +8. Negative values fade the shape (-8 is invisible); positive
values thicken it by darkening its partly covered pixels. Useful to make
thin text read heavier, or to fade a shape in. With 4 x 4 sampling the bias
moves in steps of 2, so -1 and 1 do nothing; with 8 x 8 every step counts.

## Black and white watches

Aplite, diorite and flint have no anti-aliasing: a pixel is filled when its
center is inside the shape. Colors other than black and white become
patterns:

| Color | Pattern |
|---|---|
| `GColorWhite`, `GColorBlack` | solid |
| `GColorLightGray` | 75 % white |
| `GColorDarkGray` | 25 % white |
| any other color | 50 % checkerboard |

The color bias is ignored. Pick colors with `PBL_IF_COLOR_ELSE` where a
pattern would read badly, such as small text.

<p class="screens">
<span><img src="images/color-rect-recipe-progress-ring.png" alt="Progress ring in color"><br>basalt</span>
<span><img src="images/bw-rect-recipe-progress-ring.png" alt="The same ring on black and white, track dithered"><br>aplite, diorite, flint</span>
</p>
