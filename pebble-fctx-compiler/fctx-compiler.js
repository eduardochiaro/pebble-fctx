#!/usr/bin/env node
'use strict';

const fs = require('fs');
const path = require('path');
const util = require('util');
const xml2js = require('xml2js');
const { parseSVG, makeAbsolute } = require('svg-path-parser');

const FIXED_POINT_SCALE = 16;
const TAU = 2 * Math.PI;
// Font format v2 (see include/ffont.h). A v1 units_per_em is at most 1152.
const FFONT_MAGIC = 0x4646;
const FFONT_VERSION = 2;
const FFONT_HEADER_SIZE = 18;
const FGLYPH_SIZE = 8;
const FKERN_SIZE = 6;

let verbose = false;

async function main() {
    let args;
    try {
        args = util.parseArgs({
            allowPositionals: true,
            options: {
                regex: { type: 'string', short: 'r', multiple: true },
                chars: { type: 'string', short: 'c', multiple: true },
                out: { type: 'string', short: 'o' },
                name: { type: 'string', short: 'n' },
                'no-kerning': { type: 'boolean' },
                'no-merge': { type: 'boolean' },
                verbose: { type: 'boolean', short: 'v' },
                help: { type: 'boolean', short: 'h' },
            },
        });
    } catch (e) {
        usage(e.message);
    }
    if (args.values.help) {
        usage(undefined, 0);
    }
    if (args.positionals.length !== 1) {
        usage();
    }
    const filename = args.positionals[0];
    const opts = args.values;
    verbose = !!opts.verbose;
    const select = makeSelector(opts.regex, opts.chars);
    const kerning = !opts['no-kerning'];

    console.log('fctx-compiler: %s', filename);

    let outdir = opts.out;
    if (!outdir) {
        outdir = isDirectory('resources') ? 'resources' : '.';
    } else if (!isDirectory(outdir)) {
        fail('output directory "' + outdir + '" does not exist');
    }

    let data;
    try {
        data = fs.readFileSync(filename);
    } catch (e) {
        fail('failed to read "' + filename + '": ' + e.message);
    }
    const ext = path.extname(filename).toLowerCase();
    const baseName = opts.name || path.basename(filename, path.extname(filename));
    const merge = opts['no-merge'] ? null : await loadMerger();

    if (ext === '.ffont') {
        // A v1 font gets the v2 layout; then (v1 or v2) overlapping contours
        // are merged, which compiler 1.x never did.
        let packed;
        try {
            const v1 = data.readUInt16LE(0) !== FFONT_MAGIC;
            if (!v1 && !merge) {
                throw new Error('this font is already v2; nothing to do with --no-merge');
            }
            packed = v1 ? upgradeFont(data) : data;
            if (merge) {
                packed = packFont(readFfont(packed), merge);
            }
        } catch (e) {
            fail(e.message);
        }
        if (packed) {
            write(path.join(outdir, baseName + '.ffont'), packed);
        }
        return;
    }

    if (ext === '.ttf' || ext === '.otf' || ext === '.woff') {
        const opentype = require('opentype.js');
        let font;
        try {
            font = opentype.parse(data.buffer.slice(data.byteOffset, data.byteOffset + data.byteLength));
        } catch (e) {
            fail('failed to parse "' + filename + '": ' + e.message);
        }
        const packed = packFont(readOpenType(font, select, kerning), merge);
        if (!packed) {
            process.exit(1);
        }
        write(path.join(outdir, baseName + '.ffont'), packed);
        return;
    }

    let svg;
    try {
        svg = await xml2js.parseStringPromise(data, { explicitArray: true });
    } catch (e) {
        fail('failed to parse "' + filename + '": ' + e.message);
    }
    const fonts = findElements(svg, 'font');
    const paths = collectPaths(svg);
    if (!fonts.length && !paths.length) {
        fail('no <font> or <path id="..."> elements found in "' + filename + '"');
    }
    for (const p of paths) {
        console.log('path id %s', p.id);
        let packed;
        try {
            const d = (merge && !p.evenOdd) ? merge(p.d) : p.d;
            packed = p.matrix ? packCommands(transformCommands(normalizePath(d), p.matrix), 1) : packPath(d);
        } catch (e) {
            fail('path "' + p.id + '": ' + e.message);
        }
        write(path.join(outdir, p.id + '.fpath'), packed);
    }
    for (const fontElement of fonts) {
        const id = opts.name || (fontElement.$ && fontElement.$.id) || baseName;
        console.log('font id %s', id);
        const model = readSvgFont(fontElement, select, kerning);
        const packed = model && packFont(model, merge);
        if (packed) {
            write(path.join(outdir, id + '.ffont'), packed);
        } else {
            process.exitCode = 1;
        }
    }
}

