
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

// Writes color to screen columns x0..x1 of a frame buffer row.
static void fill_span_bw(uint8_t* row, int16_t x0, int16_t x1, uint8_t color) {
#ifdef PBL_COLOR
    memset(row + x0, color, x1 - x0 + 1);
#else
    // 1 bit per pixel, pixel x at bit x % 8. color is a pattern byte.
    int16_t b0 = x0 >> 3;
    int16_t b1 = x1 >> 3;
    uint8_t m0 = (uint8_t)(0xFF << (x0 & 7));
    uint8_t m1 = (uint8_t)(0xFF >> (7 - (x1 & 7)));
    if (b0 == b1) {
        m0 &= m1;
        row[b0] = (row[b0] & ~m0) | (color & m0);
        return;
    }
    row[b0] = (row[b0] & ~m0) | (color & m0);
    memset(row + b0 + 1, color, b1 - b0 - 1);
    row[b1] = (row[b1] & ~m1) | (color & m1);
#endif
}

static void end_fill_bw(FContext* fctx) {

    // Pattern bytes for even and odd screen rows.
    uint8_t even, odd;
#ifdef PBL_COLOR
    even = odd = fctx->fill_color.argb;
#else
    // Nested 2x2 patterns: 25 % white is a subset of 50 %, which is a
    // subset of 75 %, so neighboring gray fills line up.
    GColor c = fctx->fill_color;
    if (gcolor_equal(c, GColorWhite)) {
        even = odd = 0xFF;
    } else if (gcolor_equal(c, GColorBlack)) {
        even = odd = 0x00;
    } else if (gcolor_equal(c, GColorLightGray)) {
        even = 0xFF; // 75 % white
        odd = 0x55;
    } else if (gcolor_equal(c, GColorDarkGray)) {
        even = 0x00; // 25 % white
        odd = 0x55;
    } else {
        even = 0xAA; // 50 % checkerboard, any other color
        odd = 0x55;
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
        uint8_t color = (sy & 1) ? odd : even;
        GBitmapDataRowInfo fbRow = gbitmap_get_data_row_info(fb, sy);
        // The on-screen columns of this row, in buffer coordinates.
        int16_t spanMin = max32(fbRow.min_x - ox, colMin);
        int16_t spanMax = min32(fbRow.max_x - ox, colMax);
        uint8_t* src = flags + row * stride;

        // Each flag toggles inside/outside; fill from an "in" flag up to the
        // column before the next one. Whole zero bytes are skipped.
        bool inside = false;
        int16_t start = 0;
        for (int16_t b = colMin >> 3; b <= colMax >> 3; ++b) {
            uint8_t bits = src[b];
            if (!bits) {
                continue;
            }
            int16_t base = b << 3;
            // Only the columns of the extent count.
            if (base < colMin) {
                bits &= (uint8_t)(0xFF << (colMin - base));
            }
            if (base + 7 > colMax) {
                bits &= (uint8_t)(0xFF >> (base + 7 - colMax));
            }
            src[b] &= ~bits;
            while (bits) {
                int16_t col = base + __builtin_ctz(bits);
                bits &= bits - 1;
                if (inside) {
                    int16_t x0 = max32(start, spanMin), x1 = min32(col - 1, spanMax);
                    if (x0 <= x1) {
                        fill_span_bw(fbRow.data, x0 + ox, x1 + ox, color);
                    }
                } else {
                    start = col;
                }
                inside = !inside;
            }
        }
        if (inside) {
            int16_t x0 = max32(start, spanMin), x1 = spanMax;
            if (x0 <= x1) {
                fill_span_bw(fbRow.data, x0 + ox, x1 + ox, color);
            }
        }
        // An edge just right of the extent (or clamped into column 0 by a
        // shape left of the buffer) leaves its flag here: clear it.
        int16_t after = max32(colMax + 1, colMin);
        if (after < size.w) {
            src[after >> 3] &= ~(1 << (after & 7));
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

// The flag buffer, read once per edge or fill rather than per sub-pixel:
// the gbitmap getters are firmware calls on the watch.
typedef struct {
    GBitmap* bitmap;
    uint8_t* data;
    uint16_t stride;
    int16_t w;
    int16_t h;
} FlagRows;

static inline FlagRows flag_rows_aa(FContext* fctx) {
    return (FlagRows){
        fctx->flag_buffer,
        gbitmap_get_data(fctx->flag_buffer),
        gbitmap_get_bytes_per_row(fctx->flag_buffer),
        fctx->flag_bounds.size.w,
        fctx->flag_bounds.size.h,
    };
}

#ifndef FCTX_AA_8X8
// Flags live in a 1 bit bitmap 4x as wide as the buffer: pixel x is the
// nibble at bit 4x.
static inline void flag_row_aa(const FlagRows* f, int32_t y, uint8_t** data, int16_t* min_x, int16_t* max_x) {
    *data = f->data + y * f->stride;
    *min_x = 0;
    *max_x = f->w - 1;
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
// ponytail: a call per sub-pixel, for circular rows; 8x8 is the opt-in mode.
static inline void flag_row_aa(const FlagRows* f, int32_t y, uint8_t** data, int16_t* min_x, int16_t* max_x) {
    GBitmapDataRowInfo row = gbitmap_get_data_row_info(f->bitmap, y);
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
static inline void plot_subpixel_aa(const FlagRows* f, int32_t x, int32_t y) {
    if (y < 0) {
        return;
    }
    int32_t pixelY = y >> SUBPIXEL_SHIFT;
    if (pixelY >= f->h) {
        return;
    }
    int32_t ySub = y & (SUBPIXEL_COUNT - 1);
    int32_t pixelX = (x + k_sampling_offsets[ySub]) >> SUBPIXEL_SHIFT;
    uint8_t* data;
    int16_t min_x, max_x;
    flag_row_aa(f, pixelY, &data, &min_x, &max_x);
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
    FlagRows f = flag_rows_aa(fctx);
    int32_t end_y = f.h * SUBPIXEL_COUNT;
    while (edge.height > 0 && edge.y < end_y) {
        plot_subpixel_aa(&f, edge.x, edge.y);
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
    FlagRows f = flag_rows_aa(fctx);

    fixed_t m = r - 1;
    fixed_t n = 0;
    fixed_t E = 1 - 2*r;
    while (m >= n) {

        plot_subpixel_aa(&f, cx-m-1, cy+n);
        plot_subpixel_aa(&f, cx+m+1, cy+n);
        plot_subpixel_aa(&f, cx-m-1, cy-n-1);
        plot_subpixel_aa(&f, cx+m+1, cy-n-1);

        E += 4*n + 4;
        if (E > 0) {
            /* See plot_circle_bw. */
            if (m != n) {
                plot_subpixel_aa(&f, cx-n-1, cy+m);
                plot_subpixel_aa(&f, cx+n+1, cy+m);
                plot_subpixel_aa(&f, cx-n-1, cy-m-1);
                plot_subpixel_aa(&f, cx+n+1, cy-m-1);
            }

            E += -4*m;
            --m;
        }
        ++n;
    }
}

// The first column in col..last with flags, or last + 1.
static inline int16_t next_flag_aa(const uint8_t* data, int16_t col, int16_t last) {
#ifndef FCTX_AA_8X8
    // Two pixels per byte: col even in the low nibble, odd in the high one.
    if (col & 1) {
        if (data[col >> 1] & 0xF0) {
            return col;
        }
        ++col;
    }
    while (col <= last && (col & 7) && data[col >> 1] == 0) {
        col += 2;
    }
    if (col <= last && !(col & 7)) {
        // A word of flags is 8 pixels: skip empty ones whole.
        uint32_t word;
        while (col + 7 <= last && (memcpy(&word, data + (col >> 1), 4), word == 0)) {
            col += 8;
        }
        while (col <= last && data[col >> 1] == 0) {
            col += 2;
        }
    }
    if (col <= last && !(data[col >> 1] & 0x0F)) {
        ++col;
    }
    return min32(col, last + 1);
#else
    uint32_t word;
    while (col + 3 <= last && (memcpy(&word, data + col, 4), word == 0)) {
        col += 4;
    }
    while (col <= last && data[col] == 0) {
        ++col;
    }
    return col;
#endif
}

// Covers dest[x0..x1] with the fill color at a / SUBPIXEL_COUNT opacity.
static void blend_span_aa(uint8_t* dest, int16_t x0, int16_t x1, GColor8 s, int32_t a) {
    if (a >= SUBPIXEL_COUNT) {
        uint8_t c = s.argb & 0x3F;
        for (int16_t x = x0; x <= x1; ++x) {
            dest[x] = (dest[x] & 0xC0) | c;
        }
    } else if (a > 0) {
        GColor8 d;
        for (int16_t x = x0; x <= x1; ++x) {
            d.argb = dest[x];
            d.r = (s.r*a + d.r*(SUBPIXEL_COUNT - a) + SUBPIXEL_COUNT / 2) / SUBPIXEL_COUNT;
            d.g = (s.g*a + d.g*(SUBPIXEL_COUNT - a) + SUBPIXEL_COUNT / 2) / SUBPIXEL_COUNT;
            d.b = (s.b*a + d.b*(SUBPIXEL_COUNT - a) + SUBPIXEL_COUNT / 2) / SUBPIXEL_COUNT;
            dest[x] = d.argb;
        }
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

    FlagRows flags = flag_rows_aa(fctx);
    GColor8 s = fctx->fill_color;
    int32_t bias = fctx->color_bias * SUBPIXEL_COUNT / 8;
    for (int16_t row = rowMin; row <= rowMax; ++row) {
        GBitmapDataRowInfo fbRow = gbitmap_get_data_row_info(fb, row + oy);
        uint8_t* src;
        int16_t flagMin, flagMax;
        flag_row_aa(&flags, row, &src, &flagMin, &flagMax);
        // Scan every flag of the extent; write only the on-screen columns.
        int16_t first = max32(colMin, flagMin);
        int16_t last = min32(colMax, flagMax);
        int16_t spanMin = fbRow.min_x - ox;
        int16_t spanMax = fbRow.max_x - ox;
        uint8_t* dest = fbRow.data + ox;

        // mask: the sub-pixel rows inside the shape at col. It changes only
        // where there are flags, so runs without flags are written at once.
        uint8_t mask = 0;
        int16_t col = first;
        while (col <= last) {
            int16_t next = next_flag_aa(src, col, last);
            int16_t end = next - 1;
            if (next == col) {
                mask ^= take_flags_aa(src, col);
                end = col;
            }
            // No coverage: outside the shape, whatever the bias.
            if (mask) {
                int16_t x0 = max32(col, spanMin), x1 = min32(end, spanMax);
                if (x0 <= x1) {
                    blend_span_aa(dest, x0, x1, s, __builtin_popcount(mask) + bias);
                }
            }
            col = end + 1;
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
    fctx->flag_origin = bounds.origin;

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

bool fctx_init_context_layer(FContext* fctx, GContext* gctx, const Layer* layer) {
    // The layer's (0, 0) on screen. A scrolled layer (bounds.origin not zero)
    // has it away from the corner of its frame, which is what is visible.
    GPoint zero = layer_convert_point_to_screen(layer, GPoint(0, 0));
    GRect frame = layer_get_frame(layer);
    GRect bounds = layer_get_bounds(layer);
    frame.origin = GPoint(zero.x - bounds.origin.x, zero.y - bounds.origin.y);
    if (!init_context(fctx, gctx, &frame)) {
        return false;
    }
    fctx->flag_origin.x -= zero.x;
    fctx->flag_origin.y -= zero.y;
    return true;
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

// Context coordinates to flag buffer coordinates.
static inline FPoint to_buffer(FContext* fctx, const FPoint* p) {
    return FPoint(p->x - INT_TO_FIXED(fctx->flag_origin.x),
                  p->y - INT_TO_FIXED(fctx->flag_origin.y));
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

// --------------------------------------------------------------------------
// Shapes: lines, arcs, rounded rectangles. Each is one closed outline added
// to the current fill, in path coordinates, transformed like fctx_draw_path.
// --------------------------------------------------------------------------

static uint32_t isqrt64(uint64_t v) {
    uint64_t r = 0, bit = (uint64_t)1 << 62;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return (uint32_t)r;
}

// Builds a closed outline point by point, plotting its edges as it goes:
// no buffer, whatever the number of points.
typedef struct {
    FContext* fctx;
    FPoint first;
    FPoint prev;
    bool started;
} Outline;

static void outline_add(Outline* o, FPoint p) {
    FPoint t;
    fctx_transform_points(o->fctx, 1, &p, &t, FPointZero);
    if (o->started) {
        fctx_plot_edge(o->fctx, &o->prev, &t);
    } else {
        o->first = t;
        o->started = true;
    }
    o->prev = t;
}

static void outline_close(Outline* o) {
    if (o->started) {
        fctx_plot_edge(o->fctx, &o->prev, &o->first);
        o->started = false;
    }
}

// Chords for an arc of radius r (path units) spanning `span` (trig angle),
// each within about 1/8 pixel of the circle on screen: span (radians) times
// sqrt(radius in pixels).
static int32_t arc_segments(FContext* fctx, fixed_t r, int32_t span) {
    int64_t sx = (int64_t)r * abs(fctx->transform_scale_to.x) / abs(fctx->transform_scale_from.x);
    int64_t sy = (int64_t)r * abs(fctx->transform_scale_to.y) / abs(fctx->transform_scale_from.y);
    uint32_t root = isqrt64(sx > sy ? sx : sy); // sqrt(r16) = 4 sqrt(px)
    int64_t n = (int64_t)span * 6283 * root / ((int64_t)TRIG_MAX_ANGLE * 1000 * 4) + 1;
    // ponytail: at most 128 chords per arc; past r = 400 px they exceed 1/8 px.
    return n < 1 ? 1 : (n > 128 ? 128 : (int32_t)n);
}

// Adds the points of an arc from a0 to a1, both ends included.
static void outline_arc(Outline* o, FPoint c, fixed_t r, int32_t a0, int32_t a1) {
    int32_t n = arc_segments(o->fctx, r, abs(a1 - a0));
    for (int32_t i = 0; i <= n; ++i) {
        outline_add(o, fpoint_polar(c, a0 + (int32_t)((int64_t)(a1 - a0) * i / n), r));
    }
}

void fctx_draw_line(FContext* fctx, FPoint a, FPoint b, fixed_t width, FCap cap) {
    fixed_t h = width / 2;
    if (h <= 0) {
        return;
    }
    int64_t dx = b.x - a.x, dy = b.y - a.y;
    uint32_t len = isqrt64(dx * dx + dy * dy);
    Outline o = { .fctx = fctx };
    if (len == 0) {
        // A dot: round and square caps still show.
        if (cap == FCapRound) {
            outline_arc(&o, a, h, 0, TRIG_MAX_ANGLE);
        } else if (cap == FCapSquare) {
            outline_add(&o, FPoint(a.x - h, a.y - h));
            outline_add(&o, FPoint(a.x + h, a.y - h));
            outline_add(&o, FPoint(a.x + h, a.y + h));
            outline_add(&o, FPoint(a.x - h, a.y + h));
        }
        outline_close(&o);
        return;
    }
    // u: along the line, n: across it, both half the width long.
    FPoint u = FPoint((fixed_t)(dx * h / len), (fixed_t)(dy * h / len));
    FPoint n = FPoint(-u.y, u.x);
    if (cap == FCapSquare) {
        a = FPoint(a.x - u.x, a.y - u.y);
        b = FPoint(b.x + u.x, b.y + u.y);
    }
    outline_add(&o, FPoint(a.x + n.x, a.y + n.y));
    outline_add(&o, FPoint(b.x + n.x, b.y + n.y));
    if (cap == FCapRound) {
        // Half circles around b (through b + u) and a (through a - u).
        int32_t k = arc_segments(fctx, h, TRIG_MAX_ANGLE / 2);
        for (int32_t i = 1; i < k; ++i) {
            int32_t t = TRIG_MAX_ANGLE / 2 * i / k;
            int64_t c = cos_lookup(t), s = sin_lookup(t);
            outline_add(&o, FPoint(b.x + (fixed_t)((n.x * c + u.x * s) / TRIG_MAX_RATIO),
                                   b.y + (fixed_t)((n.y * c + u.y * s) / TRIG_MAX_RATIO)));
        }
        outline_add(&o, FPoint(b.x - n.x, b.y - n.y));
        outline_add(&o, FPoint(a.x - n.x, a.y - n.y));
        for (int32_t i = 1; i < k; ++i) {
            int32_t t = TRIG_MAX_ANGLE / 2 * i / k;
            int64_t c = cos_lookup(t), s = sin_lookup(t);
            outline_add(&o, FPoint(a.x - (fixed_t)((n.x * c + u.x * s) / TRIG_MAX_RATIO),
                                   a.y - (fixed_t)((n.y * c + u.y * s) / TRIG_MAX_RATIO)));
        }
    } else {
        outline_add(&o, FPoint(b.x - n.x, b.y - n.y));
        outline_add(&o, FPoint(a.x - n.x, a.y - n.y));
    }
    outline_close(&o);
}

void fctx_draw_arc(FContext* fctx, FPoint center, fixed_t r_inner, fixed_t r_outer,
                   int32_t angle_start, int32_t angle_end) {
    // Clockwise from start to end: an end before the start wraps past 12
    // o'clock.
    while (angle_end < angle_start) {
        angle_end += TRIG_MAX_ANGLE;
    }
    if (r_inner > r_outer) {
        fixed_t t = r_inner;
        r_inner = r_outer;
        r_outer = t;
    }
    if (r_outer <= 0 || angle_end == angle_start) {
        return;
    }
    Outline o = { .fctx = fctx };
    if (angle_end - angle_start >= TRIG_MAX_ANGLE) {
        // Full circle, or ring: the even-odd fill makes the inner circle a hole.
        outline_arc(&o, center, r_outer, 0, TRIG_MAX_ANGLE);
        outline_close(&o);
        if (r_inner > 0) {
            outline_arc(&o, center, r_inner, 0, TRIG_MAX_ANGLE);
            outline_close(&o);
        }
        return;
    }
    outline_arc(&o, center, r_outer, angle_start, angle_end);
    if (r_inner > 0) {
        outline_arc(&o, center, r_inner, angle_end, angle_start);
    } else {
        outline_add(&o, center);
    }
    outline_close(&o);
}

// The ring left by an arc whose round caps (h half the width) meet in the gap
// between its ends: two outlines, the outer and inner edge, each following
// the caps only to where they cross, halfway across the gap. Drawn whole, the
// caps would overlap, which the even-odd fill turns into a hole.
static void joined_arc(FContext* fctx, FPoint center, fixed_t r, fixed_t h,
                       int32_t a0, int32_t a1, int32_t half_gap) {
    Outline o = { .fctx = fctx };
    FPoint end = fpoint_polar(center, a1, r), start = fpoint_polar(center, a0, r);
    int64_t s = sin_lookup(half_gap);
    fixed_t off = (fixed_t)(s * r / TRIG_MAX_RATIO); // cap center to mid-gap
    fixed_t mid = (fixed_t)((int64_t)cos_lookup(half_gap) * r / TRIG_MAX_RATIO);
    fixed_t root = (fixed_t)isqrt64((int64_t)h * h - (int64_t)off * off);
    int32_t n = arc_segments(fctx, h, TRIG_MAX_ANGLE / 2);
    for (int32_t side = 1; side >= -1; side -= 2) { // outer, then inner
        outline_arc(&o, center, r + side * h, a0, a1);
        // Around the end cap up to mid-gap, the crossing, and back around the
        // start cap, its mirror image.
        int32_t from = side > 0 ? 0 : TRIG_MAX_ANGLE / 2;
        int32_t i = 0;
        for (; i <= n; ++i) {
            int32_t t = from + side * (TRIG_MAX_ANGLE / 2 * i / n);
            if (side * (t - half_gap - TRIG_MAX_ANGLE / 4) >= 0
                || (int64_t)sin_lookup(t - half_gap) * h / TRIG_MAX_RATIO >= off) {
                break;
            }
            outline_add(&o, fpoint_polar(end, a1 + t, h));
        }
        outline_add(&o, fpoint_polar(center, a1 + half_gap, mid + side * root));
        while (--i >= 0) {
            int32_t t = from + side * (TRIG_MAX_ANGLE / 2 * i / n);
            outline_add(&o, fpoint_polar(start, a0 - t, h));
        }
        outline_close(&o);
    }
}

void fctx_draw_arc_line(FContext* fctx, FPoint center, fixed_t r, fixed_t width,
                        int32_t angle_start, int32_t angle_end, FCap cap) {
    fixed_t h = min32(width / 2, r); // a wider line would cross the center
    if (h <= 0) {
        return;
    }
    while (angle_end < angle_start) {
        angle_end += TRIG_MAX_ANGLE;
    }
    if (cap == FCapSquare) {
        // Half the width further along the circle, at each end.
        int32_t more = (int32_t)((int64_t)h * TRIG_MAX_ANGLE * 1000 / (6283 * (int64_t)r));
        angle_start -= more;
        angle_end += more;
    }
    int32_t gap = TRIG_MAX_ANGLE - (angle_end - angle_start);
    if (cap != FCapRound || gap <= 0) {
        fctx_draw_arc(fctx, center, r - h, r + h, angle_start, angle_end);
        return;
    }
    if (gap < TRIG_MAX_ANGLE / 2 && (int64_t)sin_lookup(gap / 2) * r / TRIG_MAX_RATIO < h) {
        joined_arc(fctx, center, r, h, angle_start, angle_end, gap / 2);
        return;
    }
    int32_t half = TRIG_MAX_ANGLE / 2;
    Outline o = { .fctx = fctx };
    outline_arc(&o, center, r + h, angle_start, angle_end);
    outline_arc(&o, fpoint_polar(center, angle_end, r), h, angle_end, angle_end + half);
    outline_arc(&o, center, r - h, angle_end, angle_start);
    outline_arc(&o, fpoint_polar(center, angle_start, r), h, angle_start + half, angle_start + 2 * half);
    outline_close(&o);
}

void fctx_draw_round_rect(FContext* fctx, FRect rect, fixed_t radius) {
    fixed_t x0 = rect.origin.x, y0 = rect.origin.y;
    fixed_t x1 = x0 + rect.size.w, y1 = y0 + rect.size.h;
    fixed_t r = min32(radius, min32(abs(rect.size.w), abs(rect.size.h)) / 2);
    Outline o = { .fctx = fctx };
    if (r <= 0) {
        outline_add(&o, FPoint(x0, y0));
        outline_add(&o, FPoint(x1, y0));
        outline_add(&o, FPoint(x1, y1));
        outline_add(&o, FPoint(x0, y1));
    } else {
        int32_t q = TRIG_MAX_ANGLE / 4;
        outline_arc(&o, FPoint(x1 - r, y0 + r), r, 0, q);         // top right
        outline_arc(&o, FPoint(x1 - r, y1 - r), r, q, 2 * q);     // bottom right
        outline_arc(&o, FPoint(x0 + r, y1 - r), r, 2 * q, 3 * q); // bottom left
        outline_arc(&o, FPoint(x0 + r, y0 + r), r, 3 * q, 4 * q); // top left
    }
    outline_close(&o);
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
    if (!font) {
        return;
    }
    fctx->transform_scale_from.x = FIXED_TO_INT(font->units_per_em);
    fctx->transform_scale_from.y = -fctx->transform_scale_from.x;
    fctx->transform_scale_to.x = pixels;
    fctx->transform_scale_to.y = pixels;
}

void fctx_set_text_cap_height(FContext* fctx, FFont* font, int16_t pixels) {
    if (!font) {
        return;
    }
    fctx->transform_scale_from.x = FIXED_TO_INT(font->cap_height);
    fctx->transform_scale_from.y = -fctx->transform_scale_from.x;
    fctx->transform_scale_to.x = pixels;
    fctx->transform_scale_to.y = pixels;
}

void fctx_set_text_letter_spacing(FContext* fctx, fixed_t pixels) {
    fctx->text_letter_spacing = pixels;
}

// The letter spacing in font units, for the current text size.
static fixed_t spacing_units(FContext* fctx) {
    if (!fctx->text_letter_spacing || !fctx->transform_scale_to.x) {
        return 0;
    }
    return (int64_t)fctx->text_letter_spacing * fctx->transform_scale_from.x / fctx->transform_scale_to.x;
}

// The circle a line of text runs along.
typedef struct {
    FPoint center;
    fixed_t r;
    int32_t angle;
    int32_t dir; // 1: tops out, clockwise; -1: tops in, counterclockwise
} TextArc;

// Turns the context to draw at x (font units along the line) on the circle.
// Not inlined: its stack would stay in use under every glyph drawn.
static __attribute__((noinline)) void text_arc_place(FContext* fctx, const TextArc* arc, fixed_t x) {
    int64_t turn = (int64_t)x * fctx->transform_scale_to.x * TRIG_MAX_ANGLE * 1000
                 / ((int64_t)fctx->transform_scale_from.x * arc->r * 6283);
    int32_t a = arc->angle + arc->dir * (int32_t)turn;
    fctx->transform_offset = fpoint_polar(arc->center, a, arc->r);
    fctx->transform_rotation = arc->dir > 0 ? a : a + TRIG_MAX_ANGLE / 2;
}

// Walks one line of text, up to a '\n' or the end: returns its width in font
// units (kerning and letter spacing included) and, when draw is set, draws it
// at advance, along arc if there is one. *next is the start of the next line,
// or NULL after the last.
static fixed_t text_line(FContext* fctx, const char* text, FFont* font, fixed_t spacing,
                         bool draw, FPoint advance, const TextArc* arc, const char** next) {
    uint16_t code_point;
    uint16_t decode_state = 0;
    FGlyph* prev = NULL;
    fixed_t x = 0;
    const char* p;
    for (p = text; *p && *p != '\n'; ++p) {
        if (0 == utf8_decode_byte(*p, &decode_state, &code_point)) {
            FGlyph* glyph = ffont_glyph_info(font, code_point);
            if (glyph) {
                if (prev) {
                    x += ffont_kerning(font, prev, glyph) + spacing;
                }
                prev = glyph;
                if (draw) {
                    void* path_data = ffont_glyph_outline(font, glyph);
                    if (path_data) {
                        FPoint at = FPoint(advance.x + x, advance.y);
                        if (arc) {
                            // Each glyph stands on the circle at its middle.
                            text_arc_place(fctx, arc, at.x + glyph->horiz_adv_x / 2);
                            at.x = -glyph->horiz_adv_x / 2;
                        }
                        fctx_draw_commands(fctx, at, path_data, glyph->path_data_length);
                    }
                }
                x += glyph->horiz_adv_x;
            }
        }
    }
    *next = *p ? p + 1 : NULL;
    return x;
}

fixed_t fctx_string_width(FContext* fctx, const char* text, FFont* font) {
    if (!font || !text) {
        return 0;
    }
    fixed_t spacing = spacing_units(fctx);
    fixed_t widest = 0;
    for (const char* line = text; line;) {
        fixed_t w = text_line(fctx, line, font, spacing, false, FPointZero, NULL, &line);
        if (w > widest) {
            widest = w;
        }
    }
    return (int64_t)widest * fctx->transform_scale_to.x / fctx->transform_scale_from.x;
}

fixed_t ffont_string_width(FFont* font, const char* text, int16_t cap_height) {
    FContext f = { 0 }; // measuring uses only the text size, not the buffer
    fctx_set_text_cap_height(&f, font, cap_height);
    return fctx_string_width(&f, text, font);
}

int16_t ffont_fit_cap_height(FFont* font, const char* text, int16_t cap_height, fixed_t max_width) {
    if (max_width <= 0) {
        return 0;
    }
    fixed_t width = ffont_string_width(font, text, cap_height);
    return (width > max_width) ? (int16_t)((int64_t)cap_height * max_width / width) : cap_height;
}

// Where the first baseline goes, in font units up from the offset. Lines are
// ascent - descent apart. The anchor places the first line (baseline, top, cap
// top), the last (bottom) or the middle of the block, of breaks + 1 lines.
static fixed_t first_baseline(FFont* font, FTextAnchor anchor, int32_t breaks) {
    fixed_t line_height = font->ascent - font->descent;
    switch (anchor) {
        case FTextAnchorBottom: return -font->descent + breaks * line_height;
        case FTextAnchorMiddle: return -font->ascent / 2 + breaks * line_height / 2;
        case FTextAnchorCapMiddle: return -font->cap_height / 2 + breaks * line_height / 2;
        case FTextAnchorTop: return -font->ascent;
        case FTextAnchorCapTop: return -font->cap_height;
        default: return 0;
    }
}

// The radius for a line whose baseline is up font units above the first one's
// place: each line has a circle of its own, so that all are spaced alike.
static __attribute__((noinline)) fixed_t line_radius(FContext* fctx, fixed_t r, fixed_t up) {
    return r + (fixed_t)((int64_t)up * fctx->transform_scale_to.x / fctx->transform_scale_from.x);
}

// Draws every line of text, straight or along arc (whose radius it changes).
static void draw_text(FContext* fctx, const char* text, FFont* font, TextArc* arc,
                      GTextAlignment alignment, FTextAnchor anchor) {
    int32_t breaks = 0;
    for (const char* p = text; *p; ++p) {
        breaks += (*p == '\n');
    }
    fixed_t spacing = spacing_units(fctx);
    fixed_t y = first_baseline(font, anchor, breaks);
    fixed_t y_one = first_baseline(font, anchor, 0);
    fixed_t r = arc ? arc->r : 0;
    for (const char* line = text; line; y -= font->ascent - font->descent) {
        const char* next;
        fixed_t x = 0;
        if (alignment != GTextAlignmentLeft) {
            fixed_t w = text_line(fctx, line, font, spacing, false, FPointZero, NULL, &next);
            x = (alignment == GTextAlignmentRight) ? -w : -w / 2;
        }
        if (arc) {
            arc->r = line_radius(fctx, r, arc->dir * (y - y_one));
        }
        // Past the center there is no circle: skip the line.
        text_line(fctx, line, font, spacing, !arc || arc->r > 0, FPoint(x, arc ? y_one : y), arc, &line);
    }
}

void fctx_draw_string(FContext* fctx, const char* text, FFont* font, GTextAlignment alignment, FTextAnchor anchor) {
    if (font && text) {
        draw_text(fctx, text, font, NULL, alignment, anchor);
    }
}

void fctx_draw_string_arc(FContext* fctx, const char* text, FFont* font, fixed_t r, FTextFace face,
                          GTextAlignment alignment, FTextAnchor anchor) {
    if (!font || !text) {
        return;
    }
    FPoint offset = fctx->transform_offset;
    fixed_t rotation = fctx->transform_rotation;
    bool out = face == FTextFaceOut || (face == FTextFaceUp && cos_lookup(rotation) >= 0);
    TextArc arc = { offset, r, rotation, out ? 1 : -1 };
    draw_text(fctx, text, font, &arc, alignment, anchor);
    fctx->transform_offset = offset;
    fctx->transform_rotation = rotation;
}
