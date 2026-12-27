// research: what sits on / over a map prop (n.rel static entries of any flag whose xz box overlaps it)
//   node tools/mapstack.js map_forest02 4:48 [4:49 ...]
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.resolve(__dirname, '..', '..', '..');
const R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js'));
const L = require(path.join(ROOT, '_modtools', 'lib.js'));
const mapObj = require('./mapobj.js');
const MAP = process.argv[2];
const b = fs.readFileSync(path.join(ROOT, 'dvd', 'scene', MAP + 'n.rel'));
const root = L.relRoot(b), ns = b.readUInt32LE(root + 8), so = b.readUInt32LE(root + 16);
const objs = [];
for (let s = 0; s < ns; s++) {
  const o = so + s * 0x34, sx = b.readFloatLE(o + 4), sy = b.readFloatLE(o + 8), sz = b.readFloatLE(o + 12);
  const st = b.readUInt32LE(o + 32), cnt = b.readUInt32LE(o + 40);
  for (let k = 0; k < cnt; k++) {
    const e = st + k * 16, fl = b.readUInt32LE(e + 12);
    const tris = mapObj.tris(b, b.readUInt32LE(e), [1, 0, 0, sx, 0, 1, 0, sy, 0, 0, 1, sz, 0, 0, 0, 1]);
    if (!tris.length) continue;
    const mn = [1e9, 1e9, 1e9], mx = [-1e9, -1e9, -1e9];
    for (const t of tris) for (const v of t.p) for (let q = 0; q < 3; q++) { mn[q] = Math.min(mn[q], v[q]); mx[q] = Math.max(mx[q], v[q]); }
    objs.push({ id: s + ':' + k, fl, n: tris.length, mn, mx, tex: [...new Set(tris.map(t => t.tex))] });
  }
}
const f = v => v.map(x => x.toFixed(0)).join(',');
for (const id of process.argv.slice(3)) {
  const a = objs.find(o => o.id === id); console.log('==', id, 'fl', a.fl.toString(16), 'min', f(a.mn), 'max', f(a.mx), 'tex', a.tex.join('/'));
  for (const o of objs) if (o !== a && o.mn[0] < a.mx[0] + 2 && o.mx[0] > a.mn[0] - 2 && o.mn[2] < a.mx[2] + 2 && o.mx[2] > a.mn[2] - 2 && o.mx[1] > a.mn[1])
    console.log('  ', o.id, 'fl', o.fl.toString(16), 'tris', o.n, 'min', f(o.mn), 'max', f(o.mx), 'tex', o.tex.join('/'));
}
