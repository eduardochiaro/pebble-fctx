'use strict';
// Self-check: node test.js
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const xml2js = require('xml2js');
const opentype = require('opentype.js');
const fc = require('./fctx-compiler');
const { packPath, packFont, readSvgFont } = fc;
const all = () => true;

const PARAMS = { M: 2, L: 2, H: 1, V: 1, C: 6, S: 4, Q: 4, T: 2, Z: 0 };

function decode(buf) {
    const cmds = [];
    for (let o = 0; o < buf.length;) {
        const code = String.fromCharCode(buf.readUInt16LE(o));
        o += 2;
        const p = [];
        for (let k = 0; k < PARAMS[code]; k++, o += 2) p.push(buf.readInt16LE(o) / 16);
        cmds.push({ code, p });
    }
    return cmds;
}

function bezierPoint(p0, c, t) {
    const u = 1 - t;
    return [0, 1].map((i) => u * u * u * p0[i] + 3 * u * u * t * c[i] + 3 * u * t * t * c[2 + i] + t * t * t * c[4 + i]);
}

// Every point along every bezier stays on the circle of radius r around (cx, cy).
function assertOnCircle(d, cx, cy, r) {
    const cmds = decode(packPath(d));
    let cur = cmds[0].p;
    let curves = 0;
    for (const c of cmds.slice(1)) {
        assert.strictEqual(c.code, 'C', d);
        for (let t = 0; t <= 1; t += 0.125) {
            const [x, y] = bezierPoint(cur, c.p, t);
            assert.ok(Math.abs(Math.hypot(x - cx, y - cy) - r) < 0.05 * r, `${d}: (${x},${y}) off circle`);
        }
        cur = c.p.slice(4);
        curves++;
    }
    return curves;
}

// Absolute semicircles: each 180 degree arc needs two beziers.
assert.strictEqual(assertOnCircle('M0 -40 A40 40 0 0 1 0 40 A40 40 0 0 1 0 -40', 0, 0, 40), 4);
// Relative arc, large arc flag, counter-clockwise: 270 degrees around (90, 10).
assert.strictEqual(assertOnCircle('M90 50 a40 40 0 1 0 -40 -40', 90, 10, 40), 3);
// Radius too small is scaled up to reach: center at midpoint.
assertOnCircle('M0 0 A1 1 0 0 1 20 0', 10, 0, 10);
// Degenerate arcs.
assert.deepStrictEqual(decode(packPath('M5 5 A3 3 0 0 1 5 5')).map((c) => c.code), ['M']);
assert.deepStrictEqual(decode(packPath('M5 5 a0 3 0 0 1 5 5')), [{ code: 'M', p: [5, 5] }, { code: 'L', p: [10, 10] }]);
// Relative commands become absolute.
assert.deepStrictEqual(decode(packPath('M10 10 l5 5 h3 v-2 z m1 1 l2 2')), [
    { code: 'M', p: [10, 10] }, { code: 'L', p: [15, 15] }, { code: 'H', p: [18] }, { code: 'V', p: [13] },
    { code: 'Z', p: [] }, { code: 'M', p: [11, 11] }, { code: 'L', p: [13, 13] }]);
assert.throws(() => packPath('M3000 0'), RangeError);

// Silence the compiler's progress output while packing.
function quiet(fn) {
    const log = console.log, warn = console.warn;
    console.log = console.warn = () => {};
    try { return fn(); } finally { console.log = log; console.warn = warn; }
}

// v2 font layout, read back.
function readFont(buf) {
    const h = {
        magic: buf.readUInt16LE(0), version: buf.readUInt16LE(2),
        metrics: [4, 6, 8, 10].map((o) => buf.readInt16LE(o)),
        indexLength: buf.readUInt16LE(12), tableLength: buf.readUInt16LE(14), kernLength: buf.readUInt16LE(16),
    };
    let o = 18;
    h.ranges = [];
    for (let i = 0; i < h.indexLength; i++, o += 4) h.ranges.push([buf.readUInt16LE(o), buf.readUInt16LE(o + 2)]);
    h.glyphs = [];
    for (let i = 0; i < h.tableLength; i++, o += 8) h.glyphs.push({ offset: buf.readUInt32LE(o), length: buf.readUInt16LE(o + 4), advance: buf.readInt16LE(o + 6) });
    h.kerns = [];
    for (let i = 0; i < h.kernLength; i++, o += 6) h.kerns.push([buf.readUInt16LE(o), buf.readUInt16LE(o + 2), buf.readInt16LE(o + 4)]);
    h.paths = buf.subarray(o);
    h.glyphPath = (i) => decode(h.paths.subarray(h.glyphs[i].offset, h.glyphs[i].offset + h.glyphs[i].length));
    return h;
}

