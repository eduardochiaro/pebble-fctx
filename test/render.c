// Host rendering tests: draws each scene on each screen configuration,
// prints "<name> <hash>" per image and writes <outdir>/<name>.png.
// Usage: render <outdir> <variant>. Exits non-zero if a check fails.
#include <math.h>
#include <pebble.h>
#include <fctx.h>
#include <ffont.h>
#include <fpath.h>
#include <zlib.h>

enum { RES_FONT = 1, RES_PATH, RES_KERN, RES_KERN_NOMERGE, RES_V1, RES_HEART };
const char* stub_resources[] = { NULL, "../fctx-test/resources/nunito.ffont", "../fctx-test/resources/test.fpath",
    "fixtures/kern.ffont", "fixtures/kern-nomerge.ffont", "fixtures/v1.ffont", "fixtures/heart.fpath" };

static FFont* s_font;
static FFont* s_kern;         // fixtures/kern.svg: kerning pairs, merged X
static FFont* s_kern_nomerge; // the same, compiled with --no-merge
static FPath* s_path;
static FPath* s_heart;      // fixtures/heart.svg, for the svg-icon recipe
static int s_failures;

#define CHECK(cond, ...) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
    fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); ++s_failures; } } while (0)

// --------------------------------------------------------------------------
// Scenes
// --------------------------------------------------------------------------

static void circle(FContext* f, FPoint c, fixed_t r) {
    fctx_plot_circle(f, &c, r);
}

static void star(FContext* f, FPoint c, int n, int r) {
    FPoint p[40];
    for (int i = 0; i < n; i++) {
        int32_t a = TRIG_MAX_ANGLE * i / n;
        int rr = (i & 1) ? r / 2 : r;
        p[i] = FPoint(c.x + INT_TO_FIXED(sin_lookup(a) * rr) / TRIG_MAX_RATIO,
                      c.y - INT_TO_FIXED(cos_lookup(a) * rr) / TRIG_MAX_RATIO);
    }
    fctx_draw_path(f, p, n);
}

static void text(FContext* f, const char* str, FPoint at, int px, GTextAlignment align, FTextAnchor anchor) {
    fctx_set_rotation(f, 0);
    fctx_set_text_cap_height(f, s_font, px);
    fctx_set_offset(f, at);
    fctx_draw_string(f, str, s_font, align, anchor);
}

static void scene_circles(GContext* ctx, GSize s) {
    int cx = s.w / 2, cy = s.h / 2;
    FContext f;
    fctx_init_context(&f, ctx);

    // Crossing each screen edge.
    fctx_set_fill_color(&f, GColorOrange);
    fctx_begin_fill(&f);
    circle(&f, FPointI(cx, 3), INT_TO_FIXED(24));
    circle(&f, FPointI(cx, s.h - 3), INT_TO_FIXED(16));
    circle(&f, FPointI(2, cy), INT_TO_FIXED(14));
    circle(&f, FPointI(s.w - 2, cy), INT_TO_FIXED(14));
    fctx_end_fill(&f);

    // Even-odd: a circle inside a circle is a ring.
    fctx_set_fill_color(&f, GColorCyan);
    fctx_begin_fill(&f);
    circle(&f, FPointI(cx, cy), INT_TO_FIXED(40));
    circle(&f, FPointI(cx, cy), INT_TO_FIXED(31));
    fctx_end_fill(&f);

    // Small radii at sub-pixel positions.
    fctx_set_fill_color(&f, GColorWhite);
    fctx_begin_fill(&f);
    for (int i = 1; i <= 6; i++) {
        circle(&f, FPoint(INT_TO_FIXED(cx - 42 + i * 12) + i * 2, INT_TO_FIXED(cy + 56) + i), INT_TO_FIXED(i) / 2 + i);
    }
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
}

static void scene_polygons(GContext* ctx, GSize s) {
    int cx = s.w / 2;
    FContext f;
    fctx_init_context(&f, ctx);

    // Points 3000 px out, rotated 3 degrees: overflowed int32 before 1.7.
    fctx_set_fill_color(&f, GColorYellow);
    fctx_begin_fill(&f);
    FPoint bar[4] = { FPointI(-3000, -6), FPointI(3000, -6), FPointI(3000, 6), FPointI(-3000, 6) };
    fctx_set_rotation(&f, TRIG_MAX_ANGLE * 3 / 360);
    fctx_set_offset(&f, FPointI(cx, s.h / 5));
    fctx_draw_path(&f, bar, 4);
    fctx_end_fill(&f);

    // Stars of 20 (stack) and 40 (heap) points.
    fctx_set_rotation(&f, 0);
    fctx_set_offset(&f, FPointZero);
    fctx_set_fill_color(&f, GColorCyan);
    fctx_begin_fill(&f);
    star(&f, FPointI(cx - 30, s.h / 2), 20, 24);
    star(&f, FPointI(cx + 30, s.h / 2), 40, 24);
    fctx_end_fill(&f);

    // A square scaled 3:2 and rotated 30 degrees about its center (pivot).
    fctx_set_fill_color(&f, GColorRed);
    fctx_begin_fill(&f);
    FPoint sq[4] = { FPointI(0, 0), FPointI(20, 0), FPointI(20, 20), FPointI(0, 20) };
    fctx_set_pivot(&f, FPointI(10, 10));
    fctx_set_scale(&f, FPointI(2, 2), FPointI(3, 3));
    fctx_set_rotation(&f, TRIG_MAX_ANGLE * 30 / 360);
    fctx_set_offset(&f, FPointI(cx - 30, s.h * 4 / 5));
    fctx_draw_path(&f, sq, 4);
    fctx_end_fill(&f);

    // Path commands: a leaf of two curves, and a triangle.
    fctx_set_pivot(&f, FPointZero);
    fctx_set_scale(&f, FPointOne, FPointOne);
    fctx_set_rotation(&f, 0);
    fctx_set_offset(&f, FPointI(cx + 30, s.h * 4 / 5));
    fctx_set_fill_color(&f, GColorGreen);
    fctx_begin_fill(&f);
    fctx_move_to(&f, FPointI(-16, 0));
    fctx_curve_to(&f, FPointI(-8, -18), FPointI(8, -18), FPointI(16, 0));
    fctx_curve_to(&f, FPointI(8, 18), FPointI(-8, 18), FPointI(-16, 0));
    fctx_close_path(&f);
    fctx_move_to(&f, FPointI(-4, -4));
    fctx_line_to(&f, FPointI(4, -4));
    fctx_line_to(&f, FPointI(0, 4));
    fctx_close_path(&f);
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
}

static void scene_fpath(GContext* ctx, GSize s) {
    FContext f;
    fctx_init_context(&f, ctx);
    fctx_set_fill_color(&f, GColorCyan);
    fctx_begin_fill(&f);
    fctx_set_offset(&f, FPointI(s.w / 2 - 50, 8));
    fctx_draw_commands(&f, FPointZero, s_path->data, s_path->size);
    fctx_end_fill(&f);

    // Half size, rotated 45 degrees about the path's center.
    fctx_set_fill_color(&f, GColorMagenta);
    fctx_begin_fill(&f);
    fctx_set_pivot(&f, FPointI(50, 45));
    fctx_set_scale(&f, FPointI(2, 2), FPointI(1, 1));
    fctx_set_rotation(&f, TRIG_MAX_ANGLE / 8);
    fctx_set_offset(&f, FPointI(s.w / 2, s.h * 3 / 4));
    fctx_draw_commands(&f, FPointZero, s_path->data, s_path->size);
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
}

