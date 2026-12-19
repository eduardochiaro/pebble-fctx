#include "ffont.h"
#include <stddef.h>

// A streamed font keeps only its header, glyph index and glyph table in RAM.
// Each outline is read from the resource into glyph_buffer when it is drawn.
#define KEPT_GLYPHS 6

typedef struct FFontStream {
    struct FFontStream* next;
    ResHandle res;
    uint32_t path_data_offset;  // where outlines start in the resource
    uint8_t* glyph_buffer;      // sized to the largest outline
    uint16_t buffer_size;
    uint16_t used;              // bytes of it, by the glyphs read last, end to end
    uint16_t count;             // how many glyphs that is
    struct {
        FGlyph* glyph;
        uint16_t at;
    } kept[KEPT_GLYPHS];
    FFont font;                 // followed by the glyph index and table
} FFontStream;

// ponytail: linear list, apps open one or two fonts.
static FFontStream* s_streams;
// Set by ffont_create_from_resource_streamed, so that only an app that calls
// it links the code.
static void* (*s_stream_outline)(FFont* font, FGlyph* glyph);
static bool (*s_stream_destroy)(FFont* font);

static FFontStream* stream_for(FFont* font) {
    for (FFontStream* s = s_streams; s; s = s->next) {
        if (&s->font == font) {
            return s;
        }
    }
    return NULL;
}

// Fonts from fctx-compiler 1.x have no magic number: their first field is
// units_per_em, at most 1152.
static bool is_v2(const FFont* font) {
    if (font->magic == FFONT_MAGIC && font->version == FFONT_VERSION) {
        return true;
    }
    APP_LOG(APP_LOG_LEVEL_ERROR, "fctx: font format v%d, recompile it with fctx-compiler 2",
            font->magic == FFONT_MAGIC ? font->version : 1);
    return false;
}

FFont* ffont_create_from_resource(uint32_t resource_id) {
    ResHandle rh = resource_get_handle(resource_id);
    size_t rs = resource_size(rh);
    void* buffer = malloc(rs);
    if (buffer) {
        resource_load(rh, buffer, rs);
        if (is_v2(buffer)) {
            return (FFont*)buffer;
        }
        free(buffer);
    }
    return NULL;
}

FFont* ffont_load_from_resource_into_buffer(uint32_t resource_id, void* buffer) {
    ResHandle rh = resource_get_handle(resource_id);
    size_t rs = resource_size(rh);
    if (buffer) {
        resource_load(rh, buffer, rs);
        if (is_v2(buffer)) {
            return (FFont*)buffer;
        }
    }
    return NULL;
}

static FGlyphRange* ffont_glyph_index(FFont* font) {
    void* buffer = (void*)font;
    void* index = buffer + sizeof(FFont);
    return (FGlyphRange*)index;
}

static FGlyph* ffont_glyph_table(FFont* font) {
    void* buffer = (void*)font;
    void* table = buffer + sizeof(FFont)
                + font->glyph_index_length * sizeof(FGlyphRange);
    return (FGlyph*)table;
}

static FKernPair* ffont_kern_table(FFont* font) {
    return (FKernPair*)(ffont_glyph_table(font) + font->glyph_table_length);
}

static size_t ffont_metadata_size(FFont* font) {
    return sizeof(FFont)
         + font->glyph_index_length * sizeof(FGlyphRange)
         + font->glyph_table_length * sizeof(FGlyph)
         + font->kern_table_length * sizeof(FKernPair);
}

// NULL if the font is not streamed.
static void* stream_outline(FFont* font, FGlyph* glyph) {
    FFontStream* s = stream_for(font);
    if (!s) {
        return NULL;
    }
    // A flash read takes longer than drawing the glyph: the buffer, big
    // enough for the largest, keeps the last few smaller ones.
    for (uint16_t k = 0; k < s->count; ++k) {
        if (s->kept[k].glyph == glyph) {
            return s->glyph_buffer + s->kept[k].at;
        }
    }
    if (s->count == KEPT_GLYPHS || s->used + glyph->path_data_length > s->buffer_size) {
        s->used = s->count = 0;
    }
    void* outline = s->glyph_buffer + s->used;
    resource_load_byte_range(s->res, s->path_data_offset + glyph->path_data_offset,
                             outline, glyph->path_data_length);
    s->kept[s->count].glyph = glyph;
    s->kept[s->count++].at = s->used;
    s->used += glyph->path_data_length;
    return outline;
}

// False if the font is not streamed.
static bool stream_destroy(FFont* font) {
    for (FFontStream** p = &s_streams; *p; p = &(*p)->next) {
        if (&(*p)->font == font) {
            FFontStream* s = *p;
            *p = s->next;
            free(s->glyph_buffer);
            free(s);
            return true;
        }
    }
    return false;
}

