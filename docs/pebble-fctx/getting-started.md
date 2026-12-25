---
title: Getting started
parent: pebble-fctx
nav_order: 1
---

# Getting started
{: .no_toc }

1. TOC
{:toc}

## Install

In your Pebble project:

```bash
pebble package install @pblkit/pebble-fctx
npm install @pblkit/pebble-fctx-compiler --save-dev
```

The first adds the library to `dependencies` in `package.json`. The second
installs the compiler, which you need only if you draw text or SVG paths. It
needs Node.js 18.3 or later.

Include the headers you use:

```c
#include <@pblkit/pebble-fctx/fctx.h>   // drawing
#include <@pblkit/pebble-fctx/ffont.h>  // fonts
#include <@pblkit/pebble-fctx/fpath.h>  // compiled SVG paths
```

## Add a font

fctx draws text from its own font format, `.ffont`, made by the compiler
from a TrueType, OpenType, WOFF or SVG font. Compile only the characters you
draw: a watchface showing the time needs the digits and a colon.

```bash
mkdir -p resources
./node_modules/.bin/fctx-compiler Nunito-Bold.ttf -c "0123456789:"
```

This writes `resources/Nunito-Bold.ffont`. Declare it as a raw resource in
`package.json`:

```json
"resources": {
  "media": [
    { "type": "raw", "name": "FONT_TIME", "file": "Nunito-Bold.ffont" }
  ]
}
```

Check the font's license before you ship it in a watchface. Fonts from
[Google Fonts](https://fonts.google.com) are under the Open Font License,
which allows it.

## A first watchface

The time in the middle of the screen, over a ring that fills as the minutes
pass.

```c
#include <pebble.h>
#include <@pblkit/pebble-fctx/fctx.h>
#include <@pblkit/pebble-fctx/ffont.h>

static Window* s_window;
static Layer* s_layer;
static FFont* s_font;

static void update(Layer* layer, GContext* ctx) {
    GRect bounds = layer_get_bounds(layer);
    FPoint center = g2fpoint(grect_center_point(&bounds));
    time_t now = time(NULL);
    struct tm* t = localtime(&now);
    char text[8];
    strftime(text, sizeof(text), clock_is_24h_style() ? "%H:%M" : "%I:%M", t);

    FContext f;
    if (!fctx_init_context(&f, ctx)) {
        return; // not enough memory for the drawing buffer
    }

    // The minutes ring.
    fctx_set_fill_color(&f, PBL_IF_COLOR_ELSE(GColorOrange, GColorWhite));
    fctx_begin_fill(&f);
    fctx_draw_arc(&f, center, INT_TO_FIXED(58), INT_TO_FIXED(64),
                  0, t->tm_min * TRIG_MAX_ANGLE / 60);
    fctx_end_fill(&f);

    // The time, 30 px tall, centered on the screen.
    fctx_set_fill_color(&f, GColorWhite);
    fctx_begin_fill(&f);
    fctx_set_text_cap_height(&f, s_font, 30);
    fctx_set_offset(&f, center);
    fctx_draw_string(&f, text, s_font, GTextAlignmentCenter, FTextAnchorCapMiddle);
    fctx_end_fill(&f);

    fctx_deinit_context(&f);
}

static void tick(struct tm* t, TimeUnits changed) {
    layer_mark_dirty(s_layer);
}

static void window_load(Window* window) {
    Layer* root = window_get_root_layer(window);
    s_layer = layer_create(layer_get_bounds(root));
    layer_set_update_proc(s_layer, update);
    layer_add_child(root, s_layer);
}

int main(void) {
    // Streamed: only the glyph tables stay in RAM; outlines are read as drawn.
    s_font = ffont_create_from_resource_streamed(RESOURCE_ID_FONT_TIME);
    s_window = window_create();
    window_set_background_color(s_window, GColorBlack);
    window_set_window_handlers(s_window, (WindowHandlers){ .load = window_load });
    window_stack_push(s_window, true);
    tick_timer_service_subscribe(MINUTE_UNIT, tick);
    app_event_loop();
    tick_timer_service_unsubscribe();
    window_destroy(s_window);
    layer_destroy(s_layer);
    ffont_destroy(s_font);
}
```

What happens in `update`:

1. `fctx_init_context` allocates a buffer the size of the screen, where
   shapes are collected before they are painted.
2. Each `fctx_begin_fill` ... `fctx_end_fill` pair paints one color: the
   shapes added in between are filled together.
3. `fctx_deinit_context` frees the buffer.

Coordinates are in 1/16 pixels: `INT_TO_FIXED(58)` is 58 px, and
`g2fpoint` converts a `GPoint`. See [Concepts](concepts.md).

## Build

```bash
pebble build
pebble install --emulator basalt
```

The library is compiled for every platform your app targets. On black and
white watches the same code draws with dithered grays instead of
anti-aliasing.

## Next

- [Recipes](recipes.md) for hands, rings, icons and more.
- [Memory and performance](memory.md) before you target aplite or diorite.
