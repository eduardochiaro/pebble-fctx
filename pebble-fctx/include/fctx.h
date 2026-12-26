
#pragma once
#include "pebble.h"

#define FCTX_VERSION 0x020100 // 2.1.0

// -----------------------------------------------------------------------------
// Fixed point graphics context.
// -----------------------------------------------------------------------------

typedef int32_t fixed_t;
struct FFont;
typedef struct FFont FFont;

// Defines the fixed point conversions
#define FIXED_POINT_SHIFT 4
#define FIXED_POINT_SCALE 16
#define INT_TO_FIXED(a) ((a) * FIXED_POINT_SCALE)
#define FIXED_TO_INT(a) ((a) / FIXED_POINT_SCALE)
#define FIXED_MULTIPLY(a, b) (((a) * (b)) / FIXED_POINT_SCALE)
#define FIX1 FIXED_POINT_SCALE

typedef struct FPoint {
    fixed_t x;
    fixed_t y;
} FPoint;
#define FPoint(x, y) ((FPoint){(x), (y)})
#define FPointI(x, y) ((FPoint){INT_TO_FIXED(x), INT_TO_FIXED(y)})
#define FPointZero FPoint(0, 0)
#define FPointOne FPoint(1, 1)

static inline bool fpoint_equal(const FPoint* const a, const FPoint* const b) {
	return a->x == b->x && a->y == b->y;
}

static inline FPoint g2fpoint(GPoint gpoint) {
	return FPoint(INT_TO_FIXED(gpoint.x), INT_TO_FIXED(gpoint.y));
}

static inline GPoint f2gpoint(FPoint fpoint) {
	return GPoint(FIXED_TO_INT(fpoint.x), FIXED_TO_INT(fpoint.y));
}

static inline FPoint fpoint_add(FPoint a, FPoint b) {
	return (FPoint){a.x + b.x, a.y + b.y};
}

static inline GPoint gpoint_add(GPoint a, GPoint b) {
	return (GPoint){a.x + b.x, a.y + b.y};
}

// The point r from center at a trig angle: 0 at 12 o'clock, clockwise.
FPoint fpoint_polar(FPoint center, int32_t angle, fixed_t r);
// Rounds the corners of a line through points, for fctx_draw_string_path or
// fctx_draw_path. Writes up to FPOINTS_PER_CORNER points for each one into out,
// which must not be points, and returns how many. Closed joins the last point
// to the first; an open line keeps its ends. A corner takes up at most half of
// each side beside it: it is tighter than radius where they are short.
#define FPOINTS_PER_CORNER 7
uint32_t fpoint_round_corners(FPoint* out, const FPoint* points, uint32_t num_points, bool closed, fixed_t radius);

typedef struct FSize {
    fixed_t w;
    fixed_t h;
} FSize;

typedef struct FRect {
    FPoint origin;
    FSize size;
} FRect;

typedef struct FContext {
	GContext* gctx;
	GBitmap* flag_buffer;
    GRect flag_bounds; // screen area covered by flag_buffer
    GPoint flag_origin; // its top left corner, in the context's coordinates
	FPoint extent_min;
	FPoint extent_max;
    FPoint path_init_point;
    FPoint path_cur_point;
    FPoint transform_pivot;
    FPoint transform_offset;
    FPoint transform_scale_from;
	FPoint transform_scale_to;
    fixed_t transform_rotation;
	fixed_t subpixel_adjust;

    GColor fill_color;
	int16_t color_bias;
	fixed_t text_letter_spacing; // pixels between glyphs, fixed point
	uint8_t aa_shift; // when anti-aliased: 2 for 4x4 sub-pixels, 3 for 8x8
	bool aa; // this context renders anti-aliased
} FContext;

void fctx_set_fill_color(FContext* fctx, GColor c);
void fctx_set_color_bias(FContext* fctx, int16_t bias);
void fctx_set_pivot(FContext* fctx, FPoint pivot);
void fctx_set_offset(FContext* fctx, FPoint offset);
void fctx_set_scale(FContext* fctx, FPoint scale_from, FPoint scale_to);
void fctx_set_rotation(FContext* fctx, uint32_t rotation);

void fctx_transform_points(FContext* fctx, uint16_t pcount, FPoint* ppoints, FPoint* tpoints, FPoint advance);

void fctx_move_to   (FContext* fctx, FPoint p);
void fctx_line_to   (FContext* fctx, FPoint p);
void fctx_curve_to  (FContext* fctx, FPoint cp0, FPoint cp1, FPoint p);
void fctx_close_path(FContext* fctx);
void fctx_draw_path (FContext* fctx, FPoint* points, uint32_t num_points);
void fctx_draw_path_with_buffer(FContext* fctx, FPoint* points, FPoint* buffer, uint32_t num_points);

// Shapes, added to the current fill like fctx_draw_path: path coordinates,
// transformed. Angles are trig angles (TRIG_MAX_ANGLE is a full turn), 0 at
// 12 o'clock, clockwise. The fill rule is even-odd: shapes that overlap in
// one fill cancel out where they overlap, so give each its own fill.
typedef enum {
    FCapButt,   // ends at a and b
    FCapRound,  // half circles past a and b
    FCapSquare, // half the width past a and b
} FCap;
// A line from a to b, width wide.
void fctx_draw_line(FContext* fctx, FPoint a, FPoint b, fixed_t width, FCap cap);
// The part of a ring between r_inner and r_outer, clockwise from angle_start
// to angle_end (an end before the start wraps past 12 o'clock). r_inner 0 is
// a pie slice; a span of TRIG_MAX_ANGLE or more is the whole ring (or disc).
void fctx_draw_arc(FContext* fctx, FPoint center, fixed_t r_inner, fixed_t r_outer,
                   int32_t angle_start, int32_t angle_end);
