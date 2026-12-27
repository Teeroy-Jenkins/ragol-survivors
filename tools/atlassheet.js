// Contact sheet of chosen sprites from an atlas: node tools/atlassheet.js <sprites.dat> <out.png> <row> [<row> ...]
// a row = comma-separated sprite names or name prefixes (every match, in atlas order); sprites on a dark grey ground,
// additive pixels drawn as light, see-through pixels at 50%
'use strict';
const fs = require('fs'), path = require('path'), A = require('./atlaslib.js');
const R = require(path.join(__dirname, '..', '..', '..', '_npc_previews', 'tools', 'render.js'));
const [file, out, ...rows] = process.argv.slice(2);
const at = A.read(fs.readFileSync(file)), G = 10, BG = 52;
const pick = row => row.split(',').flatMap(k => at.sprites.filter(s => s.name === k || (k.endsWith('*') && s.name.startsWith(k.slice(0, -1)))));
const R2 = rows.map(pick), W = Math.max(...R2.map(r => r.reduce((a, s) => a + s.w + G, G))), H = R2.reduce((a, r) => a + Math.max(0, ...r.map(s => s.h)) + G, G);
const img = new Uint8Array(W * H * 4); for (let i = 0; i < W * H; i++) img.set([BG, BG, BG, 255], i * 4);
let y = G;
for (const r of R2) { let x = G; const rh = Math.max(0, ...r.map(s => s.h));
  for (const s of r) { const px = A.rgba(at, s);
    for (let j = 0; j < s.h; j++) for (let i = 0; i < s.w; i++) { const k = (j * s.w + i) * 4, a = px[k + 3]; if (!a) continue; const o = ((y + rh - s.h + j) * W + x + i) * 4;
      const w = a === 255 ? 1 : 0.5; for (let c = 0; c < 3; c++) img[o + c] = a === 100 ? Math.min(255, img[o + c] + px[k + c]) : img[o + c] * (1 - w) + px[k + c] * w; }
    x += s.w + G; }
  y += rh + G; }
fs.writeFileSync(out, R.png(img, W, H)); console.log(out, W + 'x' + H);
