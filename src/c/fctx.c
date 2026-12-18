
#include "fctx.h"
#include "ffont.h"
#include <stdlib.h>
#include <string.h>
#include <pebble-utf8/pebble-utf8.h>

/*
 * Credit where credit is due:
 *
 * The functions floor_div_mod, edge_init, and edge_step
 * are derived from Chris Hecker's "Perspective Texture Mapping"
 * series of articles in Game Developer Magazine (1995).  See
 * http://chrishecker.com/Miscellaneous_Technical_Articles
 *
 * The functions plot_edge_aa and end_fill_aa are derived
 * from:
 *   Scanline edge-flag algorithm for antialiasing
 *   Copyright (c) 2005-2007 Kiia Kallio <kkallio@uiah.fi>
 *   http://mlab.uiah.fi/~kkallio/antialiasing/
 *
 * The Edge Flag algorithm as used in both the black & white and
 * antialiased rendering functions here was presented by Bryan D. Ackland
 * and Neil H. Weste in "The Edge Flag Algorithm-A Fill Method for
 * Raster Scan Displays" (January 1981).
 *
 * The bezier segment count uses Wang's formula, from Shiaw-Ling Wang's
 * "Computing the number of segments needed to approximate a Bezier curve"
 * (via Ron Goldman, "Pyramid Algorithms", 2003).
 *
 */

static inline int32_t min32(int32_t a, int32_t b) { return a < b ? a : b; }
static inline int32_t max32(int32_t a, int32_t b) { return a > b ? a : b; }

// --------------------------------------------------------------------------
// Edge stepping, shared between BW and AA.
// --------------------------------------------------------------------------

// Floor division for a positive denominator. 64 bit so that edges of
// shapes far off screen do not overflow.
static void floor_div_mod(int64_t numerator, int32_t denominator, int32_t* floor, int32_t* mod) {
    int64_t q = numerator / denominator;
    int64_t r = numerator % denominator;
    if (r < 0) {
        --q;
        r += denominator;
    }
    *floor = (int32_t)q;
    *mod = (int32_t)r;
}

typedef struct Edge {
    int32_t x;
    int32_t xStep;
    int32_t numerator;
    int32_t denominator;
    int32_t errorTerm; // DDA info for x
    int32_t y;         // current y
    int32_t height;    // vertical count
} Edge;

// Sets up an edge from top to bottom (top->y <= bottom->y), scanning rows of
// `scale` fixed point units: whole pixels in BW (16), sub-pixels in AA (2).
static void edge_init(Edge* e, const FPoint* top, const FPoint* bottom, int32_t scale) {
    int32_t mod;
    floor_div_mod((int64_t)top->y + scale - 1, scale, &e->y, &mod);
    int32_t yEnd;
    floor_div_mod((int64_t)bottom->y + scale - 1, scale, &yEnd, &mod);
    e->height = yEnd - e->y;
    if (e->height > 0) {
        int64_t dN = bottom->y - top->y;
        int64_t dM = bottom->x - top->x;
        int64_t initialNumerator = dM * scale * e->y - dM * top->y + dN * top->x - 1 + dN * scale;
        floor_div_mod(initialNumerator, dN * scale, &e->x, &e->errorTerm);
        floor_div_mod(dM * scale, dN * scale, &e->xStep, &e->numerator);
        e->denominator = dN * scale;
    }
}

static inline void edge_step(Edge* e) {
    e->x += e->xStep;
    ++e->y;
    --e->height;
    e->errorTerm += e->numerator;
    if (e->errorTerm >= e->denominator) {
        ++e->x;
        e->errorTerm -= e->denominator;
    }
}

// Same as calling edge_step n times.
static void edge_skip(Edge* e, int32_t n) {
    e->x += e->xStep * n;
    e->y += n;
    e->height -= n;
    int32_t carry;
    floor_div_mod((int64_t)e->errorTerm + (int64_t)e->numerator * n, e->denominator, &carry, &e->errorTerm);
    e->x += carry;
}

// Sets up the edge from a to b, skipping rows above the screen.
static bool edge_begin(Edge* e, const FPoint* a, const FPoint* b, int32_t scale) {
    if (a->y > b->y) {
        edge_init(e, b, a, scale);
    } else {
        edge_init(e, a, b, scale);
    }
    if (e->height > 0 && e->y < 0) {
        edge_skip(e, min32(-e->y, e->height));
    }
    return e->height > 0;
}

static inline void grow_extent(FContext* fctx, fixed_t x0, fixed_t y0, fixed_t x1, fixed_t y1) {
    if (x0 < fctx->extent_min.x) fctx->extent_min.x = x0;
    if (y0 < fctx->extent_min.y) fctx->extent_min.y = y0;
    if (x1 > fctx->extent_max.x) fctx->extent_max.x = x1;
    if (y1 > fctx->extent_max.y) fctx->extent_max.y = y1;
}

// --------------------------------------------------------------------------
// BW - black and white drawing with 1 bit-per-pixel flag buffer.
// --------------------------------------------------------------------------

