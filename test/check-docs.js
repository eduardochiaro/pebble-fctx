#!/usr/bin/env node
// Keeps the docs site in step with the code (run by npm test):
// - every function declared in <library>/include/*.h has a heading in its API
//   pages, docs/<library>/api*;
// - every recipe in the docs is the code in the library's test file;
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

const libraries = [
    { name: 'pebble-fctx', recipes: 'test/recipes.c' },
    { name: 'pebble-frame-cache', recipes: 'test/frame_cache.c' },
];
for (const { name, recipes } of libraries) {
    const pages = markdownFiles(path.join(docs, name));

    // Functions: declarations start at column 0, outside #define and typedef.
    const headings = pages
        .filter((f) => path.relative(path.join(docs, name), f).startsWith('api'))
        .flatMap((f) => fs.readFileSync(f, 'utf8').split('\n'))
        .filter((l) => l.startsWith('#'))
        .join('\n');
    for (const h of fs.readdirSync(path.join(root, name, 'include')).filter((f) => f.endsWith('.h'))) {
        for (const line of read(`${name}/include/${h}`).split('\n')) {
            if (!/^[A-Za-z]/.test(line) || /^(typedef|#)/.test(line)) continue;
            const m = line.match(/\b([a-z][a-z0-9_]*)\s*\(/);
            if (m && !new RegExp(`\\b${m[1]}\\b`).test(headings)) {
                errors.push(`${name}/include/${h}: ${m[1]} has no heading in docs/${name}/api`);
            }
        }
    }

    // Recipes: the code block after <!-- recipe: name --> equals the block in
    // the test file.
    const sources = Object.fromEntries(
        [...read(recipes).matchAll(/\/\/ recipe: (\S+)\n([\s\S]*?)\n\/\/ end recipe/g)].map((m) => [m[1], m[2]]));
    const shown = Object.fromEntries(pages.flatMap((f) =>
        [...fs.readFileSync(f, 'utf8').matchAll(/<!-- recipe: (\S+) -->\n```c\n([\s\S]*?)\n```/g)].map((m) => [m[1], m[2]])));
    for (const recipe of new Set([...Object.keys(sources), ...Object.keys(shown)])) {
        if (sources[recipe] !== shown[recipe]) {
            errors.push(`recipe ${recipe}: docs/${name} differs from ${recipes} (copy it over)`);
        }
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
