// What changed between two sprite atlases (sprites.dat / eq_<L>.dat), per group, and an optional before | after sheet.
//   node tools/atlasdiff.js <old.dat> <new.dat> [--sheet out.png] [--max 12] [--scale 2] [--only prefix,prefix]
// Pixels are compared in RGBA with each group's main palette; variant palettes (cosmetics) are compared per group.
// The sheet: one row per changed sprite, old on the left, new on the right (up to --max per group); out.txt names the rows.
'use strict';
const fs = require('fs'), path = require('path');
const A = require('./atlaslib.js');
const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); if (i < 0) return d; const v = args[i + 1]; args.splice(i, 2); return v; };
const SHEET = opt('--sheet', null), MAX = +opt('--max', 12), SC = +opt('--scale', 2), ONLY = opt('--only', null);
const [fa, fb] = args;
if (!fa || !fb) { console.log('usage: node tools/atlasdiff.js <old.dat> <new.dat> [--sheet out.png] [--max 12] [--scale 2] [--only prefixes]'); process.exit(1); }
const a = A.read(fs.readFileSync(fa)), b = A.read(fs.readFileSync(fb));
const want = n => !ONLY || ONLY.split(',').some(p => n.startsWith(p));
const mapA = new Map(a.sprites.map(s => [s.name, s])), mapB = new Map(b.sprites.map(s => [s.name, s]));
const grp = n => n.split('_').slice(0, 2).join('_');
const stats = new Map(), changed = [];
const st = g => { if (!stats.has(g)) stats.set(g, { same: 0, changed: 0, added: 0, removed: 0, vars: '' }); return stats.get(g); };
for (const s of b.sprites) {
  if (!want(s.name)) continue;
  const o = mapA.get(s.name), g = st(grp(s.name));
  if (!o) { g.added++; changed.push([null, s]); continue; }
  const same = o.w === s.w && o.h === s.h && o.ax === s.ax && o.ay === s.ay && Buffer.compare(Buffer.from(A.rgba(a, o)), Buffer.from(A.rgba(b, s))) === 0;
  if (same) g.same++; else { g.changed++; changed.push([o, s]); }
}
for (const s of a.sprites) if (want(s.name) && !mapB.has(s.name)) { st(grp(s.name)).removed++; changed.push([s, null]); }
// variant palettes: same count and colours?
const varOf = (atl, gname) => { const g = atl.groups.find(x => x.name === gname); return g && g.vars ? g.vars.raw.subarray(2) : null; };   // variant palettes without the group index (order may differ)
for (const [gname, g] of stats) { const va = varOf(a, gname), vb = varOf(b, gname); if (!va && !vb) continue; if (!va || !vb) g.vars = 'variants added/removed'; else if (Buffer.compare(va, vb)) g.vars = 'variant palettes differ'; }
let tot = { same: 0, changed: 0, added: 0, removed: 0 };
const rows = [...stats].filter(([, g]) => g.changed || g.added || g.removed || g.vars);
for (const [, g] of stats) for (const k in tot) tot[k] += g[k];
console.log(`${fa} -> ${fb}`);
console.log(`sprites: ${tot.same} same, ${tot.changed} changed, ${tot.added} added, ${tot.removed} removed`);
for (const [n, g] of rows) console.log(`  ${n.padEnd(22)} changed ${String(g.changed).padStart(5)}  added ${String(g.added).padStart(5)}  removed ${String(g.removed).padStart(5)}  same ${String(g.same).padStart(5)}  ${g.vars}`);
if (!rows.length) console.log('  identical');

if (SHEET && changed.length) {
  // grid of cells, each = old | new (white bar between), cells in reading order; out.txt lists them row by row
  const per = new Map(), pick = [];
  for (const c of changed) { const n = grp((c[1] || c[0]).name), k = per.get(n) || 0; if (k < MAX) { pick.push(c); per.set(n, k + 1); } }
  const PAD = 6, half = Math.max(...pick.map(([o, s]) => Math.max(o ? o.w : 0, s ? s.w : 0))) * SC + PAD * 2, cellW = half * 2 + 2;
  const cellH = Math.max(...pick.map(([o, s]) => Math.max(o ? o.h : 0, s ? s.h : 0))) * SC + PAD * 2;
  const COLS = Math.max(1, Math.min(pick.length, +(opt('--cols', 0)) || Math.floor(1600 / cellW) || 1)), ROWS = Math.ceil(pick.length / COLS);
  const W = COLS * cellW + (COLS - 1) * 4, H = ROWS * cellH, img = new Uint8Array(W * H * 4);
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const cx = Math.floor(x / (cellW + 4)), lx = x - cx * (cellW + 4), cy = Math.floor(y / cellH);
    const c = lx >= cellW ? [20, 20, 20] : lx === half || lx === half + 1 ? [255, 255, 255] : ((cx + cy) & 1) ? [58, 70, 64] : [72, 86, 78]; img.set([...c, 255], (y * W + x) * 4); }
  const blit = (atl, s, ox, oy) => { if (!s) return; const px = A.rgba(atl, s);
    for (let y = 0; y < s.h * SC; y++) for (let x = 0; x < s.w * SC; x++) { const k = ((y / SC | 0) * s.w + (x / SC | 0)) * 4; if (px[k + 3]) img.set(px.subarray(k, k + 4), ((oy + y) * W + ox + x) * 4); } };
  const names = [];
  pick.forEach(([o, s], i) => { const ox = (i % COLS) * (cellW + 4), oy = Math.floor(i / COLS) * cellH;
    blit(a, o, ox + PAD, oy + PAD); blit(b, s, ox + half + 2 + PAD, oy + PAD);
    names.push(`row ${Math.floor(i / COLS) + 1} col ${i % COLS + 1}: ${(s || o).name}${!o ? ' (added)' : !s ? ' (removed)' : ''}`); });
  const R = require(path.join(__dirname, '..', '..', '..', '_npc_previews', 'tools', 'render.js'));
  fs.writeFileSync(SHEET, R.png(img, W, H));
  fs.writeFileSync(SHEET.replace(/\.png$/i, '') + '.txt', names.join('\n') + '\n');
  console.log(`sheet: ${pick.length} sprites, ${COLS} x ${ROWS} cells (old | new) -> ${SHEET}`);
}
