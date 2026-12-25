---
title: Memory and performance
parent: pebble-fctx
nav_order: 5
---

# Memory and performance
{: .no_toc }

1. TOC
{:toc}

## The drawing buffer

A context allocates one buffer, where fills mark the edges of shapes before
they are painted: 4 bits per pixel when anti-aliasing (4 x 4 samples), 1 bit
per pixel otherwise, or 8 bits after
[`fctx_enable_aa_8x8`](api/fctx.md#fctx_enable_aa_8x8). `fctx_init_context` allocates it and
`fctx_deinit_context` frees it. Measured in the emulator, in bytes:

| | basalt | chalk | diorite/flint | emery | gabbro |
|---|---|---|---|---|---|
| Anti-aliased, whole screen | 12,136 | 16,600 | n/a | 22,840 | 34,360 |
| Anti-aliased, 8 x 8 | 24,232 | 32,440 | n/a | 45,640 | 67,640 |
| 1 bit, whole screen | 3,400 | 4,360 | 3,400 | 6,424 | 9,400 |
| Heap free in an empty app | ~56K | ~56K | ~57K | ~121K | ~121K |

Aplite needs the same 3,400 bytes, but an app there has 24 KB of RAM in all and often under 10 KB of heap left: draw into rectangles, stream fonts, or fall back to system fonts on aplite.

If an 8 x 8 buffer does not fit, the context falls back to 4 x 4. If the
anti-aliasing buffer does not fit at all, it falls back to 1 bit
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

## Code size

The linker drops the functions an app does not call, so a feature costs
nothing until it is used. Whole test apps that draw one thing, in bytes of
code and data:

| The app uses | basalt | diorite |
|---|---|---|
| A circle | 2,926 | 2,001 |
| A path | 3,601 | 2,760 |
| Text | 5,733 | 4,888 |
| Text with a streamed font | 6,081 | 5,236 |
| Nearly everything | 8,745 | 7,636 |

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
- **4 x 4 is faster than 8 x 8**, which takes 15 to 45% longer in the
  [benchmarks](#single-operations): save 8 x 8 for the shapes that need it.
- **1 bit is faster** than anti-aliasing, and black and white watches are
  1 bit.
- **Arcs** (`fctx_draw_arc`, round caps and corners) are split into line
  segments by their size on screen: a large ring costs more edges than a
  small one, at most 128 per arc.

## Benchmarks

fctx 2.0 against 1.6.5, the last release of the original library. The times
come from the SDK 4.44 emulators, not from watches: compare the columns,
and do not read them as what a watch takes.

### A whole watchface

A full redraw of the [Ultra](https://apps.repebble.com/6abf59c037b3780009304810)
watchface, in milliseconds: dial, hands, gauges, curved text and complications,
over 17 different faces (14 on basalt and chalk). The 1.6.5 build
draws its own thick lines and curved text; the 2.0 build uses
[`fctx_draw_line`](api/fctx.md#fctx_draw_line),
[`fctx_draw_string_arc`](api/fctx.md#fctx_draw_string_arc) and the rest.

| | 1.6.5 | 2.0 | Time saved | App code and data |
|---|---|---|---|---|
| basalt | 17.1 ms | 11.7 ms | 31% | +1,826 bytes |
| chalk | 17.8 ms | 13.4 ms | 25% | +1,794 bytes |
| diorite | 14.8 ms | 11.1 ms | 25% | +2,162 bytes |
| flint | 10.2 ms | 8.2 ms | 19% | +2,162 bytes |
| emery | 34.1 ms | 20.5 ms | 40% | +1,718 bytes |
| gabbro | 39.6 ms | 22.9 ms | 42% | +1,696 bytes |

No face was slower. On color watches the drawing buffer is also about half the
size or less: 1.6.5 uses what [The drawing buffer](#the-drawing-buffer) lists
as 8 x 8, except on chalk, where it uses 25,984 bytes.

### Single operations

In microseconds, each in its own context and fill, with the font in RAM:

| | basalt 1.6.5 | basalt 2.0 | basalt 2.0, 8 x 8 | diorite 1.6.5 | diorite 2.0 |
|---|---|---|---|---|---|
| Circle, radius 60 | 806 µs | 208 µs | 274 µs | 328 µs | 91 µs |
| 60 point polygon, radius 60 | 794 µs | 227 µs | 303 µs | 326 µs | 113 µs |
| 60 tick marks, 10 x 1 px | 1,064 µs | 471 µs | 678 µs | 480 µs | 237 µs |
| "12:34", 40 px tall | 679 µs | 365 µs | 475 µs | 329 µs | 221 µs |
| "San Diego 123", 9 px tall | 538 µs | 376 µs | 440 µs | 383 µs | 281 µs |
| Ten `fctx_string_width` calls | 51 µs | 51 µs | 54 µs | 48 µs | 57 µs |
| Empty fill | 40 µs | 32 µs | 34 µs | 35 µs | 36 µs |

1.6.5 always samples 8 x 8 on color watches, so compare it with the 8 x 8
column for the same edges, and with the 4 x 4 one for the default.

### How they were measured

Both tables average builds that differ only in where the code lands in memory:
three for the watchface, five for the operations. That alone moves a single
operation by 10 to 50% in the emulator, so differences under 10% mean little,
and one build proves nothing.

For the watchface, each build's time is the best of six runs of four redraws.
Anti-aliasing is on for the color watches, with the default 4 x 4 samples in
2.0. Basalt and chalk leave out the three faces where 1.6.5 had no heap left
for anti-aliasing.

To time your own drawing in the emulator, note that code running deep in the
2 KB stack can be 20 times slower there. Draw from a stack you allocate
yourself, or compare only code that uses the same stack.

`make -C test bench` times fills on your computer, and
`make -C test bench FCTX=path/to/fctx.c` another copy of the library.
