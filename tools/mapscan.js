// research: renders every static object of a PSO map n.rel (XJ) as a 3/4-view thumbnail contact sheet.
//   node tools/mapscan.js map_forest01 [outdir]   -> <outdir>/<map>_sheet.png + index list on stdout
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.resolve(__dirname, '..', '..', '..');
const R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js'));
const L = require(path.join(ROOT, '_modtools', 'lib.js'));
const MAP = process.argv[2] || 'map_forest01', OUT = process.argv[3] || path.join(__dirname, '..', 'shots', 'mapprops');
const b = fs.readFileSync(path.join(ROOT, 'dvd', 'scene', MAP + 'n.rel'));
const tex = R.decodeXVM(fs.readFileSync(path.join(ROOT, 'dvd', 'scene', (process.env.MAPTEX || MAP) + '.xvm')));
const mapObj = require('./mapobj.js');
const root = L.relRoot(b), ns = b.readUInt32LE(root + 8), so = b.readUInt32LE(root + 16);
const objs = [];
for (let s = 0; s < ns; s++) {
  const o = so + s * 0x34, sx = b.readFloatLE(o + 4), sz = b.readFloatLE(o + 12), roty = b.readInt32LE(o + 20);
  const st = b.readUInt32LE(o + 32), cnt = b.readUInt32LE(o + 40);
  for (let k = 0; k < cnt; k++) { const e = st + k * 16; objs.push({ s, k, off: b.readUInt32LE(e), flags: b.readUInt32LE(e + 12).toString(16), sx, sz, roty }); }
}
// one thumbnail per distinct mesh (same textures, triangle count and rough size)
const seen = new Map(), uniq = [];
for (const ob of objs) { const t = mapObj.tris(b, ob.off); ob.tris = t; if (!t.length) continue;
  let mn = [1e9, 1e9, 1e9], mx = [-1e9, -1e9, -1e9];
  for (const q of t) for (const v of q.p) for (let k = 0; k < 3; k++) { mn[k] = Math.min(mn[k], v[k]); mx[k] = Math.max(mx[k], v[k]); }
  ob.size = mx.map((x, k) => Math.round(x - mn[k]));
  const key = [...new Set(t.map(q => q.tex))].join(',') + '/' + t.length + '/' + ob.size.map(x => Math.round(x / 10)).join('x');
  if (seen.has(key)) { seen.get(key).n++; continue; } ob.n = 1; seen.set(key, ob); uniq.push(ob); }
objs.length = 0; objs.push(...uniq);
const W = 128, H = 128, COLS = 12, rows = Math.ceil(objs.length / COLS);
const sheet = new Uint8Array(COLS * W * rows * H * 4);
objs.forEach((ob, i) => {
  const tris = ob.tris;
  if (!tris.length) { console.log(i, 'x' + ob.n, 's' + ob.s, 'k' + ob.k, 'empty'); return; }
  let mn = [1e9, 1e9, 1e9], mx = [-1e9, -1e9, -1e9];
  for (const t of tris) for (const v of t.p) for (let q = 0; q < 3; q++) { mn[q] = Math.min(mn[q], v[q]); mx[q] = Math.max(mx[q], v[q]); }
  const texs = [...new Set(tris.map(t => t.tex))].join(',');
  console.log(i, 's' + ob.s, 'k' + ob.k, 'off', ob.off.toString(16), 'fl', ob.flags, 'tris', tris.length, 'size', (mx[0] - mn[0]).toFixed(0), (mx[1] - mn[1]).toFixed(0), (mx[2] - mn[2]).toFixed(0), 'tex', texs);
  const pitch = 0.75, c = Math.cos(pitch), s = Math.sin(pitch);
  const tt = tris.map(t => ({ ...t, p: t.p.map(v => [v[0], v[1] * c + v[2] * s, -v[1] * s + v[2] * c]) }));
  const img = R.render(tt, tex, W, H, 0);
  const gx = (i % COLS) * W, gy = Math.floor(i / COLS) * H;
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const si = (y * W + x) * 4, di = ((gy + y) * COLS * W + gx + x) * 4; for (let q = 0; q < 4; q++) sheet[di + q] = img[si + q]; if (x === 0 || y === 0) { sheet[di] = 80; sheet[di + 1] = 80; sheet[di + 2] = 80; } }
});
fs.mkdirSync(OUT, { recursive: true });
fs.writeFileSync(path.join(OUT, MAP + '_sheet.png'), R.png(sheet, COLS * W, rows * H));
