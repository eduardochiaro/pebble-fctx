---
title: pebble-frame-cache
nav_order: 3
has_toc: false
---

# pebble-frame-cache
{: .no_toc }

Keeps a compressed copy of the drawn screen, to redraw only what moves.
{: .fs-6 .fw-300 }

Drawing a whole dial is slow, but between two ticks only the hands change.
Draw the dial once, keep a copy of the screen, then on each tick put the copy
back and draw the hands on top.

It works with anything that draws on the screen: the SDK's own graphics
calls, [pebble-fctx](../pebble-fctx/index.md), or both. It runs on every
Pebble: aplite, basalt, chalk, diorite, emery, flint and gabbro.

1. TOC
{:toc}

## Install

    pebble package install @pblkit/pebble-frame-cache

```c
#include <@pblkit/pebble-frame-cache/frame_cache.h>
```

## How it works

Take the copy before drawing what moves, then draw that on top each time:

```
First time:   draw the dial -> take the copy -> draw the hands
Every tick:   put the copy back -> draw the hands
```

The copy is always the whole screen, never a part of it. Putting it back
also erases the old hands, and leaves a clean dial to draw the new ones on.
Hands drawn before the copy was taken would stay in it, under the new ones.

You choose what counts as moving. With a seconds hand, the hour and minute
hands can be in the copy too: each second draws one hand, and each minute
needs a new copy.

## A cached dial

`draw_dial` and `draw_hands` are your own drawing functions.

<!-- recipe: cached-dial -->
```c
// The heap left for what is drawn over the copy. Here an fctx context: half a
// byte a pixel (a bit on black and white), and some to spare.
#define KEEP_FREE (PBL_DISPLAY_WIDTH * PBL_DISPLAY_HEIGHT / PBL_IF_COLOR_ELSE(2, 8) + 4000)

static FrameCache* s_cache;

// False while the window slides in or out: a copy taken then is off for good,
// and one put back then covers the whole screen at once.
static bool at_rest(const Layer* layer) {
    GPoint origin = layer_get_frame(window_get_root_layer(layer_get_window(layer))).origin;
    return origin.x == 0 && origin.y == 0;
}

// The layer's update procedure.
static void update(Layer* layer, GContext* ctx) {
    GRect bounds = layer_get_bounds(layer);
    if (!at_rest(layer) || !frame_cache_draw(s_cache, ctx)) {
        // Sliding, no copy yet, or no room for one: draw it all, then try to
        // keep it.
        draw_dial(ctx, bounds);
        if (at_rest(layer)) {
            frame_cache_destroy(s_cache);
            s_cache = frame_cache_create(ctx, KEEP_FREE);
        }
    }
    draw_hands(ctx, bounds);
}

// Call it when the dial itself changes: a new day, the battery, a setting.
static void dial_changed(Layer* layer) {
    frame_cache_destroy(s_cache);
    s_cache = NULL;
    layer_mark_dirty(layer);
}

// Call it when the window unloads.
static void unload(void) {
    frame_cache_destroy(s_cache);
    s_cache = NULL;
}
```

When there is no room for the copy, `frame_cache_create` returns `NULL` and
the dial is drawn on every tick, as it would be without the library.

## Update one piece

When only the date changes, or the battery, there is no need to draw the
whole dial again. Put the copy back, draw that piece, and take a new copy.
This goes with the code above:

<!-- recipe: update-one-piece -->
```c
// Set it when the date changes, and mark the layer dirty.
static bool s_date_changed;

// Call it first in the update procedure, before the copy is put back.
static void refresh_date(const Layer* layer, GContext* ctx, GRect bounds) {
    if (!at_rest(layer)) {
        return; // it is drawn again when the window stops
    }
    if (s_date_changed && frame_cache_draw(s_cache, ctx)) {
        // The dial without its hands: draw the new date over the old one, and
        // copy it again.
        draw_date(ctx, bounds);
        frame_cache_destroy(s_cache);
        s_cache = frame_cache_create(ctx, KEEP_FREE);
    }
    s_date_changed = false;
}
```

`draw_date` must fill its own background first, or the old date shows under
the new one. `draw_dial` draws the date too, for when there is no copy.

There is still a single copy in memory. Keeping one for each piece would not
erase what moves, and would need the pieces put back in the right order.

## How much to keep free

`keep_free` is the heap that must be left once the copy is made. Set it to
what you allocate while drawing over the copy:

- An fctx context needs half a byte a pixel, or a bit on black and white
  watches: see [its drawing buffer](../pebble-fctx/memory.md#the-drawing-buffer).
- The SDK's own lines, circles and text need little: a few KB is plenty.

## When to use it

- **Seconds hands and animations**, where most of the screen stays the same.
- **Flat colors.** On color watches each row is kept as runs of one color, 2
  bytes a run. Photos and dithered pictures don't compress: they are kept as
  they are, a byte a pixel, which is often more than the heap has.
- **Text over a drawn dial.** Pebble has no partial redraw: when any layer is
  marked dirty, the whole window is drawn again. Changing the text of a
  `TextLayer` also runs the dial's update procedure. Keep the `TextLayer` above
  the dial's layer, so that it stays out of the copy.

It is not worth it for a watchface that is quick to draw, such as one made only
of `TextLayer`, or that changes everywhere on every tick.

## What it costs

The copy of a full dial from the Ultra watchface:

| Screen | As it is | Compressed |
|---|---|---|
| emery, plain ring | 45.6 KB | 8.2 KB |
| emery, dive ring | 45.6 KB | 10.0 KB |
| basalt, plain ring | 24.2 KB | 4.0 KB |
| basalt, dive ring | 24.2 KB | 5.2 KB |

Anti-aliased edges add runs, so a busy dial takes more. Black and white
screens are copied as they are: 3.4 KB on aplite, diorite and
flint.

The code adds about 430 bytes to a color app, 190 to a black and white one.

## Good to know

- It copies **the whole screen**, not a layer. Layers underneath are in the
  copy, so a change in one of them doesn't show until you take a new copy. Put
  layers that update on their own above it: they are drawn after it, as usual.
- When the dial changes, destroy the copy, or the old one comes back. If only
  one piece changes, [update that piece](#update-one-piece) instead.
- **Use the copy only when the window is at rest.** An animated
  `window_stack_push` over another window, or an animated pop back to yours,
  draws it while it slides in. A copy taken then holds the shifted screen, with
  the other window in it, and is put back like that every time. A good copy put
  back then fills the screen at once: the dial jumps in instead of sliding.
  `at_rest` in the [recipe](#a-cached-dial) checks for both, and the dial is
  drawn whole until the window stops. The first window of an app does not slide
  in, so a watchface with a single window is not affected.
- See the [API](api.md) and the [changelog](changelog.md).
