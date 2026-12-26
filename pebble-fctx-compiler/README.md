# pebble-fctx-compiler

Maintained fork of [jrmobley/pebble-fctx-compiler](https://github.com/jrmobley/pebble-fctx-compiler), published as `@pblkit/pebble-fctx-compiler`.

Compiles fonts (TTF, OTF, WOFF, SVG fonts) and SVG paths into the binary resources drawn by the [pebble-fctx](https://www.npmjs.com/package/@pblkit/pebble-fctx) library.

Using an AI assistant?  Give it [pblkit.com/llms.txt](https://pblkit.com/llms.txt): all the documentation, condensed into one file.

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

### Changes

See the [changelog](https://github.com/eduardochiaro/pblkit/blob/main/pebble-fctx-compiler/CHANGELOG.md).
