# Released: 2.1

Published on December 26, 2026:

| Package | Version | What |
|---|---|---|
| `@pblkit/pebble-fctx` | 2.1.0 | The drawing library: adds text along a path, `fctx_draw_string_path`, and rounded corners, `fpoint_round_corners` |
| `@pblkit/pebble-frame-cache` | 1.0.0 | New: the screen cache, from the Ultra watchface |
| `@pblkit/pebble-fctx-compiler` | 2.0.2 | The font and path compiler: new links only |

With it, the repository became `pblkit`, a home for several packages: detached from the fork network and renamed from `pebble-fctx` on December 24, with a documentation section for each library at [pblkit.com](https://pblkit.com/). The npm names stayed, so no app has to change anything.

# Next

No version or date yet. What was planned for 2.1 and did not make it, and what came up since:

1. **The repository:** its layout, and what is left of the documentation.
2. **Ultra** switches to `pebble-frame-cache`.
3. **Additions to `pebble-fctx`.** The code comes from the Ultra watchface, which has its own version of most of them today. The signatures are proposals: nothing has been built or compiled. Sizes are Ultra's own code on emery, unless they say otherwise.

# The repository

## Layout

- The packages move under `packages/`; `docs/` stays at the root.
- `test/` and `fctx-test/` are fctx's: they move beside it, and `test/frame_cache.c` beside the frame cache. The stand-in SDK in `test/stub/` is shared.
- Paths to update: the root `package.json` scripts, `test/Makefile`, `test/check-docs.js`, `.github/workflows/test.yml`.

## Documentation

Each library has a folder in `docs/` and its own section in the menu, under a pblkit home page. `/fonts.html` and `/migrating.html` redirect into `docs/pebble-fctx/`: published packages link to them, so keep the redirects.

To add a library:

- `docs/<package>/index.md` with `title: <package>`, `has_toc: false` and the next `nav_order`; its pages have `parent: <package>`. A page under an API reference also has `grand_parent: <package>`, which keeps the libraries' API pages apart.
- Its entry under Libraries in `docs/index.md`.
- Its line in `libraries` in `test/check-docs.js`.

Left to do:

- The root README introduces pblkit and its packages. Today it is still fctx's, with the others in a table; each package keeps its own README and changelog.
- Links in fctx and the compiler (`homepage`, READMEs) go to `https://pblkit.com/pebble-fctx/`, with their next release.

## Watch out for

- **The old documentation address is gone:** `eduardochiaro.github.io/pebble-fctx/` is a 404, and the versions published before the rename link to it. Library 2.1.0 and compiler 2.0.2 have the new links.
- **Don't create another repository called `pebble-fctx`** on the account: it would end GitHub's redirects.
- Moving the packages under `packages/` changes `repository.directory` in each `package.json`, and the changelog links in the compiler's README and in `docs/pebble-fctx/changelog.md` and `docs/pebble-frame-cache/changelog.md`.
- Versions: when the font format changes, the library and compiler are released together, as the library reads what the compiler writes. Otherwise each package has its own version: library 2.1.0 works with any 2.x compiler.
- Tags: `<package>@<version>`, such as `pebble-frame-cache@1.0.0`, on the commit it was published from, and only for the package that is published. The plain tags, `v1.0.0` to `v2.0.0`, are all fctx's: they stay, and no new ones are added.

# Ultra

- Switch it to `@pblkit/pebble-frame-cache`, in place of its `pack`, `unpack`, `save_cache` and `draw_cache`.

# Additions to `pebble-fctx`

## To add

### 1. Arc box with rounded corners

```c
// The part of a ring between r_inner and r_outer, clockwise from angle_start
// to angle_end (wrapping like fctx_draw_arc), its four corners rounded to
// radius (at most half the shorter side).
void fctx_draw_round_arc(FContext* fctx, FPoint center, fixed_t r_inner, fixed_t r_outer,
                         int32_t angle_start, int32_t angle_end, fixed_t radius);
```

`fctx_draw_arc` plus a radius. It can be built on the private `outline_arc`, so it should cost little. Replaces the path in Ultra's `slot_box` and all of `arc_to` (658 bytes together). Ultra's corners are Bezier curves, these would be true circles: a few edge pixels change.

### 2. Cut text to fit a width

```c
// Like ffont_fit_cap_height, but no smaller than min_cap_height: past that,
// the end of text is replaced by "...", in place, on whole characters.
// Returns the cap height to draw it at.
int16_t ffont_clip_text(FFont* font, char* text, int16_t cap_height, int16_t min_cap_height,
                        fixed_t max_width);
```

Three dots, not U+2026, which a font compiled with a few characters may lack. Ultra's `comp_clip` (120 bytes) does this.

### 3. Smaller `fctx_draw_arc_line`

718 bytes on emery, much of it `joined_arc`: a nearly full ring whose round caps meet. Every app that draws an arc line links it. Shrink it, or let an app leave it out.

### 4. Anti-aliasing on black and white watches

Put off from 2.0. Today a pixel on aplite, diorite and flint is filled when its center is inside the shape, so slanted and curved edges come out as steps. The screen has no grays to soften them with, so the edge pixels would be dithered: each on or off by how much of it the shape covers, against a threshold that changes from pixel to pixel.

```c
// Now on every watch. On black and white ones edges are dithered, and it is
// off by default.
void fctx_enable_aa(bool enable);
bool fctx_is_aa_enabled(void);
```

- **Prototype it first.** Dithered edges may read as noise, above all on thin lines and small text. Compare hands, a ring and text at 12 to 18 px with today's, on a real watch as well as in the emulator. If only large shapes gain, say so in the docs; if none do, drop it.
- **Off by default:** apps already tuned for sharp edges keep them, to the pixel.
- **Memory:** 4 x 4 samples take 4 bits a pixel, about 12 KB for the whole screen instead of 3.4 KB. Too much for aplite except in small rectangles. Without room it falls back to 1 bit, as on color watches.
- **Code:** the edge plotting and coverage of the color version are reused (they are compiled only for `PBL_COLOR` now). New is painting a partly covered pixel. An app that never turns it on should not link it, as with `fctx_keep_buffer`.
- **To settle:** gray fills are dither patterns already, so their edges need a rule that doesn't break the pattern. The color bias, ignored on black and white today, could move the threshold.
- **Tests and docs:** golden images with it on; `docs/pebble-fctx/concepts.md`, `docs/pebble-fctx/memory.md` and the API page say these watches have none.

## Maybe

### 5. Polygon with an outline

```c
// A closed polygon, every edge moved out by grow (negative: in). Convex only.
// Sharp corners are cut off at twice grow, so a thin tip doesn't run far out.
void fctx_draw_polygon(FContext* fctx, const FPoint* points, uint32_t num_points, fixed_t grow);
```

For a rim: once grown in the rim's color, once at 0 in the shape's. Ultra draws its pointed hands five times instead. Lines and arc lines don't need it: a wider one drawn first is their rim.

### 6. Ticks around a circle

```c
// count flat-ended ticks from r_inner to r_outer, width wide, clockwise from
// angle_start, spaced as if divisions of them filled the circle.
void fctx_draw_ticks(FContext* fctx, FPoint center, fixed_t r_inner, fixed_t r_outer, fixed_t width,
                     int32_t angle_start, uint16_t divisions, uint16_t count);
```

`divisions` and not a step angle: a 60th of `TRIG_MAX_ANGLE` is not a whole number, so a step would drift. Handy for any dial, but Ultra would keep its own, whose ticks can also end on a rounded rectangle.

### 7. Text along an SVG path

`fctx_draw_string_path` takes points. A path compiled from SVG would first have to be turned into them, curves flattened.

## Not planned

- **Points, bands and sectors along a rounded rectangle:** about 910 bytes in Ultra, but shaped around its dial. Reconsider if another watchface needs them.