// A line of the given width bent along a circle: its middle runs at radius r,
// clockwise from angle_start to angle_end (wrapping like fctx_draw_arc). Caps
// reach past the angles; round ones that meet, on a nearly full ring, join
// without leaving a hole.
void fctx_draw_arc_line(FContext* fctx, FPoint center, fixed_t r, fixed_t width,
                        int32_t angle_start, int32_t angle_end, FCap cap);
// A rectangle with corners rounded to radius (at most half the shorter side).
void fctx_draw_round_rect(FContext* fctx, FRect rect, fixed_t radius);

// Allocates a flag buffer the size of the frame buffer: 4 bits per pixel when
// anti-aliasing (8 after fctx_enable_aa_8x8), else 1 bit per pixel. If there is
// not enough heap, the context falls back from 8x8 to 4x4 (fctx->aa_shift tells),
// then to 1 bit (check fctx->aa).
// Returns false if no buffer could be allocated; drawing is then a no-op.
bool fctx_init_context(FContext* fctx, GContext* gctx);
// Same, with a flag buffer covering only rect (screen coordinates), so the
// heap used is proportional to rect instead of the screen. Drawing is
// clipped to rect.
bool fctx_init_context_rect(FContext* fctx, GContext* gctx, GRect rect);
// Same, for the layer being drawn: (0, 0) is the layer's origin, as in the
// graphics_* functions, and the flag buffer covers only the layer's frame.
bool fctx_init_context_layer(FContext* fctx, GContext* gctx, const Layer* layer);
void fctx_deinit_context(FContext* fctx);
// Keep the flag buffer allocated after fctx_deinit_context and reuse it in
// the next context of the same size, instead of freeing and allocating it
// every frame (which can fragment the heap). fctx_keep_buffer(false) frees it.
void fctx_keep_buffer(bool keep);
void fctx_begin_fill(FContext* fctx);
void fctx_end_fill(FContext* fctx);

// Primitive plotting: the transform is not applied.
void fctx_plot_edge(FContext* fctx, const FPoint* a, const FPoint* b);
void fctx_plot_circle(FContext* fctx, const FPoint* c, fixed_t r);

#ifdef PBL_COLOR
// Applies to contexts initialized afterwards. Anti-aliasing is on by default.
void fctx_enable_aa(bool enable);
// 8x8 sub-pixels instead of 4x4 in contexts initialized afterwards: cleaner
// edges for twice the buffer. Off by default.
void fctx_enable_aa_8x8(bool enable);
bool fctx_is_aa_enabled(void);
#endif

// -----------------------------------------------------------------------------
// Compiled SVG path drawing.
// -----------------------------------------------------------------------------

typedef int16_t fixed16_t;
typedef struct {
	uint16_t code;
	fixed16_t params[];
} FPathDrawCommand;

void fctx_draw_commands(FContext* fctx, FPoint advance, void* path_data, uint16_t length);

// -----------------------------------------------------------------------------
// Text drawing.
// -----------------------------------------------------------------------------

typedef enum {
	FTextAnchorBaseline = 0,
    FTextAnchorCapMiddle,
	FTextAnchorMiddle,
	FTextAnchorTop,
    FTextAnchorCapTop,
	FTextAnchorBottom
} FTextAnchor;

// Which way text on a circle faces.
typedef enum {
    FTextFaceOut, // tops away from the center, reading clockwise
    FTextFaceIn,  // tops toward the center, reading counterclockwise
    FTextFaceUp   // whichever is upright at the rotation: out in the top half
} FTextFace;

void fctx_set_text_em_height(FContext* fctx, FFont* font, int16_t pixels);
void fctx_set_text_cap_height(FContext* fctx, FFont* font, int16_t pixels);
// Extra space between glyphs, in pixels (fixed point; negative tightens).
void fctx_set_text_letter_spacing(FContext* fctx, fixed_t pixels);
// Width of the widest line of text, in pixels (fixed point).
fixed_t fctx_string_width(FContext* fctx, const char* text, FFont* font);
// Draws text at the offset. '\n' starts a new line, ascent - descent below;
// each line is aligned on its own. The anchor places the first line
// (baseline, top, cap top), the last one (bottom) or the block's middle.
void fctx_draw_string(FContext* fctx, const char* text, FFont* font, GTextAlignment alignment, FTextAnchor anchor);
// Draws text along a circle of radius r (pixels, fixed point) centered on the
// offset. The rotation is the angle on the circle the text is aligned to: 0 at
// 12 o'clock, clockwise. The anchor is the height of the letters that runs on
// the circle, where they are spaced as in straight text.
void fctx_draw_string_arc(FContext* fctx, const char* text, FFont* font, fixed_t r, FTextFace face,
                          GTextAlignment alignment, FTextAnchor anchor);
// Draws one line of text along the straight segments between points (pixels,
// fixed point, from the offset; not scaled or rotated). Tops are on the left
// of the way the points go: out, for a shape drawn clockwise. Closed joins the
// last point to the first, where the text is then aligned. Letters that do not
// fit on the path are left out.
void fctx_draw_string_path(FContext* fctx, const char* text, FFont* font, const FPoint* points, uint32_t num_points,
                           bool closed, GTextAlignment alignment, FTextAnchor anchor);