// Toggles the flag at (x, y). Flags left of the buffer land in column 0.
static inline void plot_pixel_bw(uint8_t* data, int16_t stride, GSize size, int32_t x, int32_t y) {
    if (y < 0 || y >= size.h) {
        return;
    }
    if (x < 0) {
        x = 0;
    }
    if (x < size.w) {
        data[y * stride + x / 8] ^= 1 << (x % 8);
    }
}

static void plot_edge_bw(FContext* fctx, const FPoint* a, const FPoint* b) {
    Edge edge;
    if (!edge_begin(&edge, a, b, FIXED_POINT_SCALE)) {
        return;
    }
    uint8_t* data = gbitmap_get_data(fctx->flag_buffer);
    int16_t stride = gbitmap_get_bytes_per_row(fctx->flag_buffer);
    GSize size = fctx->flag_bounds.size;
    while (edge.height > 0 && edge.y < size.h) {
        plot_pixel_bw(data, stride, size, edge.x, edge.y);
        edge_step(&edge);
    }
}

static void plot_circle_bw(FContext* fctx, const FPoint* fc, fixed_t fr) {
    uint8_t* data = gbitmap_get_data(fctx->flag_buffer);
    int16_t stride = gbitmap_get_bytes_per_row(fctx->flag_buffer);
    GSize size = fctx->flag_bounds.size;

    int32_t r = fr >> FIXED_POINT_SHIFT;
    int32_t cx = fc->x >> FIXED_POINT_SHIFT;
    int32_t cy = fc->y >> FIXED_POINT_SHIFT;

    int32_t x = r - 1;
    int32_t y = 0;
    int32_t E = 1 - 2*r;
    while (x >= y) {

        plot_pixel_bw(data, stride, size, cx-x-1, cy+y);
        plot_pixel_bw(data, stride, size, cx+x+1, cy+y);
        plot_pixel_bw(data, stride, size, cx-x-1, cy-y-1);
        plot_pixel_bw(data, stride, size, cx+x+1, cy-y-1);

        E += 4*y + 4;
        if (E > 0) {

            /* Only plot the diagonally reflected octants when we
             * are going to step in x (but before the step).
             * This way, we only plot the one, maximal span
             * for each reflected row.
             * Also, do not plot these octants when x==y,
             * since that would double-plot the same points, which,
             * with the edge-flag algorithm, complete erases the span!
             */
            if (x != y) {
                plot_pixel_bw(data, stride, size, cx-y-1, cy+x);
                plot_pixel_bw(data, stride, size, cx+y+1, cy+x);
                plot_pixel_bw(data, stride, size, cx-y-1, cy-x-1);
                plot_pixel_bw(data, stride, size, cx+y+1, cy-x-1);
            }

            E += -4*x;
            --x;
        }
        ++y;
    }
}

static void end_fill_bw(FContext* fctx) {

    uint8_t color;
#ifdef PBL_COLOR
    color = fctx->fill_color.argb;
#else
    uint8_t gray = 0;
    if (gcolor_equal(fctx->fill_color, GColorWhite)) {
        color = 0xff;
    } else if (gcolor_equal(fctx->fill_color, GColorBlack)) {
        color = 0x00;
    } else {
        gray = 0b01010101;
        color = gray;
    }
#endif

    GSize size = fctx->flag_bounds.size;
    int16_t ox = fctx->flag_bounds.origin.x;
    int16_t oy = fctx->flag_bounds.origin.y;
    int16_t rowMin = max32(FIXED_TO_INT(fctx->extent_min.y), 0);
    int16_t rowMax = min32(FIXED_TO_INT(fctx->extent_max.y), size.h - 1);
    int16_t colMin = max32(FIXED_TO_INT(fctx->extent_min.x), 0);
    int16_t colMax = min32(FIXED_TO_INT(fctx->extent_max.x), size.w - 1);

    GBitmap* fb = graphics_capture_frame_buffer(fctx->gctx);
    if (!fb) {
        return;
    }
    uint8_t* flags = gbitmap_get_data(fctx->flag_buffer);
    int16_t stride = gbitmap_get_bytes_per_row(fctx->flag_buffer);

    for (int16_t row = rowMin; row <= rowMax; ++row) {
        int16_t sy = row + oy;
#ifdef PBL_BW
        if (gray) {
            color = (sy & 1) ? gray : ~gray;
        }
#endif
        GBitmapDataRowInfo fbRow = gbitmap_get_data_row_info(fb, sy);
        // The on-screen columns of this row, in buffer coordinates.
        int16_t spanMin = fbRow.min_x - ox;
        int16_t spanMax = fbRow.max_x - ox;
        uint8_t* src = flags + row * stride;
        bool inside = false;
        int16_t col;
        for (col = colMin; col <= colMax; ++col) {
            uint8_t mask = 1 << (col % 8);
            if (src[col / 8] & mask) {
                inside = !inside;
                src[col / 8] &= ~mask;
            }
            if (inside && col >= spanMin && col <= spanMax) {
                int16_t sx = col + ox;
#ifdef PBL_COLOR
                fbRow.data[sx] = color;
#else
                uint8_t m = 1 << (sx % 8);
                fbRow.data[sx / 8] = (color & m) | (fbRow.data[sx / 8] & ~m);
#endif
            }
        }
        // An edge just right of the extent leaves its flag here: clear it.
        if (col < size.w) {
            src[col / 8] &= ~(1 << (col % 8));
        }
    }

    graphics_release_frame_buffer(fctx->gctx, fb);

}

