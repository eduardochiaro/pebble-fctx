---
title: Home
nav_order: 1
---

# pblkit

C libraries for Pebble watchfaces and apps.
{: .fs-6 .fw-300 }

Each library is a package of its own: install only the ones you need.

## Libraries

### [pebble-fctx](pebble-fctx/index.md)

Anti-aliased vector drawing and scalable fonts: lines, arcs, rounded
rectangles, Bézier paths, paths compiled from SVG, and text in any TrueType,
OpenType or SVG font, at any size and angle.

<p class="screens">
<span><img src="pebble-fctx/images/color-rect-recipe-analog-clock.png" alt="Analog clock with tick marks and round-capped hands"><br>basalt</span>
<span><img src="pebble-fctx/images/color-round-recipe-progress-ring.png" alt="Progress ring at 70 percent on a round screen"><br>chalk</span>
<span><img src="pebble-fctx/images/color-rect-recipe-digital-clock.png" alt="Digital clock, 12:34, with the date under it"><br>basalt</span>
<span><img src="pebble-fctx/images/color-emery-recipe-svg-icon.png" alt="Heart icons at three sizes and angles on a larger rectangular screen"><br>emery</span>
<span><img src="pebble-fctx/images/color-gabbro-recipe-curved-text.png" alt="FRIDAY and 18 DECEMBER curved along the edge of a larger round screen"><br>gabbro</span>
</p>

    pebble package install @pblkit/pebble-fctx

[Getting started](pebble-fctx/getting-started.md) ·
[Recipes](pebble-fctx/recipes.md) ·
[API reference](pebble-fctx/api/index.md) ·
[Fonts and the compiler](pebble-fctx/fonts.md)

### [pebble-frame-cache](pebble-frame-cache/index.md)

Keeps a compressed copy of the drawn screen, so that a watchface redraws only
what moves. Draw the dial once, then just the hands on each tick.

    pebble package install @pblkit/pebble-frame-cache

[A cached dial](pebble-frame-cache/index.md#a-cached-dial) ·
[API reference](pebble-frame-cache/api.md)

## Using an AI assistant?

Give it this link: [pblkit.com/llms.txt](llms.txt). It is the documentation of
every package condensed into one plain text file: the rules, every function and
working examples.

## Source

Everything is in one repository, [eduardochiaro/pblkit](https://github.com/eduardochiaro/pblkit),
and on npm under [`@pblkit`](https://www.npmjs.com/org/pblkit). MIT licensed.
