---
title: Recipes
parent: pebble-fctx
nav_order: 6
---

# Recipes
{: .no_toc }

Complete drawing functions for common watchface parts. Call them from a
layer's update procedure, with the layer's bounds:

```c
static void update(Layer* layer, GContext* ctx) {
    time_t now = time(NULL);
    struct tm* t = localtime(&now);
    draw_clock(ctx, layer_get_bounds(layer), t->tm_hour, t->tm_min);
}
```

The code below is the code the library's tests run, and the pictures are
what it draws on every Pebble screen: rectangular and round, color, and black
and white.

1. TOC
{:toc}

## Analog clock

Each tick and hand is a line drawn pointing at 12 o'clock around (0, 0), then
placed by the transform: the offset moves (0, 0) to the center, the rotation
turns it to its hour. The hands cross, so each one is its own fill.

On color watches, [8 x 8 anti-aliasing](concepts.md#anti-aliasing) gives
slanted hands cleaner edges, if the heap has room for twice the buffer.

<p class="screens">
<span><img src="images/color-rect-recipe-analog-clock.png" alt="Analog clock at 10:08, on a rectangular color screen"><br>basalt</span>
<span><img src="images/color-round-recipe-analog-clock.png" alt="Analog clock at 10:08, on a round screen"><br>chalk</span>
<span><img src="images/bw-rect-recipe-analog-clock.png" alt="Analog clock at 10:08, on a black and white screen"><br>aplite, diorite, flint</span>
<span><img src="images/color-emery-recipe-analog-clock.png" alt="Analog clock at 10:08, on a larger rectangular color screen"><br>emery</span>
<span><img src="images/color-gabbro-recipe-analog-clock.png" alt="Analog clock at 10:08, on a larger round screen"><br>gabbro</span>
</p>

<!-- recipe: analog-clock -->
```c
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
```

## Progress ring

A gray track with the progress drawn over it. `fctx_draw_arc_line` rounds the
ends, and joins them when the ring is nearly full.

<p class="screens">
<span><img src="images/color-rect-recipe-progress-ring.png" alt="Progress ring at 70 percent, on a rectangular color screen"><br>basalt</span>
<span><img src="images/color-round-recipe-progress-ring.png" alt="Progress ring at 70 percent, on a round screen"><br>chalk</span>
<span><img src="images/bw-rect-recipe-progress-ring.png" alt="Progress ring at 70 percent, on a black and white screen"><br>aplite, diorite, flint</span>
<span><img src="images/color-emery-recipe-progress-ring.png" alt="Progress ring at 70 percent, on a larger rectangular color screen"><br>emery</span>
<span><img src="images/color-gabbro-recipe-progress-ring.png" alt="Progress ring at 70 percent, on a larger round screen"><br>gabbro</span>
</p>

<!-- recipe: progress-ring -->
```c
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
```

## Digital clock

The time as large as fits the screen: `ffont_fit_cap_height` shrinks the
size if the text is too wide. Text is centered on its capitals
(`FTextAnchorCapMiddle`), so digits sit in the visual middle. The date is
small and spaced out with letter spacing.

<p class="screens">
<span><img src="images/color-rect-recipe-digital-clock.png" alt="Digital clock showing 12:34 and FRI 18 DEC, on a rectangular color screen"><br>basalt</span>
<span><img src="images/color-round-recipe-digital-clock.png" alt="Digital clock showing 12:34 and FRI 18 DEC, on a round screen"><br>chalk</span>
<span><img src="images/bw-rect-recipe-digital-clock.png" alt="Digital clock showing 12:34 and FRI 18 DEC, on a black and white screen"><br>aplite, diorite, flint</span>
<span><img src="images/color-emery-recipe-digital-clock.png" alt="Digital clock showing 12:34 and FRI 18 DEC, on a larger rectangular color screen"><br>emery</span>
<span><img src="images/color-gabbro-recipe-digital-clock.png" alt="Digital clock showing 12:34 and FRI 18 DEC, on a larger round screen"><br>gabbro</span>
</p>

<!-- recipe: digital-clock -->
```c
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
```

## Text on a curve

Text along the edge of a round dial. `fctx_draw_string_arc` takes the center
of the circle from the offset and the place on it from the rotation.
`FTextFaceUp` turns the text so it reads upright, at the top and at the
bottom.

<p class="screens">
<span><img src="images/color-rect-recipe-curved-text.png" alt="FRIDAY curved over the top of a dial and 18 DECEMBER under the bottom, on a rectangular color screen"><br>basalt</span>
<span><img src="images/color-round-recipe-curved-text.png" alt="FRIDAY curved over the top of a dial and 18 DECEMBER under the bottom, on a round screen"><br>chalk</span>
<span><img src="images/bw-rect-recipe-curved-text.png" alt="FRIDAY curved over the top of a dial and 18 DECEMBER under the bottom, on a black and white screen"><br>aplite, diorite, flint</span>
<span><img src="images/color-emery-recipe-curved-text.png" alt="FRIDAY curved over the top of a dial and 18 DECEMBER under the bottom, on a larger rectangular color screen"><br>emery</span>
<span><img src="images/color-gabbro-recipe-curved-text.png" alt="FRIDAY curved over the top of a dial and 18 DECEMBER under the bottom, on a larger round screen"><br>gabbro</span>
</p>

<!-- recipe: curved-text -->
```c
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
```

## Text along a path

Text along any line: a box, a wave, a spiral. `fctx_draw_string_path` takes
the points of the line, and `closed` joins the last one to the first. Curves
are short segments: here `sin_lookup` makes the wave, and
[`fpoint_round_corners`](api/fctx.md#fpoint_round_corners) rounds the box, so
that the letters turn smoothly at its corners. For a plain circle,
`fctx_draw_string_arc` above needs no points.

<p class="screens">
<span><img src="images/color-rect-recipe-text-path.png" alt="Text all around a box with rounded corners and a second text along a wave inside it, on a rectangular color screen"><br>basalt</span>
<span><img src="images/color-round-recipe-text-path.png" alt="Text all around a box with rounded corners and a second text along a wave inside it, on a round screen"><br>chalk</span>
<span><img src="images/bw-rect-recipe-text-path.png" alt="Text all around a box with rounded corners and a second text along a wave inside it, on a black and white screen"><br>aplite, diorite, flint</span>
<span><img src="images/color-emery-recipe-text-path.png" alt="Text all around a box with rounded corners and a second text along a wave inside it, on a larger rectangular color screen"><br>emery</span>
<span><img src="images/color-gabbro-recipe-text-path.png" alt="Text all around a box with rounded corners and a second text along a wave inside it, on a larger round screen"><br>gabbro</span>
</p>

<!-- recipe: text-path -->
```c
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
```

## Icons from SVG

Draw the icon in any editor, on a 100 x 90 artboard here, and compile it:

```xml
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 90">
  <!-- Icon for the svg-icon recipe: 100 x 90 units, center (50, 45). -->
  <path id="heart" d="M50 88C20 66 0 48 0 26C0 10 12 0 26 0C37 0 45 6 50 14C55 6 63 0 74 0C88 0 100 10 100 26C100 48 80 66 50 88Z"/>
</svg>
```

```bash
fctx-compiler heart.svg
```

```json
{ "type": "raw", "name": "ICON_HEART", "file": "heart.fpath" }
```

Load it once with `fpath_create_from_resource(RESOURCE_ID_ICON_HEART)`, and
draw it at any size and angle: the pivot is its center, the scale maps its
100 units to the size in pixels. All three icons share one fill, since they
do not overlap.

<p class="screens">
<span><img src="images/color-rect-recipe-svg-icon.png" alt="A heart icon at three sizes and angles, on a rectangular color screen"><br>basalt</span>
<span><img src="images/color-round-recipe-svg-icon.png" alt="A heart icon at three sizes and angles, on a round screen"><br>chalk</span>
<span><img src="images/bw-rect-recipe-svg-icon.png" alt="A heart icon at three sizes and angles, on a black and white screen"><br>aplite, diorite, flint</span>
<span><img src="images/color-emery-recipe-svg-icon.png" alt="A heart icon at three sizes and angles, on a larger rectangular color screen"><br>emery</span>
<span><img src="images/color-gabbro-recipe-svg-icon.png" alt="A heart icon at three sizes and angles, on a larger round screen"><br>gabbro</span>
</p>

<!-- recipe: svg-icon -->
```c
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
```

## Redraw part of the screen

A context made with `fctx_init_context_rect` covers only its rectangle: its
buffer is that size, its fills only walk that area, and nothing outside it is
touched. Here it draws a seconds bar under the time (the time is the digital
clock above). To redraw only the bar each second, draw it from a layer that
covers the bar, and mark that layer dirty in a `SECOND_UNIT` tick handler.
Pass it the screen's bounds, not the small layer's: this context draws in
screen coordinates (`fctx_init_context_layer` makes one that draws in the
layer's).

<p class="screens">
<span><img src="images/color-rect-recipe-rect-context.png" alt="The digital clock with a seconds bar under it, on a rectangular color screen"><br>basalt</span>
<span><img src="images/color-round-recipe-rect-context.png" alt="The digital clock with a seconds bar under it, on a round screen"><br>chalk</span>
<span><img src="images/bw-rect-recipe-rect-context.png" alt="The digital clock with a seconds bar under it, on a black and white screen"><br>aplite, diorite, flint</span>
<span><img src="images/color-emery-recipe-rect-context.png" alt="The digital clock with a seconds bar under it, on a larger rectangular color screen"><br>emery</span>
<span><img src="images/color-gabbro-recipe-rect-context.png" alt="The digital clock with a seconds bar under it, on a larger round screen"><br>gabbro</span>
</p>

<!-- recipe: rect-context -->
```c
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
```