static void scene_text(GContext* ctx, GSize s) {
    int cx = s.w / 2;
    FContext f;
    fctx_init_context(&f, ctx);
    fctx_set_fill_color(&f, GColorWhite);
    fctx_begin_fill(&f);
    text(&f, "12:34", FPointI(cx, 30), 30, GTextAlignmentCenter, FTextAnchorCapMiddle);
    text(&f, "Left", FPointI(20, 66), 12, GTextAlignmentLeft, FTextAnchorBaseline);
    text(&f, "Right", FPointI(s.w - 20, 70), 12, GTextAlignmentRight, FTextAnchorTop);
    text(&f, "Mid", FPointI(cx, 94), 12, GTextAlignmentCenter, FTextAnchorMiddle);
    text(&f, "CapTop", FPointI(cx, 110), 10, GTextAlignmentCenter, FTextAnchorCapTop);
    text(&f, "Bottom", FPointI(cx, 138), 10, GTextAlignmentCenter, FTextAnchorBottom);
    fctx_end_fill(&f);

    // Rotated, sub-pixel offset, em height.
    fctx_set_fill_color(&f, GColorYellow);
    fctx_begin_fill(&f);
    fctx_set_text_em_height(&f, s_font, 18);
    fctx_set_offset(&f, FPoint(INT_TO_FIXED(cx) + 5, INT_TO_FIXED(s.h - 14) + 3));
    fctx_set_rotation(&f, -TRIG_MAX_ANGLE / 24);
    fctx_draw_string(&f, "fctx 2", s_font, GTextAlignmentCenter, FTextAnchorBaseline);
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
}

static void scene_clip(GContext* ctx, GSize s) {
    int cx = s.w / 2;
    // A strip: drawing is clipped to it.
    GRect strip = GRect(s.w / 6, s.h / 2 - 24, s.w * 2 / 3, 48);
    FContext f;
    CHECK(fctx_init_context_rect(&f, ctx, strip), "init strip");
    fctx_set_fill_color(&f, GColorOrange);
    fctx_begin_fill(&f);
    circle(&f, FPointI(strip.origin.x, strip.origin.y + 24), INT_TO_FIXED(30));
    fctx_end_fill(&f);
    fctx_set_fill_color(&f, GColorWhite);
    fctx_begin_fill(&f);
    text(&f, "12:34", FPointI(cx + 8, strip.origin.y + 24), 40, GTextAlignmentCenter, FTextAnchorCapMiddle);
    fctx_end_fill(&f);
    fctx_deinit_context(&f);

    // A rect hanging off the top left corner is clipped to the screen.
    CHECK(fctx_init_context_rect(&f, ctx, GRect(-20, -20, 60, 60)), "init corner");
    CHECK(f.flag_bounds.size.w == 40 && f.flag_bounds.size.h == 40, "corner clipped to %dx%d",
          f.flag_bounds.size.w, f.flag_bounds.size.h);
    fctx_set_fill_color(&f, GColorGreen);
    fctx_begin_fill(&f);
    circle(&f, FPointI(20, 20), INT_TO_FIXED(30));
    fctx_end_fill(&f);
    fctx_deinit_context(&f);

    // Entirely off screen: init fails, drawing is a no-op.
    CHECK(!fctx_init_context_rect(&f, ctx, GRect(s.w + 10, 0, 20, 20)), "init off screen");
    fctx_begin_fill(&f);
    circle(&f, FPointI(0, 0), INT_TO_FIXED(10));
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
}

static void scene_colors(GContext* ctx, GSize s) {
    int cx = s.w / 2, cy = s.h / 2;
    FContext f;
    fctx_init_context(&f, ctx);
    // Overlapping fills blend at the edges.
    GColor colors[3] = { GColorRed, GColorGreen, GColorBlue };
    for (int i = 0; i < 3; i++) {
        int32_t a = TRIG_MAX_ANGLE * i / 3;
        fctx_set_fill_color(&f, colors[i]);
        fctx_begin_fill(&f);
        circle(&f, FPoint(INT_TO_FIXED(cx) + INT_TO_FIXED(sin_lookup(a) * 16) / TRIG_MAX_RATIO,
                          INT_TO_FIXED(cy - 36) - INT_TO_FIXED(cos_lookup(a) * 16) / TRIG_MAX_RATIO),
               INT_TO_FIXED(22));
        fctx_end_fill(&f);
    }
    // Color bias thins and thickens the same text.
    int16_t bias[3] = { -4, 0, 4 };
    for (int i = 0; i < 3; i++) {
        fctx_set_fill_color(&f, GColorWhite);
        fctx_set_color_bias(&f, bias[i]);
        fctx_begin_fill(&f);
        text(&f, "Bias", FPointI(cx, cy + 12 + 14 * i), 11, GTextAlignmentCenter, FTextAnchorCapMiddle);
        fctx_end_fill(&f);
    }
    fctx_set_color_bias(&f, 0);
    fctx_set_offset(&f, FPointZero);
    fctx_set_scale(&f, FPointOne, FPointOne);
    // Grays (dithered on BW).
    GColor grays[4] = { GColorWhite, GColorLightGray, GColorDarkGray, GColorOrange };
    for (int i = 0; i < 4; i++) {
        fctx_set_fill_color(&f, grays[i]);
        fctx_begin_fill(&f);
        FPoint r[4] = { FPointI(cx - 48 + 24 * i, s.h - 34), FPointI(cx - 26 + 24 * i, s.h - 34),
                        FPointI(cx - 26 + 24 * i, s.h - 14), FPointI(cx - 48 + 24 * i, s.h - 14) };
        fctx_draw_path(&f, r, 4);
        fctx_end_fill(&f);
    }
    fctx_deinit_context(&f);
}

static void scene_fallback(GContext* ctx, GSize s) {
    // Too little heap for the anti-aliasing buffer, enough for 1 bit.
    stub_bitmap_limit = (size_t)s.w * s.h / 4;
    FContext f;
    CHECK(fctx_init_context(&f, ctx), "init with little heap");
    CHECK(!f.aa, "expected the 1 bit fallback");
    stub_bitmap_limit = 0;
    fctx_set_fill_color(&f, GColorGreen);
    fctx_begin_fill(&f);
    circle(&f, FPointI(s.w / 2, s.h / 3), INT_TO_FIXED(22));
    fctx_end_fill(&f);
    fctx_deinit_context(&f);

    // No heap at all: init fails, drawing is a no-op.
    stub_bitmap_limit = 1;
    CHECK(!fctx_init_context(&f, ctx), "init with no heap");
    stub_bitmap_limit = 0;
    fctx_begin_fill(&f);
    circle(&f, FPointI(s.w / 2, s.h * 2 / 3), INT_TO_FIXED(22));
    fctx_end_fill(&f);
    fctx_deinit_context(&f);

    // Kept buffer: the second context reuses the first one's buffer.
    fctx_keep_buffer(true);
    fctx_init_context(&f, ctx);
    GBitmap* first = f.flag_buffer;
    fctx_deinit_context(&f);
    fctx_init_context(&f, ctx);
    CHECK(f.flag_buffer == first, "kept buffer not reused");
    fctx_set_fill_color(&f, GColorCyan);
    fctx_begin_fill(&f);
    star(&f, FPointI(s.w / 2, s.h * 2 / 3), 10, 20);
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
    fctx_keep_buffer(false);
}

static void scene_kerning(GContext* ctx, GSize s) {
    int cx = s.w / 2;
    FContext f;
    fctx_init_context(&f, ctx);
    fctx_set_fill_color(&f, GColorWhite);
    fctx_begin_fill(&f);
    FFont* rows[4] = { s_kern, s_kern, s_kern, s_kern_nomerge };
    const char* text[4] = { "AVAVA", "ToTo", "XoX", "XoX" };
    for (int i = 0; i < 4; i++) {
        fctx_set_text_cap_height(&f, rows[i], 22);
        fctx_set_offset(&f, FPointI(cx, 26 + 34 * i));
        fctx_draw_string(&f, text[i], rows[i], GTextAlignmentCenter, FTextAnchorCapMiddle);
    }
    // A missing font draws nothing.
    fctx_draw_string(&f, "AV", NULL, GTextAlignmentCenter, FTextAnchorCapMiddle);
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
}

