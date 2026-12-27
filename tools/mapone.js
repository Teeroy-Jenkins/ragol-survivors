// research: renders chosen map objects (section:k) side by side, 3/4 view, same scale. node tools/mapone.js map s:k,s:k,... [scale]
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.resolve(__dirname, '..', '..', '..');
const R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js'));
const L = require(path.join(ROOT, '_modtools', 'lib.js'));
const mapObj = require('./mapobj.js');
const [MAP, LIST, SC] = process.argv.slice(2);
const b = fs.readFileSync(path.join(ROOT, 'dvd', 'scene', MAP + 'n.rel'));
const tex = R.decodeXVM(fs.readFileSync(path.join(ROOT, 'dvd', 'scene', MAP + '.xvm')));
const root = L.relRoot(b), so = b.readUInt32LE(root + 16);
const W = 260, H = 260, items = LIST.split(','), sheet = new Uint8Array(items.length * W * H * 4);
items.forEach((it, i) => {
  const [s, k] = it.split(':').map(Number), o = so + s * 0x34, e = b.readUInt32LE(o + 32) + k * 16;
  const tris = mapObj.tris(b, b.readUInt32LE(e));
  let mn = [1e9, 1e9, 1e9], mx = [-1e9, -1e9, -1e9];
  for (const t of tris) for (const v of t.p) for (let q = 0; q < 3; q++) { mn[q] = Math.min(mn[q], v[q]); mx[q] = Math.max(mx[q], v[q]); }
  const cx = (mn[0] + mx[0]) / 2, cz = (mn[2] + mx[2]) / 2, p = 0.7, c = Math.cos(p), sn = Math.sin(p);
  const tt = tris.map(t => ({ ...t, p: t.p.map(v => { const x = v[0] - cx, y = v[1] - mn[1], z = v[2] - cz; return [x, y * c - z * sn, y * sn + z * c]; }) }));
  // add 2 marker tris so all items share a scale (+-SC units box)
  const S = +(SC || 150); tt.push({ p: [[-S, -S, -999], [-S + 0.01, -S, -999], [-S, -S + 0.01, -999]], uv: [null, null, null], tex: -1 }, { p: [[S, S, -999], [S - 0.01, S, -999], [S, S - 0.01, -999]], uv: [null, null, null], tex: -1 });
  const img = R.render(tt, tex, W, H, 0);
  console.log(i, it, 'size', mx.map((x, q) => (x - mn[q]).toFixed(0)).join('x'), 'tex', [...new Set(tris.map(t => t.tex))].join(','), 'alpha', tris.filter(t => t.alpha).length + '/' + tris.length);
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const si = (y * W + x) * 4, di = (y * items.length * W + i * W + x) * 4; for (let q = 0; q < 4; q++) sheet[di + q] = img[si + q]; if (!x) sheet[di] = sheet[di + 1] = sheet[di + 2] = 90; }
});
fs.writeFileSync(path.join(__dirname, '..', 'shots', 'mapprops', 'one.png'), R.png(sheet, items.length * W, H));