// --------------------------------------------------------------------------
// AA - anti-aliased drawing with a flag buffer of sub-pixel rows.
// --------------------------------------------------------------------------

#ifdef PBL_COLOR

// 4x4 sub-pixels by default; build with FCTX_AA_8X8 defined for 8x8, which
// takes twice the buffer for output that is hard to tell apart.
#ifndef FCTX_AA_8X8
// 4x4 sub-pixels, 4 flag bits per pixel: half the buffer of 8x8.
#define SUBPIXEL_COUNT 4
#define SUBPIXEL_SHIFT 2
static const int32_t k_sampling_offsets[SUBPIXEL_COUNT] = {
    1, 3, 0, 2 // 1/4ths
};
#else
// 8x8 sub-pixels, 8 flag bits (one byte) per pixel.
#define SUBPIXEL_COUNT 8
#define SUBPIXEL_SHIFT 3
static const int32_t k_sampling_offsets[SUBPIXEL_COUNT] = {
    2, 7, 4, 1, 6, 3, 0, 5 // 1/8ths
};
#endif

/*
 * FPoint is at a scale factor of 16.  Treating FPoint coordinates as having
 * a scale factor of 16 / SUBPIXEL_COUNT, we scan in sub-pixel coordinates,
 * with sub-sub-pixel correct endpoints.
 */
#define FIXED_POINT_SCALE_AA (FIXED_POINT_SCALE / SUBPIXEL_COUNT)
#define FIXED_POINT_SHIFT_AA (FIXED_POINT_SHIFT - SUBPIXEL_SHIFT)

static bool s_aa_enabled = true;

#ifndef FCTX_AA_8X8
// Flags live in a 1 bit bitmap 4x as wide as the buffer: pixel x is the
// nibble at bit 4x.
static inline void flag_row_aa(FContext* fctx, int32_t y, uint8_t** data, int16_t* min_x, int16_t* max_x) {
    *data = gbitmap_get_data(fctx->flag_buffer) + y * gbitmap_get_bytes_per_row(fctx->flag_buffer);
    *min_x = 0;
    *max_x = fctx->flag_bounds.size.w - 1;
}
static inline void toggle_flag_aa(uint8_t* data, int32_t x, int32_t ySub) {
    data[x >> 1] ^= (1 << ySub) << ((x & 1) * 4);
}
static inline uint8_t take_flags_aa(uint8_t* data, int32_t x) {
    int32_t shift = (x & 1) * 4;
    uint8_t v = (data[x >> 1] >> shift) & 0xF;
    data[x >> 1] &= ~(0xF << shift);
    return v;
}
#else
static inline void flag_row_aa(FContext* fctx, int32_t y, uint8_t** data, int16_t* min_x, int16_t* max_x) {
    GBitmapDataRowInfo row = gbitmap_get_data_row_info(fctx->flag_buffer, y);
    *data = row.data;
    *min_x = row.min_x;
    *max_x = row.max_x;
}
static inline void toggle_flag_aa(uint8_t* data, int32_t x, int32_t ySub) {
    data[x] ^= 1 << ySub;
}
static inline uint8_t take_flags_aa(uint8_t* data, int32_t x) {
    uint8_t v = data[x];
    data[x] = 0;
    return v;
}
#endif

// Toggles the flag for sub-pixel (x, y). Flags left of the row land on its
// first pixel.
static inline void plot_subpixel_aa(FContext* fctx, int32_t x, int32_t y) {
    if (y < 0) {
        return;
    }
    int32_t pixelY = y >> SUBPIXEL_SHIFT;
    if (pixelY >= fctx->flag_bounds.size.h) {
        return;
    }
    int32_t ySub = y & (SUBPIXEL_COUNT - 1);
    int32_t pixelX = (x + k_sampling_offsets[ySub]) >> SUBPIXEL_SHIFT;
    uint8_t* data;
    int16_t min_x, max_x;
    flag_row_aa(fctx, pixelY, &data, &min_x, &max_x);
    if (pixelX < min_x) {
        pixelX = min_x;
    }
    if (pixelX <= max_x) {
        toggle_flag_aa(data, pixelX, ySub);
    }
}

static void plot_edge_aa(FContext* fctx, const FPoint* a, const FPoint* b) {
    Edge edge;
    if (!edge_begin(&edge, a, b, FIXED_POINT_SCALE_AA)) {
        return;
    }
    int32_t end_y = fctx->flag_bounds.size.h * SUBPIXEL_COUNT;
    while (edge.height > 0 && edge.y < end_y) {
        plot_subpixel_aa(fctx, edge.x, edge.y);
        edge_step(&edge);
    }
}