function usage(message, code = 1) {
    const log = code ? console.error : console.log;
    if (message) {
        log(message);
    }
    log('Usage: fctx-compiler <input> [options]');
    log('Input: a TTF, OTF or WOFF font; an SVG with <font> or <path id> elements;');
    log('       or an .ffont: upgraded to v2 if it is v1, overlaps merged.');
    log('Options:');
    log('   -c, --chars <chars>   only compile these characters (repeatable)');
    log('   -r, --regex <regex>   only compile glyphs matching regex (repeatable)');
    log('   -o, --out <dir>       output directory (default: ./resources if present, else .)');
    log('   -n, --name <name>     output name of the font (default: the SVG font id, else the file name)');
    log('       --no-kerning      leave out the kerning table');
    log('       --no-merge        keep overlapping contours (they render as holes)');
    log('   -v, --verbose         log discarded glyphs and merged contours');
    log('   -h, --help            show this help');
    process.exit(code);
}

function fail(message) {
    console.error('error: ' + message);
    process.exit(1);
}

function isDirectory(dir) {
    return fs.existsSync(dir) && fs.statSync(dir).isDirectory();
}

function write(file, buffer) {
    fs.writeFileSync(file, buffer);
    console.log('Wrote %d bytes to %s', buffer.length, file);
}

/** Glyph filter: every glyph, or those in chars or matching a regex. */
function makeSelector(regexes, chars) {
    const patterns = (regexes || []).map((r) => new RegExp(r));
    const set = new Set([...(chars || []).join('')]);
    if (!patterns.length && !set.size) {
        return () => true;
    }
    return (ch) => set.has(ch) || patterns.some((p) => p.test(ch));
}

// --------------------------------------------------------------------------
// Paths
// --------------------------------------------------------------------------

/**
 * Encodes SVG path data (the 'd' attribute) into fctx draw commands.
 * Coordinates are made absolute; arcs are converted to cubic beziers.
 */
function packPath(d, emScale) {
    const commands = makeAbsolute(parseSVG(d || ''));
    return Buffer.concat(commands.map((cmd) => packPathCommand(cmd, emScale || 1)));
}

function packPathCommand(cmd, emScale) {
    switch (cmd.command) {
        case 'moveto':
        case 'lineto':
        case 'smooth quadratic curveto':
            return packObject(cmd, 'CXY', ['code', 'x', 'y'], emScale);
        case 'closepath':
            return packObject(cmd, 'C', ['code'], emScale);
        case 'horizontal lineto':
            return packObject(cmd, 'CX', ['code', 'x'], emScale);
        case 'vertical lineto':
            return packObject(cmd, 'CY', ['code', 'y'], emScale);
        case 'curveto':
            return packObject(cmd, 'CXYXYXY', ['code', 'x1', 'y1', 'x2', 'y2', 'x', 'y'], emScale);
        case 'smooth curveto':
            return packObject(cmd, 'CXYXY', ['code', 'x2', 'y2', 'x', 'y'], emScale);
        case 'quadratic curveto':
            return packObject(cmd, 'CXYXY', ['code', 'x1', 'y1', 'x', 'y'], emScale);
        case 'elliptical arc':
            return packCommands(arcToCubics(cmd), emScale);
    }
    throw new Error('unsupported path command "' + cmd.command + '"');
}

const PACK_FORMAT = {
    M: ['CXY', ['code', 'x', 'y']],
    L: ['CXY', ['code', 'x', 'y']],
    C: ['CXYXYXY', ['code', 'x1', 'y1', 'x2', 'y2', 'x', 'y']],
    Q: ['CXYXY', ['code', 'x1', 'y1', 'x', 'y']],
    Z: ['C', ['code']],
};

/** Packs normalized commands ({code: M|L|C|Q|Z, x1, y1, x2, y2, x, y}). */
function packCommands(commands, emScale) {
    return Buffer.concat(commands.map((c) => packObject(c, PACK_FORMAT[c.code][0], PACK_FORMAT[c.code][1], emScale)));
}

/**
 * Packs the listed keys of obj as little-endian 16 bit values.
 * C: command letter, X/Y/F: fixed point coordinate (scaled), U: unsigned int.
 */
function packObject(obj, format, keys, emScale) {
    const buffer = Buffer.alloc(2 * keys.length);
    keys.forEach(function (key, index) {
        const fmt = format[index];
        let val = obj[key];
        if (fmt === 'C') {
            buffer.writeUInt16LE(val.toUpperCase().charCodeAt(0), 2 * index);
        } else if (fmt === 'U') {
            buffer.writeUInt16LE(val, 2 * index);
        } else {
            buffer.writeInt16LE(toFixed16(val * emScale, key + '=' + obj[key], emScale), 2 * index);
        }
    });
    return buffer;
}

function toFixed16(value, what, emScale) {
    const v = Math.floor(value * FIXED_POINT_SCALE + 0.5);
    if (v < -32768 || v > 32767) {
        throw new RangeError(what + ' is out of range for 16 bit fixed point (max ' +
            Math.floor(32767 / ((emScale || 1) * FIXED_POINT_SCALE)) + ')');
    }
    return v;
}

/**
 * Path data as absolute M, L, C, Q and Z commands with explicit control
 * points: H/V become L, S/T get their reflected control point, arcs become
 * cubic beziers. Every point can then be transformed.
 */
