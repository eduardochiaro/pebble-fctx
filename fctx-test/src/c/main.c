// Visual test for pebble-fctx. SELECT switches scene.
// Scene 0: circles crossing the top and bottom screen edges, a compiled SVG
//          path (S after L, 270 degree arc, ring of half-circle arcs), text.
// Scene 1: a rotated bar 6000 px wide (int32 overflow), and a context made
//          with too little heap to anti-alias (falls back to 1 bit).
// Scene 2: a context covering only a strip (clipping, heap used), the kept
//          buffer, and stars of 20 (stack) and 40 (heap) points.
// Scene 3: 2.0 shapes (lines with caps, arcs, rounded rectangles, a rotated
//          hand) and two-line text with letter spacing.
// Scene 4: arc lines with round caps (apart, meeting, full), and a small,
//          scrolled layer: the red frame (graphics_draw_rect) and the fctx
//          frame just inside it must line up, with text that fits between.
// Scene 5: text along a circle: over the top, under the bottom, two lines.
// Scene 6: the same fan of thin lines with 4x4 (top) and 8x8 (bottom)
//          anti-aliasing; the log has the heap each context takes.
#include <pebble.h>
#include <@pblkit/pebble-fctx/fctx.h>
#include <@pblkit/pebble-fctx/ffont.h>
#include <@pblkit/pebble-fctx/fpath.h>

static Window *s_window;
static Layer *s_layer;
static Layer *s_small;
static FFont *s_font;
static FPath *s_path;
static int s_scene;
static char s_status[48];


static void text(FContext *f, const char *str, GPoint at, int px) {
  fctx_set_rotation(f, 0);
  fctx_set_text_cap_height(f, s_font, px);
  fctx_set_offset(f, FPointI(at.x, at.y));
  fctx_draw_string(f, str, s_font, GTextAlignmentCenter, FTextAnchorCapMiddle);
}

static void scene0(GContext *ctx, GRect b) {
  int cx = b.size.w / 2;
  FContext f;
  fctx_init_context(&f, ctx);

  // Circles crossing the top and bottom edge of the screen.
  fctx_set_fill_color(&f, PBL_IF_COLOR_ELSE(GColorOrange, GColorWhite));
  fctx_begin_fill(&f);
  FPoint c = FPointI(cx, 3);
  fctx_plot_circle(&f, &c, INT_TO_FIXED(24));
  c = FPointI(cx, b.size.h - 3);
  fctx_plot_circle(&f, &c, INT_TO_FIXED(16));
  fctx_end_fill(&f);

  // Compiled SVG path, 100x90.
  fctx_set_fill_color(&f, PBL_IF_COLOR_ELSE(GColorCyan, GColorWhite));
  fctx_begin_fill(&f);
  fctx_set_offset(&f, FPointI(cx - 50, b.size.h / 2 - 52));
  fctx_draw_commands(&f, FPointZero, s_path->data, s_path->size);
  fctx_end_fill(&f);

  fctx_set_fill_color(&f, GColorWhite);
  fctx_begin_fill(&f);
  text(&f, "Fctx 2.0 ok", GPoint(cx, b.size.h - 34), 14);
  fctx_end_fill(&f);
  fctx_deinit_context(&f);
}

