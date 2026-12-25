---
title: API reference
parent: pebble-frame-cache
nav_order: 1
---

# frame_cache.h

```c
#include <@pblkit/pebble-frame-cache/frame_cache.h>
```

The library version is `FRAME_CACHE_VERSION`, `0xMMmmpp`.

## frame_cache_create

```c
FrameCache* frame_cache_create(GContext* ctx, size_t keep_free);
```

Copies the screen as drawn so far. Call it in the update procedure, after
what stays and before what moves. Free the copy with
[`frame_cache_destroy`](#frame_cache_destroy).

Returns `NULL`, and changes nothing, when:

- the copy would leave less than `keep_free` bytes of heap, or there is no
  single free block large enough for it;
- the frame buffer could not be captured, because something else holds it.

It needs no memory beyond the copy itself.

## frame_cache_draw

```c
bool frame_cache_draw(const FrameCache* cache, GContext* ctx);
```

Puts the copy back over the whole screen, whatever the layer's frame. The
copy can be drawn any number of times.

Returns `false`, having drawn nothing, when `cache` is `NULL` or the frame
buffer could not be captured.

## frame_cache_destroy

```c
void frame_cache_destroy(FrameCache* cache);
```

Frees the copy. `NULL` is fine. Set your pointer to `NULL` afterwards, so that
`frame_cache_draw` does not use it.