static void plot_circle_aa(FContext* fctx, const FPoint* c, fixed_t r) {

    /* Throw away the extra fixed point precision and
     * work directly in subpixels.
     */
    r = r >> FIXED_POINT_SHIFT_AA;
    fixed_t cx = c->x >> FIXED_POINT_SHIFT_AA;
    fixed_t cy = c->y >> FIXED_POINT_SHIFT_AA;

    fixed_t m = r - 1;
    fixed_t n = 0;
    fixed_t E = 1 - 2*r;
    while (m >= n) {

        plot_subpixel_aa(fctx, cx-m-1, cy+n);
        plot_subpixel_aa(fctx, cx+m+1, cy+n);
        plot_subpixel_aa(fctx, cx-m-1, cy-n-1);
        plot_subpixel_aa(fctx, cx+m+1, cy-n-1);

        E += 4*n + 4;
        if (E > 0) {
            /* See plot_circle_bw. */
            if (m != n) {
                plot_subpixel_aa(fctx, cx-n-1, cy+m);
                plot_subpixel_aa(fctx, cx+n+1, cy+m);
                plot_subpixel_aa(fctx, cx-n-1, cy-m-1);
                plot_subpixel_aa(fctx, cx+n+1, cy-m-1);
            }

            E += -4*m;
            --m;
        }
        ++n;
    }
}

static void end_fill_aa(FContext* fctx) {

    GSize size = fctx->flag_bounds.size;
    int16_t ox = fctx->flag_bounds.origin.x;
    int16_t oy = fctx->flag_bounds.origin.y;
    int16_t rowMin = max32(FIXED_TO_INT(fctx->extent_min.y), 0);
    int16_t rowMax = min32(FIXED_TO_INT(fctx->extent_max.y), size.h - 1);
    int16_t colMin = FIXED_TO_INT(fctx->extent_min.x);
    int16_t colMax = FIXED_TO_INT(fctx->extent_max.x);

    GBitmap* fb = graphics_capture_frame_buffer(fctx->gctx);
    if (!fb) {
        return;
    }

    GColor8 d;
    GColor8 s = fctx->fill_color;
    int32_t bias = fctx->color_bias * SUBPIXEL_COUNT / 8;
    for (int16_t row = rowMin; row <= rowMax; ++row) {
        GBitmapDataRowInfo fbRow = gbitmap_get_data_row_info(fb, row + oy);
        uint8_t* src;
        int16_t flagMin, flagMax;
        flag_row_aa(fctx, row, &src, &flagMin, &flagMax);
        // Scan every flag of the extent; write only the on-screen columns.
        int16_t first = max32(colMin, flagMin);
        int16_t last = min32(colMax, flagMax);
        int16_t spanMin = fbRow.min_x - ox;
        int16_t spanMax = fbRow.max_x - ox;
        uint8_t* dest = fbRow.data + ox;

        uint8_t mask = 0;
        int16_t col;
        for (col = first; col <= last; ++col) {
            mask ^= take_flags_aa(src, col);
            if (col < spanMin || col > spanMax) {
                continue;
            }
            int32_t a = __builtin_popcount(mask) + bias;
            if (a >= SUBPIXEL_COUNT) {
                dest[col] = (dest[col] & 0xC0) | (s.argb & 0x3F);
            } else if (a > 0) {
                d.argb = dest[col];
                d.r = (s.r*a + d.r*(SUBPIXEL_COUNT - a) + SUBPIXEL_COUNT / 2) / SUBPIXEL_COUNT;
                d.g = (s.g*a + d.g*(SUBPIXEL_COUNT - a) + SUBPIXEL_COUNT / 2) / SUBPIXEL_COUNT;
                d.b = (s.b*a + d.b*(SUBPIXEL_COUNT - a) + SUBPIXEL_COUNT / 2) / SUBPIXEL_COUNT;
                dest[col] = d.argb;
            }
        }
        // An edge just right of the extent leaves its flag here: clear it.
        if (col <= flagMax) {
            take_flags_aa(src, col);
        }
    }

    graphics_release_frame_buffer(fctx->gctx, fb);

}

void fctx_enable_aa(bool enable) {
    s_aa_enabled = enable;
}

bool fctx_is_aa_enabled(void) {
    return s_aa_enabled;
}

#endif

// --------------------------------------------------------------------------
// Flag buffer allocation.
// --------------------------------------------------------------------------

// ponytail: one kept buffer; contexts of different sizes in turn reallocate.
static bool s_keep_buffer;
static GBitmap* s_kept_buffer;

static void clear_buffer(GBitmap* b) {
    GRect bounds = gbitmap_get_bounds(b);
    bool bits = gbitmap_get_format(b) == GBitmapFormat1Bit;
    for (int16_t y = 0; y < bounds.size.h; ++y) {
        GBitmapDataRowInfo r = gbitmap_get_data_row_info(b, y);
        if (bits) {
            memset(r.data + r.min_x / 8, 0, r.max_x / 8 - r.min_x / 8 + 1);
        } else {
            memset(r.data + r.min_x, 0, r.max_x - r.min_x + 1);
        }
    }
}

static GBitmap* buffer_create(GSize size, GBitmapFormat format) {
    GBitmap* b = s_kept_buffer;
    if (b) {
        s_kept_buffer = NULL;
        GRect bounds = gbitmap_get_bounds(b);
        if (gbitmap_get_format(b) == format && bounds.size.w == size.w && bounds.size.h == size.h) {
            return b;
        }
        gbitmap_destroy(b);
    }
    return gbitmap_create_blank(size, format);
}