static void scene1(GContext *ctx, GRect b) {
  int cx = b.size.w / 2;
  FContext f;
  fctx_init_context(&f, ctx);
  fctx_set_fill_color(&f, PBL_IF_COLOR_ELSE(GColorChromeYellow, GColorWhite));
  fctx_begin_fill(&f);
  // Points 3000 px out, rotated 3 degrees: overflowed int32 before 1.7.
  FPoint bar[4] = { FPointI(-3000, -6), FPointI(3000, -6), FPointI(3000, 6), FPointI(-3000, 6) };
  fctx_set_rotation(&f, TRIG_MAX_ANGLE * 3 / 360);
  fctx_set_offset(&f, FPointI(cx, b.size.h / 3));
  fctx_draw_path(&f, bar, 4);
  fctx_end_fill(&f);
  fctx_deinit_context(&f);

#ifdef FCTX_VERSION
  // Leave less heap than the anti-aliasing buffer needs, more than 1 bit.
  size_t need = b.size.w * b.size.h;
  static void *hog[160];
  int n = 0;
  while (n < 160 && heap_bytes_free() > need / 2) {
    if (!(hog[n] = malloc(1024))) break;
    n++;
  }
  size_t free_before = heap_bytes_free();
  bool ok = fctx_init_context(&f, ctx);
  snprintf(s_status, sizeof(s_status), "init %d aa %d free %d", ok, f.aa, (int)free_before);
  APP_LOG(APP_LOG_LEVEL_INFO, "fallback: %s", s_status);
  fctx_set_fill_color(&f, PBL_IF_COLOR_ELSE(GColorGreen, GColorWhite));
  fctx_begin_fill(&f);
  FPoint c = FPointI(cx, b.size.h * 2 / 3);
  fctx_plot_circle(&f, &c, INT_TO_FIXED(22));
  text(&f, f.aa ? "AA" : "1 BIT", GPoint(cx, b.size.h * 2 / 3 + 34), 12);
  fctx_end_fill(&f);
  fctx_deinit_context(&f);
  while (n) free(hog[--n]);
#else
  snprintf(s_status, sizeof(s_status), "old fctx");
#endif
  graphics_context_set_text_color(ctx, GColorWhite);
  graphics_draw_text(ctx, s_status, fonts_get_system_font(FONT_KEY_GOTHIC_14),
                     GRect(0, b.size.h / 3 + 12, b.size.w, 20), GTextOverflowModeFill,
                     GTextAlignmentCenter, NULL);
}


static void star(FContext *f, GPoint c, int n, int r) {
  FPoint p[40];
  for (int i = 0; i < n; i++) {
    int32_t a = TRIG_MAX_ANGLE * i / n;
    int rr = (i & 1) ? r / 2 : r;
    p[i] = FPointI(c.x + sin_lookup(a) * rr / TRIG_MAX_RATIO, c.y - cos_lookup(a) * rr / TRIG_MAX_RATIO);
  }
  fctx_draw_path(f, p, n);
}

static void scene2(GContext *ctx, GRect b) {
  int cx = b.size.w / 2;
  GRect strip = GRect(b.size.w / 6, b.size.h / 2 - 24, b.size.w * 2 / 3, 48);
  graphics_context_set_stroke_color(ctx, GColorDarkGray);
  graphics_draw_rect(ctx, grect_inset(strip, GEdgeInsets(-1)));

  int h0 = heap_bytes_free();
  FContext f;
  fctx_init_context_rect(&f, ctx, strip);
  int used = h0 - (int)heap_bytes_free();
  // Circle on the strip's left edge and text: both clipped to the strip.
  fctx_set_fill_color(&f, PBL_IF_COLOR_ELSE(GColorOrange, GColorWhite));
  fctx_begin_fill(&f);
  FPoint c = FPointI(strip.origin.x, strip.origin.y + 24);
  fctx_plot_circle(&f, &c, INT_TO_FIXED(30));
  fctx_end_fill(&f);
  fctx_set_fill_color(&f, GColorWhite);
  fctx_begin_fill(&f);
  text(&f, "12:34", GPoint(cx + 8, strip.origin.y + 24), 40);
  fctx_end_fill(&f);
  fctx_deinit_context(&f);

  // Kept buffer: the second context reuses the first one's buffer.
  fctx_keep_buffer(true);
  fctx_init_context(&f, ctx);
  void *first = f.flag_buffer;
  fctx_deinit_context(&f);
  int kept = h0 - (int)heap_bytes_free();
  fctx_init_context(&f, ctx);
  bool reused = f.flag_buffer == first;
  fctx_set_fill_color(&f, PBL_IF_COLOR_ELSE(GColorCyan, GColorWhite));
  fctx_begin_fill(&f);
  star(&f, GPoint(cx - 30, b.size.h - 40), 20, 22);
  star(&f, GPoint(cx + 30, b.size.h - 40), 40, 22);
  fctx_end_fill(&f);
  fctx_deinit_context(&f);
  fctx_keep_buffer(false);
  int after = h0 - (int)heap_bytes_free();

  snprintf(s_status, sizeof(s_status), "rect %d kept %d %s end %d", used, kept, reused ? "reused" : "NEW", after);
  APP_LOG(APP_LOG_LEVEL_INFO, "scene2: %s", s_status);
  graphics_context_set_text_color(ctx, GColorWhite);
  graphics_draw_text(ctx, s_status, fonts_get_system_font(FONT_KEY_GOTHIC_14),
                     GRect(0, PBL_IF_ROUND_ELSE(b.size.h / 5, 4), b.size.w, 20), GTextOverflowModeFill,
                     GTextAlignmentCenter, NULL);
}