static void fill(FContext* f, GColor c) {
    fctx_end_fill(f);
    fctx_set_fill_color(f, c);
    fctx_begin_fill(f);
}

static void scene_shapes(GContext* ctx, GSize s) {
    int cx = s.w / 2;
    FContext f;
    fctx_init_context(&f, ctx);
    fctx_begin_fill(&f);

    // Lines: butt, round, square caps; thin, sub-pixel, diagonal.
    FCap caps[3] = { FCapButt, FCapRound, FCapSquare };
    GColor colors[3] = { GColorRed, GColorGreen, GColorCyan };
    for (int i = 0; i < 3; i++) {
        fill(&f, colors[i]);
        fctx_draw_line(&f, FPointI(cx - 50, 16 + 12 * i), FPointI(cx - 10, 16 + 12 * i), INT_TO_FIXED(8), caps[i]);
        fctx_draw_line(&f, FPointI(cx + 10 + 14 * i, 10), FPointI(cx + 22 + 14 * i, 42), INT_TO_FIXED(5), caps[i]);
    }
    fill(&f, GColorWhite);
    fctx_draw_line(&f, FPoint(INT_TO_FIXED(cx - 50), INT_TO_FIXED(54) + 8), FPointI(cx + 50, 52), FIX1, FCapButt);
    fctx_draw_line(&f, FPointI(cx - 40, 60), FPointI(cx - 40, 60), INT_TO_FIXED(6), FCapRound); // dot
    fctx_draw_line(&f, FPointI(cx - 28, 60), FPointI(cx - 28, 60), INT_TO_FIXED(6), FCapSquare);
    fctx_draw_line(&f, FPointI(cx - 16, 60), FPointI(cx - 16, 60), INT_TO_FIXED(6), FCapButt); // nothing

    // Arcs: a progress ring at 70 %, a pie slice, a sliver crossing 12
    // o'clock (end before start wraps), a full ring.
    fill(&f, GColorDarkGray);
    fctx_draw_arc(&f, FPointI(cx - 40, 96), INT_TO_FIXED(14), INT_TO_FIXED(20), 0, TRIG_MAX_ANGLE);
    fill(&f, GColorOrange);
    fctx_draw_arc(&f, FPointI(cx - 40, 96), INT_TO_FIXED(14), INT_TO_FIXED(20), 0, TRIG_MAX_ANGLE * 7 / 10);
    fill(&f, GColorYellow);
    fctx_draw_arc(&f, FPointI(cx, 96), 0, INT_TO_FIXED(20), TRIG_MAX_ANGLE / 8, TRIG_MAX_ANGLE * 3 / 8);
    fctx_draw_arc(&f, FPointI(cx, 96), INT_TO_FIXED(17), INT_TO_FIXED(20), TRIG_MAX_ANGLE * 15 / 16, TRIG_MAX_ANGLE / 16);
    fill(&f, GColorMagenta);
    fctx_draw_arc(&f, FPointI(cx + 40, 96), INT_TO_FIXED(10), INT_TO_FIXED(20), TRIG_MAX_ANGLE / 2, TRIG_MAX_ANGLE * 5 / 2);

    // Rounded rectangles: square corners, small radius, a pill (radius
    // clamped), and one through the transform (rotated, scaled 2x).
    fill(&f, GColorBlue);
    fctx_draw_round_rect(&f, (FRect){ FPointI(cx - 60, 124), { INT_TO_FIXED(20), INT_TO_FIXED(14) } }, 0);
    fctx_draw_round_rect(&f, (FRect){ FPointI(cx - 34, 124), { INT_TO_FIXED(24), INT_TO_FIXED(14) } }, INT_TO_FIXED(4));
    fctx_draw_round_rect(&f, (FRect){ FPointI(cx - 4, 124), { INT_TO_FIXED(30), INT_TO_FIXED(14) } }, INT_TO_FIXED(99));
    fill(&f, GColorGreen);
    fctx_set_scale(&f, FPointI(1, 1), FPointI(2, 2));
    fctx_set_rotation(&f, TRIG_MAX_ANGLE / 12);
    fctx_set_offset(&f, FPointI(cx + 46, 132));
    fctx_draw_round_rect(&f, (FRect){ FPointI(-6, -4), { INT_TO_FIXED(12), INT_TO_FIXED(8) } }, INT_TO_FIXED(3));

    // An analog hand: a round-capped line rotated about the pivot.
    fill(&f, GColorRed);
    fctx_set_scale(&f, FPointOne, FPointOne);
    fctx_set_rotation(&f, TRIG_MAX_ANGLE * 40 / 360);
    fctx_set_offset(&f, FPointI(cx, s.h - 12));
    fctx_draw_line(&f, FPointI(0, 6), FPointI(0, -24), INT_TO_FIXED(4), FCapRound);
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
}

static void scene_lines(GContext* ctx, GSize s) {
    int cx = s.w / 2, cy = s.h / 2;
    FContext f;
    fctx_init_context(&f, ctx);
    fctx_set_fill_color(&f, GColorWhite);
    fctx_begin_fill(&f);
    int inset = cx - 50;
    text(&f, "Left\naligned", FPointI(inset, 18), 9, GTextAlignmentLeft, FTextAnchorTop);
    text(&f, "Right\nside", FPointI(s.w - inset, 18), 9, GTextAlignmentRight, FTextAnchorTop);
    text(&f, "two\nlines", FPointI(cx, cy - 12), 9, GTextAlignmentCenter, FTextAnchorMiddle);
    text(&f, "last line\nat bottom", FPointI(cx, s.h - 10), 9, GTextAlignmentCenter, FTextAnchorBottom);
    fctx_end_fill(&f);

    // Letter spacing: 3 px wider, 1 px tighter, then back to 0.
    fctx_set_fill_color(&f, GColorYellow);
    fctx_begin_fill(&f);
    fctx_set_text_letter_spacing(&f, INT_TO_FIXED(3));
    text(&f, "12:34", FPointI(cx, cy + 16), 10, GTextAlignmentCenter, FTextAnchorCapMiddle);
    fctx_set_text_letter_spacing(&f, -FIX1);
    text(&f, "12:34", FPointI(cx, cy + 32), 10, GTextAlignmentCenter, FTextAnchorCapMiddle);
    fctx_set_text_letter_spacing(&f, 0);
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
}

static void scene_arc_lines(GContext* ctx, GSize s) {
    int cx = s.w / 2;
    FContext f;
    fctx_init_context(&f, ctx);
    fctx_begin_fill(&f);

    // Butt, round and square caps over the same 3/4 turn, wrapping past 12.
    FCap caps[3] = { FCapButt, FCapRound, FCapSquare };
    GColor colors[3] = { GColorRed, GColorGreen, GColorCyan };
    for (int i = 0; i < 3; i++) {
        fill(&f, colors[i]);
        fctx_draw_arc_line(&f, FPointI(cx - 42 + 42 * i, 34), INT_TO_FIXED(14), INT_TO_FIXED(8),
                           TRIG_MAX_ANGLE * 5 / 8, TRIG_MAX_ANGLE * 3 / 8, caps[i]);
    }
    // Round caps apart, meeting, nearly closed, closed.
    int32_t percent[4] = { 70, 88, 94, 100 };
    fill(&f, GColorOrange);
    for (int i = 0; i < 4; i++) {
        fctx_draw_arc_line(&f, FPointI(cx - 48 + 32 * i, 76), INT_TO_FIXED(10), INT_TO_FIXED(8),
                           0, TRIG_MAX_ANGLE * percent[i] / 100, FCapRound);
    }
    // No length: nothing, a dot, a square. Then a line as wide as it can be.
    fill(&f, GColorYellow);
    for (int i = 0; i < 3; i++) {
        fctx_draw_arc_line(&f, FPointI(cx - 48 + 24 * i, 124), INT_TO_FIXED(16), INT_TO_FIXED(8), 0, 0, caps[i]);
    }
    fctx_draw_arc_line(&f, FPointI(cx + 36, 116), INT_TO_FIXED(8), INT_TO_FIXED(99), 0, TRIG_MAX_ANGLE / 4, FCapRound);
    // Through the transform: 2x, rotated.
    fill(&f, GColorMagenta);
    fctx_set_scale(&f, FPointI(1, 1), FPointI(2, 2));
    fctx_set_rotation(&f, -TRIG_MAX_ANGLE / 8);
    fctx_set_offset(&f, FPointI(cx, s.h - 8));
    fctx_draw_arc_line(&f, FPointZero, INT_TO_FIXED(12), INT_TO_FIXED(3), 0, TRIG_MAX_ANGLE / 4, FCapRound);
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
}

