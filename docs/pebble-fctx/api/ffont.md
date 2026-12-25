---
title: ffont.h
parent: API reference
grand_parent: pebble-fctx
nav_order: 2
---

# ffont.h
{: .no_toc }

Fonts made by [fctx-compiler](../fonts.md). Draw them with
[`fctx_draw_string`](fctx.md#fctx_draw_string).

1. TOC
{:toc}

## Loading

All loaders return `NULL` when there is not enough memory, or when the
resource is not a version 2 font (one made by fctx-compiler 1.x: recompile
it, or [upgrade it](../migrating.md#fonts)), and log why.

### ffont_create_from_resource_streamed

```c
FFont* ffont_create_from_resource_streamed(uint32_t resource_id);
```

Loads the font's header and glyph tables, and a buffer for its largest
glyph. Each outline is read from the resource as it is drawn. Draws exactly
what a fully loaded font does, in a fraction of the RAM. The best choice in
most watchfaces. Free with `ffont_destroy`.

### ffont_create_from_resource

```c
FFont* ffont_create_from_resource(uint32_t resource_id);
```

Loads the whole font into RAM. Free with `ffont_destroy`.

### ffont_load_from_resource_into_buffer

```c
FFont* ffont_load_from_resource_into_buffer(uint32_t resource_id, void* buffer);
```

Loads the whole font into `buffer`, which must hold
`resource_size(resource_get_handle(resource_id))` bytes. Returns `buffer` as
the font. You own the buffer: do not call `ffont_destroy`.

### ffont_destroy

```c
void ffont_destroy(FFont* font);
```

Frees a font from `ffont_create_from_resource` or
`ffont_create_from_resource_streamed`. `NULL` is fine.

## Measuring

These need no context, so no drawing buffer: call them anywhere, for example
to lay out a screen before drawing it. They include kerning, but not letter
spacing, which belongs to a context.

### ffont_string_width

```c
fixed_t ffont_string_width(FFont* font, const char* text, int16_t cap_height);
```

The width of `text`, fixed point pixels, when its capitals are `cap_height`
pixels tall: what [`fctx_string_width`](fctx.md#fctx_string_width) returns
after `fctx_set_text_cap_height`. For text with line breaks, the widest line.
0 for a `NULL` font.

### ffont_fit_cap_height

```c
int16_t ffont_fit_cap_height(FFont* font, const char* text, int16_t cap_height, fixed_t max_width);
```

The largest cap height, at most `cap_height`, at which `text` is no wider
than `max_width` (fixed point pixels).

```c
int cap = ffont_fit_cap_height(font, text, 40, INT_TO_FIXED(bounds.size.w - 16));
fctx_set_text_cap_height(&f, font, cap);
```

## Glyphs

Most apps never need these: `fctx_draw_string` uses them.

### ffont_glyph_info

```c
FGlyph* ffont_glyph_info(FFont* font, uint16_t unicode);
```

The glyph for a code point, or `NULL` if the font does not have it.
`glyph->horiz_adv_x` is its advance width, in font units (fixed point).

### ffont_glyph_outline

```c
void* ffont_glyph_outline(FFont* font, FGlyph* glyph);
```

The glyph's compiled path, `glyph->path_data_length` bytes, for
[`fctx_draw_commands`](fctx.md#fctx_draw_commands), or `NULL` for a glyph with
no outline, such as a space. For a streamed font the data is valid until the
next call.

### ffont_kerning

```c
fixed_t ffont_kerning(FFont* font, FGlyph* left, FGlyph* right);
```

The kerning between two glyphs, in font units (usually negative, as in
"AV"); 0 when the pair has none or either glyph is `NULL`.

### ffont_debug_log

```c
void ffont_debug_log(FFont* font, uint8_t log_level);
```

Logs the font's metrics and tables at `APP_LOG_LEVEL_DEBUG` or more verbose
levels.

## Types

### FFont

```c
typedef struct FFont {
    uint16_t magic;              // FFONT_MAGIC
    uint16_t version;            // FFONT_VERSION, 2
    fixed16_t units_per_em;
    fixed16_t ascent;
    fixed16_t descent;           // negative: below the baseline
    fixed16_t cap_height;
    uint16_t glyph_index_length;
    uint16_t glyph_table_length;
    uint16_t kern_table_length;
} FFont;
```

The font header; metrics in font units, fixed point. Read the metrics to lay
out text, for example the line height `ascent - descent`.

### FGlyph, FGlyphRange, FKernPair

```c
typedef struct FGlyph { uint32_t path_data_offset; uint16_t path_data_length; fixed16_t horiz_adv_x; } FGlyph;
typedef struct FGlyphRange { uint16_t begin; uint16_t end; } FGlyphRange;
typedef struct FKernPair { uint16_t left; uint16_t right; fixed16_t adjust; } FKernPair;
```

The font's tables. The file format: header, glyph ranges (code points),
glyphs, kerning pairs sorted by left then right glyph index, then outlines,
all little endian and packed.