static void buffer_destroy(GBitmap* b) {
    if (s_keep_buffer && !s_kept_buffer) {
        clear_buffer(b); // in case a fill was left unfinished
        s_kept_buffer = b;
    } else {
        gbitmap_destroy(b);
    }
}

void fctx_keep_buffer(bool keep) {
    s_keep_buffer = keep;
    if (!keep && s_kept_buffer) {
        gbitmap_destroy(s_kept_buffer);
        s_kept_buffer = NULL;
    }
}

// --------------------------------------------------------------------------
// Context and fill.
// --------------------------------------------------------------------------

static bool init_context(FContext* fctx, GContext* gctx, const GRect* rect) {
    memset(fctx, 0, sizeof(*fctx));
    fctx->fill_color = GColorWhite;
    fctx->transform_scale_from = FPointOne;
    fctx->transform_scale_to = FPointOne;

    GBitmap* frameBuffer = graphics_capture_frame_buffer(gctx);
    if (!frameBuffer) {
        APP_LOG(APP_LOG_LEVEL_ERROR, "fctx: cannot capture frame buffer");
        return false;
    }
    GRect screen = gbitmap_get_bounds(frameBuffer);
#if defined(PBL_COLOR) && defined(FCTX_AA_8X8)
    GBitmapFormat format = gbitmap_get_format(frameBuffer);
#endif
    graphics_release_frame_buffer(gctx, frameBuffer);

    GRect bounds = screen;
    if (rect) {
        bounds = *rect;
        grect_clip(&bounds, &screen);
    }
    if (bounds.size.w <= 0 || bounds.size.h <= 0) {
        return false;
    }
    fctx->flag_bounds = bounds;

#ifdef PBL_COLOR
    if (s_aa_enabled) {
#ifndef FCTX_AA_8X8
        fctx->flag_buffer = buffer_create(GSize(bounds.size.w * 4, bounds.size.h), GBitmapFormat1Bit);
#else
        // The whole screen uses the frame buffer's format, which is smaller
        // on chalk (circular rows); part of the screen is a plain rectangle.
        bool whole = grect_equal(&bounds, &screen);
        fctx->flag_buffer = buffer_create(bounds.size, whole ? format : GBitmapFormat8Bit);
#endif
        fctx->aa = (fctx->flag_buffer != NULL);
    }
#endif
    if (!fctx->flag_buffer) {
        // BW, or not enough heap to anti-alias: one bit per pixel.
        fctx->flag_buffer = buffer_create(bounds.size, GBitmapFormat1Bit);
    }
    if (!fctx->flag_buffer) {
        APP_LOG(APP_LOG_LEVEL_ERROR, "fctx: no memory for flag buffer");
        return false;
    }
    fctx->gctx = gctx;
    fctx->subpixel_adjust = -FIXED_POINT_SCALE / 2;
#ifdef PBL_COLOR
    if (fctx->aa) {
        fctx->subpixel_adjust = -FIXED_POINT_SCALE_AA / 2;
    }
#endif
    return true;
}

bool fctx_init_context(FContext* fctx, GContext* gctx) {
    return init_context(fctx, gctx, NULL);
}

bool fctx_init_context_rect(FContext* fctx, GContext* gctx, GRect rect) {
    return init_context(fctx, gctx, &rect);
}

void fctx_deinit_context(FContext* fctx) {
    if (fctx->flag_buffer) {
        buffer_destroy(fctx->flag_buffer);
        fctx->flag_buffer = NULL;
    }
    fctx->gctx = NULL;
}

void fctx_begin_fill(FContext* fctx) {
    // The extent is kept in buffer coordinates, starting empty.
    fctx->extent_max = FPointZero;
    fctx->extent_min = FPointI(fctx->flag_bounds.size.w, fctx->flag_bounds.size.h);

    fctx->path_init_point = FPointZero;
    fctx->path_cur_point = FPointZero;
}

// Screen coordinates to flag buffer coordinates.
static inline FPoint to_buffer(FContext* fctx, const FPoint* p) {
    return FPoint(p->x - INT_TO_FIXED(fctx->flag_bounds.origin.x),
                  p->y - INT_TO_FIXED(fctx->flag_bounds.origin.y));
}

void fctx_plot_edge(FContext* fctx, const FPoint* a, const FPoint* b) {
    if (!fctx->flag_buffer) {
        return;
    }
    FPoint la = to_buffer(fctx, a);
    FPoint lb = to_buffer(fctx, b);
    grow_extent(fctx, min32(la.x, lb.x), min32(la.y, lb.y), max32(la.x, lb.x), max32(la.y, lb.y));
#ifdef PBL_COLOR
    if (fctx->aa) {
        plot_edge_aa(fctx, &la, &lb);
        return;
    }
#endif
    plot_edge_bw(fctx, &la, &lb);
}

