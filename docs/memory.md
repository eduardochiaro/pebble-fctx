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

Streaming reads each outline from flash as it is drawn, keeping the last few
in its buffer: text that repeats a few glyphs, such as digits, reads less. A
60 glyph font that takes 18 KB in full takes about 1 KB streamed, and draws the
same pixels. The compiler prints the size of the largest glyph, which is the
streamed font's buffer.

Compiling only the characters you draw (`-c "0123456789:"`) shrinks every
loader's cost. See [Fonts](fonts.md).

## The stack

Apps have 2 KB of stack on aplite, basalt, chalk, diorite and flint, and
4 KB on emery and gabbro. fctx uses at most about 490 bytes of it, while
drawing text, or 530 for text along a circle. Keep your own update procedure's
locals small: a 1 KB array on the stack plus fctx can overflow on a 2 KB watch.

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

## Benchmarks

fctx 2.0 against 1.6.5, the last release of the original library. The times
come from the SDK 4.44 emulators, not from watches: compare the two columns,
and do not read them as what a watch takes.

### A whole watchface

A full redraw of the Ultra watchface, in milliseconds: dial, hands, gauges,
curved text and complications, over up to 17 different faces. The 1.6.5 build
draws its own thick lines and curved text; the 2.0 build uses
[`fctx_draw_line`](api/fctx.md#fctx_draw_line),
[`fctx_draw_string_arc`](api/fctx.md#fctx_draw_string_arc) and the rest.

| | 1.6.5 | 2.0 | Time saved | App code and data |
|---|---|---|---|---|
| basalt | 16.0 | 9.5 | 41% | +1,725 bytes |
| chalk | 14.6 | 10.9 | 27% | +1,693 bytes |
| diorite | 15.1 | 11.8 | 25% | +2,190 bytes |
| flint | 8.6 | 6.9 | 20% | +2,190 bytes |
| emery | 36.5 | 27.1 | 26% | +1,616 bytes |
| gabbro | 43.9 | 24.6 | 44% | +1,592 bytes |

No face was slower. On color watches the drawing buffer is also about half the
size or less: 1.6.5 uses what [The drawing buffer](#the-drawing-buffer) lists
as `FCTX_AA_8X8` (chalk saves about a third).

### Single operations

In microseconds, each in its own context and fill, with the font in RAM:

| | basalt 1.6.5 | basalt 2.0 | diorite 1.6.5 | diorite 2.0 |
|---|---|---|---|---|
| Circle, radius 60 | 1,472 | 216 | 280 | 83 |
| 60 point polygon, radius 60 | 1,464 | 271 | 304 | 122 |
| 60 tick marks, 10 x 1 px | 1,378 | 743 | 418 | 326 |
| "12:34", 40 px tall | 918 | 482 | 328 | 231 |
| "San Diego 123", 9 px tall | 611 | 555 | 393 | 292 |
| Ten `fctx_string_width` calls | 57 | 71 | 54 | 65 |
| Empty fill | 42 | 39 | 39 | 40 |

Measuring text takes about a quarter longer, as 2.0 also looks up kerning:
roughly 1 microsecond more per string.

### How they were measured

Each figure is the best of several runs: five for the face on diorite and
flint, two on the other watches, three for the operations. The same build
varies by up to 50% from one emulator run to the next, so one run proves
little. Anti-aliasing is on for the color watches; basalt and chalk count 14
faces and emery and gabbro 16, leaving out those that could not be timed or
lost anti-aliasing for lack of heap in either build.

To time your own drawing in the emulator, note that code running deep in the
2 KB stack can be 20 times slower there. Draw from a stack you allocate
yourself, or compare only code that uses the same stack.

`make -C test bench` times fills on your computer, and
`make -C test bench FCTX=path/to/fctx.c` another copy of the library.
