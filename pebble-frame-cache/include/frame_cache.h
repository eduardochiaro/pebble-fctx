#pragma once
#include "pebble.h"

#define FRAME_CACHE_VERSION 0x010000 // 1.0.0

// A copy of the whole screen: compressed on color watches, as it is on black
// and white ones.
typedef struct FrameCache FrameCache;

// Copies the screen as drawn so far. Call it in the update procedure, after
// what stays and before what moves. NULL if the copy would leave less than
// keep_free bytes of heap, or the frame buffer could not be captured.
FrameCache* frame_cache_create(GContext* ctx, size_t keep_free);

// Puts the copy back over the whole screen. False if cache is NULL or the
// frame buffer could not be captured: nothing was drawn.
bool frame_cache_draw(const FrameCache* cache, GContext* ctx);

// NULL is fine.
void frame_cache_destroy(FrameCache* cache);
