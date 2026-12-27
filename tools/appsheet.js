// node tools/appsheet.js <dir from APPEAR_SCAN=1 --preview> <outPrefix>
// PNG contact sheets of PSO head options: <out>_hair.png (rows = human/newman classes, cols = hairstyles 1-10),
// <out>_faces.png (rows = classes, cols = face 1-5 x skin 1-4), <out>_heads.png (rows = androids, cols = heads 1-5)
const fs = require('fs'), path = require('path');
const R = require(path.resolve(__dirname, '../../../_npc_previews/tools/render.js'));
const [dir, out] = process.argv.slice(2);
const { readPng } = require('./appgallery_png.js');
const A = readPng(path.join(dir, 'sprites_preview.png'));
const T = new Map(fs.readFileSync(path.join(dir, 'sprites_preview.txt'), 'utf8').trim().split('\n').map(l => l.split(' ')).filter(a => a[0].startsWith('app_')).map(a => [a[0], a.slice(1).map(Number)]));
function sheet(rows, cols, cellW, cellH, k, headFrac, nameOf, file) {
  const W = cols * cellW, H = rows.length * cellH, img = new Uint8Array(W * H * 4);
  for (let i = 0; i < W * H; i++) img.set(((i % W) / cellW | 0) % 2 ^ ((i / W | 0) / cellH | 0) % 2 ? [22, 38, 62, 255] : [16, 28, 48, 255], i * 4);
  rows.forEach((r, ri) => { for (let ci = 0; ci < cols; ci++) {
    const e = T.get(nameOf(r, ci)); if (!e) continue; const [x, y, w, h, ax] = e, hh = Math.round(h * headFrac);
    const ox = ci * cellW + (cellW >> 1) - ax * k, oy = ri * cellH + 4;
    for (let yy = 0; yy < hh * k && yy < cellH - 4; yy++) for (let xx = 0; xx < w * k; xx++) {
      const s = ((y + (yy / k | 0)) * A.w + x + (xx / k | 0)) * 4; if (A.px[s] === 255 && A.px[s + 1] === 0 && A.px[s + 2] === 255) continue;
      const X = ox + xx, Y = oy + yy; if (X < ci * cellW || X >= (ci + 1) * cellW) continue; img.set([A.px[s], A.px[s + 1], A.px[s + 2], 255], (Y * W + X) * 4); }
  } });
  fs.writeFileSync(file, R.png(img, W, H)); console.log('wrote', file, W + 'x' + H);
}
if (process.env.FACES_ONLY) { const L = process.env.FACES_ONLY.split(''); sheet(L, 20, 120, 120, 1, 0.22, (l, c) => `app_${l}_face${(c / 4 | 0) + 1}${'abcd'[c % 4]}`, out + '_faces_zoom.png'); process.exit(0); }
const HUM = 'ABDGHIKL'.split(''), AND = 'CEFJ'.split('');
sheet(HUM, 10, 96, 160, 2, 0.3, (L, c) => `app_${L}_hair${String(c).padStart(2, '0')}`, out + '_hair.png');
sheet(HUM, 20, 84, 120, 3, 0.3, (L, c) => `app_${L}_face${(c / 4 | 0) + 1}${'abcd'[c % 4]}`, out + '_faces.png');
sheet(AND, 5, 110, 170, 1, 1, (L, c) => `app_${L}_head0${c}`, out + '_heads.png');
