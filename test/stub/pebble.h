// Host stand-in for the parts of the Pebble SDK that the libraries use.
// ponytail: only what they and the test scenes call; add as needed.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(PBL_COLOR) && !defined(PBL_BW)
#error "build with -DPBL_COLOR or -DPBL_BW"
#endif

#ifdef PBL_COLOR
#define PBL_IF_COLOR_ELSE(a, b) (a)
#else
#define PBL_IF_COLOR_ELSE(a, b) (b)
#endif

#define ARRAY_LENGTH(a) (sizeof(a) / sizeof((a)[0]))

typedef struct GPoint { int16_t x, y; } GPoint;
typedef struct GSize { int16_t w, h; } GSize;
typedef struct GRect { GPoint origin; GSize size; } GRect;
#define GPoint(x, y) ((GPoint){(x), (y)})
#define GSize(w, h) ((GSize){(w), (h)})
#define GRect(x, y, w, h) ((GRect){{(x), (y)}, {(w), (h)}})
static inline GPoint grect_center_point(const GRect* r) {
    return GPoint(r->origin.x + r->size.w / 2, r->origin.y + r->size.h / 2);
}

bool grect_equal(const GRect* a, const GRect* b);
void grect_clip(GRect* rect, const GRect* clipper);

typedef union GColor8 {
    uint8_t argb;
    struct { uint8_t b:2; uint8_t g:2; uint8_t r:2; uint8_t a:2; };
} GColor8;
typedef GColor8 GColor;
#define GColorFromARGB(v) ((GColor8){.argb = (v)})
#define GColorClear      GColorFromARGB(0x00)
#define GColorBlack      GColorFromARGB(0xC0)
#define GColorWhite      GColorFromARGB(0xFF)
#define GColorDarkGray   GColorFromARGB(0xD5)
#define GColorLightGray  GColorFromARGB(0xEA)
#define GColorRed        GColorFromARGB(0xF0)
#define GColorGreen      GColorFromARGB(0xCC)
#define GColorBlue       GColorFromARGB(0xC3)
#define GColorOrange     GColorFromARGB(0xF4)
#define GColorYellow     GColorFromARGB(0xFC)
#define GColorCyan       GColorFromARGB(0xCF)
#define GColorMagenta    GColorFromARGB(0xF3)
static inline bool gcolor_equal(GColor8 a, GColor8 b) { return a.argb == b.argb; }

typedef enum {
    GBitmapFormat1Bit = 0,
    GBitmapFormat8Bit,
    GBitmapFormat1BitPalette,
    GBitmapFormat2BitPalette,
    GBitmapFormat4BitPalette,
    GBitmapFormat8BitCircular,
} GBitmapFormat;

typedef struct GBitmap GBitmap;
typedef struct {
    uint8_t* data;
    int16_t min_x;
    int16_t max_x;
} GBitmapDataRowInfo;

GBitmap* gbitmap_create_blank(GSize size, GBitmapFormat format);
void gbitmap_destroy(GBitmap* b);
uint8_t* gbitmap_get_data(const GBitmap* b);
uint16_t gbitmap_get_bytes_per_row(const GBitmap* b);
GRect gbitmap_get_bounds(const GBitmap* b);
GBitmapFormat gbitmap_get_format(const GBitmap* b);
GBitmapDataRowInfo gbitmap_get_data_row_info(const GBitmap* b, uint16_t y);

typedef struct GContext GContext;
GBitmap* graphics_capture_frame_buffer(GContext* ctx);
bool graphics_release_frame_buffer(GContext* ctx, GBitmap* fb);

size_t heap_bytes_free(void);

typedef struct Layer {
    struct Layer* parent;
    GRect frame;
    GRect bounds;
} Layer;
GRect layer_get_frame(const Layer* layer);
GRect layer_get_bounds(const Layer* layer);
GPoint layer_convert_point_to_screen(const Layer* layer, GPoint point);

typedef enum { GTextAlignmentLeft, GTextAlignmentCenter, GTextAlignmentRight } GTextAlignment;

#define TRIG_MAX_RATIO 0xffff
#define TRIG_MAX_ANGLE 0x10000
int32_t sin_lookup(int32_t angle);
int32_t cos_lookup(int32_t angle);
int32_t atan2_lookup(int16_t y, int16_t x);

typedef enum {
    APP_LOG_LEVEL_ERROR = 1,
    APP_LOG_LEVEL_WARNING = 50,
    APP_LOG_LEVEL_INFO = 100,
    APP_LOG_LEVEL_DEBUG = 200,
    APP_LOG_LEVEL_DEBUG_VERBOSE = 255,
} AppLogLevel;
#define APP_LOG(level, fmt, ...) fprintf(stderr, "[%d] " fmt "\n", (int)(level), ##__VA_ARGS__)

typedef const char* ResHandle; // the file path
ResHandle resource_get_handle(uint32_t resource_id);
size_t resource_size(ResHandle h);
size_t resource_load(ResHandle h, uint8_t* buffer, size_t max_length);
size_t resource_load_byte_range(ResHandle h, uint32_t start_offset, uint8_t* buffer, size_t num_bytes);

// --- Test controls, not Pebble API. ---

// Creates the screen: an 8 bit (color) or 1 bit (BW) frame buffer filled
// with `background`. round: 8 bit circular rows, as on chalk.
GContext* stub_screen_create(GSize size, bool round, uint8_t background);
void stub_screen_destroy(GContext* ctx);
GBitmap* stub_screen_bitmap(GContext* ctx);
// gbitmap_create_blank fails for buffers larger than this (0: no limit).
extern size_t stub_bitmap_limit;
// What heap_bytes_free returns. malloc does not go by it.
extern size_t stub_heap_free;
// Live bitmaps, to catch leaks.
extern int stub_bitmap_count;
// resource_get_handle(id) returns stub_resources[id].
extern const char* stub_resources[];