static void scene_text_arc(GContext* ctx, GSize s) {
    int cx = s.w / 2, cy = s.h / 2;
    FContext f;
    fctx_init_context(&f, ctx);
    fctx_begin_fill(&f);
    fctx_set_offset(&f, FPointI(cx, cy));
    // The circles the text runs on.
    fill(&f, GColorDarkGray);
    fctx_draw_arc(&f, FPointZero, INT_TO_FIXED(54) - 8, INT_TO_FIXED(54) + 8, 0, TRIG_MAX_ANGLE);
    fctx_draw_arc(&f, FPointZero, INT_TO_FIXED(24) - 8, INT_TO_FIXED(24) + 8, 0, TRIG_MAX_ANGLE);

    // Baseline outside the circle, cap top on it, each way round; aligned by
    // the start, the middle and the end at 12, 3 and 9 o'clock.
    fill(&f, GColorWhite);
    fctx_set_text_cap_height(&f, s_font, 9);
    fctx_set_rotation(&f, 0);
    fctx_draw_string_arc(&f, "Left 12", s_font, INT_TO_FIXED(54), FTextFaceOut, GTextAlignmentLeft, FTextAnchorBaseline);
    fctx_set_rotation(&f, TRIG_MAX_ANGLE * 3 / 8);
    fctx_draw_string_arc(&f, "Up", s_font, INT_TO_FIXED(54), FTextFaceUp, GTextAlignmentCenter, FTextAnchorCapTop);
    fctx_set_rotation(&f, TRIG_MAX_ANGLE / 2);
    fctx_draw_string_arc(&f, "under", s_font, INT_TO_FIXED(54), FTextFaceIn, GTextAlignmentCenter, FTextAnchorCapTop);
    fctx_set_rotation(&f, -TRIG_MAX_ANGLE / 4);
    fctx_draw_string_arc(&f, "End 9", s_font, INT_TO_FIXED(54), FTextFaceOut, GTextAlignmentRight, FTextAnchorBaseline);

    // Two lines on circles of their own, spaced alike; a tight circle.
    fill(&f, GColorYellow);
    fctx_set_text_cap_height(&f, s_font, 6);
    fctx_set_rotation(&f, TRIG_MAX_ANGLE / 16);
    fctx_draw_string_arc(&f, "two\nlines", s_font, INT_TO_FIXED(36), FTextFaceOut, GTextAlignmentCenter, FTextAnchorCapMiddle);
    fctx_set_rotation(&f, TRIG_MAX_ANGLE * 9 / 16);
    fctx_draw_string_arc(&f, "two\nlines", s_font, INT_TO_FIXED(36), FTextFaceUp, GTextAlignmentCenter, FTextAnchorCapMiddle);
    fill(&f, GColorCyan);
    fctx_set_rotation(&f, 0);
    fctx_set_text_letter_spacing(&f, FIX1);
    fctx_draw_string_arc(&f, "0123456789", s_font, INT_TO_FIXED(12), FTextFaceOut, GTextAlignmentCenter, FTextAnchorBaseline);
    fctx_set_text_letter_spacing(&f, 0);
    // Nothing: no circle, no font.
    fctx_draw_string_arc(&f, "12", s_font, 0, FTextFaceOut, GTextAlignmentCenter, FTextAnchorBaseline);
    fctx_draw_string_arc(&f, "12", NULL, INT_TO_FIXED(20), FTextFaceOut, GTextAlignmentCenter, FTextAnchorBaseline);
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
}

static int distance(FPoint a, FPoint b) {
    return (int)lround(hypot(a.x - b.x, a.y - b.y));
}

static void check_round_corners(void) {
    FPoint out[5 * FPOINTS_PER_CORNER];
    // A box: each corner is a quarter circle around a point radius inside it.
    FPoint box[4] = { FPointI(-50, -30), FPointI(50, -30), FPointI(50, 30), FPointI(-50, 30) };
    fixed_t r = INT_TO_FIXED(20);
    CHECK(fpoint_round_corners(out, box, 4, true, r) == 28, "box points");
    for (int i = 0; i < 28; i++) {
        FPoint b = box[i / 7];
        FPoint c = FPoint(b.x + (b.x < 0 ? r : -r), b.y + (b.y < 0 ? r : -r));
        CHECK(abs(distance(out[i], c) - r) <= 1, "box point %d is %d from its center", i, distance(out[i], c));
    }
    CHECK(out[0].x == box[0].x && out[6].y == box[0].y, "box corner ends off its sides");
    // Too large for the short sides: half of them.
    CHECK(fpoint_round_corners(out, box, 4, true, INT_TO_FIXED(500)) == 28, "large radius points");
    CHECK(distance(out[0], box[0]) == INT_TO_FIXED(30) && distance(out[6], box[0]) == INT_TO_FIXED(30), "large radius not capped");
    // An equilateral triangle rounded to its inner circle is that circle.
    FPoint tri[3];
    for (int i = 0; i < 3; i++) {
        tri[i] = fpoint_polar(FPointZero, i * TRIG_MAX_ANGLE / 3, INT_TO_FIXED(60));
    }
    CHECK(fpoint_round_corners(out, tri, 3, true, INT_TO_FIXED(30)) == 21, "triangle points");
    for (int i = 0; i < 21; i++) {
        CHECK(abs(distance(out[i], FPointZero) - INT_TO_FIXED(30)) <= 2, "triangle point %d", i);
    }
    // Open: the ends stay. So do repeated, straight on and unrounded points.
    CHECK(fpoint_round_corners(out, box, 4, false, r) == 16, "open points");
    CHECK(distance(out[0], box[0]) == 0 && distance(out[15], box[3]) == 0, "open ends moved");
    FPoint odd[5] = { FPointI(0, 0), FPointI(10, 0), FPointI(20, 0), FPointI(20, 0), FPointI(20, 10) };
    CHECK(fpoint_round_corners(out, odd, 5, false, r) == 5, "straight or repeated points rounded");
    CHECK(fpoint_round_corners(out, box, 4, true, 0) == 4, "radius 0");
    CHECK(fpoint_round_corners(out, box, 0, true, r) == 0, "no points");
    CHECK(fpoint_round_corners(out, box, 1, true, r) == 1, "one point");
    // Straight back: no circle fits, but nothing breaks.
    CHECK(fpoint_round_corners(out, box, 2, true, r) == 14, "two points");
}