function normalizePath(d) {
    const out = [];
    let prev = null; // previous command, normalized
    let prevCode = ''; // and as written
    for (const c of makeAbsolute(parseSVG(d || ''))) {
        let n;
        switch (c.code) {
            case 'M':
                n = { code: 'M', x: c.x, y: c.y };
                break;
            case 'L':
            case 'H':
            case 'V':
                n = { code: 'L', x: c.x, y: c.y };
                break;
            case 'C':
                n = { code: 'C', x1: c.x1, y1: c.y1, x2: c.x2, y2: c.y2, x: c.x, y: c.y };
                break;
            case 'S': {
                const r = (prevCode === 'C' || prevCode === 'S') ? reflect(prev.x2, prev.y2, c.x0, c.y0) : [c.x0, c.y0];
                n = { code: 'C', x1: r[0], y1: r[1], x2: c.x2, y2: c.y2, x: c.x, y: c.y };
                break;
            }
            case 'Q':
                n = { code: 'Q', x1: c.x1, y1: c.y1, x: c.x, y: c.y };
                break;
            case 'T': {
                const r = (prevCode === 'Q' || prevCode === 'T') ? reflect(prev.x1, prev.y1, c.x0, c.y0) : [c.x0, c.y0];
                n = { code: 'Q', x1: r[0], y1: r[1], x: c.x, y: c.y };
                break;
            }
            case 'A':
                arcToCubics(c).forEach((b) => out.push(b));
                prev = null;
                prevCode = 'A';
                continue;
            case 'Z':
                n = { code: 'Z' };
                break;
            default:
                throw new Error('unsupported path command "' + c.command + '"');
        }
        out.push(n);
        prev = n;
        prevCode = c.code;
    }
    return out;
}

function reflect(px, py, cx, cy) {
    return [2 * cx - px, 2 * cy - py];
}

/** Applies matrix [a, b, c, d, e, f] to every point of normalized commands. */
function transformCommands(commands, m) {
    const map = (o, kx, ky) => {
        if (o[kx] === undefined) return;
        const x = o[kx], y = o[ky];
        o[kx] = m[0] * x + m[2] * y + m[4];
        o[ky] = m[1] * x + m[3] * y + m[5];
    };
    return commands.map((c) => {
        const o = Object.assign({}, c);
        map(o, 'x1', 'y1');
        map(o, 'x2', 'y2');
        map(o, 'x', 'y');
        return o;
    });
}

const IDENTITY = [1, 0, 0, 1, 0, 0];

function multiply(m, n) {
    return [
        m[0] * n[0] + m[2] * n[1], m[1] * n[0] + m[3] * n[1],
        m[0] * n[2] + m[2] * n[3], m[1] * n[2] + m[3] * n[3],
        m[0] * n[4] + m[2] * n[5] + m[4], m[1] * n[4] + m[3] * n[5] + m[5],
    ];
}

/** Parses an SVG transform attribute into a matrix [a, b, c, d, e, f]. */
function parseTransform(text) {
    let m = IDENTITY;
    const re = /(matrix|translate|scale|rotate|skewX|skewY)\s*\(([^)]*)\)/g;
    let match;
    while ((match = re.exec(text || '')) !== null) {
        const v = match[2].split(/[\s,]+/).filter(Boolean).map(Number);
        let t;
        switch (match[1]) {
            case 'matrix': t = v; break;
            case 'translate': t = [1, 0, 0, 1, v[0], v[1] || 0]; break;
            case 'scale': t = [v[0], 0, 0, v.length > 1 ? v[1] : v[0], 0, 0]; break;
            case 'rotate': {
                const a = v[0] * TAU / 360, cos = Math.cos(a), sin = Math.sin(a);
                t = [cos, sin, -sin, cos, 0, 0];
                if (v.length === 3) {
                    t = multiply(multiply([1, 0, 0, 1, v[1], v[2]], t), [1, 0, 0, 1, -v[1], -v[2]]);
                }
                break;
            }
            case 'skewX': t = [1, 0, Math.tan(v[0] * TAU / 360), 1, 0, 0]; break;
            case 'skewY': t = [1, Math.tan(v[0] * TAU / 360), 0, 1, 0, 0]; break;
        }
        m = multiply(m, t);
    }
    return m;
}

function isIdentity(m) {
    return m.every((v, i) => Math.abs(v - IDENTITY[i]) < 1e-12);
}

// Containers whose paths are not drawn as they are.
const SKIP_ELEMENTS = new Set(['font', 'clipPath', 'mask', 'pattern', 'marker']);

function fillRule(element) {
    const $ = element.$ || {};
    const style = /fill-rule\s*:\s*([a-z]+)/.exec($.style || '');
    return $['fill-rule'] || (style && style[1]);
}

/**
 * Every <path id="..." d="..."> in the document, with the transform of the
 * path and its ancestors (matrix, or null when there is none) and its fill
 * rule.
 */
