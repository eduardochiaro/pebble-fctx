---
title: API reference
parent: pebble-fctx
nav_order: 4
has_children: true
---

# API reference

Three headers, each with its page:

| Header | Covers |
|---|---|
| [`fctx.h`](fctx.md) | Contexts, fills, colors, transforms, shapes, paths, text |
| [`ffont.h`](ffont.md) | Loading fonts, measuring text, glyphs, kerning |
| [`fpath.h`](fpath.md) | Loading compiled SVG paths |

```c
#include <@pblkit/pebble-fctx/fctx.h>
#include <@pblkit/pebble-fctx/ffont.h>
#include <@pblkit/pebble-fctx/fpath.h>
```

**Units.** *Pixels* are screen pixels. *Fixed point* values (`fixed_t`) are
1/16 pixels: `INT_TO_FIXED(px)`. *Path units* are the coordinates you pass
to the draw functions, before the [transform](../concepts.md#transforms);
with the default transform they are fixed point pixels. *Font units* are the
font's own design units, fixed point. *Angles* are Pebble trig angles:
`TRIG_MAX_ANGLE` is a full turn, 0 is 12 o'clock, clockwise.

The library version is `FCTX_VERSION`, `0xMMmmpp`.
