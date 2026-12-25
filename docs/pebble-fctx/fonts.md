---
title: Fonts and the compiler
parent: pebble-fctx
nav_order: 3
redirect_from: /fonts.html
---

# Fonts and the compiler
{: .no_toc }

`fctx-compiler` turns fonts and SVG paths into the resources fctx draws:
`.ffont` for fonts, `.fpath` for paths.

1. TOC
{:toc}

## Install

```bash
npm install @pblkit/pebble-fctx-compiler --save-dev
```

Run it as `./node_modules/.bin/fctx-compiler`, or `npx fctx-compiler`. It
needs Node.js 18.3 or later. Output goes to `./resources` when that folder
exists, else to the current folder; `-o <dir>` picks another.

## Compile a font

```bash
fctx-compiler Nunito-Bold.ttf -c "0123456789:"
```

The input can be a TTF, OTF or WOFF file, or an SVG file with `<font>`
elements. Output: `Nunito-Bold.ffont`. Then declare it in `package.json`:

```json
{ "type": "raw", "name": "FONT_TIME", "file": "Nunito-Bold.ffont" }
```

and load it with
[`ffont_create_from_resource_streamed(RESOURCE_ID_FONT_TIME)`](api/ffont.md#ffont_create_from_resource_streamed).

### Choose the characters

A whole font can take hundreds of KB; a watchface usually needs a dozen
glyphs. Select them:

| Option | Selects |
|---|---|
| `-c "0123456789:"` | these characters |
| `-r "[0-9A-Z]"` | glyphs whose character matches the regular expression |

Both can be repeated and combined. With neither, every glyph is compiled.
Characters above U+FFFF (emoji, for example) are left out: fctx code points
are 16 bit.

Characters the font lacks are skipped when drawn. A date in capitals needs
`-c "0123456789 ADEFHIJLMNOPRSTUVWY"` plus the letters of your languages.

### Size on the watch

The compiler prints a summary:

```
total size  : 5984 bytes
max glyph   : 640 bytes
```

The total is the resource size, and the RAM a fully loaded font takes. A
streamed font takes its tables (a few bytes per glyph) plus the largest
glyph. Resources live in flash: 5 KB is cheap there.

There is no limit on the font's size beyond the watch's resource space.

## Kerning

Kerning moves letter pairs closer or apart ("AV", "To"). The compiler reads
it from TTF/OTF fonts (GPOS pair adjustments, or a `kern` table) and from
`<hkern>` in SVG fonts, keeps the pairs between the glyphs you selected, and
`fctx_draw_string` applies them. `--no-kerning` leaves them out.

For a TTF/OTF the compiler checks every pair of selected glyphs, so it
warns when you compile more than 400: that takes a while.

## Overlapping contours

Many fonts, variable fonts especially, draw a glyph as overlapping pieces:
the two strokes of an X, the bowl and stem of a P. Font renderers fill with
the nonzero rule, where overlaps stay filled. fctx fills with the
[even-odd rule](concepts.md#the-even-odd-rule), where they become holes.

The compiler finds glyphs whose two fills differ and rewrites their outlines
without overlaps (with Skia's PathKit). Fonts without overlaps compile
unchanged. `--no-merge` skips it; `-v` lists the glyphs merged.

## SVG paths

```bash
fctx-compiler icons.svg
```

Every `<path id="..." d="...">` in the file becomes `<id>.fpath`. Paths
inside `<clipPath>`, `<mask>`, `<pattern>` and `<marker>` are skipped. The
path's `transform`, and those of the groups around it, are applied.
Overlapping contours are merged as for fonts, unless the path has
`fill-rule="evenodd"`.

Draw a path with [`fctx_draw_commands`](api/fctx.md#fctx_draw_commands), in
the SVG's units: use [`fctx_set_scale`](api/fctx.md#fctx_set_scale) to size
it and the pivot to center it. See the [icon recipe](recipes.md#icons-from-svg).

Coordinates must fit in 16 bits after the compiler's 1/16 scaling: keep
paths within about ±2000 units.

### From a design tool

- **Figma**: select the shape, *Flatten* (Ctrl/Cmd+E), then *Export* as SVG.
  Rename the `id` of the path to the resource name you want.
- **Inkscape**: *Path > Object to Path* on shapes and text, then save as
  *Plain SVG*. Set each path's `id` in the *Object Properties*.
- Strokes are not compiled, only fills: outline strokes first (*Outline
  stroke* in Figma, *Path > Stroke to Path* in Inkscape).
- Use whole numbers for the artboard size, such as 100 x 100, so the scale
  is easy to set.

## Upgrade a 1.x font

fctx 2 reads only fonts made by fctx-compiler 2. If you have the source
font, compile it again. If you only have the old `.ffont`:

```bash
fctx-compiler old.ffont -o upgraded
```

writes the same font in the new format, with overlapping contours merged:
compiler 1.x did not merge them, so old fonts often show specks of gray at
the joins of letters (where the strokes of a 4 cross, for example). Running
it on a version 2 `.ffont` merges its overlaps too; with `--no-merge` it only
upgrades.

## Options

```
fctx-compiler <input> [options]

  -c, --chars <chars>   only compile these characters (repeatable)
  -r, --regex <regex>   only compile glyphs matching regex (repeatable)
  -o, --out <dir>       output directory (default: ./resources if present, else .)
  -n, --name <name>     output name of the font (default: the SVG font id, else the file name)
      --no-kerning      leave out the kerning table
      --no-merge        keep overlapping contours (they render as holes)
  -v, --verbose         log discarded glyphs and merged contours
  -h, --help            show this help
```
