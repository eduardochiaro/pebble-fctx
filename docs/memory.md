---
title: Memory and performance
nav_order: 6
---

# Memory and performance
{: .no_toc }

1. TOC
{:toc}

## The drawing buffer

A context allocates one buffer, where fills mark the edges of shapes before
they are painted: 4 bits per pixel when anti-aliasing (4 x 4 samples), 1 bit
per pixel otherwise. `fctx_init_context` allocates it and
`fctx_deinit_context` frees it. Measured in the emulator, in bytes:

| | basalt | chalk | diorite, flint | emery | gabbro |
|---|---|---|---|---|---|
| Anti-aliased, whole screen | 12,136 | 16,600 | n/a | 22,840 | 34,360 |
| Anti-aliased, `FCTX_AA_8X8` | 24,232 | 25,984 | n/a | 45,640 | 67,640 |
| 1 bit, whole screen | 3,400 | 4,360 | 3,400 | 6,424 | 9,400 |
| Heap free in an empty app | ~56K | ~56K | ~57K | ~121K | ~121K |

Aplite needs the same 3,400 bytes, but an app there has 24 KB of RAM in all and often under 10 KB of heap left: draw into rectangles, stream fonts, or fall back to system fonts on aplite.

If the anti-aliasing buffer does not fit, the context falls back to 1 bit
(`f.aa` is `false`) instead of failing. `fctx_init_context` returns `false`
only when not even that fits; drawing is then skipped.

## Draw into a rectangle

When the drawing covers part of the screen, give the context that part:

```c
GRect bar = GRect(20, 140, 104, 10);
fctx_init_context_rect(&f, ctx, bar);   // buffer for 104 x 10 px
```

The buffer is sized to the rectangle (screen coordinates), and drawing is
clipped to it: pixels outside stay as they are. This is the cheap way to
redraw a seconds hand or a progress bar every second. See the
[recipe](recipes.md#redraw-part-of-the-screen).

In a layer smaller than the screen, `fctx_init_context_layer(&f, ctx, layer)`
does the same with the layer's frame, and lets you draw in the layer's
coordinates.

Measuring text needs no buffer at all: use
[`ffont_string_width`](api/ffont.md#ffont_string_width) and
[`ffont_fit_cap_height`](api/ffont.md#ffont_fit_cap_height), not a context
made only to measure.

## Keep the buffer between frames

Allocating and freeing a 12 KB buffer every frame is fast, but if other
allocations come and go in between it can fragment the heap until the
buffer no longer fits.

```c
fctx_keep_buffer(true);    // once, at startup
```

The buffer then stays allocated after `fctx_deinit_context` and is reused by
the next context of the same size. `fctx_keep_buffer(false)` frees it.

## Fonts

| Loader | RAM |
|---|---|
| `ffont_create_from_resource` | the whole font |
| `ffont_create_from_resource_streamed` | header and glyph tables, plus a buffer for the largest glyph |
| `ffont_load_from_resource_into_buffer` | the whole font, in your buffer |

Streaming reads each outline from flash as it is drawn. A 60 glyph font
that takes 18 KB in full takes about 1 KB streamed, and draws the same
pixels. The compiler prints the size of the largest glyph, which is the
streamed font's buffer.

Compiling only the characters you draw (`-c "0123456789:"`) shrinks every
loader's cost. See [Fonts](fonts.md).

## The stack

Apps have 2 KB of stack on aplite, basalt, chalk, diorite and flint, and
4 KB on emery and gabbro. fctx uses at most about 530 bytes of it, while
drawing text, or 580 for text along a circle. Keep your own update procedure's locals small: a 1 KB array on
the stack plus fctx can overflow on a 2 KB watch.

`fctx_draw_path` copies up to 8 points on the stack and allocates on the
heap for longer paths; `fctx_draw_path_with_buffer` takes your buffer
instead. Lines, arcs, rounded rectangles and compiled paths need no buffer.

## Speed

- **One fill per color.** Each fill walks the rows its shapes span, so ten
  dots in one fill cost about what one fill of their bounding box does.
- **Small contexts.** A rect context's fills walk only the rectangle.
- **1 bit is faster** than anti-aliasing, and black and white watches are
  1 bit.
- **Arcs** (`fctx_draw_arc`, round caps and corners) are split into line
  segments by their size on screen: a large ring costs more edges than a
  small one, at most 128 per arc.