static void scene_text_path(GContext* ctx, GSize s) {
    FContext f;
    fctx_init_context(&f, ctx);
    fctx_begin_fill(&f);
    fctx_set_offset(&f, FPointI(s.w / 2, s.h / 2));

    // A square with sharp corners, all the way round. Rotation is ignored.
    FPoint square[4] = { FPointI(-48, -48), FPointI(48, -48), FPointI(48, 48), FPointI(-48, 48) };
    fill(&f, GColorWhite);
    fctx_set_text_cap_height(&f, s_font, 9);
    fctx_set_rotation(&f, TRIG_MAX_ANGLE / 8);
    fctx_draw_string_path(&f, "AROUND THE SQUARE AND ALL THE WAY BACK, past its end", s_font, square, 4, true,
                          GTextAlignmentLeft, FTextAnchorBaseline);
    CHECK(f.transform_rotation == TRIG_MAX_ANGLE / 8 && f.transform_offset.x == INT_TO_FIXED(s.w / 2), "transform changed");

    // Open: a spiral from its start, a wave from its middle, a corner to its end.
    FPoint p[61];
    for (int i = 0; i < 61; i++) {
        p[i] = fpoint_polar(FPointI(0, -8), i * TRIG_MAX_ANGLE / 30, INT_TO_FIXED(8) + i * 6);
    }
    fill(&f, GColorYellow);
    fctx_set_text_cap_height(&f, s_font, 6);
    fctx_draw_string_path(&f, "a spiral, all the way out to its end and off it", s_font, p, 61, false,
                          GTextAlignmentLeft, FTextAnchorBaseline);
    for (int i = 0; i < 25; i++) {
        p[i] = FPoint(INT_TO_FIXED(-42 + i * 84 / 24), INT_TO_FIXED(36) + sin_lookup(i * TRIG_MAX_ANGLE / 12) * 64 / TRIG_MAX_RATIO);
    }
    fill(&f, GColorCyan);
    fctx_set_text_letter_spacing(&f, FIX1);
    fctx_draw_string_path(&f, "wave AV", s_font, p, 25, false, GTextAlignmentCenter, FTextAnchorCapMiddle);
    fctx_set_text_letter_spacing(&f, 0);
    // Closed, over the first point: centered on it and ending at it. The
    // repeated point is a segment without length.
    FPoint top[5] = { FPointI(0, -64), FPointI(0, -64), FPointI(40, -64), FPointI(40, -60), FPointI(-40, -60) };
    fill(&f, GColorGreen);
    fctx_draw_string_path(&f, "MIDDLE", s_font, top, 5, true, GTextAlignmentCenter, FTextAnchorBaseline);
    for (int i = 0; i < 5; i++) {
        top[i].y += INT_TO_FIXED(134);
    }
    fctx_draw_string_path(&f, "END", s_font, top, 5, true, GTextAlignmentRight, FTextAnchorBaseline);

    // Nothing: no path, no length, no font, no text.
    FPoint same[2] = { FPointZero, FPointZero };
    fctx_draw_string_path(&f, "12", s_font, square, 1, false, GTextAlignmentLeft, FTextAnchorBaseline);
    fctx_draw_string_path(&f, "12", s_font, NULL, 4, true, GTextAlignmentLeft, FTextAnchorBaseline);
    fctx_draw_string_path(&f, "12", s_font, same, 2, true, GTextAlignmentLeft, FTextAnchorBaseline);
    fctx_draw_string_path(&f, "12", NULL, square, 4, true, GTextAlignmentLeft, FTextAnchorBaseline);
    fctx_draw_string_path(&f, "", s_font, square, 4, true, GTextAlignmentRight, FTextAnchorBaseline);
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
}

// A frame around the layer's edge and text in its middle, in its coordinates.
static void draw_panel(GContext* ctx, const Layer* layer, GColor c) {
    FContext f;
    CHECK(fctx_init_context_layer(&f, ctx, layer), "init layer");
    int w = layer->bounds.size.w, h = layer->bounds.size.h;
    fctx_set_fill_color(&f, c);
    fctx_begin_fill(&f);
    fctx_draw_round_rect(&f, (FRect){ FPointZero, { INT_TO_FIXED(w), INT_TO_FIXED(h) } }, INT_TO_FIXED(8));
    fctx_draw_round_rect(&f, (FRect){ FPointI(2, 2), { INT_TO_FIXED(w - 4), INT_TO_FIXED(h - 4) } }, INT_TO_FIXED(6));
    text(&f, "12:34", FPointI(w / 2, h / 2), 14, GTextAlignmentCenter, FTextAnchorCapMiddle);
    circle(&f, FPointI(10, 10), INT_TO_FIXED(4)); // plotting too
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
}

static void scene_layer(GContext* ctx, GSize s) {
    int cx = s.w / 2;
    Layer root = { NULL, GRect(0, 0, s.w, s.h), GRect(0, 0, s.w, s.h) };
    Layer group = { &root, GRect(cx - 50, 20, 100, 120), GRect(0, 0, 100, 120) };
    Layer panel = { &group, GRect(10, 6, 80, 34), GRect(0, 0, 80, 34) };
    draw_panel(ctx, &panel, GColorCyan);
    // Scrolled 20 px down: the top of its 60 px is above the frame, clipped.
    Layer scrolled = { &group, GRect(10, 50, 80, 34), GRect(0, -20, 80, 60) };
    draw_panel(ctx, &scrolled, GColorOrange);
    // Hanging off the left edge of the screen.
    Layer edge = { &root, GRect(-30, s.h / 2 + 24, 80, 34), GRect(0, 0, 80, 34) };
    draw_panel(ctx, &edge, GColorGreen);

    FContext f;
    CHECK(fctx_init_context_layer(&f, ctx, &panel), "init layer");
    CHECK(f.flag_bounds.size.w == 80 && f.flag_bounds.size.h == 34, "layer buffer %dx%d",
          f.flag_bounds.size.w, f.flag_bounds.size.h);
    fctx_deinit_context(&f);
    Layer off = { &root, GRect(s.w, 0, 20, 20), GRect(0, 0, 20, 20) };
    CHECK(!fctx_init_context_layer(&f, ctx, &off), "init layer off screen");
}

#include "recipes.c"

static void scene_recipe_analog_clock(GContext* ctx, GSize s) {
    draw_clock(ctx, GRect(0, 0, s.w, s.h), 10, 8);
}

static void scene_recipe_progress_ring(GContext* ctx, GSize s) {
    draw_progress(ctx, GRect(0, 0, s.w, s.h), s_font, 70);
}

static void scene_recipe_digital_clock(GContext* ctx, GSize s) {
    draw_time(ctx, GRect(0, 0, s.w, s.h), s_font, "12:34", "FRI 18 DEC");
}

static void scene_recipe_curved_text(GContext* ctx, GSize s) {
    draw_curved(ctx, GRect(0, 0, s.w, s.h), s_font, "FRIDAY", "18 DECEMBER");
}

static void scene_recipe_text_path(GContext* ctx, GSize s) {
    draw_paths(ctx, GRect(0, 0, s.w, s.h), s_font, "AROUND THE BOX AND ALL THE WAY BACK", "one squiggly line");
}

static void scene_recipe_svg_icon(GContext* ctx, GSize s) {
    draw_icons(ctx, GRect(0, 0, s.w, s.h), s_heart);
}

static void scene_recipe_rect_context(GContext* ctx, GSize s) {
    draw_time(ctx, GRect(0, 0, s.w, s.h), s_font, "12:34", "FRI 18 DEC");
    draw_seconds(ctx, GRect(0, 0, s.w, s.h), 42);
}

