# pebble-fctx

Anti-aliased vector drawing and scalable fonts for Pebble watches.

fctx fills shapes with sub-pixel precision, anti-aliased on color watches and dithered on black and white ones: lines, arcs, rounded rectangles, Bézier paths, paths compiled from SVG, and text in any TrueType, OpenType or SVG font, at any size and angle.  It runs on every Pebble: aplite, basalt, chalk, diorite, emery, flint and gabbro.

**Documentation: [pblkit.com](https://pblkit.com/)**: getting started, concepts, recipes, the API reference and the compiler.

Maintained fork of [jrmobley/pebble-fctx](https://github.com/jrmobley/pebble-fctx), published as `@pblkit/pebble-fctx`.

Using an AI assistant?  Give it [pblkit.com/llms.txt](https://pblkit.com/llms.txt): all the documentation, condensed into one file.

## Install

    pebble package install @pblkit/pebble-fctx
    npm install @pblkit/pebble-fctx-compiler --save-dev

The second is the [compiler](https://www.npmjs.com/package/@pblkit/pebble-fctx-compiler), which turns fonts and SVG paths into resources; you need it only for text and SVG paths.

## Example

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

Coming from 1.x? Fonts must be recompiled: see [Migrating from 1.x](https://pblkit.com/migrating.html).

Source, tests and changelog: [github.com/eduardochiaro/pblkit](https://github.com/eduardochiaro/pblkit).  MIT licensed.