static void fill(FContext *f, GColor color) {
  fctx_end_fill(f);
  fctx_set_fill_color(f, color);
  fctx_begin_fill(f);
}

static void scene3(GContext *ctx, GRect b) {
  int cx = b.size.w / 2, cy = b.size.h / 2;
  FContext f;
  fctx_init_context(&f, ctx);
  fctx_begin_fill(&f);
  fill(&f, PBL_IF_COLOR_ELSE(GColorDarkGray, GColorLightGray));
  fctx_draw_arc(&f, FPointI(cx, cy), INT_TO_FIXED(50), INT_TO_FIXED(58), 0, TRIG_MAX_ANGLE);
  fill(&f, PBL_IF_COLOR_ELSE(GColorOrange, GColorWhite));
  fctx_draw_arc(&f, FPointI(cx, cy), INT_TO_FIXED(50), INT_TO_FIXED(58), -TRIG_MAX_ANGLE / 8, TRIG_MAX_ANGLE * 5 / 8);
  fill(&f, PBL_IF_COLOR_ELSE(GColorBlue, GColorDarkGray));
  fctx_draw_round_rect(&f, (FRect){ FPointI(cx - 34, cy + 14), { INT_TO_FIXED(68), INT_TO_FIXED(22) } }, INT_TO_FIXED(11));
  fill(&f, PBL_IF_COLOR_ELSE(GColorGreen, GColorWhite));
  fctx_draw_line(&f, FPointI(cx - 40, cy - 30), FPointI(cx - 20, cy - 30), INT_TO_FIXED(6), FCapButt);
  fctx_draw_line(&f, FPointI(cx - 10, cy - 30), FPointI(cx + 10, cy - 30), INT_TO_FIXED(6), FCapRound);
  fctx_draw_line(&f, FPointI(cx + 20, cy - 30), FPointI(cx + 40, cy - 30), INT_TO_FIXED(6), FCapSquare);
  fill(&f, PBL_IF_COLOR_ELSE(GColorRed, GColorWhite));
  fctx_set_rotation(&f, TRIG_MAX_ANGLE / 6);
  fctx_set_offset(&f, FPointI(cx, cy));
  fctx_draw_line(&f, FPointI(0, 8), FPointI(0, -44), INT_TO_FIXED(4), FCapRound);
  fill(&f, GColorWhite);
  fctx_set_text_letter_spacing(&f, INT_TO_FIXED(2));
  fctx_set_rotation(&f, 0);
  fctx_set_text_cap_height(&f, s_font, 8);
  fctx_set_offset(&f, FPointI(cx, cy + 25));
  fctx_draw_string(&f, "two\nlines", s_font, GTextAlignmentCenter, FTextAnchorCapMiddle);
  fctx_end_fill(&f);
  fctx_deinit_context(&f);
}

static void scene4(GContext *ctx, GRect b) {
  int cx = b.size.w / 2;
  FContext f;
  fctx_init_context(&f, ctx);
  fctx_set_fill_color(&f, PBL_IF_COLOR_ELSE(GColorOrange, GColorWhite));
  fctx_begin_fill(&f);
  int percent[3] = { 70, 92, 100 };
  for (int i = 0; i < 3; i++) {
    fctx_draw_arc_line(&f, FPointI(cx - 40 + 40 * i, b.size.h / 2 - 34), INT_TO_FIXED(13), INT_TO_FIXED(8),
                       0, TRIG_MAX_ANGLE * percent[i] / 100, FCapRound);
  }
  fctx_end_fill(&f);
  fctx_deinit_context(&f);
}