function collectPaths(svg) {
    const out = [];
    function visit(element, matrix, evenOdd) {
        const $ = element.$ || {};
        const m = $.transform ? multiply(matrix, parseTransform($.transform)) : matrix;
        const rule = fillRule(element);
        const eo = rule ? rule === 'evenodd' : evenOdd;
        for (const tag of Object.keys(element)) {
            if (tag === '$' || tag === '_' || SKIP_ELEMENTS.has(tag) || !Array.isArray(element[tag])) {
                continue;
            }
            for (const child of element[tag]) {
                if (typeof child !== 'object') {
                    continue;
                }
                if (tag === 'path') {
                    const c$ = child.$ || {};
                    if (c$.id && c$.d) {
                        const pm = c$.transform ? multiply(m, parseTransform(c$.transform)) : m;
                        const cr = fillRule(child);
                        out.push({
                            id: c$.id,
                            d: c$.d,
                            matrix: isIdentity(pm) ? null : pm,
                            evenOdd: cr ? cr === 'evenodd' : eo,
                        });
                    }
                } else {
                    visit(child, m, eo);
                }
            }
        }
    }
    for (const root of Object.keys(svg)) {
        visit(svg[root], IDENTITY, false);
    }
    return out;
}

/** All elements named tag, anywhere in the document. */
function findElements(node, tag, out) {
    out = out || [];
    for (const key of Object.keys(node)) {
        if (key === '$' || key === '_' || !Array.isArray(node[key]) && typeof node[key] !== 'object') {
            continue;
        }
        const children = Array.isArray(node[key]) ? node[key] : [node[key]];
        for (const child of children) {
            if (typeof child !== 'object') {
                continue;
            }
            if (key === tag) {
                out.push(child);
            } else {
                findElements(child, tag, out);
            }
        }
    }
    return out;
}

/**
 * Converts an absolute 'A' command (with start point x0,y0) to cubic beziers.
 * See SVG 1.1 Appendix F.6, http://www.w3.org/TR/SVG11/implnote.html#ArcImplementationNotes
 */
function arcToCubics(cmd) {
    /* F.6.2: identical endpoints means the arc is omitted. */
    if (cmd.x0 === cmd.x && cmd.y0 === cmd.y) {
        return [];
    }

    /* F.6.2: a zero radius means a straight line. */
    if (cmd.rx === 0 || cmd.ry === 0) {
        return [{ code: 'L', x: cmd.x, y: cmd.y }];
    }

    let rx = Math.abs(cmd.rx);
    let ry = Math.abs(cmd.ry);
    const phi = (cmd.xAxisRotation % 360) * TAU / 360;
    const cosPhi = Math.cos(phi);
    const sinPhi = Math.sin(phi);

    /* F.6.5.1: transformed start point. */
    const dx2 = (cmd.x0 - cmd.x) / 2;
    const dy2 = (cmd.y0 - cmd.y) / 2;
    const x1 = cosPhi * dx2 + sinPhi * dy2;
    const y1 = -sinPhi * dx2 + cosPhi * dy2;

    /* F.6.6: scale up radii that are too small to reach. */
    const radiiCheck = (x1 * x1) / (rx * rx) + (y1 * y1) / (ry * ry);
    if (radiiCheck > 1) {
        rx *= Math.sqrt(radiiCheck);
        ry *= Math.sqrt(radiiCheck);
    }

    /* F.6.5.2: transformed center. */
    const rxSq = rx * rx, rySq = ry * ry, x1Sq = x1 * x1, y1Sq = y1 * y1;
    const sign = (cmd.largeArc === cmd.sweep) ? -1 : 1;
    const sq = Math.max(0, (rxSq * rySq - rxSq * y1Sq - rySq * x1Sq) / (rxSq * y1Sq + rySq * x1Sq));
    const coef = sign * Math.sqrt(sq);
    const cx1 = coef * ((rx * y1) / ry);
    const cy1 = coef * -((ry * x1) / rx);

    /* F.6.5.3: center. */
    const cx = (cmd.x0 + cmd.x) / 2 + (cosPhi * cx1 - sinPhi * cy1);
    const cy = (cmd.y0 + cmd.y) / 2 + (sinPhi * cx1 + cosPhi * cy1);

    /* F.6.5.4 - F.6.5.6: start angle and extent. */
    const ux = (x1 - cx1) / rx, uy = (y1 - cy1) / ry;
    const vx = (-x1 - cx1) / rx, vy = (-y1 - cy1) / ry;
    const angleStart = vectorAngle(1, 0, ux, uy);
    let angleExtent = vectorAngle(ux, uy, vx, vy);
    if (!cmd.sweep && angleExtent > 0) {
        angleExtent -= TAU;
    } else if (cmd.sweep && angleExtent < 0) {
        angleExtent += TAU;
    }

    /* Approximate the unit circle arc, then map it onto the ellipse. */
    const beziers = arcToBeziers(angleStart, angleExtent);
    const transform = function (o, xp, yp) {
        const x = o[xp] * rx * cosPhi - o[yp] * ry * sinPhi + cx;
        const y = o[xp] * rx * sinPhi + o[yp] * ry * cosPhi + cy;
        o[xp] = x;
        o[yp] = y;
    };
    beziers.forEach(function (b) {
        transform(b, 'x1', 'y1');
        transform(b, 'x2', 'y2');
        transform(b, 'x', 'y');
    });

    /* End exactly on the requested point. */
    beziers[beziers.length - 1].x = cmd.x;
    beziers[beziers.length - 1].y = cmd.y;
    return beziers;
}

