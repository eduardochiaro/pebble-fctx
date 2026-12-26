// Host tests for pebble-frame-cache: the screen comes back to the byte, the
// copy is as small as documented, and it gives up when the heap is short.
#include "frame_cache.h"

const char* stub_resources[] = { NULL }; // none used

static int s_failures;
#define CHECK(cond, ...) do { \
    if (!(cond)) { \
        fprintf(stderr, "%s:%d: ", __FILE__, __LINE__); \
        fprintf(stderr, __VA_ARGS__); \
        fputc('\n', stderr); \
        s_failures++; \
    } \
} while (0)

static size_t screen_bytes(GContext* ctx) {
    GBitmap* fb = stub_screen_bitmap(ctx);
    return (size_t)gbitmap_get_bytes_per_row(fb) * gbitmap_get_bounds(fb).size.h;
}

// The bytes a row shows: columns on color, 8 pixels each on black and white.
static void fill_row(GContext* ctx, int y, int from, int to, int (*value)(int x, int y)) {
    GBitmapDataRowInfo row = gbitmap_get_data_row_info(stub_screen_bitmap(ctx), y);
    int first = PBL_IF_COLOR_ELSE(row.min_x, 0);
    int last = PBL_IF_COLOR_ELSE(row.max_x, row.max_x / 8);
    for (int x = first > from ? first : from; x <= last && x < to; x++) {
        row.data[x] = value(x, y);
    }
}

static int flat(int x, int y) { return 0xC0; }
static int bands(int x, int y) { return 0xC0 | (y / 20 + x / 50) % 64; }
static int noise(int x, int y) { return 0xC0 | (x * 7 + y * 13 + x * y) % 64; }
static int checker(int x, int y) { return (x + y) & 1 ? 0xFF : 0xC0; }

static void paint(GContext* ctx, int (*value)(int x, int y)) {
    for (int y = 0; y < gbitmap_get_bounds(stub_screen_bitmap(ctx)).size.h; y++) {
        fill_row(ctx, y, 0, 1000, value);
    }
}

// The least free heap that makes a copy: its size.
static size_t cache_size(GContext* ctx) {
    size_t lo = 0, hi = 200000;
    while (lo < hi) {
        stub_heap_free = (lo + hi) / 2;
        FrameCache* c = frame_cache_create(ctx, 0);
        if (c) hi = stub_heap_free; else lo = stub_heap_free + 1;
        frame_cache_destroy(c);
    }
    stub_heap_free = SIZE_MAX;
    return lo;
}

static void check_screen(GSize size, bool round) {
    int (*pictures[])(int, int) = { flat, bands, noise, checker };
    size_t visible = 0;
    GContext* ctx = stub_screen_create(size, round, 0);
    GBitmap* fb = stub_screen_bitmap(ctx);
    for (int y = 0; y < size.h; y++) {
        GBitmapDataRowInfo row = gbitmap_get_data_row_info(fb, y);
        visible += row.max_x - row.min_x + 1;
    }
    visible = PBL_IF_COLOR_ELSE(visible, screen_bytes(ctx));
    uint8_t* before = malloc(screen_bytes(ctx));
    for (size_t i = 0; i < ARRAY_LENGTH(pictures); i++) {
        paint(ctx, pictures[i]);
        memcpy(before, gbitmap_get_data(fb), screen_bytes(ctx));
        FrameCache* cache = frame_cache_create(ctx, 0);
        CHECK(cache, "%dx%d picture %d: no cache", size.w, size.h, (int)i);
        CHECK(!memcmp(before, gbitmap_get_data(fb), screen_bytes(ctx)), "creating changed the screen");
        // Draw over it, and put it back, twice: the cache is not used up.
        for (int n = 0; n < 2; n++) {
            paint(ctx, i == 2 ? flat : noise);
            CHECK(frame_cache_draw(cache, ctx), "not drawn");
            CHECK(!memcmp(before, gbitmap_get_data(fb), screen_bytes(ctx)), "%dx%d picture %d differs", size.w, size.h, (int)i);
        }
        frame_cache_destroy(cache);
        size_t bytes = cache_size(ctx);
        CHECK(bytes <= visible + 4, "%dx%d picture %d: %d bytes for %d visible", size.w, size.h, (int)i, (int)bytes, (int)visible);
#ifdef PBL_COLOR
        if (pictures[i] == flat) {
            // One run a row, one more every 255 pixels.
            size_t runs = 0;
            for (int y = 0; y < size.h; y++) {
                GBitmapDataRowInfo row = gbitmap_get_data_row_info(fb, y);
                runs += (row.max_x - row.min_x + 1 + 254) / 255;
            }
            CHECK(bytes >= 2 * runs && bytes <= 2 * runs + 4, "flat: %d bytes, %d runs", (int)bytes, (int)runs);
        }
#endif
    }
    free(before);
    stub_screen_destroy(ctx);
}