static void scene5(GContext *ctx, GRect b) {
  FContext f;
  fctx_init_context(&f, ctx);
  int r = (b.size.w < b.size.h ? b.size.w : b.size.h) / 2 - 12;
  fctx_set_offset(&f, g2fpoint(grect_center_point(&b)));
  fctx_set_text_cap_height(&f, s_font, 12);
  fctx_set_fill_color(&f, GColorWhite);
  fctx_begin_fill(&f);
  fctx_draw_string_arc(&f, "FRIDAY", s_font, INT_TO_FIXED(r), FTextFaceUp, GTextAlignmentCenter, FTextAnchorCapMiddle);
  fctx_set_rotation(&f, TRIG_MAX_ANGLE / 2);
  fctx_draw_string_arc(&f, "18 DECEMBER", s_font, INT_TO_FIXED(r), FTextFaceUp, GTextAlignmentCenter, FTextAnchorCapMiddle);
  fill(&f, PBL_IF_COLOR_ELSE(GColorYellow, GColorWhite));
  fctx_set_rotation(&f, -TRIG_MAX_ANGLE / 4);
  fctx_draw_string_arc(&f, "two\nlines", s_font, INT_TO_FIXED(r / 2), FTextFaceOut, GTextAlignmentCenter, FTextAnchorCapMiddle);
  fctx_end_fill(&f);
  fctx_deinit_context(&f);
}

static void scene6(GContext *ctx, GRect b) {
  for (int i = 0; i < 2; i++) {
#ifdef PBL_COLOR
    fctx_enable_aa_8x8(i == 1);
#endif
    int h0 = heap_bytes_free();
    FContext f;
    fctx_init_context(&f, ctx);
    APP_LOG(APP_LOG_LEVEL_INFO, "scene6: aa %d shift %d, %d bytes", f.aa, f.aa_shift, h0 - (int)heap_bytes_free());
    fctx_set_fill_color(&f, GColorWhite);
    fctx_set_offset(&f, FPointI(b.size.w / 2 - 45, b.size.h / 2 - 60 + i * 60));
    // One fill per line: where lines of one fill overlap, they cancel out.
    for (int k = 0; k < 7; k++) {
      fctx_begin_fill(&f);
      fctx_set_rotation(&f, TRIG_MAX_ANGLE * (2 + k * 5) / 360);
      fctx_draw_line(&f, FPointI(20, 0), FPointI(90, 0), INT_TO_FIXED(3), FCapRound);
      fctx_end_fill(&f);
    }
    fctx_deinit_context(&f);
  }
#ifdef PBL_COLOR
  fctx_enable_aa_8x8(false);
#endif
}

static void path_text(FContext *f, const char *str, int cap, FPoint *p, int n, bool closed, GTextAlignment align) {
  fctx_set_text_cap_height(f, s_font, cap);
  fctx_draw_string_path(f, str, s_font, p, n, closed, align, FTextAnchorBaseline);
}

// Text along a box with rounded corners, a circle, a spiral and a wave.
static void scene7(GContext *ctx, GRect b) {
  static FPoint p[61];
  FContext f;
  fctx_init_context(&f, ctx);
  int half = (b.size.w < b.size.h ? b.size.w : b.size.h) * 3 / 8 - PBL_IF_ROUND_ELSE(8, 0);
  fctx_set_offset(&f, g2fpoint(grect_center_point(&b)));
  fctx_begin_fill(&f);
  fill(&f, GColorWhite);
  FPoint box[4] = { FPointI(-half, -half), FPointI(half, -half), FPointI(half, half), FPointI(-half, half) };
  int n = fpoint_round_corners(p, box, 4, true, INT_TO_FIXED(half / 3));
  path_text(&f, "AROUND THE BOX AND ALL THE WAY BACK", half / 6, p, n, true, GTextAlignmentLeft);

  fill(&f, PBL_IF_COLOR_ELSE(GColorYellow, GColorWhite));
  fctx_set_offset(&f, FPointI(b.size.w / 2 - half / 2, b.size.h / 2 - half / 3));
  for (int i = 0; i < 40; i++) {
    p[i] = fpoint_polar(FPointZero, i * TRIG_MAX_ANGLE / 40, INT_TO_FIXED(half) * 3 / 10);
  }
  path_text(&f, "ROUND THE CIRCLE", half / 8, p, 40, true, GTextAlignmentCenter);

  fill(&f, PBL_IF_COLOR_ELSE(GColorCyan, GColorWhite));
  fctx_set_offset(&f, FPointI(b.size.w / 2 + half * 2 / 5, b.size.h / 2 - half / 3));
  for (int i = 0; i < 61; i++) {
    p[i] = fpoint_polar(FPointZero, i * TRIG_MAX_ANGLE / 30, INT_TO_FIXED(half) / 12 + i * half * 16 / 160);
  }
  path_text(&f, "a spiral, out to its end", half / 8, p, 61, false, GTextAlignmentLeft);

  fill(&f, PBL_IF_COLOR_ELSE(GColorOrange, GColorWhite));
  fctx_set_offset(&f, FPointI(b.size.w / 2, b.size.h / 2 + half * 6 / 10));
  for (int i = 0; i < 49; i++) {
    p[i] = FPoint(INT_TO_FIXED(half) * (i - 24) / 27, -sin_lookup(i * TRIG_MAX_ANGLE / 24) * half * 2 / TRIG_MAX_RATIO);
  }
  path_text(&f, "a squiggly line", half / 7, p, 49, false, GTextAlignmentCenter);
  fctx_end_fill(&f);
  fctx_deinit_context(&f);
}