/* Signed angle from vector u to vector v. */
function vectorAngle(ux, uy, vx, vy) {
    const cos = (ux * vx + uy * vy) / (Math.hypot(ux, uy) * Math.hypot(vx, vy));
    const angle = Math.acos(Math.max(-1, Math.min(1, cos)));
    return (ux * vy - uy * vx < 0) ? -angle : angle;
}

/**
 * Cubic beziers approximating a unit circle arc from angleStart sweeping
 * angleExtent (radians), at most 90 degrees per bezier.
 * The start point of the arc is not included.
 */
function arcToBeziers(angleStart, angleExtent) {
    const numSegments = Math.max(1, Math.ceil(Math.abs(angleExtent) / (Math.PI / 2) - 1e-9));
    const angleIncrement = angleExtent / numSegments;
    const controlLength = 4 / 3 * Math.tan(angleIncrement / 4);
    const commands = [];
    for (let i = 0; i < numSegments; i++) {
        let angle = angleStart + i * angleIncrement;
        let dx = Math.cos(angle);
        let dy = Math.sin(angle);
        const cmd = { code: 'C' };
        cmd.x1 = dx - controlLength * dy;
        cmd.y1 = dy + controlLength * dx;
        angle += angleIncrement;
        dx = Math.cos(angle);
        dy = Math.sin(angle);
        cmd.x2 = dx + controlLength * dy;
        cmd.y2 = dy - controlLength * dx;
        cmd.x = dx;
        cmd.y = dy;
        commands.push(cmd);
    }
    return commands;
}

// --------------------------------------------------------------------------
// Overlapping contours
// --------------------------------------------------------------------------

/**
 * Resolves a function that rewrites path data whose contours overlap (so
 * that fctx's even-odd fill would leave holes) into non-overlapping
 * contours, with Skia's PathKit. Paths without overlaps come back unchanged.
 */
async function loadMerger() {
    const PathKitInit = require('pathkit-wasm/bin/pathkit.js');
    // Its own loader fetch()es the wasm file, which fails in Node 18+.
    const wasmBinary = fs.readFileSync(require.resolve('pathkit-wasm/bin/pathkit.wasm'));
    const PK = await PathKitInit({ wasmBinary });
    return function merge(d) {
        const p = d && PK.FromSVGString(d);
        if (!p) {
            return d;
        }
        p.setFillType(PK.FillType.WINDING);
        const eo = p.copy();
        eo.setFillType(PK.FillType.EVENODD);
        // Overlaps are inside the nonzero fill but not the even-odd one.
        const diff = PK.MakeFromOp(p, eo, PK.PathOp.DIFFERENCE);
        let out = d;
        if (diff && diff.toSVGString() !== '') {
            out = p.simplify().toSVGString();
        }
        [p, eo, diff].forEach((o) => o && o.delete());
        return out;
    };
}

// --------------------------------------------------------------------------
// Fonts
// --------------------------------------------------------------------------

/*
 * A font model: { unitsPerEm, ascent, descent, capHeight,
 *   glyphs: [{ codePoint, name, advance, d }],
 *   kerning: [{ left, right, value }] }   (code points; value is added to the
 * advance of left, in font units; negative tightens)
 */

