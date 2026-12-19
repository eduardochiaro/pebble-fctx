#include "pebble.h"
#include <math.h>

size_t stub_bitmap_limit;
int stub_bitmap_count;

struct GBitmap {
    GSize size;
    GBitmapFormat format;
    uint16_t stride;
    uint8_t* data;
    int16_t* row_min; // circular: visible columns per row, else NULL
    int16_t* row_max;
};

struct GContext {
    GBitmap* fb;
    bool captured;
};

bool grect_equal(const GRect* a, const GRect* b) {
    return a->origin.x == b->origin.x && a->origin.y == b->origin.y &&
           a->size.w == b->size.w && a->size.h == b->size.h;
}

void grect_clip(GRect* r, const GRect* c) {
    int x0 = r->origin.x > c->origin.x ? r->origin.x : c->origin.x;
    int y0 = r->origin.y > c->origin.y ? r->origin.y : c->origin.y;
    int x1 = r->origin.x + r->size.w < c->origin.x + c->size.w ? r->origin.x + r->size.w : c->origin.x + c->size.w;
    int y1 = r->origin.y + r->size.h < c->origin.y + c->size.h ? r->origin.y + r->size.h : c->origin.y + c->size.h;
    *r = GRect(x0, y0, x1 > x0 ? x1 - x0 : 0, y1 > y0 ? y1 - y0 : 0);
}

static uint16_t stride_for(GSize size, GBitmapFormat format) {
    if (format == GBitmapFormat1Bit) {
        return (size.w + 31) / 32 * 4; // word aligned rows, as on the watch
    }
    return size.w;
}

GBitmap* gbitmap_create_blank(GSize size, GBitmapFormat format) {
    uint16_t stride = stride_for(size, format);
    size_t bytes = (size_t)stride * size.h;
    if (stub_bitmap_limit && bytes > stub_bitmap_limit) {
        return NULL;
    }
    GBitmap* b = calloc(1, sizeof(GBitmap));
    b->size = size;
    b->format = format;
    b->stride = stride;
    b->data = calloc(1, bytes);
    if (format == GBitmapFormat8BitCircular) {
        // Visible columns of a circle inscribed in the bitmap.
        b->row_min = malloc(size.h * sizeof(int16_t));
        b->row_max = malloc(size.h * sizeof(int16_t));
        double r = size.w / 2.0;
        for (int y = 0; y < size.h; ++y) {
            double dy = y + 0.5 - size.h / 2.0;
            double half = sqrt(fmax(0, r * r - dy * dy));
            b->row_min[y] = (int16_t)floor(r - half + 0.5);
            b->row_max[y] = (int16_t)(size.w - 1 - b->row_min[y]);
        }
    }
    ++stub_bitmap_count;
    return b;
}

void gbitmap_destroy(GBitmap* b) {
    if (!b) return;
    free(b->data);
    free(b->row_min);
    free(b->row_max);
    free(b);
    --stub_bitmap_count;
}

uint8_t* gbitmap_get_data(const GBitmap* b) { return b->data; }
uint16_t gbitmap_get_bytes_per_row(const GBitmap* b) { return b->stride; }
GRect gbitmap_get_bounds(const GBitmap* b) { return GRect(0, 0, b->size.w, b->size.h); }
GBitmapFormat gbitmap_get_format(const GBitmap* b) { return b->format; }

GBitmapDataRowInfo gbitmap_get_data_row_info(const GBitmap* b, uint16_t y) {
    if (y >= b->size.h) {
        fprintf(stderr, "gbitmap_get_data_row_info: row %d out of %d\n", y, b->size.h);
        abort();
    }
    GBitmapDataRowInfo info = { b->data + y * b->stride, 0, b->size.w - 1 };
    if (b->row_min) {
        info.min_x = b->row_min[y];
        info.max_x = b->row_max[y];
    }
    return info;
}

GBitmap* graphics_capture_frame_buffer(GContext* ctx) {
    if (ctx->captured) {
        return NULL; // as on the watch: one capture at a time
    }
    ctx->captured = true;
    return ctx->fb;
}

