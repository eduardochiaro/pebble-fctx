// Recipes from docs/pebble-fctx/recipes.md. Each block between "// recipe: <name>" and
// "// end recipe" is copied verbatim into the docs (test/check-docs.js fails
// if they differ), and rendered by render.c into test/golden/*-recipe-*.png,
// so the code and the picture on the page are the ones tested here.

// recipe: analog-clock
// Hour ticks and two hands. Every shape is drawn pointing at 12 o'clock
// around (0, 0); the offset moves it to the center and the rotation turns it.
static void draw_clock(GContext* ctx, GRect bounds, int hour, int minute) {
    FContext f;
    if (!fctx_init_context(&f, ctx)) {
        return;
    }
    GPoint c = grect_center_point(&bounds);
    int radius = (bounds.size.w < bounds.size.h ? bounds.size.w : bounds.size.h) / 2 - 4;
    fctx_set_offset(&f, g2fpoint(c));

    // Ticks: longer and thicker every 3 hours.
    fctx_set_fill_color(&f, GColorLightGray);
    fctx_begin_fill(&f);
    for (int i = 0; i < 12; i++) {
        int len = (i % 3) ? 6 : 12;
        fctx_set_rotation(&f, i * TRIG_MAX_ANGLE / 12);
        fctx_draw_line(&f, FPointI(0, -radius), FPointI(0, len - radius), INT_TO_FIXED((i % 3) ? 2 : 4), FCapButt);
    }
    fctx_end_fill(&f);

    // The hands cross: each gets its own fill, or the even-odd rule would cut
    // a hole where they overlap.
    fctx_set_fill_color(&f, GColorWhite);
    fctx_begin_fill(&f);
    fctx_set_rotation(&f, ((hour % 12) * 60 + minute) * TRIG_MAX_ANGLE / (12 * 60));
    fctx_draw_line(&f, FPointI(0, 8), FPointI(0, -radius / 2), INT_TO_FIXED(6), FCapRound);
    fctx_end_fill(&f);

    fctx_set_fill_color(&f, PBL_IF_COLOR_ELSE(GColorRed, GColorWhite));
    fctx_begin_fill(&f);
    fctx_set_rotation(&f, minute * TRIG_MAX_ANGLE / 60);
    fctx_draw_line(&f, FPointI(0, 12), FPointI(0, 8 - radius), INT_TO_FIXED(4), FCapRound);
    fctx_end_fill(&f);

    fctx_set_fill_color(&f, GColorWhite);
    fctx_begin_fill(&f);
    fctx_draw_arc(&f, FPointZero, 0, INT_TO_FIXED(5), 0, TRIG_MAX_ANGLE);
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
}
// end recipe

// recipe: progress-ring
// A ring filled to a percentage, with round ends and the number inside.
static void draw_progress(GContext* ctx, GRect bounds, FFont* font, int percent) {
    FContext f;
    if (!fctx_init_context(&f, ctx)) {
        return;
    }
    FPoint c = g2fpoint(grect_center_point(&bounds));
    int outer = (bounds.size.w < bounds.size.h ? bounds.size.w : bounds.size.h) / 2 - 12;
    int width = 12;
    int32_t end = TRIG_MAX_ANGLE * percent / 100;

    // The track, then the progress over it.
    fctx_set_fill_color(&f, GColorDarkGray);
    fctx_begin_fill(&f);
    fctx_draw_arc(&f, c, INT_TO_FIXED(outer - width), INT_TO_FIXED(outer), 0, TRIG_MAX_ANGLE);
    fctx_end_fill(&f);

    fctx_set_fill_color(&f, PBL_IF_COLOR_ELSE(GColorGreen, GColorWhite));
    fctx_begin_fill(&f);
    fctx_draw_arc_line(&f, c, INT_TO_FIXED(outer - width / 2), INT_TO_FIXED(width), 0, end, FCapRound);
    fctx_end_fill(&f);

    char text[8];
    snprintf(text, sizeof(text), "%d", percent);
    fctx_set_fill_color(&f, GColorWhite);
    fctx_begin_fill(&f);
    fctx_set_offset(&f, c);
    fctx_set_text_cap_height(&f, font, 20);
    fctx_draw_string(&f, text, font, GTextAlignmentCenter, FTextAnchorCapMiddle);
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
}
// end recipe