async function main() {
    // SVG font: header, index ranges, glyph table, kerning, scaled to 72 units per em.
    const font = {
        $: { id: 'f', 'horiz-adv-x': '500' },
        'font-face': [{ $: { 'units-per-em': '1000', ascent: '800', descent: '-200', 'cap-height': '700' } }],
        glyph: [
            { $: { unicode: 'A', 'glyph-name': 'A', d: 'M0 0L500 0L250 700Z', 'horiz-adv-x': '612.5' } },
            { $: { unicode: 'B', 'glyph-name': 'B', d: 'M0 0H100V100Z' } },
            { $: { unicode: 'D', d: '' } },
        ],
        hkern: [{ $: { u1: 'A', u2: 'B,D', k: '50' } }, { $: { g1: 'B', u2: 'A', k: '-25' } }, { $: { u1: 'A', u2: 'Z', k: '10' } }],
    };
    const s = 72 / 1000 * 16;
    const fx = (v) => Math.floor(v * s + 0.5);
    let f = readFont(quiet(() => packFont(readSvgFont(font, all, true), null)));
    assert.deepStrictEqual([f.magic, f.version], [fc.FFONT_MAGIC, 2]);
    assert.deepStrictEqual(f.metrics, [1000, 800, -200, 700].map(fx));
    assert.deepStrictEqual(f.ranges, [[0x41, 0x43], [0x44, 0x45]]);
    assert.deepStrictEqual(f.glyphs.map((g) => g.advance), [fx(612.5), fx(500), fx(500)]); // fractional kept, font default
    assert.deepStrictEqual(f.glyphPath(0).map((c) => c.code), ['M', 'L', 'L', 'Z']);
    assert.strictEqual(f.glyphs[2].length, 0);
    // Pairs by glyph index, sorted; k is subtracted; pairs with unselected glyphs dropped.
    assert.deepStrictEqual(f.kerns, [[0, 1, fx(-50)], [0, 2, fx(-50)], [1, 0, fx(25)]]);
    f = readFont(quiet(() => packFont(readSvgFont(font, all, false), null)));
    assert.strictEqual(f.kernLength, 0);

    // Glyph selection: --chars and -r together.
    const sel = fc.makeSelector(['[0-9]'], ['AB', ':']);
    assert.deepStrictEqual([...'0A:Bx9a'].map(sel), [true, true, true, true, false, true, false]);
    f = readFont(quiet(() => packFont(readSvgFont(font, fc.makeSelector(undefined, ['BD']), true), null)));
    assert.deepStrictEqual(f.ranges, [[0x42, 0x43], [0x44, 0x45]]);
    assert.deepStrictEqual(f.kerns, []);

    // v1 -> v2 upgrade: a hand-made v1 font, then the real test font.
    const v1 = Buffer.alloc(12 + 4 + 2 * 6 + 6);
    [1152, 900, -300, 700].forEach((v, i) => v1.writeInt16LE(v, 2 * i));
    v1.writeUInt16LE(1, 8); v1.writeUInt16LE(2, 10);
    v1.writeUInt16LE(0x41, 12); v1.writeUInt16LE(0x43, 14);
    [[0, 4, 100], [4, 2, -7]].forEach(([o, l, a], i) => { v1.writeUInt16LE(o, 16 + 6 * i); v1.writeUInt16LE(l, 18 + 6 * i); v1.writeInt16LE(a, 20 + 6 * i); });
    Buffer.from([1, 2, 3, 4, 5, 6]).copy(v1, 28);
    f = readFont(fc.upgradeFont(v1));
    assert.deepStrictEqual([f.magic, f.version, f.kernLength], [fc.FFONT_MAGIC, 2, 0]);
    assert.deepStrictEqual(f.metrics, [1152, 900, -300, 700]);
    assert.deepStrictEqual(f.ranges, [[0x41, 0x43]]);
    assert.deepStrictEqual(f.glyphs, [{ offset: 0, length: 4, advance: 100 }, { offset: 4, length: 2, advance: -7 }]);
    assert.deepStrictEqual([...f.paths], [1, 2, 3, 4, 5, 6]);
    assert.throws(() => fc.upgradeFont(fc.upgradeFont(v1)), /already v2/);
    // A v2 font decodes to a model that packs back to the same bytes.
    const quietPack = (m, mg) => quiet(() => packFont(m, mg));
    for (const p of ['../fctx-test/resources/nunito.ffont', '../test/fixtures/kern.ffont']) {
        const b = fs.readFileSync(path.join(__dirname, p));
        assert.ok(quietPack(fc.readFfont(b), null).equals(b), p + ' roundtrip');
    }
    // Merging an upgraded v1 font removes its overlaps; merging again changes
    // nothing. The hand-made font above has no real outlines, so use squares.
    const sq = 'M0 0L10 0L10 10L0 10ZM5 5L15 5L15 15L5 15Z';
    const sqModel = { unitsPerEm: 72, ascent: 60, descent: -12, capHeight: 50, kerning: [{ left: 0x41, right: 0x41, value: -2 }],
        glyphs: [{ codePoint: 0x41, name: 'A', advance: 20, d: sq }] };
    const unmerged = quietPack(sqModel, null);
    const merger = await fc.loadMerger();
    const merged = quietPack(fc.readFfont(unmerged), merger);
    const back = fc.readFfont(merged);
    assert.strictEqual((back.glyphs[0].d.match(/M/g) || []).length, 1);
    assert.deepStrictEqual(back.kerning, sqModel.kerning);
    assert.deepStrictEqual([back.unitsPerEm, back.ascent, back.descent, back.capHeight, back.glyphs[0].advance], [72, 60, -12, 50, 20]);
    assert.ok(quietPack(fc.readFfont(merged), merger).equals(merged), "merge is idempotent");
    assert.strictEqual(fc.decodePath(packPath('M1 2H5V6Q7 8 9 10T11 12Z')), 'M1 2H5V6Q7 8 9 10T11 12Z');

    const nunito = fs.readFileSync(path.join(__dirname, '../fctx-test/resources/nunito.ffont'));
    if (nunito.readUInt16LE(0) !== fc.FFONT_MAGIC) {
        f = readFont(fc.upgradeFont(nunito));
        assert.ok(f.tableLength > 50);
        assert.strictEqual(f.paths.length, f.glyphs.reduce((n, g) => n + g.length, 0));
    }

    // Overlapping contours are merged; holes and clean shapes are left alone.
    const merge = await fc.loadMerger();
    const squares = 'M0 0L10 0L10 10L0 10Z M5 5L15 5L15 15L5 15Z';
    assert.notStrictEqual(merge(squares), squares);
    assert.deepStrictEqual(decode(packPath(merge(squares))).filter((c) => c.code === 'M').length, 1); // one outline
    const ring = 'M0 0L10 0L10 10L0 10Z M2 2L2 8L8 8L8 2Z';
    assert.strictEqual(merge(ring), ring);
    assert.strictEqual(merge('M0 0C0 10 10 10 10 0Z'), 'M0 0C0 10 10 10 10 0Z');
    assert.strictEqual(merge(''), '');

    // Normalized commands: H/V to L, S/T reflections, arcs to cubics.
    const n = fc.normalizePath('M0 0 h10 v10 C10 20 20 20 20 10 S30 0 30 10 T40 10 A5 5 0 0 1 50 10 S60 0 60 10 z');
    assert.deepStrictEqual(n.map((c) => c.code), ['M', 'L', 'L', 'C', 'C', 'Q', 'C', 'C', 'C', 'Z']);
    assert.deepStrictEqual([n[4].x1, n[4].y1], [20, 0]); // S after C reflects (20,20) about (20,10)
    assert.deepStrictEqual([n[5].x1, n[5].y1], [30, 10]); // T after S: no quadratic to reflect
    assert.deepStrictEqual([n[8].x1, n[8].y1], [50, 10]); // S after A: no reflection

    // Transforms.
    const apply = (m, x, y) => [m[0] * x + m[2] * y + m[4], m[1] * x + m[3] * y + m[5]].map((v) => Math.round(v * 1e9) / 1e9);
    assert.deepStrictEqual(apply(fc.parseTransform('translate(10 20) scale(2)'), 1, 1), [12, 22]);
    assert.deepStrictEqual(apply(fc.parseTransform('rotate(90, 10, 10)'), 20, 10), [10, 20]);
    assert.deepStrictEqual(apply(fc.parseTransform('matrix(1,0,0,-1,0,100)'), 3, 4), [3, 96]);
    const moved = fc.transformCommands(fc.normalizePath('M0 0L10 0Z'), fc.parseTransform('translate(5,5)'));
    assert.deepStrictEqual(decode(fc.packCommands(moved, 1)), [{ code: 'M', p: [5, 5] }, { code: 'L', p: [15, 5] }, { code: 'Z', p: [] }]);

    // Paths with an id anywhere in the document, with their transforms.
    const svg = await xml2js.parseStringPromise(`<svg xmlns="http://www.w3.org/2000/svg">
      <defs><path id="a" d="M0 0L1 1"/><clipPath id="c"><path id="clip" d="M0 0L1 0"/></clipPath></defs>
      <g transform="translate(10 0)" fill-rule="evenodd"><g transform="scale(2)"><path id="b" d="M1 1L2 2"/></g></g>
      <path d="M0 0L5 5"/><path id="e" style="fill-rule:evenodd" transform="translate(0 0)" d="M0 0L1 1"/>
    </svg>`, { explicitArray: true });
    const paths = fc.collectPaths(svg);
    assert.deepStrictEqual(paths.map((p) => [p.id, p.matrix, p.evenOdd]), [
        ['a', null, false], ['b', [2, 0, 0, 2, 10, 0], true], ['e', null, true]]);

    // TTF/OTF: a font written by opentype.js, parsed back.
    const glyph = (name, unicode, d) => {
        const p = new opentype.Path();
        d.forEach(([x, y], i) => (i ? p.lineTo(x, y) : p.moveTo(x, y)));
        p.close();
        return new opentype.Glyph({ name, unicode, advanceWidth: 600, path: p });
    };
    const otf = new opentype.Font({
        familyName: 'Test', styleName: 'Regular', unitsPerEm: 1000, ascender: 800, descender: -200,
        glyphs: [
            new opentype.Glyph({ name: '.notdef', advanceWidth: 500, path: new opentype.Path() }),
            glyph('A', 0x41, [[0, 0], [500, 0], [250, 700]]),
            glyph('B', 0x42, [[0, 0], [100, 0], [100, 100], [0, 100]]),
            glyph('C', 0x43, [[0, 0], [100, 0], [100, 100]]),
        ],
    });
    const parsed = opentype.parse(otf.toArrayBuffer());
    parsed.getKerningValue = (a, b) => (a.name === 'A' && b.name === 'B' ? -40 : 0);
    // A legacy 'kern' table pair, which opentype.js skips when there is GPOS.
    parsed.kerningPairs = { '2,1': -30 };
    const model = fc.readOpenType(parsed, fc.makeSelector(undefined, ['AB']), true);
    assert.deepStrictEqual(model.glyphs.map((g) => g.codePoint), [0x41, 0x42]);
    assert.deepStrictEqual(model.kerning, [{ left: 0x41, right: 0x42, value: -40 }, { left: 0x42, right: 0x41, value: -30 }]);
    f = readFont(quiet(() => packFont(model, merge)));
    assert.deepStrictEqual(f.ranges, [[0x41, 0x43]]);
    assert.deepStrictEqual(f.kerns, [[0, 1, fx(-40)], [1, 0, fx(-30)]]);
    assert.strictEqual(model.glyphs[1].d, 'M0 0L100 0L100 100L0 100Z'); // font units, y up
    const u = fx(100) / 16;
    assert.deepStrictEqual(f.glyphPath(1), [
        { code: 'M', p: [0, 0] }, { code: 'L', p: [u, 0] }, { code: 'L', p: [u, u] }, { code: 'L', p: [0, u] }, { code: 'Z', p: [] }]);

    console.log('ok');
}

main().catch((e) => {
    console.error(e);
    process.exit(1);
});
