#include "frame_cache.h"

struct FrameCache {
    bool runs; // data is (length, color) pairs, else the pixels
    uint8_t data[];
};

#ifdef PBL_COLOR

// The visible pixels of every row into out, unless it is NULL, as they are or
// as runs, none across a row's end. Returns their size. Rows are clipped on
// round screens.
static size_t pack(GBitmap* fb, bool runs, uint8_t* out) {
    int rows = gbitmap_get_bounds(fb).size.h;
    size_t size = 0;
    for (int y = 0; y < rows; y++) {
        GBitmapDataRowInfo row = gbitmap_get_data_row_info(fb, y);
        if (!runs) {
            size_t n = row.max_x - row.min_x + 1;
            if (out) {
                memcpy(out + size, row.data + row.min_x, n);
            }
            size += n;
            continue;
        }
        for (int x = row.min_x; x <= row.max_x; size += 2) {
            int n = 1;
            while (n < 255 && x + n <= row.max_x && row.data[x + n] == row.data[x]) {
                n++;
            }
            if (out) {
                out[size] = n;
                out[size + 1] = row.data[x];
            }
            x += n;
        }
    }
    return size;
}

static void unpack(GBitmap* fb, bool runs, const uint8_t* p) {
    int rows = gbitmap_get_bounds(fb).size.h;
    for (int y = 0; y < rows; y++) {
        GBitmapDataRowInfo row = gbitmap_get_data_row_info(fb, y);
        if (!runs) {
            size_t n = row.max_x - row.min_x + 1;
            memcpy(row.data + row.min_x, p, n);
            p += n;
            continue;
        }
        for (int x = row.min_x; x <= row.max_x; p += 2) {
            memset(row.data + x, p[1], p[0]);
            x += p[0];
        }
    }
}

#else

// Black and white: about 3 KB as it is, and dithered grays would not compress.
static size_t pack(GBitmap* fb, bool runs, uint8_t* out) {
    size_t size = gbitmap_get_bytes_per_row(fb) * gbitmap_get_bounds(fb).size.h;
    if (out) {
        memcpy(out, gbitmap_get_data(fb), size);
    }
    return size;
}

static void unpack(GBitmap* fb, bool runs, const uint8_t* p) {
    memcpy(gbitmap_get_data(fb), p, pack(fb, false, NULL));
}

#endif

FrameCache* frame_cache_create(GContext* ctx, size_t keep_free) {
    GBitmap* fb = graphics_capture_frame_buffer(ctx);
    if (!fb) {
        return NULL;
    }
    bool runs = false;
    size_t size = pack(fb, false, NULL);
#ifdef PBL_COLOR
    // Photos and dithered pictures: runs can take twice the pixels' size.
    size_t runs_size = pack(fb, true, NULL);
    if (runs_size < size) {
        runs = true;
        size = runs_size;
    }
#endif
    size += sizeof(FrameCache);
    size_t available = heap_bytes_free();
    FrameCache* cache = NULL;
    if (available >= size && available - size >= keep_free) {
        cache = malloc(size);
    }
    if (cache) {
        cache->runs = runs;
        pack(fb, runs, cache->data);
    }
    graphics_release_frame_buffer(ctx, fb);
    return cache;
}

bool frame_cache_draw(const FrameCache* cache, GContext* ctx) {
    GBitmap* fb = cache ? graphics_capture_frame_buffer(ctx) : NULL;
    if (!fb) {
        return false;
    }
    unpack(fb, cache->runs, cache->data);
    graphics_release_frame_buffer(ctx, fb);
    return true;
}

void frame_cache_destroy(FrameCache* cache) {
    free(cache);
}