bool graphics_release_frame_buffer(GContext* ctx, GBitmap* fb) {
    if (!ctx->captured || fb != ctx->fb) {
        fprintf(stderr, "graphics_release_frame_buffer: not captured\n");
        abort();
    }
    ctx->captured = false;
    return true;
}

GContext* stub_screen_create(GSize size, bool round, uint8_t background) {
    GContext* ctx = calloc(1, sizeof(GContext));
#ifdef PBL_COLOR
    ctx->fb = gbitmap_create_blank(size, round ? GBitmapFormat8BitCircular : GBitmapFormat8Bit);
    memset(ctx->fb->data, background, (size_t)ctx->fb->stride * size.h);
#else
    (void)round;
    ctx->fb = gbitmap_create_blank(size, GBitmapFormat1Bit);
    memset(ctx->fb->data, background ? 0xFF : 0x00, (size_t)ctx->fb->stride * size.h);
#endif
    return ctx;
}

void stub_screen_destroy(GContext* ctx) {
    gbitmap_destroy(ctx->fb);
    free(ctx);
}

GBitmap* stub_screen_bitmap(GContext* ctx) { return ctx->fb; }

// ponytail: libm, not the watch's table; can differ from the device by 1.
int32_t sin_lookup(int32_t angle) {
    return (int32_t)lround(sin(angle * 2 * M_PI / TRIG_MAX_ANGLE) * TRIG_MAX_RATIO);
}

int32_t cos_lookup(int32_t angle) {
    return (int32_t)lround(cos(angle * 2 * M_PI / TRIG_MAX_ANGLE) * TRIG_MAX_RATIO);
}

ResHandle resource_get_handle(uint32_t resource_id) { return stub_resources[resource_id]; }

size_t resource_size(ResHandle h) {
    FILE* f = fopen(h, "rb");
    if (!f) {
        fprintf(stderr, "cannot open resource %s\n", h);
        abort();
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fclose(f);
    return (size_t)n;
}

size_t resource_load_byte_range(ResHandle h, uint32_t start, uint8_t* buffer, size_t num_bytes) {
    FILE* f = fopen(h, "rb");
    if (!f) return 0;
    fseek(f, start, SEEK_SET);
    size_t n = fread(buffer, 1, num_bytes, f);
    fclose(f);
    return n;
}

size_t resource_load(ResHandle h, uint8_t* buffer, size_t max_length) {
    return resource_load_byte_range(h, 0, buffer, max_length);
}

// pebble-utf8 ships ARM binaries only: same contract, host build.
uint16_t utf8_decode_byte(uint8_t byte, uint16_t* state, uint16_t* cp) {
    // state: number of continuation bytes still expected.
    if (*state == 0) {
        if (byte < 0x80) { *cp = byte; return 0; }
        if ((byte & 0xE0) == 0xC0) { *cp = byte & 0x1F; *state = 1; return 1; }
        if ((byte & 0xF0) == 0xE0) { *cp = byte & 0x0F; *state = 2; return 2; }
        return *state = 0xFFFF; // 4 byte sequences are outside uint16_t
    }
    if (*state == 0xFFFF || (byte & 0xC0) != 0x80) {
        *state = (byte & 0xC0) == 0x80 ? 0xFFFF : 0;
        return *state ? *state : utf8_decode_byte(byte, state, cp);
    }
    *cp = (*cp << 6) | (byte & 0x3F);
    return --*state;
}

GRect layer_get_frame(const Layer* layer) { return layer->frame; }
GRect layer_get_bounds(const Layer* layer) { return layer->bounds; }

// Like the firmware: both origins of every layer up to the root.
GPoint layer_convert_point_to_screen(const Layer* layer, GPoint point) {
    for (; layer; layer = layer->parent) {
        point.x += layer->frame.origin.x + layer->bounds.origin.x;
        point.y += layer->frame.origin.y + layer->bounds.origin.y;
    }
    return point;
}