void fctx_plot_circle(FContext* fctx, const FPoint* c, fixed_t r) {
    if (!fctx->flag_buffer) {
        return;
    }
    FPoint lc = to_buffer(fctx, c);
    grow_extent(fctx, lc.x - r, lc.y - r, lc.x + r, lc.y + r);
#ifdef PBL_COLOR
    if (fctx->aa) {
        plot_circle_aa(fctx, &lc, r);
        return;
    }
#endif
    plot_circle_bw(fctx, &lc, r);
}

void fctx_end_fill(FContext* fctx) {
    if (!fctx->flag_buffer || !fctx->gctx) {
        return;
    }
#ifdef PBL_COLOR
    if (fctx->aa) {
        end_fill_aa(fctx);
        return;
    }
#endif
    end_fill_bw(fctx);
}

void fctx_set_fill_color(FContext* fctx, GColor c) {
    fctx->fill_color = c;
}

void fctx_set_color_bias(FContext* fctx, int16_t bias) {
    fctx->color_bias = bias;
}

void fctx_set_pivot(FContext* fctx, FPoint pivot) {
    fctx->transform_pivot = pivot;
}

void fctx_set_offset(FContext* fctx, FPoint offset) {
    fctx->transform_offset = offset;
}

void fctx_set_scale(FContext* fctx, FPoint scale_from, FPoint scale_to) {
    fctx->transform_scale_from = scale_from;
    fctx->transform_scale_to = scale_to;
}

void fctx_set_rotation(FContext* fctx, uint32_t rotation) {
    fctx->transform_rotation = rotation;
}

// --------------------------------------------------------------------------
// Transformed Drawing
// --------------------------------------------------------------------------

// Flattens a cubic bezier into n chords, n from Wang's formula so that every
// chord is within BEZIER_TOLERANCE of the curve: n = ceil(sqrt(3 M / (4 tol)))
// where M is the largest second difference of the control points (L1 norm, an
// upper bound of the Euclidean one). A loop rather than recursion: apps have
// only 2 KB of stack on the 64 KB watches.
#define BEZIER_TOLERANCE 2 // fixed point units: 1/8 pixel
#define BEZIER_MAX_SEGMENTS 64

static void bezier(FContext* fctx, const FPoint* p0, const FPoint* p) {
    const FPoint* p1 = p + 0;
    const FPoint* p2 = p + 1;
    const FPoint* p3 = p + 2;
    int32_t m = max32(abs(p0->x - 2*p1->x + p2->x) + abs(p0->y - 2*p1->y + p2->y),
                      abs(p1->x - 2*p2->x + p3->x) + abs(p1->y - 2*p2->y + p3->y));
    int32_t n = 1;
    while (n < BEZIER_MAX_SEGMENTS && 4 * BEZIER_TOLERANCE * n * n < 3 * m) {
        ++n;
    }

    int64_t n3 = (int64_t)n * n * n;
    FPoint prev = *p0;
    for (int32_t i = 1; i <= n; ++i) {
        FPoint cur = *p3;
        if (i < n) {
            int64_t t = i;
            int64_t u = n - i;
            int64_t b0 = u * u * u, b1 = 3 * u * u * t, b2 = 3 * u * t * t, b3 = t * t * t;
            cur.x = (b0 * p0->x + b1 * p1->x + b2 * p2->x + b3 * p3->x) / n3;
            cur.y = (b0 * p0->y + b1 * p1->y + b2 * p2->y + b3 * p3->y) / n3;
        }
        fctx_plot_edge(fctx, &prev, &cur);
        prev = cur;
    }
}

static void fctx_move_to_func(FContext* fctx, FPoint* params) {
    fctx->path_init_point = params[0];
    fctx->path_cur_point = params[0];
}

static void fctx_line_to_func(FContext* fctx, FPoint* params) {
    fctx_plot_edge(fctx, &fctx->path_cur_point, params + 0);
    fctx->path_cur_point = params[0];
}

static void fctx_curve_to_func(FContext* fctx, FPoint* params) {
    bezier(fctx, &fctx->path_cur_point, params);
    fctx->path_cur_point = params[2];
}

typedef void (*fctx_draw_cmd_func)(FContext* fctx, FPoint* params);

void fctx_transform_points(FContext* fctx, uint16_t pcount, FPoint* ppoints, FPoint* tpoints, FPoint advance) {

    bool rotate = (fctx->transform_rotation % TRIG_MAX_ANGLE) != 0;
    int64_t c = cos_lookup(fctx->transform_rotation);
    int64_t s = sin_lookup(fctx->transform_rotation);

    /* transform the parameters; 64 bit so that large shapes do not overflow */
    FPoint* src = ppoints;
    FPoint* dst = tpoints;
    FPoint* end = dst + pcount;
    while (dst != end) {
        int64_t x = (int64_t)(src->x - fctx->transform_pivot.x + advance.x) * fctx->transform_scale_to.x / fctx->transform_scale_from.x;
        int64_t y = (int64_t)(src->y - fctx->transform_pivot.y + advance.y) * fctx->transform_scale_to.y / fctx->transform_scale_from.y;
        if (rotate) {
            int64_t rx = (x * c - y * s) / TRIG_MAX_RATIO;
            y = (x * s + y * c) / TRIG_MAX_RATIO;
            x = rx;
        }
        dst->x = (fixed_t)x + fctx->transform_offset.x + fctx->subpixel_adjust;
        dst->y = (fixed_t)y + fctx->transform_offset.y + fctx->subpixel_adjust;
        ++src;
        ++dst;
    }
}

