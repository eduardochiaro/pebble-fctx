---
title: pebble-fctx
nav_order: 2
has_toc: false
---

# pebble-fctx

Anti-aliased vector drawing and scalable fonts for Pebble watches.
{: .fs-6 .fw-300 }

fctx fills shapes with sub-pixel precision (1/16 of a pixel), anti-aliased on
color watches and dithered on black and white ones. It draws lines, arcs,
rounded rectangles, Bézier paths, paths compiled from SVG, and text in any
TrueType, OpenType or SVG font, at any size and angle.

<p class="screens">
<span><img src="images/color-rect-recipe-analog-clock.png" alt="Analog clock with tick marks and round-capped hands"><br>basalt</span>
<span><img src="images/color-round-recipe-progress-ring.png" alt="Progress ring at 70 percent on a round screen"><br>chalk</span>
<span><img src="images/color-rect-recipe-digital-clock.png" alt="Digital clock, 12:34, with the date under it"><br>basalt</span>
<span><img src="images/bw-rect-recipe-svg-icon.png" alt="Heart icons at three sizes on a black and white screen"><br>aplite, diorite, flint</span>
<span><img src="images/color-emery-recipe-svg-icon.png" alt="Heart icons at three sizes and angles on a larger rectangular screen"><br>emery</span>
<span><img src="images/color-gabbro-recipe-curved-text.png" alt="FRIDAY and 18 DECEMBER curved along the edge of a larger round screen"><br>gabbro</span>
</p>

Every picture in this section is rendered by the library's own tests, from the
code shown next to it.

## In 30 seconds

```c
#include <@pblkit/pebble-fctx/fctx.h>

static void update(Layer* layer, GContext* ctx) {
    GRect bounds = layer_get_bounds(layer);
    FContext f;
    fctx_init_context(&f, ctx);
    fctx_set_fill_color(&f, GColorOrange);
    fctx_begin_fill(&f);
    // A ring, 70 % of the way round, 10 px wide.
    fctx_draw_arc(&f, g2fpoint(grect_center_point(&bounds)),
                  INT_TO_FIXED(50), INT_TO_FIXED(60), 0, TRIG_MAX_ANGLE * 70 / 100);
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
}
```

## Two packages

| Package | What it is |
|---|---|
| [`@pblkit/pebble-fctx`](https://www.npmjs.com/package/@pblkit/pebble-fctx) | The C library, a Pebble package. Runs on every Pebble: aplite, basalt, chalk, diorite, emery, flint, gabbro. |
| [`@pblkit/pebble-fctx-compiler`](https://www.npmjs.com/package/@pblkit/pebble-fctx-compiler) | A Node.js tool that turns fonts and SVG paths into the resources the library draws. |

## Where next

- [Getting started](getting-started.md): install, a first watchface, build.
- [Concepts](concepts.md): fixed point, fills, transforms, anti-aliasing.
- [Recipes](recipes.md): analog hands, progress rings, digital clocks, curved text,
  text along a path, icons.
- [API reference](api/index.md): every function.
- [Fonts and the compiler](fonts.md): from a `.ttf` to text on the watch.
- [Memory and performance](memory.md): what it costs on a 64 KB watch.
- [Migrating from 1.x](migrating.md).
- [Changelog](changelog.md).
