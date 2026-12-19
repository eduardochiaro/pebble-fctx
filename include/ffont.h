
#pragma once
#include "fctx.h"

// Font format v2, as written by fctx-compiler 2 (little endian, packed):
// header, glyph index (FGlyphRange[glyph_index_length]), glyph table
// (FGlyph[glyph_table_length]), kerning (FKernPair[kern_table_length], sorted
// by left then right glyph), then the outlines. Metrics and advances are in
// font units, fixed point (1/16).
#define FFONT_MAGIC 0x4646
#define FFONT_VERSION 2

typedef struct __attribute__((__packed__)) FFont {
    uint16_t magic;             // FFONT_MAGIC
    uint16_t version;           // FFONT_VERSION
    fixed16_t units_per_em;
    fixed16_t ascent;
    fixed16_t descent;
    fixed16_t cap_height;
    uint16_t glyph_index_length;
    uint16_t glyph_table_length;
    uint16_t kern_table_length;
} FFont;

typedef struct __attribute__((__packed__)) FGlyphRange {
    uint16_t begin;
    uint16_t end;
} FGlyphRange;

typedef struct __attribute__((__packed__)) FGlyph {
    uint32_t path_data_offset;
    uint16_t path_data_length;
    fixed16_t horiz_adv_x;
} FGlyph;

typedef struct __attribute__((__packed__)) FKernPair {
    uint16_t left;              // glyph table index
    uint16_t right;
    fixed16_t adjust;           // added to the left glyph's advance
} FKernPair;

// The loaders return NULL for a font that is not v2 (a 1.x font: recompile
// it, or run fctx-compiler on the old .ffont to upgrade it) or when there is
// not enough memory.
FFont* ffont_load_from_resource_into_buffer(uint32_t resource_id, void* buffer);
FFont* ffont_create_from_resource(uint32_t resource_id);
// Loads only the font's header and glyph tables; each outline is read from the
// resource as it is drawn, into a buffer sized to the largest glyph. Uses a
// fraction of the heap of ffont_create_from_resource. Free with ffont_destroy.
FFont* ffont_create_from_resource_streamed(uint32_t resource_id);
void ffont_destroy(FFont* font);
void ffont_debug_log(FFont* font, uint8_t log_level);
FGlyph* ffont_glyph_info(FFont* font, uint16_t unicode);
// For a streamed font, the outline stays valid until the next call.
void* ffont_glyph_outline(FFont* font, FGlyph* glyph);
// Kerning between two glyphs of the font, in font units; 0 if none.
fixed_t ffont_kerning(FFont* font, FGlyph* left, FGlyph* right);
// Width of text in pixels (fixed point) at a cap height in pixels, without a
// context: what fctx_string_width returns, with no letter spacing.
fixed_t ffont_string_width(FFont* font, const char* text, int16_t cap_height);
// The largest cap height, at most cap_height, at which text is no wider than
// max_width (pixels, fixed point).
int16_t ffont_fit_cap_height(FFont* font, const char* text, int16_t cap_height, fixed_t max_width);