static void check_limits(void) {
    GContext* ctx = stub_screen_create(GSize(144, 168), false, 0);
    size_t size = cache_size(ctx);
    // keep_free, to the byte, and too large to add up.
    stub_heap_free = size + 5000;
    FrameCache* cache = frame_cache_create(ctx, 5000);
    CHECK(cache, "no cache with just enough heap");
    frame_cache_destroy(cache);
    CHECK(!frame_cache_create(ctx, 5001), "keep_free not kept");
    CHECK(!frame_cache_create(ctx, SIZE_MAX), "keep_free overflows");
    stub_heap_free = SIZE_MAX;

    // The frame buffer is released each time, and one in use is left alone.
    cache = frame_cache_create(ctx, 0);
    GBitmap* fb = graphics_capture_frame_buffer(ctx);
    CHECK(fb, "still captured");
    CHECK(!frame_cache_create(ctx, 0), "copied a captured screen");
    CHECK(!frame_cache_draw(cache, ctx), "drew on a captured screen");
    graphics_release_frame_buffer(ctx, fb);
    CHECK(!frame_cache_draw(NULL, ctx), "drew nothing");
    CHECK(frame_cache_draw(cache, ctx), "not drawn after the release");
    frame_cache_destroy(cache);
    frame_cache_destroy(NULL);
    stub_screen_destroy(ctx);
}

// The docs recipes (docs/pebble-frame-cache/index.md), on a dial with a date
// and hands over it. Counts how often the dial is drawn whole.
#define PBL_DISPLAY_WIDTH 144
#define PBL_DISPLAY_HEIGHT 168
static int s_dials, s_hand_x, s_date;
static void layer_mark_dirty(Layer* layer) {}
typedef Layer Window; // here a window is its root layer
static Window* layer_get_window(const Layer* layer) { return layer->parent; }
static Layer* window_get_root_layer(Window* window) { return window; }
static int date_pixels(int x, int y) { return 0xC0 | (s_date * 5 + x) % 64; }
static void draw_date(GContext* ctx, GRect bounds) {
    for (int y = 60; y < 80; y++) { // the hands cross it
        fill_row(ctx, y, 4, 12, date_pixels);
    }
}
static void draw_dial(GContext* ctx, GRect bounds) {
    s_dials++;
    paint(ctx, bands);
    draw_date(ctx, bounds);
}
static void draw_hands(GContext* ctx, GRect bounds) {
    for (int y = 40; y < 100; y++) {
        fill_row(ctx, y, s_hand_x, s_hand_x + 3, flat);
    }
}

// recipe: cached-dial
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
// end recipe

// recipe: update-one-piece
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
// end recipe

static void check_recipes(void) {
    GRect bounds = GRect(0, 0, PBL_DISPLAY_WIDTH, PBL_DISPLAY_HEIGHT);
    Layer root = { .frame = bounds, .bounds = bounds };
    Layer layer = { .parent = &root, .frame = bounds, .bounds = bounds };
    GContext* cached = stub_screen_create(bounds.size, false, 0);
    GContext* plain = stub_screen_create(bounds.size, false, 0);
    for (int tick = 0; tick < 10; tick++) {
        s_hand_x = tick;
        stub_heap_free = 60000;
        if (tick == 2 || tick == 7) {
            s_date++; // drawn into the copy: the dial is not drawn again
            s_date_changed = true;
        }
        refresh_date(&layer, cached, bounds);
        update(&layer, cached);
        CHECK(s_dials == (tick < 5 ? 1 : 2), "tick %d: %d dials", tick, s_dials);
        if (tick == 4) {
            dial_changed(&layer);
        }
        paint(plain, bands);
        draw_date(plain, bounds);
        draw_hands(plain, bounds);
        CHECK(!memcmp(gbitmap_get_data(stub_screen_bitmap(cached)), gbitmap_get_data(stub_screen_bitmap(plain)), screen_bytes(plain)),
              "tick %d differs from a full redraw", tick);
    }
    // While the window slides, no copy is taken and a new date has to wait.
    FrameCache* before = s_cache;
    root.frame.origin.x = PBL_DISPLAY_WIDTH - 1;
    s_date_changed = true;
    refresh_date(&layer, cached, bounds);
    CHECK(s_cache == before && s_date_changed, "date copied while sliding");
    s_dials = 0;
    update(&layer, cached);
    CHECK(s_dials == 1 && s_cache == before, "copy used while sliding");
    dial_changed(&layer);
    update(&layer, cached);
    CHECK(!s_cache, "dial copied while sliding");
    root.frame.origin.x = 0;
    update(&layer, cached);
    CHECK(s_cache, "no copy at rest");
    unload();
    // Without room, the dial is drawn every time.
    s_dials = 0;
    stub_heap_free = 4000;
    for (int tick = 0; tick < 3; tick++) {
        s_date++;
        s_date_changed = true;
        refresh_date(&layer, cached, bounds);
        update(&layer, cached);
        paint(plain, bands);
        draw_date(plain, bounds);
        draw_hands(plain, bounds);
        CHECK(!memcmp(gbitmap_get_data(stub_screen_bitmap(cached)), gbitmap_get_data(stub_screen_bitmap(plain)), screen_bytes(plain)),
              "date %d differs without room", s_date);
    }
    CHECK(s_dials == 3 && !s_cache, "%d dials without room", s_dials);
    stub_heap_free = SIZE_MAX;
    stub_screen_destroy(cached);
    stub_screen_destroy(plain);
}

int main(void) {
    check_screen(GSize(144, 168), false);
    check_screen(GSize(200, 228), false);
#ifdef PBL_COLOR
    check_screen(GSize(180, 180), true);
    check_screen(GSize(260, 260), true); // rows over 255 pixels: two runs
#endif
    check_limits();
    check_recipes();
    CHECK(stub_bitmap_count == 0, "%d bitmaps leaked", stub_bitmap_count);
    if (!s_failures) {
        printf("ok: frame cache, %s\n", PBL_IF_COLOR_ELSE("color", "black and white"));
    }
    return s_failures ? 1 : 0;
}
