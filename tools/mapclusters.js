// research: groups a PSO map's prop objects (n.rel static entries that are not floor) into clusters that touch
// (a tree = trunk pieces + roots + leaves), renders each cluster 3/4-view at a fixed scale onto a contact sheet.
//   node tools/mapclusters.js map_forest01 [maxClusters]
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.resolve(__dirname, '..', '..', '..');
const R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js'));
const L = require(path.join(ROOT, '_modtools', 'lib.js'));
const mapObj = require('./mapobj.js');
const MAP = process.argv[2] || 'map_forest01';
const b = fs.readFileSync(path.join(ROOT, 'dvd', 'scene', MAP + 'n.rel'));
const tex = R.decodeXVM(fs.readFileSync(path.join(ROOT, 'dvd', 'scene', MAP + '.xvm')));
const root = L.relRoot(b), ns = b.readUInt32LE(root + 8), so = b.readUInt32LE(root + 16);
const objs = [];
for (let s = 0; s < ns; s++) {
  const o = so + s * 0x34, sx = b.readFloatLE(o + 4), sy = b.readFloatLE(o + 8), sz = b.readFloatLE(o + 12);
  const st = b.readUInt32LE(o + 32), cnt = b.readUInt32LE(o + 40);
  for (let k = 0; k < cnt; k++) {
    const e = st + k * 16, fl = b.readUInt32LE(e + 12);
    if (fl !== 0x200000) continue;                       // props only (floor pieces are 0x10002 / 0x10010)
    const base = R.mul(R.I(), [1, 0, 0, sx, 0, 1, 0, sy, 0, 0, 1, sz, 0, 0, 0, 1]);
    const tris = mapObj.tris(b, b.readUInt32LE(e), base);
    if (!tris.length) continue;
    let mn = [1e9, 1e9, 1e9], mx = [-1e9, -1e9, -1e9];
    for (const t of tris) for (const v of t.p) for (let q = 0; q < 3; q++) { mn[q] = Math.min(mn[q], v[q]); mx[q] = Math.max(mx[q], v[q]); }
    objs.push({ s, k, tris, mn, mx, tex: [...new Set(tris.map(t => t.tex))] });
  }
}
// union-find on overlapping xz boxes (1 unit slack); tiny decals (< 3 units) never join
const par = objs.map((_, i) => i), find = i => par[i] === i ? i : (par[i] = find(par[i]));
const big = o => Math.max(o.mx[0] - o.mn[0], o.mx[2] - o.mn[2]) >= 3;
for (let i = 0; i < objs.length; i++) for (let j = i + 1; j < objs.length; j++) {
  const a = objs[i], c = objs[j]; if (!big(a) || !big(c)) continue;
  if (a.mn[0] - 1 <= c.mx[0] && c.mn[0] - 1 <= a.mx[0] && a.mn[2] - 1 <= c.mx[2] && c.mn[2] - 1 <= a.mx[2]) par[find(i)] = find(j);
}
const groups = new Map();
objs.forEach((o, i) => { const r = find(i); if (!groups.has(r)) groups.set(r, []); groups.get(r).push(o); });
const cl = [...groups.values()].map(g => {
  const mn = [1e9, 1e9, 1e9], mx = [-1e9, -1e9, -1e9];
  for (const o of g) for (let q = 0; q < 3; q++) { mn[q] = Math.min(mn[q], o.mn[q]); mx[q] = Math.max(mx[q], o.mx[q]); }
  return { g, mn, mx, foot: Math.max(mx[0] - mn[0], mx[2] - mn[2]) };
}).filter(c => c.foot >= 8).sort((a, c) => c.foot - a.foot);
module.exports = { cl, tex };
if (require.main === module) {
  const W = 200, H = 200, COLS = 8, n = Math.min(cl.length, +(process.argv[3] || 64)), rows = Math.ceil(n / COLS);
  const sheet = new Uint8Array(COLS * W * rows * H * 4);
  for (let i = 0; i < n; i++) {
    const c = cl[i], cx = (c.mn[0] + c.mx[0]) / 2, cz = (c.mn[2] + c.mx[2]) / 2, y0 = c.mn[1];
    const p = 0.7, cc = Math.cos(p), s = Math.sin(p);
    const tris = c.g.flatMap(o => o.tris).map(t => ({ ...t, p: t.p.map(v => { const x = v[0] - cx, y = v[1] - y0, z = v[2] - cz; return [x, y * cc - z * s, y * s + z * cc]; }) }));
    const img = R.render(tris, tex, W, H, 0);
    console.log(i, 'objs', c.g.length, 'foot', c.foot.toFixed(0), 'h', (c.mx[1] - c.mn[1]).toFixed(0), 'at', cx.toFixed(0), cz.toFixed(0), 'tex', [...new Set(c.g.flatMap(o => o.tex))].join(','));
    const gx = (i % COLS) * W, gy = Math.floor(i / COLS) * H;
    for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const si = (y * W + x) * 4, di = ((gy + y) * COLS * W + gx + x) * 4; for (let q = 0; q < 4; q++) sheet[di + q] = img[si + q]; if (!x || !y) sheet[di] = sheet[di + 1] = sheet[di + 2] = 90; }
  }
  fs.writeFileSync(path.join(__dirname, '..', 'shots', 'mapprops', MAP + '_clusters.png'), R.png(sheet, COLS * W, rows * H));
}
