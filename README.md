<img src="docs/assets/logo.svg" alt="pblkit logo" width="96" height="96">

# pebble-fctx

Anti-aliased vector drawing and scalable fonts for Pebble watches.

fctx fills shapes with sub-pixel precision, anti-aliased on color watches and dithered on black and white ones: lines, arcs, rounded rectangles, Bézier paths, paths compiled from SVG, and text in any TrueType, OpenType or SVG font, at any size and angle.  It runs on every Pebble: aplite, basalt, chalk, diorite, emery, flint and gabbro.

**Documentation: [pblkit.com](https://pblkit.com/)** (also readable here, in [`docs/`](docs/index.md)): getting started, concepts, recipes, the API reference and the compiler.

Maintained fork of [jrmobley/pebble-fctx](https://github.com/jrmobley/pebble-fctx), published as `@pblkit/pebble-fctx`.

Using an AI assistant?  Give it [pblkit.com/llms.txt](https://pblkit.com/llms.txt): all the documentation, condensed into one file.

## Install

    pebble package install @pblkit/pebble-fctx
    npm install @pblkit/pebble-fctx-compiler --save-dev

The second is the [compiler](pebble-fctx-compiler), which turns fonts and SVG paths into resources; you need it only for text and SVG paths.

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

Coming from 1.x? Fonts must be recompiled: see [Migrating from 1.x](docs/pebble-fctx/migrating.md).

## Repository

| Path | What |
|---|---|
| `pebble-fctx/` | The library, `@pblkit/pebble-fctx` |
| `pebble-fctx-compiler/` | The compiler, `@pblkit/pebble-fctx-compiler` |
| `pebble-frame-cache/` | The screen cache, `@pblkit/pebble-frame-cache`: redraw only what moves |
| `docs/` | The documentation site (GitHub Pages) |
| `test/` | Host tests: the library compiled on your computer against a stand-in SDK, every scene compared with `test/golden/` |
| `fctx-test/` | A test app for the emulator |

At the root, `npm test` runs the host tests, checks the docs against the headers and recipes, and runs the compiler's tests.  `make -C test golden` accepts new renders; `make -C test docs` copies the recipe images into the docs.  `npm run docs` previews the site at http://localhost:4000 (needs Docker; edits rebuild it, reload the page).

To run the test app: `pebble build` in `pebble-fctx/`, then in `fctx-test/` `npm run vendor && npm install && pebble build && pebble install --emulator basalt`.  Tap select to cycle the scenes.  After changing the library, repack (`npm run vendor`, `npm install`) and `pebble clean`: the build does not notice a new tarball.

## Changes

See the [library changelog](pebble-fctx/CHANGELOG.md) and the [compiler changelog](pebble-fctx-compiler/CHANGELOG.md).  MIT licensed.