// recipe: digital-clock
// The time, large and centered, with the date under it.
static void draw_time(GContext* ctx, GRect bounds, FFont* font, const char* time, const char* date) {
    FContext f;
    if (!fctx_init_context(&f, ctx)) {
        return;
    }
    GPoint c = grect_center_point(&bounds);
    fctx_set_fill_color(&f, GColorWhite);
    fctx_begin_fill(&f);

    // The width of the time sets its size: as large as fits, at most 40 px.
    int cap = ffont_fit_cap_height(font, time, 40, INT_TO_FIXED(bounds.size.w - 16));
    fctx_set_text_cap_height(&f, font, cap);
    fctx_set_offset(&f, FPointI(c.x, c.y));
    fctx_draw_string(&f, time, font, GTextAlignmentCenter, FTextAnchorCapMiddle);

    // Small caps text reads better spaced out.
    fctx_set_text_cap_height(&f, font, 10);
    fctx_set_text_letter_spacing(&f, INT_TO_FIXED(2));
    fctx_set_offset(&f, FPointI(c.x, c.y + cap / 2 + 12));
    fctx_draw_string(&f, date, font, GTextAlignmentCenter, FTextAnchorCapTop);
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
}
// end recipe

// recipe: curved-text
// Text along the edge of a round dial: the day over the top, the date under
// the bottom, both reading left to right.
static void draw_curved(GContext* ctx, GRect bounds, FFont* font, const char* day, const char* date) {
    FContext f;
    if (!fctx_init_context(&f, ctx)) {
        return;
    }
    FPoint c = g2fpoint(grect_center_point(&bounds));
    int radius = (bounds.size.w < bounds.size.h ? bounds.size.w : bounds.size.h) / 2;
    fctx_set_fill_color(&f, GColorWhite);
    fctx_begin_fill(&f);

    // The offset is the center of the circle, the rotation the place on it.
    fctx_set_offset(&f, c);
    fctx_set_text_cap_height(&f, font, 13);
    fctx_set_text_letter_spacing(&f, INT_TO_FIXED(1));
    fctx_set_rotation(&f, 0);
    fctx_draw_string_arc(&f, day, font, INT_TO_FIXED(radius - 18), FTextFaceUp,
                         GTextAlignmentCenter, FTextAnchorCapMiddle);
    fctx_set_rotation(&f, TRIG_MAX_ANGLE / 2);
    fctx_draw_string_arc(&f, date, font, INT_TO_FIXED(radius - 18), FTextFaceUp,
                         GTextAlignmentCenter, FTextAnchorCapMiddle);
    fctx_end_fill(&f);

    // The edge of the dial.
    fctx_set_fill_color(&f, PBL_IF_COLOR_ELSE(GColorOrange, GColorWhite));
    fctx_begin_fill(&f);
    fctx_set_scale(&f, FPointOne, FPointOne);
    fctx_draw_arc(&f, FPointZero, INT_TO_FIXED(radius - 6), INT_TO_FIXED(radius - 3), 0, TRIG_MAX_ANGLE);
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
}
// end recipe