static void exec_draw_func(FContext* fctx, FPoint advance, fctx_draw_cmd_func func, FPoint* ppoints, uint16_t pcount) {
    FPoint tpoints[3];
    fctx_transform_points(fctx, pcount, ppoints, tpoints, advance);
    func(fctx, tpoints);
}

void fctx_move_to(FContext* fctx, FPoint p) {
    exec_draw_func(fctx, FPointZero, fctx_move_to_func, &p, 1);
}

void fctx_line_to(FContext* fctx, FPoint p) {
    exec_draw_func(fctx, FPointZero, fctx_line_to_func, &p, 1);
}

void fctx_curve_to(FContext* fctx, FPoint cp0, FPoint cp1, FPoint p) {
    FPoint points[3];
    points[0] = cp0;
    points[1] = cp1;
    points[2] = p;
    exec_draw_func(fctx, FPointZero, fctx_curve_to_func, points, 3);
}

void fctx_close_path(FContext* fctx) {
    fctx_plot_edge(fctx, &fctx->path_cur_point, &fctx->path_init_point);
    fctx->path_cur_point = fctx->path_init_point;
}

void fctx_draw_path_with_buffer(FContext* fctx, FPoint* points, FPoint* buffer, uint32_t num_points) {

    fctx_transform_points(fctx, num_points, points, buffer, FPointZero);
    for (uint32_t k = 0; k < num_points; ++k) {
        fctx_plot_edge(fctx, buffer+k, buffer+((k+1) % num_points));
    }
}

void fctx_draw_path(FContext* fctx, FPoint* points, uint32_t num_points) {

    // Small paths need no heap, which the flag buffer may have left short.
    // ponytail: 8 points (64 B); apps have only 2 KB of stack on 64 KB watches.
    FPoint stack_buffer[8];
    FPoint* buffer = stack_buffer;
    if (num_points > ARRAY_LENGTH(stack_buffer)) {
        buffer = (FPoint*)malloc(num_points * sizeof(FPoint));
        if (!buffer) {
            APP_LOG(APP_LOG_LEVEL_WARNING, "fctx: no memory for %d path points", (int)num_points);
            return;
        }
    }
    fctx_draw_path_with_buffer(fctx, points, buffer, num_points);
    if (buffer != stack_buffer) {
        free(buffer);
    }
}

void fctx_draw_commands(FContext* fctx, FPoint advance, void* path_data, uint16_t length) {

    fctx_draw_cmd_func func;
    uint16_t pcount;
    uint16_t prev = 0;
    FPoint initpt = {0, 0};
    FPoint curpt = {0, 0};
    FPoint ctrlpt = {0, 0};
    FPoint ppoints[3];

    void* path_data_end = path_data + length;
    while (path_data < path_data_end) {

        /* choose the draw function and parameter count. */
        FPathDrawCommand* cmd = (FPathDrawCommand*)path_data;
        fixed16_t* param = cmd->params;
        switch (cmd->code) {
            case 'M': // "moveto"
                func = fctx_move_to_func;
                pcount = 1;
                ppoints[0].x = *param++;
                ppoints[0].y = *param++;
                curpt = ppoints[0];
                initpt = curpt;
                break;
            case 'Z': // "closepath"
                func = fctx_line_to_func;
                pcount = 1;
                ppoints[0] = initpt;
                curpt = ppoints[0];
                break;
            case 'L': // "lineto"
                func = fctx_line_to_func;
                pcount = 1;
                ppoints[0].x = *param++;
                ppoints[0].y = *param++;
                curpt = ppoints[0];
                break;
            case 'H': // "horizontal lineto"
                func = fctx_line_to_func;
                pcount = 1;
                ppoints[0].x = *param++;
                ppoints[0].y = curpt.y;
                curpt.x = ppoints[0].x;
                break;
            case 'V': // "vertical lineto"
                func = fctx_line_to_func;
                pcount = 1;
                ppoints[0].x = curpt.x;
                ppoints[0].y = *param++;
                curpt.y = ppoints[0].y;
                break;
            case 'C': // "cubic bezier curveto"
                func = fctx_curve_to_func;
                pcount = 3;
                ppoints[0].x = *param++;
                ppoints[0].y = *param++;
                ppoints[1].x = *param++;
                ppoints[1].y = *param++;
                ppoints[2].x = *param++;
                ppoints[2].y = *param++;
                ctrlpt = ppoints[1];
                curpt = ppoints[2];
                break;
            case 'S': // "smooth cubic bezier curveto"
                func = fctx_curve_to_func;
                pcount = 3;
                ppoints[1].x = *param++;
                ppoints[1].y = *param++;
                ppoints[2].x = *param++;
                ppoints[2].y = *param++;
                /* Reflect the previous control point only after C or S. */
                if (prev == 'C' || prev == 'S') {
                    ppoints[0].x = curpt.x - ctrlpt.x + curpt.x;
                    ppoints[0].y = curpt.y - ctrlpt.y + curpt.y;
                } else {
                    ppoints[0] = curpt;
                }
                ctrlpt = ppoints[1];
                curpt = ppoints[2];
                break;
            case 'Q': // "quadratic bezier curveto"
                func = fctx_curve_to_func;
                pcount = 3;
                ctrlpt.x = *param++;
                ctrlpt.y = *param++;
                ppoints[2].x = *param++;
                ppoints[2].y = *param++;
                ppoints[0].x = (curpt.x      + 2 * ctrlpt.x) / 3;
                ppoints[0].y = (curpt.y      + 2 * ctrlpt.y) / 3;
                ppoints[1].x = (ppoints[2].x + 2 * ctrlpt.x) / 3;
                ppoints[1].y = (ppoints[2].y + 2 * ctrlpt.y) / 3;
                curpt = ppoints[2];
                break;
            case 'T': // "smooth quadratic bezier curveto"
                func = fctx_curve_to_func;
                pcount = 3;
                /* Reflect the previous control point only after Q or T. */
                if (prev == 'Q' || prev == 'T') {
                    ctrlpt.x = curpt.x - ctrlpt.x + curpt.x;
                    ctrlpt.y = curpt.y - ctrlpt.y + curpt.y;
                } else {
                    ctrlpt = curpt;
                }
                ppoints[2].x = *param++;
                ppoints[2].y = *param++;
                ppoints[0].x = (curpt.x      + 2 * ctrlpt.x) / 3;
                ppoints[0].y = (curpt.y      + 2 * ctrlpt.y) / 3;
                ppoints[1].x = (ppoints[2].x + 2 * ctrlpt.x) / 3;
                ppoints[1].y = (ppoints[2].y + 2 * ctrlpt.y) / 3;
                curpt = ppoints[2];
                break;
            default:
                APP_LOG(APP_LOG_LEVEL_ERROR, "invalid draw command %d", cmd->code);
                return;
        }
        prev = cmd->code;

        /* advance to next draw command */
        path_data = (void*)param;

        exec_draw_func(fctx, advance, func, ppoints, pcount);
    }
}

