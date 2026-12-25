# Changelog

## v2.0.2
* The repository is now [eduardochiaro/pblkit](https://github.com/eduardochiaro/pblkit) and the documentation is at https://pblkit.com/fonts.html: links updated.  No change to the compiler; the package name stays the same.

## v2.0.1
* Fixed: the package had no `fctx-compiler` command. npm 11 drops a `bin` path that starts with `./`, which 2.0.0 used.

## v2.0.0
* Released with pebble-fctx 2.0.0.  Guide: https://pblkit.com/fonts.html
* Writes font format v2, which pebble-fctx 2 requires (and 1.x cannot read): a magic number and version, 32 bit glyph offsets (no 64 KB limit on fonts) and a kerning table.
* Reads TTF, OTF and WOFF fonts directly (with [opentype.js](https://github.com/opentypejs/opentype.js)): no conversion to an SVG font first.
* Kerning: GPOS pair adjustments and `kern` tables from TTF/OTF, `<hkern>` from SVG fonts.  `--no-kerning` leaves it out.
* Overlapping contours are merged (with Skia's PathKit), since fctx fills with the even-odd rule and would leave holes where they overlap.  Fonts and paths without overlaps compile unchanged.  `--no-merge` skips it.
* `-c, --chars "0123456789:"` selects glyphs by character, alongside `-r`.
* Upgrades a v1 `.ffont`: `fctx-compiler old.ffont` writes the same font as v2, with overlapping contours merged (1.x never merged them, which left gray specks where strokes join).  A v2 `.ffont` input is merged in place.
* `.fpath` from every `<path id="...">` in the SVG, not only those in `<defs>`, with the `transform` of the path and its groups applied.  Paths marked `fill-rule="evenodd"` are not merged.
* `-n, --name` sets the output name of a font; `-h, --help`.

## v1.3.0
* Fixed: elliptical arcs (`A`/`a`) over 90 degrees were approximated by a single bezier and came out distorted.
* Fixed: relative arcs (`a`) were placed as if their coordinates were absolute.
* Fixed: an arc whose endpoints coincide crashed the compiler; a zero-radius arc did not move the current point.
* Fractional `horiz-adv-x` values are kept instead of truncated.
* Falls back to `ascent` when the font has no `cap-height`, and reports a clear error for SVGs without `<defs>`, fonts without `<font-face>` or glyphs, and coordinates out of 16 bit range.
* Added `-o <dir>` to choose the output directory.
* Requires Node 18.3+. Dropped the `colors`, `underscore` and `minimist` dependencies; updated `xml2js` (security fix) and `svg-path-parser`.
* Output for fonts without arcs is byte-identical to v1.2.2.

## v1.2.2
* Fixed crash bug when unicode-range attribute is not present.  Fix c/o stefanheule

## v1.2.1
* Made output less verbose by default.
* Added error handling for fonts that exceed 64kb in size.
* Added installation and usage notes geared towards CloudPebble users.
* Made the presence of a resources subdirectory optional.

## v1.2
* Added cap-height to the font metadata.  Compatible with [pebble-fctx](https://www.npmjs.com/package/@pblkit/pebble-fctx) version 1.6.
