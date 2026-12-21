#!/usr/bin/env node
// Keeps the docs site in step with the code (run by npm test):
// - every function declared in pebble-fctx/include/*.h has a heading in docs/api/;
// - every recipe in docs/recipes.md is the code in test/recipes.c;
// - every relative link and image in docs/ points at a file that exists.
'use strict';
const fs = require('fs');
const path = require('path');

const root = path.join(__dirname, '..');
const docs = path.join(root, 'docs');
const errors = [];
const read = (p) => fs.readFileSync(path.join(root, p), 'utf8');

function markdownFiles(dir) {
    return fs.readdirSync(dir, { withFileTypes: true }).flatMap((e) => {
        const p = path.join(dir, e.name);
        if (e.isDirectory()) return /^[_.]/.test(e.name) ? [] : markdownFiles(p);
        return e.name.endsWith('.md') ? [p] : [];
    });
}

// Functions: declarations start at column 0, outside #define and typedef.
const headings = markdownFiles(path.join(docs, 'api'))
    .flatMap((f) => fs.readFileSync(f, 'utf8').split('\n'))
    .filter((l) => l.startsWith('#'))
    .join('\n');
for (const h of fs.readdirSync(path.join(root, 'pebble-fctx/include'))) {
    for (const line of read(`pebble-fctx/include/${h}`).split('\n')) {
        if (!/^[A-Za-z]/.test(line) || /^(typedef|#)/.test(line)) continue;
        const m = line.match(/\b([a-z][a-z0-9_]*)\s*\(/);
        if (m && !new RegExp(`\\b${m[1]}\\b`).test(headings)) {
            errors.push(`include/${h}: ${m[1]} has no heading in docs/api/`);
        }
    }
}

// Recipes: the code block after <!-- recipe: name --> equals the block in
// test/recipes.c.
const sources = Object.fromEntries(
    [...read('test/recipes.c').matchAll(/\/\/ recipe: (\S+)\n([\s\S]*?)\n\/\/ end recipe/g)].map((m) => [m[1], m[2]]));
const shown = Object.fromEntries(
    [...read('docs/recipes.md').matchAll(/<!-- recipe: (\S+) -->\n```c\n([\s\S]*?)\n```/g)].map((m) => [m[1], m[2]]));
for (const name of new Set([...Object.keys(sources), ...Object.keys(shown)])) {
    if (sources[name] !== shown[name]) {
        errors.push(`recipe ${name}: docs/recipes.md differs from test/recipes.c (copy it over)`);
    }
}

// Links and images: [text](target), src="target".
for (const file of markdownFiles(docs)) {
    const text = fs.readFileSync(file, 'utf8').replace(/```[\s\S]*?```/g, '');
    const targets = [...text.matchAll(/\]\(([^)\s]+)\)|src="([^"]+)"/g)].map((m) => m[1] || m[2]);
    for (const t of targets) {
        if (/^[a-z]+:/.test(t) || t.startsWith('#')) continue;
        const target = path.join(path.dirname(file), t.split('#')[0]);
        if (!fs.existsSync(target)) {
            errors.push(`${path.relative(root, file)}: broken link ${t}`);
        }
    }
}

if (errors.length) {
    console.error(errors.join('\n'));
    process.exit(1);
}
console.log('ok: docs match the code');