// --------------------------------------------------------------------------
// Text
// --------------------------------------------------------------------------

void fctx_set_text_em_height(FContext* fctx, FFont* font, int16_t pixels) {
    fctx->transform_scale_from.x = FIXED_TO_INT(font->units_per_em);
    fctx->transform_scale_from.y = -fctx->transform_scale_from.x;
    fctx->transform_scale_to.x = pixels;
    fctx->transform_scale_to.y = pixels;
}

void fctx_set_text_cap_height(FContext* fctx, FFont* font, int16_t pixels) {
    fctx->transform_scale_from.x = FIXED_TO_INT(font->cap_height);
    fctx->transform_scale_from.y = -fctx->transform_scale_from.x;
    fctx->transform_scale_to.x = pixels;
    fctx->transform_scale_to.y = pixels;
}

// Width of text in font units (unscaled).
static fixed_t string_advance(const char* text, FFont* font) {
    uint16_t code_point;
    uint16_t decode_state = 0;
    fixed_t width = 0;
    for (const char* p = text; *p; ++p) {
        if (0 == utf8_decode_byte(*p, &decode_state, &code_point)) {
            FGlyph* glyph = ffont_glyph_info(font, code_point);
            if (glyph) {
                width += glyph->horiz_adv_x;
            }
        }
    }
    return width;
}

fixed_t fctx_string_width(FContext* fctx, const char* text, FFont* font) {
    return (int64_t)string_advance(text, font) * fctx->transform_scale_to.x / fctx->transform_scale_from.x;
}

void fctx_draw_string(FContext* fctx, const char* text, FFont* font, GTextAlignment alignment, FTextAnchor anchor) {

    FPoint advance = {0, 0};

    if (alignment == GTextAlignmentRight) {
        advance.x = -string_advance(text, font);
    } else if (alignment == GTextAlignmentCenter) {
        advance.x = -string_advance(text, font) / 2;
    }

    if (anchor == FTextAnchorBottom) {
        advance.y = -font->descent;
    } else if (anchor == FTextAnchorMiddle) {
        advance.y = -font->ascent / 2;
    } else if (anchor == FTextAnchorCapMiddle) {
        advance.y = -font->cap_height / 2;
    } else if (anchor == FTextAnchorTop) {
        advance.y = -font->ascent;
    } else if (anchor == FTextAnchorCapTop) {
        advance.y = -font->cap_height;
    }

    uint16_t code_point;
    uint16_t decode_state = 0;
    for (const char* p = text; *p; ++p) {
        if (0 == utf8_decode_byte(*p, &decode_state, &code_point)) {
            FGlyph* glyph = ffont_glyph_info(font, code_point);
            if (glyph) {
                void* path_data = ffont_glyph_outline(font, glyph);
                if (path_data) {
                    fctx_draw_commands(fctx, advance, path_data, glyph->path_data_length);
                }
                advance.x += glyph->horiz_adv_x;
            }
        }
    }
}