function readSvgFont(font, select, kerning) {
    const fontFace = font['font-face'] && font['font-face'][0].$;
    if (!fontFace) {
        console.error('error: font "%s" has no <font-face> element', font.$ && font.$.id);
        return null;
    }
    const unicodeRange = /U\+([A-Fa-f0-9]+)-([A-Fa-f0-9]+)/.exec(fontFace['unicode-range'] || 'U+0-10FFFF');
    const rangeBegin = parseInt(unicodeRange[1], 16);
    const rangeEnd = parseInt(unicodeRange[2], 16) + 1;
    let capHeight = fontFace['cap-height'];
    if (capHeight === undefined) {
        console.warn('warning: font has no cap-height, using ascent');
        capHeight = fontFace.ascent;
    }
    const model = {
        unitsPerEm: parseFloat(fontFace['units-per-em']),
        ascent: parseFloat(fontFace.ascent),
        descent: parseFloat(fontFace.descent),
        capHeight: parseFloat(capHeight),
        glyphs: [],
        kerning: [],
    };

    const byName = {};
    (font.glyph || []).forEach(function (glyphElement) {
        const $ = glyphElement.$;
        const entryPoint = entryPointForGlyph(glyphElement);
        const name = $['glyph-name'];
        const label = 'U+' + padNumber(entryPoint || 0, 16, 4) + ' ' + ($.unicode || '').padStart(3) + ' (' + name + ')';
        if (!entryPoint) {
            if (verbose) console.log('(%s) cannot determine entry point, discarded', name);
            return;
        }
        if (entryPoint < rangeBegin || entryPoint >= rangeEnd) {
            if (verbose) console.log('%s out of range, discarded', label);
            return;
        }
        if (!select(String.fromCharCode(entryPoint))) {
            if (verbose) console.log('%s not matched, discarded', label);
            return;
        }
        if (name) {
            byName[name] = entryPoint;
        }
        model.glyphs.push({
            codePoint: entryPoint,
            name: name,
            advance: parseFloat($['horiz-adv-x'] || font.$['horiz-adv-x'] || 0),
            d: $.d,
        });
    });

    if (kerning) {
        // <hkern u1="A,T" u2="V" k="80"/>: k is subtracted from the advance.
        const list = (chars, names) => [
            ...(chars ? chars.split(',').filter((s) => s.length === 1).map((s) => s.charCodeAt(0)) : []),
            ...(names ? names.split(',').map((n) => byName[n.trim()]).filter((cp) => cp !== undefined) : []),
        ];
        (font.hkern || []).forEach(function (h) {
            const $ = h.$;
            const value = -parseFloat($.k);
            for (const left of list($.u1, $.g1)) {
                for (const right of list($.u2, $.g2)) {
                    model.kerning.push({ left, right, value });
                }
            }
        });
    }
    return model;
}

/** A font model from an opentype.js Font (TTF, OTF, WOFF). */
function readOpenType(font, select, kerning) {
    const os2 = font.tables.os2;
    const model = {
        unitsPerEm: font.unitsPerEm,
        ascent: font.ascender,
        descent: font.descender,
        capHeight: os2 && os2.sCapHeight ? os2.sCapHeight : font.ascender,
        glyphs: [],
        kerning: [],
    };
    if (!(os2 && os2.sCapHeight)) {
        console.warn('warning: font has no cap-height, using ascent');
    }
    const picked = [];
    for (let i = 0; i < font.glyphs.length; i++) {
        const glyph = font.glyphs.get(i);
        for (const cp of glyph.unicodes || []) {
            if (cp > 0xFFFF) {
                continue; // fctx code points are 16 bit
            }
            const ch = String.fromCharCode(cp);
            if (!select(ch)) {
                if (verbose) console.log('U+%s %s (%s) not matched, discarded', padNumber(cp, 16, 4), ch, glyph.name);
                continue;
            }
            model.glyphs.push({ codePoint: cp, name: glyph.name, advance: glyph.advanceWidth, d: commandsToPathData(glyph.path.commands) });
            picked.push({ cp, glyph });
        }
    }
    if (kerning && picked.length) {
        if (picked.length > 400) {
            console.warn('warning: looking up kerning for %d glyphs; use --no-kerning if this is slow', picked.length);
        }
        for (const a of picked) {
            for (const b of picked) {
                // GPOS first; opentype.js skips the legacy 'kern' table
                // when a GPOS table exists, even one without pair kerning.
                const value = font.getKerningValue(a.glyph, b.glyph) ||
                    (font.kerningPairs && font.kerningPairs[a.glyph.index + ',' + b.glyph.index]) || 0;
                if (value) {
                    model.kerning.push({ left: a.cp, right: b.cp, value });
                }
            }
        }
    }
    return model;
}

/** SVG path data from opentype.js path commands, in font units (y up). */
function commandsToPathData(commands) {
    return commands.map((c) => {
        switch (c.type) {
            case 'M': case 'L': return c.type + c.x + ' ' + c.y;
            case 'Q': return 'Q' + c.x1 + ' ' + c.y1 + ' ' + c.x + ' ' + c.y;
            case 'C': return 'C' + c.x1 + ' ' + c.y1 + ' ' + c.x2 + ' ' + c.y2 + ' ' + c.x + ' ' + c.y;
            case 'Z': return 'Z';
        }
        throw new Error('unsupported glyph command ' + c.type);
    }).join('');
}

function emScaleFor(unitsPerEm) {
    // Keeps coordinates in range for 16 bit fixed point.
    return unitsPerEm > 72 ? 72 / unitsPerEm : 1;
}

