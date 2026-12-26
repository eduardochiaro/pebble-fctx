# pebble-frame-cache

Keeps a compressed copy of the drawn screen on Pebble watches, to redraw only what moves.

Drawing a whole dial is slow, but between two ticks only the hands change.  Draw the dial once, keep a copy of the screen, then on each tick put the copy back and draw the hands on top.  It works with the SDK's own graphics calls, with [pebble-fctx](https://www.npmjs.com/package/@pblkit/pebble-fctx), or both, on every Pebble: aplite, basalt, chalk, diorite, emery, flint and gabbro.

**Documentation: [pblkit.com/pebble-frame-cache](https://pblkit.com/pebble-frame-cache/)**

Using an AI assistant?  Give it [pblkit.com/llms.txt](https://pblkit.com/llms.txt): all the documentation, condensed into one file.

## Install

    pebble package install @pblkit/pebble-frame-cache

## Example

`draw_dial` and `draw_hands` are your own drawing functions.

```c
#include <@pblkit/pebble-frame-cache/frame_cache.h>

static FrameCache* s_cache;

// False while the window slides in or out: the copy is of the whole screen.
static bool at_rest(const Layer* layer) {
    GPoint origin = layer_get_frame(window_get_root_layer(layer_get_window(layer))).origin;
    return origin.x == 0 && origin.y == 0;
}

static void update(Layer* layer, GContext* ctx) {
    if (!at_rest(layer) || !frame_cache_draw(s_cache, ctx)) {
        // Sliding, no copy yet, or no room for one: draw it all, then try to
        // keep it.
        draw_dial(ctx);
        if (at_rest(layer)) {
            frame_cache_destroy(s_cache);
            s_cache = frame_cache_create(ctx, 4000); // leave 4000 bytes of heap
        }
    }
    draw_hands(ctx);
}
```

Destroy the copy, and set it to `NULL`, when the dial itself changes.

Source, tests and changelog: [github.com/eduardochiaro/pblkit](https://github.com/eduardochiaro/pblkit).  MIT licensed.