typedef void (*Scene)(GContext* ctx, GSize s);
static const struct { const char* name; Scene draw; } k_scenes[] = {
    { "circles", scene_circles },
    { "polygons", scene_polygons },
    { "fpath", scene_fpath },
    { "text", scene_text },
    { "clip", scene_clip },
    { "colors", scene_colors },
    { "fallback", scene_fallback },
    { "kerning", scene_kerning },
    { "shapes", scene_shapes },
    { "lines", scene_lines },
    { "arc-lines", scene_arc_lines },
    { "layer", scene_layer },
    { "text-arc", scene_text_arc },
    { "text-path", scene_text_path },
    { "recipe-analog-clock", scene_recipe_analog_clock },
    { "recipe-progress-ring", scene_recipe_progress_ring },
    { "recipe-digital-clock", scene_recipe_digital_clock },
    { "recipe-curved-text", scene_recipe_curved_text },
    { "recipe-text-path", scene_recipe_text_path },
    { "recipe-svg-icon", scene_recipe_svg_icon },
    { "recipe-rect-context", scene_recipe_rect_context },
};

// --------------------------------------------------------------------------
// Output
// --------------------------------------------------------------------------

// Visible pixels as GColor8 bytes (BW: 0xFF white, 0xC0 black).
static uint8_t* screen_pixels(GContext* ctx, GSize s) {
    GBitmap* fb = stub_screen_bitmap(ctx);
    uint8_t* px = calloc((size_t)s.w * s.h, 1);
    for (int y = 0; y < s.h; ++y) {
        GBitmapDataRowInfo row = gbitmap_get_data_row_info(fb, y);
        for (int x = row.min_x; x <= row.max_x; ++x) {
#ifdef PBL_COLOR
            px[y * s.w + x] = row.data[x];
#else
            px[y * s.w + x] = (row.data[x / 8] >> (x % 8)) & 1 ? 0xFF : 0xC0;
#endif
        }
    }
    return px;
}

static uint64_t fnv1a(const uint8_t* p, size_t n) {
    uint64_t h = 0xcbf29ce484222325ULL;
    while (n--) {
        h = (h ^ *p++) * 0x100000001b3ULL;
    }
    return h;
}

static void put32(FILE* f, uint32_t v) {
    uint8_t b[4] = { v >> 24, v >> 16, v >> 8, v };
    fwrite(b, 1, 4, f);
}

static void png_chunk(FILE* f, const char* type, const uint8_t* data, uint32_t len) {
    if (!data) {
        data = (const uint8_t*)""; // fwrite must not get NULL, and crc32 returns 0 for it
    }
    put32(f, len);
    fwrite(type, 1, 4, f);
    fwrite(data, 1, len, f);
    uLong crc = crc32(crc32(0, (const Bytef*)type, 4), data, len);
    put32(f, (uint32_t)crc);
}

// 8 bit palette PNG, palette index = GColor8 value.
static void write_png(const char* path, const uint8_t* px, GSize s) {
    FILE* f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "cannot write %s\n", path);
        exit(2);
    }
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    uint8_t ihdr[13] = { 0, 0, s.w >> 8, s.w, 0, 0, s.h >> 8, s.h, 8, 3, 0, 0, 0 };
    png_chunk(f, "IHDR", ihdr, 13);
    uint8_t plte[256 * 3];
    for (int i = 0; i < 256; i++) {
        plte[i * 3 + 0] = ((i >> 4) & 3) * 85;
        plte[i * 3 + 1] = ((i >> 2) & 3) * 85;
        plte[i * 3 + 2] = (i & 3) * 85;
    }
    png_chunk(f, "PLTE", plte, sizeof(plte));
    size_t raw_len = (size_t)(s.w + 1) * s.h;
    uint8_t* raw = calloc(raw_len, 1);
    for (int y = 0; y < s.h; y++) {
        memcpy(raw + y * (s.w + 1) + 1, px + y * s.w, s.w);
    }
    uLongf z_len = compressBound(raw_len);
    uint8_t* z = malloc(z_len);
    compress2(z, &z_len, raw, raw_len, 9);
    png_chunk(f, "IDAT", z, (uint32_t)z_len);
    png_chunk(f, "IEND", NULL, 0);
    fclose(f);
    free(raw);
    free(z);
}

// --------------------------------------------------------------------------

// On a circle so large that it is flat, text lands where fctx_draw_string puts
// it: same kerning, letter spacing, alignment, anchor and line height.
static void check_text_arc(FFont* font, const char* str, GTextAlignment align, FTextAnchor anchor, bool out) {
    const int big = 1000;
    GSize s = GSize(144, 144);
    uint8_t* px[2];
    for (int pass = 0; pass < 2; pass++) {
        GContext* ctx = stub_screen_create(s, false, PBL_IF_COLOR_ELSE(0xC0, 0));
        FContext f;
        fctx_init_context(&f, ctx);
        fctx_begin_fill(&f);
        fctx_set_text_cap_height(&f, font, 12);
        fctx_set_text_letter_spacing(&f, FIX1);
        if (pass == 0) {
            fctx_set_offset(&f, FPointI(72, out ? 72 + big : 72 - big));
            fctx_set_rotation(&f, out ? 0 : TRIG_MAX_ANGLE / 2);
            fctx_draw_string_arc(&f, str, font, INT_TO_FIXED(big), FTextFaceUp, align, anchor);
            CHECK(f.transform_offset.y == INT_TO_FIXED(out ? 72 + big : 72 - big)
                  && f.transform_rotation == (out ? 0 : TRIG_MAX_ANGLE / 2), "text arc keeps the transform");
        } else {
            fctx_set_offset(&f, FPointI(72, 72));
            fctx_draw_string(&f, str, font, align, anchor);
        }
        fctx_end_fill(&f);
        fctx_deinit_context(&f);
        px[pass] = screen_pixels(ctx, s);
        stub_screen_destroy(ctx);
    }
    // The circle is 2.6 px lower 72 px from its top, so compare the ink in each
    // column: it must not move sideways, beyond the rounding of the angles (an
    // angle step is 0.1 px on this circle).
    int moved = 0, ink = 0;
    for (int x = 0; x < s.w; x++) {
        int n[2] = { 0, 0 };
        for (int i = 0; i < 2; i++) {
            for (int y = 0; y < s.h; y++) n[i] += px[i][y * s.w + x] & 3;
        }
        moved += abs(n[0] - n[1]);
        ink += n[1];
    }
    CHECK(ink > 100 && moved * 100 <= ink * PBL_IF_COLOR_ELSE(20, 25), "text arc \"%s\" align %d anchor %d %s: %d of %d ink moved",
          str, align, anchor, out ? "out" : "in", moved, ink);
    free(px[0]);
    free(px[1]);
}

// An arc with round caps is the butt arc and a dot at each end, each in its
// own fill: no hole, whatever the gap between the ends.
static void check_arc_line(int r, int width, int32_t start, int32_t span) {
    GSize s = GSize(144, 144);
    FPoint c = FPointI(72, 72);
    uint8_t* px[2];
    for (int pass = 0; pass < 2; pass++) {
        GContext* ctx = stub_screen_create(s, false, PBL_IF_COLOR_ELSE(0xC0, 0));
        FContext f;
        fctx_init_context(&f, ctx);
        fctx_begin_fill(&f);
        if (pass == 0) {
            fctx_draw_arc_line(&f, c, INT_TO_FIXED(r), INT_TO_FIXED(width), start, start + span, FCapRound);
        } else {
            fctx_draw_arc(&f, c, INT_TO_FIXED(r) - INT_TO_FIXED(width) / 2, INT_TO_FIXED(r) + INT_TO_FIXED(width) / 2,
                          start, start + span);
            for (int i = 0; i < 2; i++) {
                fill(&f, GColorWhite);
                FPoint p = fpoint_polar(c, start + i * span, INT_TO_FIXED(r));
                fctx_draw_line(&f, p, p, INT_TO_FIXED(width), FCapRound);
            }
        }
        fctx_end_fill(&f);
        fctx_deinit_context(&f);
        px[pass] = screen_pixels(ctx, s);
        stub_screen_destroy(ctx);
    }
    // Edge pixels may round differently; none may go from empty to full (on BW
    // every difference is that, so only their number counts).
    int wrong = 0, differ = 0;
    for (int i = 0; i < s.w * s.h; i++) {
        int d = abs((px[0][i] & 3) - (px[1][i] & 3));
        wrong += d > PBL_IF_COLOR_ELSE(2, 3);
        differ += d > 0;
    }
    // Blending three fills darkens or lightens the seams a little.
    CHECK(wrong == 0 && differ <= 5 * width + 16, "arc line r %d width %d start %d span %d: %d wrong, %d differ",
          r, width, (int)start, (int)span, wrong, differ);
    free(px[0]);
    free(px[1]);
}