/** Packs a font model as a v2 .ffont. Returns null on error. */
function packFont(model, merge) {
    const emScale = emScaleFor(model.unitsPerEm);
    let errorCount = 0;

    // One glyph per code point, sorted.
    const byCodePoint = new Map();
    for (const g of model.glyphs) {
        byCodePoint.set(g.codePoint, g);
    }
    const glyphs = [...byCodePoint.values()].sort((a, b) => a.codePoint - b.codePoint);
    if (!glyphs.length) {
        console.error('error: no glyphs selected');
        return null;
    }

    let offset = 0;
    let merged = 0;
    const tableIndex = new Map();
    glyphs.forEach(function (g, index) {
        const label = 'U+' + padNumber(g.codePoint, 16, 4) + ' ' + String.fromCharCode(g.codePoint).padStart(3) + ' (' + g.name + ')';
        try {
            let d = g.d;
            if (merge && d) {
                const m = merge(d);
                if (m !== d) {
                    ++merged;
                    if (verbose) console.log('%s overlapping contours merged', label);
                }
                d = m;
            }
            g.pathData = packPath(d, emScale);
        } catch (e) {
            console.error('%s error packing path data: %s', label, e.message);
            g.pathData = Buffer.alloc(0);
            ++errorCount;
        }
        if (g.pathData.length > 0xFFFF) {
            console.error('%s path data over 64 KB, dropped', label);
            g.pathData = Buffer.alloc(0);
            ++errorCount;
        }
        g.pathDataOffset = offset;
        offset += g.pathData.length;
        tableIndex.set(g.codePoint, index);
        console.log('%s  %d bytes', label, g.pathData.length);
    });

    // Contiguous code point ranges.
    const ranges = [];
    for (const g of glyphs) {
        const last = ranges[ranges.length - 1];
        if (last && last.end === g.codePoint) {
            last.end++;
        } else {
            ranges.push({ begin: g.codePoint, end: g.codePoint + 1 });
        }
    }

    // Kerning pairs between selected glyphs, by glyph table index.
    const kernMap = new Map();
    for (const k of model.kerning || []) {
        const left = tableIndex.get(k.left), right = tableIndex.get(k.right);
        if (left === undefined || right === undefined) {
            continue;
        }
        const value = toFixed16(k.value * emScale, 'kerning ' + k.left + ',' + k.right, emScale);
        if (value) {
            kernMap.set(left * 0x10000 + right, { left, right, value });
        }
    }
    const kerns = [...kernMap.values()].sort((a, b) => a.left - b.left || a.right - b.right);

    const header = Buffer.alloc(FFONT_HEADER_SIZE);
    header.writeUInt16LE(FFONT_MAGIC, 0);
    header.writeUInt16LE(FFONT_VERSION, 2);
    header.writeInt16LE(toFixed16(model.unitsPerEm * emScale, 'units-per-em'), 4);
    header.writeInt16LE(toFixed16(model.ascent * emScale, 'ascent'), 6);
    header.writeInt16LE(toFixed16(model.descent * emScale, 'descent'), 8);
    header.writeInt16LE(toFixed16(model.capHeight * emScale, 'cap-height'), 10);
    header.writeUInt16LE(ranges.length, 12);
    header.writeUInt16LE(glyphs.length, 14);
    header.writeUInt16LE(kerns.length, 16);

    const index = Buffer.alloc(4 * ranges.length);
    ranges.forEach(function (r, i) {
        index.writeUInt16LE(r.begin, 4 * i);
        index.writeUInt16LE(r.end, 4 * i + 2);
    });

    const table = Buffer.alloc(FGLYPH_SIZE * glyphs.length);
    glyphs.forEach(function (g, i) {
        table.writeUInt32LE(g.pathDataOffset, FGLYPH_SIZE * i);
        table.writeUInt16LE(g.pathData.length, FGLYPH_SIZE * i + 4);
        table.writeInt16LE(toFixed16(g.advance * emScale, 'advance of U+' + padNumber(g.codePoint, 16, 4)), FGLYPH_SIZE * i + 6);
    });

    const kern = Buffer.alloc(FKERN_SIZE * kerns.length);
    kerns.forEach(function (k, i) {
        kern.writeUInt16LE(k.left, FKERN_SIZE * i);
        kern.writeUInt16LE(k.right, FKERN_SIZE * i + 2);
        kern.writeInt16LE(k.value, FKERN_SIZE * i + 4);
    });

    const paths = Buffer.concat(glyphs.map((g) => g.pathData));
    const packed = Buffer.concat([header, index, table, kern, paths]);

    console.log('\nunicode range index:');
    ranges.forEach((r) => console.log('\tU+%s-%s', padNumber(r.begin, 16, 4), padNumber(r.end - 1, 16, 4)));
    if (merge) {
        console.log('merged      : %d glyphs with overlapping contours', merged);
    }
    console.log('font header : %d bytes', header.length);
    console.log('     index  : %d bytes', index.length);
    console.log('     table  : %d bytes', table.length);
    console.log('     kerning: %d bytes (%d pairs)', kern.length, kerns.length);
    console.log('     paths  : %d bytes', paths.length);
    console.log('total size  : %d bytes', packed.length);
    console.log('max glyph   : %d bytes', Math.max(...glyphs.map((g) => g.pathData.length)));
    if (errorCount > 0) {
        console.error('WARNING - %d errors encountered.  See above.', errorCount);
    }
    return packed;
}

