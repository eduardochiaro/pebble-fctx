# pebble-fctx-compiler

Maintained fork of [jrmobley/pebble-fctx-compiler](https://github.com/jrmobley/pebble-fctx-compiler), published as `@pblkit/pebble-fctx-compiler`.

Compiles fonts (TTF, OTF, WOFF, SVG fonts) and SVG paths into the binary resources drawn by the [pebble-fctx](https://www.npmjs.com/package/@pblkit/pebble-fctx) library.

### Release notes

##### v2.0.0
* Released with pebble-fctx 2.0.0.  Guide: https://eduardochiaro.github.io/pebble-fctx/fonts.html
* Writes font format v2, which pebble-fctx 2 requires (and 1.x cannot read): a magic number and version, 32 bit glyph offsets (no 64 KB limit on fonts) and a kerning table.
* Reads TTF, OTF and WOFF fonts directly (with [opentype.js](https://github.com/opentypejs/opentype.js)): no conversion to an SVG font first.
* Kerning: GPOS pair adjustments and `kern` tables from TTF/OTF, `<hkern>` from SVG fonts.  `--no-kerning` leaves it out.
* Overlapping contours are merged (with Skia's PathKit), since fctx fills with the even-odd rule and would leave holes where they overlap.  Fonts and paths without overlaps compile unchanged.  `--no-merge` skips it.
* `-c, --chars "0123456789:"` selects glyphs by character, alongside `-r`.
* Upgrades a v1 `.ffont`: `fctx-compiler old.ffont` writes the same font as v2, with overlapping contours merged (1.x never merged them, which left gray specks where strokes join).  A v2 `.ffont` input is merged in place.
* `.fpath` from every `<path id="...">` in the SVG, not only those in `<defs>`, with the `transform` of the path and its groups applied.  Paths marked `fill-rule="evenodd"` are not merged.
* `-n, --name` sets the output name of a font; `-h, --help`.

##### v1.3.0
* Fixed: elliptical arcs (`A`/`a`) over 90 degrees were approximated by a single bezier and came out distorted.
* Fixed: relative arcs (`a`) were placed as if their coordinates were absolute.
* Fixed: an arc whose endpoints coincide crashed the compiler; a zero-radius arc did not move the current point.
* Fractional `horiz-adv-x` values are kept instead of truncated.
* Falls back to `ascent` when the font has no `cap-height`, and reports a clear error for SVGs without `<defs>`, fonts without `<font-face>` or glyphs, and coordinates out of 16 bit range.
* Added `-o <dir>` to choose the output directory.
* Requires Node 18.3+. Dropped the `colors`, `underscore` and `minimist` dependencies; updated `xml2js` (security fix) and `svg-path-parser`.
* Output for fonts without arcs is byte-identical to v1.2.2.

##### v1.2.2
* Fixed crash bug when unicode-range attribute is not present.  Fix c/o stefanheule

##### v1.2.1
* Made output less verbose by default.
* Added error handling for fonts that exceed 64kb in size.
* Added installation and usage notes geared towards CloudPebble users.
* Made the presence of a resources subdirectory optional.

##### v1.2
* Added cap-height to the font metadata.  Compatible with [pebble-fctx](https://www.npmjs.com/package/@pblkit/pebble-fctx) version 1.6.

### Installation and invocation

This is a Node.js package.  To use it you must have node (with npm) installed on your computer.
See [nodejs.org](https://nodejs.org) for downloads and instructions.

#### For CloudPebble

Install `fctx-compiler` globally on your computer with npm:

    npm install -g @pblkit/pebble-fctx-compiler

And then, from the folder that contains your SVG font, invoke the compiler:

    fctx-compiler <your-file.svg> [-r <regex>]

Output will be written to the current directory, or if a `resources` subdirectory is present, output will be written to the `resources` directory.

To update to latest version of the compiler, run:

    npm update -g @pblkit/pebble-fctx-compiler

#### For local SDK

To install as a local `devDependency` within your pebble project:

    npm install @pblkit/pebble-fctx-compiler --save-dev

And then, from your pebble project directory, invoke the locally installed compiler:

    ./node_modules/.bin/fctx-compiler <path-to/your-file.svg> [-r <regex>]

Output will be written directly into the `resources` subdirectory, or if that directory does not exist (though it should), output will be written to the current directory.

If you have installed the compiler as a `devDependency` then the `pebble build` command should keep your packages, including `pebble-fctx-compiler` up to date, but if for some reason you need to update it, then, from your project directory, run:

    npm update @pblkit/pebble-fctx-compiler

### Usage

    fctx-compiler <input> [options]

The input can be:

* **A TTF, OTF or WOFF font.**  Output: `<font file name>.ffont`.
* **An SVG file.**  Every `<font>` element becomes `<font id>.ffont`, and every `<path id="..." d="...">` becomes `<path id>.fpath`.  A path's `transform`, and those of the groups around it, are applied.  Paths inside `<clipPath>`, `<mask>`, `<pattern>` and `<marker>` are skipped.
* **An `.ffont`.**  A v1 font (made by fctx-compiler 1.x) is rewritten as v2.  Overlapping contours are then merged, unless `--no-merge`.

Options:

    -c, --chars <chars>   only compile these characters (repeatable)
    -r, --regex <regex>   only compile glyphs matching regex (repeatable)
    -o, --out <dir>       output directory (default: ./resources if present, else .)
    -n, --name <name>     output name of the font (default: the SVG font id, else the file name)
        --no-kerning      leave out the kerning table
        --no-merge        keep overlapping contours (they render as holes)
    -v, --verbose         log discarded glyphs and merged contours
    -h, --help            show this help

With neither `-c` nor `-r`, every glyph is compiled.  Glyphs outside the Basic Multilingual Plane (above U+FFFF) are left out: fctx code points are 16 bit.

The compiler prints the size of the largest glyph, which is the buffer that `ffont_create_from_resource_streamed` allocates.

### Example: the digits of a font

    fctx-compiler Nunito-Bold.ttf -c "0123456789:" -o resources

Then in `package.json`:

    { "type": "raw", "name": "FONT_NUNITO", "file": "Nunito-Bold.ffont" }

### Kerning

Kerning pairs between the compiled glyphs are stored in the font, and `fctx_draw_string` applies them.  For a TTF/OTF the compiler checks every pair of selected glyphs, so compiling thousands of glyphs with kerning is slow; it warns past 400.

### Overlapping contours

TrueType and variable fonts often draw a glyph as overlapping pieces (the two strokes of an X, the bowl and stem of a P).  Fonts are meant to be filled with the nonzero rule, under which overlaps stay filled; fctx fills with the even-odd rule, under which they become holes.  The compiler finds glyphs and paths whose nonzero and even-odd fills differ and rewrites them as non-overlapping contours.