#ifdef PBL_COLOR
// Short of heap, an 8x8 context becomes a 4x4 one, then 1 bit. Each must draw:
// a context that plots at one scale and fills at another leaves a wrong shape.
static void check_aa_fallback(void) {
    GSize s = GSize(144, 168);
    const struct { bool on; size_t limit; bool aa; int shift; } k[] = {
        { true, 0, true, 3 }, { true, 144 * 168 - 1, true, 2 }, { false, 0, true, 2 },
        { true, 144 * 168 / 2 - 1, false, 0 },
    };
    for (size_t i = 0; i < ARRAY_LENGTH(k); i++) {
        GContext* ctx = stub_screen_create(s, false, 0xC0);
        FContext f;
        fctx_enable_aa_8x8(k[i].on);
        stub_bitmap_limit = k[i].limit;
        CHECK(fctx_init_context(&f, ctx), "fallback %d: no context", (int)i);
        stub_bitmap_limit = 0;
        CHECK(f.aa == k[i].aa && (!f.aa || f.aa_shift == k[i].shift), "fallback %d: aa %d shift %d", (int)i, f.aa, f.aa_shift);
        fctx_begin_fill(&f);
        FPoint c = FPointI(72, 84);
        fctx_plot_circle(&f, &c, INT_TO_FIXED(20));
        fctx_end_fill(&f);
        fctx_deinit_context(&f);
        uint8_t* px = screen_pixels(ctx, s);
        int ink = 0;
        for (int p = 0; p < s.w * s.h; p++) ink += px[p] & 3;
        CHECK(abs(ink - 3770) < 80, "fallback %d: %d ink", (int)i, ink); // 3 pi 20^2
        free(px);
        stub_screen_destroy(ctx);
    }
}
#endif

// --------------------------------------------------------------------------

typedef struct {
    const char* name;
    GSize size;
    bool round;
    bool aa;
    bool recipes_only; // sizes added for the docs: the other scenes are drawn for 144x168
} Screen;

static const Screen k_screens[] = {
#ifdef PBL_COLOR
    { "rect", {144, 168}, false, true, false },
    { "round", {180, 180}, true, true, false },
    { "noaa", {144, 168}, false, false, false },
    { "emery", {200, 228}, false, true, true },
    { "gabbro", {260, 260}, true, true, true },
#else
    { "rect", {144, 168}, false, false, false },
#endif
};

static uint64_t render(const char* outdir, const char* variant, const Screen* sc, int k, bool print) {
    GContext* ctx = stub_screen_create(sc->size, sc->round, PBL_IF_COLOR_ELSE(0xC0, 0));
    k_scenes[k].draw(ctx, sc->size);
    uint8_t* px = screen_pixels(ctx, sc->size);
    uint64_t h = fnv1a(px, (size_t)sc->size.w * sc->size.h);
    if (print) {
        char name[128], path[256];
        snprintf(name, sizeof(name), "%s-%s-%s", variant, sc->name, k_scenes[k].name);
        snprintf(path, sizeof(path), "%s/%s.png", outdir, name);
        write_png(path, px, sc->size);
        printf("%s %016llx\n", name, (unsigned long long)h);
    }
    free(px);
    stub_screen_destroy(ctx);
    return h;
}

// UTF-8 decoding, seen through the width of the text.
static void check_utf8(void) {
    // The kern font with its glyphs moved to one code point per UTF-8 length
    // (and U+F600, which U+1F600 must not be taken for).
    FFont* font = ffont_create_from_resource(RES_KERN);
    static const uint16_t points[] = { 'A', 0xE9, 0x20AC, 0xF600 };
    FGlyphRange* range = (FGlyphRange*)(font + 1);
    CHECK(font->glyph_index_length >= ARRAY_LENGTH(points), "kern font has %d ranges", font->glyph_index_length);
    font->glyph_index_length = ARRAY_LENGTH(points);
    font->kern_table_length = 0;
    int32_t adv[ARRAY_LENGTH(points)];
    for (size_t i = 0; i < ARRAY_LENGTH(points); i++) {
        CHECK(range[i].end - range[i].begin == 1, "kern font range %d", (int)i);
        range[i] = (FGlyphRange) { .begin = points[i], .end = points[i] + 1 };
    }
    for (size_t i = 0; i < ARRAY_LENGTH(points); i++) {
        adv[i] = ffont_glyph_info(font, points[i])->horiz_adv_x;
    }
    const struct { const char* text; int count[ARRAY_LENGTH(points)]; } k[] = {
        { "A\xC3\xA9\xE2\x82\xAC\xEF\x98\x80" "A", { 2, 1, 1, 1 } },
        { "A\xF0\x9F\x98\x80" "A", { 2 } },       // emoji: skipped
        { "\xA9\x80\x81" "A", { 1 } },            // stray continuation bytes
        { "\xC3" "A\xE2\x82" "A\xF0" "A", { 3 } }, // cut short: the next one counts
        { "\xC3\xC3\xA9", { 0, 1 } },
        { "\xE2\x82\n\xC3\xA9", { 0, 1 } },       // cut short by a line break
        { "A\xFF\xFE" "A", { 2 } },
        { "A\xC3", { 1 } },                        // cut short by the end
        { "A\xF0\x9F\x98", { 1 } },
    };
    FContext f = { 0 };
    f.transform_scale_from = f.transform_scale_to = FPoint(1, 1); // width in font units
    for (size_t i = 0; i < ARRAY_LENGTH(k); i++) {
        int32_t want = 0;
        for (size_t j = 0; j < ARRAY_LENGTH(points); j++) {
            want += k[i].count[j] * adv[j];
        }
        int32_t got = fctx_string_width(&f, k[i].text, font);
        CHECK(got == want, "utf-8 case %d: width %d, expected %d", (int)i, (int)got, (int)want);
    }
    ffont_destroy(font);
}

int main(int argc, char** argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: %s <outdir> <variant>\n", argv[0]);
        return 2;
    }
#ifdef PBL_COLOR
    bool aa_8x8 = strcmp(argv[2], "color8x8") == 0;
    fctx_enable_aa_8x8(aa_8x8);