/** Rewrites a v1 .ffont (fctx 1.x, compiler 1.x) in the v2 layout, glyphs unchanged. */
function upgradeFont(v1) {
    if (v1.length >= 4 && v1.readUInt16LE(0) === FFONT_MAGIC) {
        throw new Error('this font is already v' + v1.readUInt16LE(2));
    }
    if (v1.length < 12) {
        throw new Error('not a v1 font: too short');
    }
    const indexLength = v1.readUInt16LE(8);
    const tableLength = v1.readUInt16LE(10);
    const indexStart = 12;
    const tableStart = indexStart + 4 * indexLength;
    const pathStart = tableStart + 6 * tableLength;
    if (pathStart > v1.length) {
        throw new Error('not a v1 font: tables run past the end');
    }
    const header = Buffer.alloc(FFONT_HEADER_SIZE);
    header.writeUInt16LE(FFONT_MAGIC, 0);
    header.writeUInt16LE(FFONT_VERSION, 2);
    v1.copy(header, 4, 0, 12); // metrics, index and table lengths
    header.writeUInt16LE(0, 16); // no kerning
    const table = Buffer.alloc(FGLYPH_SIZE * tableLength);
    for (let i = 0; i < tableLength; i++) {
        const o = tableStart + 6 * i;
        table.writeUInt32LE(v1.readUInt16LE(o), FGLYPH_SIZE * i);
        table.writeUInt16LE(v1.readUInt16LE(o + 2), FGLYPH_SIZE * i + 4);
        table.writeInt16LE(v1.readInt16LE(o + 4), FGLYPH_SIZE * i + 6);
    }
    return Buffer.concat([header, v1.subarray(indexStart, tableStart), table, v1.subarray(pathStart)]);
}

const PATH_PARAMS = { M: 2, L: 2, H: 1, V: 1, C: 6, S: 4, Q: 4, T: 2, Z: 0 };

/** Compiled path data back to an SVG path string, in font units. */
function decodePath(buf) {
    let d = '';
    for (let o = 0; o + 2 <= buf.length;) {
        const code = String.fromCharCode(buf.readUInt16LE(o));
        if (!(code in PATH_PARAMS)) {
            throw new Error('bad path command ' + JSON.stringify(code));
        }
        o += 2;
        const p = [];
        for (let k = 0; k < PATH_PARAMS[code]; k++, o += 2) {
            p.push(buf.readInt16LE(o) / FIXED_POINT_SCALE);
        }
        d += code + p.join(' ');
    }
    return d;
}

/** A v2 .ffont back to a font model, for packFont. */
function readFfont(buf) {
    const f16 = (o) => buf.readInt16LE(o) / FIXED_POINT_SCALE;
    const rangeCount = buf.readUInt16LE(12), glyphCount = buf.readUInt16LE(14), kernCount = buf.readUInt16LE(16);
    const tableStart = FFONT_HEADER_SIZE + 4 * rangeCount;
    const kernStart = tableStart + FGLYPH_SIZE * glyphCount;
    const pathStart = kernStart + FKERN_SIZE * kernCount;
    const codePoints = [];
    for (let r = 0; r < rangeCount; r++) {
        for (let c = buf.readUInt16LE(FFONT_HEADER_SIZE + 4 * r); c < buf.readUInt16LE(FFONT_HEADER_SIZE + 4 * r + 2); c++) {
            codePoints.push(c);
        }
    }
    const glyphs = codePoints.map(function (codePoint, i) {
        const o = tableStart + FGLYPH_SIZE * i;
        const start = pathStart + buf.readUInt32LE(o);
        return {
            codePoint,
            name: String.fromCharCode(codePoint),
            advance: f16(o + 6),
            d: decodePath(buf.subarray(start, start + buf.readUInt16LE(o + 4))),
        };
    });
    const kerning = [];
    for (let i = 0; i < kernCount; i++) {
        const o = kernStart + FKERN_SIZE * i;
        kerning.push({ left: codePoints[buf.readUInt16LE(o)], right: codePoints[buf.readUInt16LE(o + 2)], value: f16(o + 4) });
    }
    return { unitsPerEm: f16(4), ascent: f16(6), descent: f16(8), capHeight: f16(10), glyphs, kerning };
}

function padNumber(num, radix, width) {
    return num.toString(radix).toUpperCase().padStart(width, '0');
}

const multiCharUnicodeAttrs = { 'fi': 0xFB01, 'fl': 0xFB02 };

/**
 * The code point for a glyph: a known ligature from the lookup table, or the
 * single character of the 'unicode' attribute. Otherwise undefined.
 */
function entryPointForGlyph(glyph) {
    const unicode = glyph.$.unicode;
    if (unicode) {
        if (Object.prototype.hasOwnProperty.call(multiCharUnicodeAttrs, unicode)) {
            return multiCharUnicodeAttrs[unicode];
        } else if (unicode.length === 1) {
            return unicode.charCodeAt(0);
        }
    }
}

if (require.main === module) {
    main();
}

module.exports = {
    packPath, packFont, arcToBeziers, readSvgFont, readOpenType, upgradeFont, readFfont, decodePath, makeSelector,
    normalizePath, transformCommands, packCommands, parseTransform, collectPaths, loadMerger,
    FFONT_MAGIC, FFONT_VERSION,
};