static void small_update(Layer *layer, GContext *ctx) {
  // The visible part of the layer, in its own coordinates.
  GRect frame = layer_get_frame(layer), bounds = layer_get_bounds(layer);
  GRect r = GRect(-bounds.origin.x, -bounds.origin.y, frame.size.w, frame.size.h);
  graphics_context_set_stroke_color(ctx, PBL_IF_COLOR_ELSE(GColorRed, GColorWhite));
  graphics_draw_rect(ctx, r);

  int h0 = heap_bytes_free();
  FContext f;
  if (!fctx_init_context_layer(&f, ctx, layer)) {
    return;
  }
  APP_LOG(APP_LOG_LEVEL_INFO, "layer context: %d bytes", h0 - (int)heap_bytes_free());
  fctx_set_fill_color(&f, PBL_IF_COLOR_ELSE(GColorCyan, GColorWhite));
  fctx_begin_fill(&f);
  for (int i = 1; i <= 2; i++) {  // 1 px wide, touching the red one on color, a gap on BW
    int d = i + PBL_IF_COLOR_ELSE(0, 1);
    fctx_draw_round_rect(&f, (FRect){ FPointI(r.origin.x + d, r.origin.y + d),
                                      { INT_TO_FIXED(r.size.w - 2 * d), INT_TO_FIXED(r.size.h - 2 * d) } }, 0);
  }
  const char *str = "12:34:56";
  int cap = ffont_fit_cap_height(s_font, str, 40, INT_TO_FIXED(r.size.w - 8));
  text(&f, str, grect_center_point(&r), cap);
  fctx_end_fill(&f);
  fctx_deinit_context(&f);
}

static void update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  if (s_scene == 0) {
    scene0(ctx, b);
  } else if (s_scene == 1) {
    scene1(ctx, b);
  } else if (s_scene == 2) {
    scene2(ctx, b);
  } else if (s_scene == 3) {
    scene3(ctx, b);
  } else if (s_scene == 4) {
    scene4(ctx, b);
  } else if (s_scene == 5) {
    scene5(ctx, b);
  } else if (s_scene == 6) {
    scene6(ctx, b);
  } else {
    scene7(ctx, b);
  }
}

static void select_click(ClickRecognizerRef r, void *context) {
  s_scene = (s_scene + 1) % 8;
  layer_set_hidden(s_small, s_scene != 4);
  layer_mark_dirty(s_layer);
}

static void click_config(void *context) {
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click);
}

static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_layer, update);
  layer_add_child(root, s_layer);

  GRect b = layer_get_bounds(root);
  s_small = layer_create(GRect(b.size.w / 2 - 45, b.size.h / 2, 90, 34));
  layer_set_bounds(s_small, GRect(5, -20, 90, 80));
  layer_set_update_proc(s_small, small_update);
  layer_set_hidden(s_small, true);
  layer_add_child(s_layer, s_small);
}

int main(void) {
#ifdef FCTX_VERSION
  s_font = ffont_create_from_resource_streamed(RESOURCE_ID_FONT);
#else
  s_font = ffont_create_from_resource(RESOURCE_ID_FONT);
#endif
  s_path = fpath_create_from_resource(RESOURCE_ID_PATH);
  APP_LOG(APP_LOG_LEVEL_INFO, "font %p path %p heap free %d", s_font, s_path, (int)heap_bytes_free());
  s_window = window_create();
  window_set_click_config_provider(s_window, click_config);
  window_set_window_handlers(s_window, (WindowHandlers){ .load = window_load });
  window_stack_push(s_window, false);
  app_event_loop();
  window_destroy(s_window);
  ffont_destroy(s_font);
  fpath_destroy(s_path);
}