#endif
    s_path = fpath_create_from_resource(RES_PATH);
    s_heart = fpath_create_from_resource(RES_HEART);
    FFont* ram = ffont_create_from_resource(RES_FONT);
    FFont* streamed = ffont_create_from_resource_streamed(RES_FONT);
    FFont* kern = ffont_create_from_resource(RES_KERN);
    FFont* kern_streamed = ffont_create_from_resource_streamed(RES_KERN);
    s_kern_nomerge = ffont_create_from_resource(RES_KERN_NOMERGE);
    CHECK(s_path && s_heart && ram && streamed && kern && kern_streamed && s_kern_nomerge, "load resources");

    for (size_t i = 0; i < ARRAY_LENGTH(k_screens); i++) {
        const Screen* sc = &k_screens[i];
#ifdef PBL_COLOR
        if (aa_8x8 && (!sc->aa || sc->recipes_only)) {
            continue; // the same as in the 4x4 variant, or not shown in the docs
        }
        fctx_enable_aa(sc->aa);
#endif
        for (size_t k = 0; k < ARRAY_LENGTH(k_scenes); k++) {
            if (sc->recipes_only && strncmp(k_scenes[k].name, "recipe-", 7) != 0) {
                continue;
            }
            s_font = ram;
            s_kern = kern;
            uint64_t h = render(argv[1], argv[2], sc, k, true);
            // A streamed font draws exactly what the same font in RAM does.
            s_font = streamed;
            s_kern = kern_streamed;
            CHECK(render(argv[1], argv[2], sc, k, false) == h, "%s %s: streamed font differs", sc->name, k_scenes[k].name);
        }
    }

    FContext f;
    GContext* ctx = stub_screen_create(GSize(144, 168), false, 0);
    fctx_init_context(&f, ctx);
    fctx_set_text_em_height(&f, ram, 20);
    fixed_t w = fctx_string_width(&f, "12:34", ram);
    CHECK(w > INT_TO_FIXED(20) && w < INT_TO_FIXED(80), "string width %d", (int)w);
    CHECK(fctx_string_width(&f, "", ram) == 0, "empty string width");
    CHECK(fctx_string_width(&f, "AV", NULL) == 0, "width without a font");
    // Several lines: the widest one.
    CHECK(fctx_string_width(&f, "12\n12:34\n1", ram) == w, "multi-line width");
    CHECK(fctx_string_width(&f, "\n", ram) == 0, "empty lines width");
    // Letter spacing goes between glyphs: 4 gaps in "12:34".
    fctx_set_text_letter_spacing(&f, INT_TO_FIXED(2));
    fixed_t spaced = fctx_string_width(&f, "12:34", ram);
    CHECK(abs(spaced - (w + INT_TO_FIXED(8))) <= 1, "letter spacing width %d vs %d", (int)spaced, (int)w);
    CHECK(abs(fctx_string_width(&f, "1", ram) - fctx_string_width(&f, "1\n1", ram)) == 0, "spacing per line");
    fctx_set_text_letter_spacing(&f, 0);

    // Measuring without a context agrees with measuring in one.
    for (int px = 5; px <= 60; px += 11) {
        fctx_set_text_cap_height(&f, ram, px);
        CHECK(ffont_string_width(ram, "12:34", px) == fctx_string_width(&f, "12:34", ram), "width at %d px", px);
        fctx_set_text_cap_height(&f, kern, px);
        CHECK(ffont_string_width(kern, "AVA\nTo", px) == fctx_string_width(&f, "AVA\nTo", kern), "kerned width at %d px", px);
    }
    CHECK(ffont_string_width(NULL, "12", 20) == 0 && ffont_string_width(ram, NULL, 20) == 0, "width of nothing");
    for (int room = 1; room <= 200; room += 7) {
        int16_t cap = ffont_fit_cap_height(ram, "12:34", 48, INT_TO_FIXED(room));
        CHECK(ffont_string_width(ram, "12:34", cap) <= INT_TO_FIXED(room), "%d px does not fit in %d", cap, room);
        CHECK(cap == 48 || ffont_string_width(ram, "12:34", cap + 1) >= INT_TO_FIXED(room), "%d px is not the largest in %d", cap, room);
    }
    CHECK(ffont_fit_cap_height(ram, "", 48, FIX1) == 48 && ffont_fit_cap_height(ram, "1", 48, 0) == 0, "fit limits");

    check_round_corners();
    FPoint east = fpoint_polar(FPointI(10, 20), TRIG_MAX_ANGLE / 4, INT_TO_FIXED(3000));
    CHECK(abs(east.x - INT_TO_FIXED(3010)) <= 1 && abs(east.y - INT_TO_FIXED(20)) <= 1, "polar %d %d", (int)east.x, (int)east.y);

    // Kerning: pairs from fixtures/kern.svg, k * 72 / 1000 * 16, rounded.
    FGlyph* A = ffont_glyph_info(kern, 'A');
    FGlyph* V = ffont_glyph_info(kern, 'V');
    FGlyph* T = ffont_glyph_info(kern, 'T');
    FGlyph* o = ffont_glyph_info(kern, 'o');
    CHECK(ffont_kerning(kern, A, V) == -230 && ffont_kerning(kern, V, A) == -230, "kerning A V");
    CHECK(ffont_kerning(kern, T, o) == -173, "kerning T o: %d", (int)ffont_kerning(kern, T, o));
    CHECK(ffont_kerning(kern, A, A) == 0 && ffont_kerning(kern, o, T) == 0, "no kerning");
    CHECK(ffont_kerning(kern, NULL, A) == 0 && ffont_kerning(ram, A, V) == 0, "no kerning table");
    fctx_set_text_em_height(&f, kern, 100);
    // Font units to pixels: em height 100 px over 72 units per em.
    fixed_t units = A->horiz_adv_x + ffont_kerning(kern, A, V) + V->horiz_adv_x;
    CHECK(fctx_string_width(&f, "AV", kern) == units * 100 / 72, "kerned width %d", (int)fctx_string_width(&f, "AV", kern));
    CHECK(fctx_string_width(&f, "AA", kern) == 2 * A->horiz_adv_x * 100 / 72, "unkerned width");
    fctx_deinit_context(&f);
    stub_screen_destroy(ctx);
    check_utf8();

#ifdef PBL_COLOR
    fctx_enable_aa(true);
    check_aa_fallback();
    fctx_enable_aa_8x8(aa_8x8);
#endif
    for (int align = GTextAlignmentLeft; align <= GTextAlignmentRight; align++) {
        for (int anchor = FTextAnchorBaseline; anchor <= FTextAnchorBottom; anchor++) {
            for (int out = 0; out < 2; out++) {
                check_text_arc(kern, "AVoT", align, anchor, out);
                check_text_arc(ram, "12:3\n4", align, anchor, out);
            }
        }
    }

    int sizes[4][2] = { { 60, 12 }, { 50, 3 }, { 30, 40 }, { 20, 40 } };
    for (int i = 0; i < 4; i++) {
        for (int deg = 0; deg < 360; deg += 1) {
            check_arc_line(sizes[i][0], sizes[i][1], TRIG_MAX_ANGLE * (deg % 7) / 7, TRIG_MAX_ANGLE * deg / 360);
        }
    }

    // A v1 font (fctx 1.x) is refused by every loader.
    uint8_t buffer[64];
    CHECK(!ffont_create_from_resource(RES_V1), "v1 font loaded");
    CHECK(!ffont_create_from_resource_streamed(RES_V1), "v1 font streamed");
    // Glyphs that fit the streamed font's buffer together are read once.
    FFont* fresh = ffont_create_from_resource_streamed(RES_FONT);
    uint8_t* one = ffont_glyph_outline(fresh, ffont_glyph_info(fresh, '1'));
    uint8_t mark = one[0] ^= 0xFF; // a second read would undo this
    ffont_glyph_outline(fresh, ffont_glyph_info(fresh, 'l'));
    CHECK(ffont_glyph_outline(fresh, ffont_glyph_info(fresh, '1')) == one && one[0] == mark, "streamed glyph read twice");
    CHECK(!ffont_glyph_outline(fresh, ffont_glyph_info(fresh, ' ')), "a space has an outline");
    ffont_destroy(fresh);
    CHECK(!ffont_load_from_resource_into_buffer(RES_V1, buffer), "v1 font loaded into buffer");

    ffont_destroy(kern);
    ffont_destroy(kern_streamed);
    ffont_destroy(s_kern_nomerge);
    ffont_destroy(ram);
    ffont_destroy(streamed);
    fpath_destroy(s_path);
    fpath_destroy(s_heart);
    CHECK(stub_bitmap_count == 0, "%d bitmaps leaked", stub_bitmap_count);
    return s_failures ? 1 : 0;
}