// recipe: text-path
// Text around a box with rounded corners, and along a wave inside it.
static void draw_paths(GContext* ctx, GRect bounds, FFont* font, const char* around, const char* wave) {
    FContext f;
    if (!fctx_init_context(&f, ctx)) {
        return;
    }
    int half = (bounds.size.w < bounds.size.h ? bounds.size.w : bounds.size.h) / 3;
    fctx_set_offset(&f, g2fpoint(grect_center_point(&bounds)));
    fctx_set_fill_color(&f, GColorWhite);
    fctx_begin_fill(&f);

    // The box, clockwise from the top left, then its corners rounded.
    FPoint box[4] = { FPointI(-half, -half), FPointI(half, -half), FPointI(half, half), FPointI(-half, half) };
    FPoint round[4 * FPOINTS_PER_CORNER];
    uint32_t count = fpoint_round_corners(round, box, 4, true, INT_TO_FIXED(half / 2));
    fctx_set_text_cap_height(&f, font, half / 5);
    fctx_draw_string_path(&f, around, font, round, count, true, GTextAlignmentLeft, FTextAnchorBaseline);

    // One and a half turns of a sine, left to right.
    FPoint line[25];
    for (int i = 0; i < 25; i++) {
        line[i].x = INT_TO_FIXED(half) * (i - 12) / 13;
        line[i].y = -sin_lookup(i * TRIG_MAX_ANGLE / 16) * INT_TO_FIXED(half) / 6 / TRIG_MAX_RATIO;
    }
    fctx_set_text_cap_height(&f, font, half / 6);
    fctx_draw_string_path(&f, wave, font, line, 25, false, GTextAlignmentCenter, FTextAnchorCapMiddle);
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
}
// end recipe

// recipe: svg-icon
// A path compiled from SVG, drawn at any size and angle. The path was drawn
// 100 x 90 units in the SVG, so its center is (50, 45).
static void draw_icon(FContext* f, FPath* icon, GPoint center, int size, int32_t angle) {
    fctx_set_pivot(f, FPointI(50, 45));
    fctx_set_scale(f, FPoint(100, 100), FPoint(size, size));
    fctx_set_rotation(f, angle);
    fctx_set_offset(f, g2fpoint(center));
    fctx_draw_commands(f, FPointZero, icon->data, icon->size);
}

static void draw_icons(GContext* ctx, GRect bounds, FPath* icon) {
    FContext f;
    if (!fctx_init_context(&f, ctx)) {
        return;
    }
    GPoint c = grect_center_point(&bounds);
    fctx_set_fill_color(&f, PBL_IF_COLOR_ELSE(GColorCyan, GColorWhite));
    fctx_begin_fill(&f);
    draw_icon(&f, icon, GPoint(c.x, c.y - 30), 80, 0);
    draw_icon(&f, icon, GPoint(c.x - 34, c.y + 44), 40, -TRIG_MAX_ANGLE / 8);
    draw_icon(&f, icon, GPoint(c.x + 34, c.y + 44), 24, TRIG_MAX_ANGLE / 4);
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
}
// end recipe

// recipe: rect-context
// A seconds bar under the time. The context covers only the bar, so its
// buffer is the bar's size, not the screen's, and nothing outside it changes.
static void draw_seconds(GContext* ctx, GRect bounds, int second) {
    GPoint c = grect_center_point(&bounds);
    GRect bar = GRect(c.x - 50, c.y + 50, 100, 10);
    FContext f;
    if (!fctx_init_context_rect(&f, ctx, bar)) {
        return;
    }
    FRect track = { g2fpoint(bar.origin), { INT_TO_FIXED(bar.size.w), INT_TO_FIXED(bar.size.h) } };
    fctx_set_fill_color(&f, GColorDarkGray);
    fctx_begin_fill(&f);
    fctx_draw_round_rect(&f, track, INT_TO_FIXED(5));
    fctx_end_fill(&f);

    FRect done = track;
    done.size.w = track.size.h + (track.size.w - track.size.h) * second / 59;
    fctx_set_fill_color(&f, PBL_IF_COLOR_ELSE(GColorOrange, GColorWhite));
    fctx_begin_fill(&f);
    fctx_draw_round_rect(&f, done, INT_TO_FIXED(5));
    fctx_end_fill(&f);
    fctx_deinit_context(&f);
}
// end recipe