FFont* ffont_create_from_resource_streamed(uint32_t resource_id) {
    ResHandle rh = resource_get_handle(resource_id);
    FFont head;
    if (resource_load_byte_range(rh, 0, (uint8_t*)&head, sizeof(head)) != sizeof(head) || !is_v2(&head)) {
        return NULL;
    }
    size_t meta_size = ffont_metadata_size(&head);
    FFontStream* s = malloc(offsetof(FFontStream, font) + meta_size);
    if (!s) {
        return NULL;
    }
    resource_load_byte_range(rh, 0, (uint8_t*)&s->font, meta_size);

    uint16_t max = 1;
    FGlyph* glyphs = ffont_glyph_table(&s->font);
    for (uint16_t k = 0; k < head.glyph_table_length; ++k) {
        if (glyphs[k].path_data_length > max) {
            max = glyphs[k].path_data_length;
        }
    }
    s->glyph_buffer = malloc(max);
    if (!s->glyph_buffer) {
        free(s);
        return NULL;
    }
    s->res = rh;
    s->buffer_size = max;
    s->used = s->count = 0;
    s->path_data_offset = meta_size;
    s->next = s_streams;
    s_streams = s;
    s_stream_outline = stream_outline;
    s_stream_destroy = stream_destroy;
    return &s->font;
}

FGlyph* ffont_glyph_info(FFont* font, uint16_t unicode) {
    FGlyphRange* range = ffont_glyph_index(font);
    FGlyphRange* end = range + font->glyph_index_length;
    uint16_t offset = 0;
    while (range < end) {
        if (unicode < range->begin) {
            break;
        }
        if (unicode < range->end) {
            FGlyph* table = ffont_glyph_table(font);
            return table + offset + (unicode - range->begin);
        }
        offset += (range->end - range->begin);
        ++range;
    }
    return NULL;
}

void* ffont_glyph_outline(FFont* font, FGlyph* glyph) {
    if (!glyph->path_data_length) {
        return NULL; // a space: nothing to draw
    }
    void* outline = s_stream_outline ? s_stream_outline(font, glyph) : NULL;
    if (outline) {
        return outline;
    }
    return (void*)font + ffont_metadata_size(font) + glyph->path_data_offset;
}

fixed_t ffont_kerning(FFont* font, FGlyph* left, FGlyph* right) {
    if (!font->kern_table_length || !left || !right) {
        return 0;
    }
    FGlyph* table = ffont_glyph_table(font);
    uint32_t key = (uint32_t)(left - table) << 16 | (uint16_t)(right - table);
    FKernPair* pairs = ffont_kern_table(font);
    int32_t lo = 0, hi = font->kern_table_length - 1;
    while (lo <= hi) {
        int32_t mid = (lo + hi) / 2;
        uint32_t k = (uint32_t)pairs[mid].left << 16 | pairs[mid].right;
        if (k == key) {
            return pairs[mid].adjust;
        }
        if (k < key) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return 0;
}

void ffont_debug_log(FFont* font, uint8_t log_level) {
    if (log_level >= APP_LOG_LEVEL_WARNING && font == NULL) {
        APP_LOG(APP_LOG_LEVEL_WARNING, "font not loaded");
        return;
    }

    if (log_level >= APP_LOG_LEVEL_DEBUG_VERBOSE) {
        APP_LOG(APP_LOG_LEVEL_DEBUG_VERBOSE, "so(FF):%d so(FGR):%d so(FG):%d", (int)sizeof(FFont), (int)sizeof(FGlyphRange), (int)sizeof(FGlyph));
        APP_LOG(APP_LOG_LEVEL_DEBUG_VERBOSE, "v%d upm:%d a:%d d:%d gil:%d gtl:%d ktl:%d", font->version, font->units_per_em, font->ascent,
                font->descent, font->glyph_index_length, font->glyph_table_length, font->kern_table_length);
    }

    if (log_level >= APP_LOG_LEVEL_DEBUG) {
        uint16_t glyph_count = 0;
        FGlyphRange* index = ffont_glyph_index(font);
        for (uint16_t k = 0; k < font->glyph_index_length; ++k) {
            FGlyphRange* r = index + k;
            glyph_count += (r->end - r->begin);
            APP_LOG(APP_LOG_LEVEL_DEBUG, "U+%04X-%04X", r->begin, r->end - 1);
        }
        APP_LOG(APP_LOG_LEVEL_DEBUG, "gc:%d", glyph_count);
    }

    if (log_level >= APP_LOG_LEVEL_DEBUG_VERBOSE) {
        FGlyph* glyphs = ffont_glyph_table(font);
        for (uint16_t k = 0; k < font->glyph_table_length; ++k) {
            FGlyph* g = glyphs + k;
            APP_LOG(APP_LOG_LEVEL_DEBUG, "glyph[%d] |%d| : %d + %d",
                k, g->horiz_adv_x, (int)g->path_data_offset, g->path_data_length);
        }
    }
}

void ffont_destroy(FFont* font) {
    if (!s_stream_destroy || !s_stream_destroy(font)) {
        free(font);
    }
}
