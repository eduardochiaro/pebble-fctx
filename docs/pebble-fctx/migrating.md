---
title: Migrating from 1.x
parent: pebble-fctx
nav_order: 7
redirect_from: /migrating.html
---

# Migrating from 1.x
{: .no_toc }

From `pebble-fctx` 1.6 (jrmobley's original) or `@pblkit/pebble-fctx` 1.7 to
2.0. Most apps need two changes: the package name and the fonts.

1. TOC
{:toc}

## Package and includes

Skip this from `@pblkit/pebble-fctx` 1.7.

In `package.json`, replace the `pebble-fctx` dependency:

```bash
pebble package uninstall pebble-fctx
pebble package install @pblkit/pebble-fctx
```

and the includes:

```c
#include <@pblkit/pebble-fctx/fctx.h>   // was <pebble-fctx/fctx.h>
#include <@pblkit/pebble-fctx/ffont.h>
#include <@pblkit/pebble-fctx/fpath.h>
```

## Fonts

fctx 2 reads a new font format, with kerning and no 64 KB limit. **A 1.x
`.ffont` does not load**: the loaders return `NULL` and log
`fctx: font format v1, recompile it with fctx-compiler 2`.

Install the new compiler:

```bash
npm uninstall pebble-fctx-compiler
npm install @pblkit/pebble-fctx-compiler --save-dev
```

Then either compile the font again from its source, now straight from the
TTF or OTF, with no FontForge step:

```bash
fctx-compiler MyFont.ttf -c "0123456789:"
```

or, without the source, upgrade the old file in place (same glyphs, new
format, and overlapping contours merged, which removes the gray specks 1.x
fonts often have where strokes join):

```bash
fctx-compiler resources/MyFont.ffont -o resources
```

A font that fails to load is `NULL`, and text with a `NULL` font now draws
nothing instead of crashing: a font you forgot to convert shows up as
missing text. Check the loader's result while testing.

`.fpath` files are unchanged; old ones still load.

## Behavior changes

| What | 1.x | 2.0 |
|---|---|---|
| Positive `fctx_set_color_bias` | painted the fill's whole bounding box | thickens the shape's edges |
| `GColorLightGray` on black and white | 50 % pattern | 75 % white |
| `GColorDarkGray` on black and white | 50 % pattern | 25 % white |
| Anti-aliasing | 8 x 8 in 1.6, 4 x 4 in 1.7 | 4 x 4; [`fctx_enable_aa_8x8(true)`](api/fctx.md#fctx_enable_aa_8x8) for 8 x 8 |
| Text with a `NULL` font | crashed | draws nothing, width 0 |
| `\n` in text | drawn as a glyph, if the font had one | starts a new line |
| Text between letter pairs | no kerning | kerned, if the font has pairs |

Kerning changes string widths slightly: recheck layouts that fit text
tightly. `fctx_string_width` agrees with what is drawn.

The `FCTX_AA_8X8` build flag of 1.7 is gone: call
[`fctx_enable_aa_8x8(true)`](api/fctx.md#fctx_enable_aa_8x8) before
`fctx_init_context` instead. To keep the edges of 1.6, call it once at startup,
and check that the heap has room for the [buffer](memory.md#the-drawing-buffer).

## Structs

`FContext` gained fields (`text_letter_spacing`, `flag_origin`, `aa_shift`) and `FFont` and `FGlyph`
changed layout. Code that uses the functions, or reads font metrics such as
`font->ascent`, compiles as before. Code that walked the font's tables by
hand must use [`ffont_glyph_info`](api/ffont.md#ffont_glyph_info) and
[`ffont_glyph_outline`](api/ffont.md#ffont_glyph_outline).

## New in 2.0

Worth replacing hand-made code with:

- [`fctx_draw_line`](api/fctx.md#fctx_draw_line) instead of thin
  rectangles built from points.
- [`fctx_draw_arc`](api/fctx.md#fctx_draw_arc) instead of two concentric
  `fctx_plot_circle` calls for rings, and for partial rings.
- [`fctx_draw_arc_line`](api/fctx.md#fctx_draw_arc_line) for rings and gauges
  with round ends.
- [`fctx_draw_round_rect`](api/fctx.md#fctx_draw_round_rect).
- [`fctx_init_context_layer`](api/fctx.md#fctx_init_context_layer) instead of
  adding the layer's position to every offset.
- [`ffont_string_width`](api/ffont.md#ffont_string_width) and
  [`ffont_fit_cap_height`](api/ffont.md#ffont_fit_cap_height) instead of a
  context made only to measure text.
- [`fctx_draw_string_arc`](api/fctx.md#fctx_draw_string_arc) instead of placing
  letters around a dial one by one.
- [`fpoint_polar`](api/fctx.md#fpoint_polar) instead of your own sine and
  cosine.
- [`fctx_enable_aa_8x8`](api/fctx.md#fctx_enable_aa_8x8) for the few shapes whose
  edges matter most, such as clock hands.
- [`fctx_set_text_letter_spacing`](api/fctx.md#fctx_set_text_letter_spacing)
  and `\n` in text.

See the [changelog](changelog.md) for everything else.
