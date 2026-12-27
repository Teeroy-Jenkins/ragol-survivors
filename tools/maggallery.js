// node tools/maggallery.js <assetsDir> <out.png> [class letter A] [key,key...]
// Every MAG look on a standing player in the 8 facings, placed exactly like game.c (draw_mag / mag_piece_pos,
// src/mag_place.h). Needs an atlas preview with the player + mags: node tools/sprites.js --only pl_A,mag --preview --out <dir>
const fs = require('fs'), path = require('path');
const R = require(path.resolve(__dirname, '../../../_npc_previews/tools/render.js'));
const zlib = require('zlib');
const [dir, out, cls = 'A', only] = process.argv.slice(2), S = 2;
function readPng(f) {
  const b = fs.readFileSync(f); let o = 8, w, h; const idat = [];
  while (o < b.length) { const l = b.readUInt32BE(o), t = b.toString('latin1', o + 4, o + 8); if (t === 'IHDR') { w = b.readUInt32BE(o + 8); h = b.readUInt32BE(o + 12); } if (t === 'IDAT') idat.push(b.subarray(o + 8, o + 8 + l)); o += 12 + l; }
  const raw = zlib.inflateSync(Buffer.concat(idat)), st = w * 4, px = new Uint8Array(w * h * 4); let prev = new Uint8Array(st);
  for (let y = 0; y < h; y++) {
    const ft = raw[y * (st + 1)], line = raw.subarray(y * (st + 1) + 1, (y + 1) * (st + 1)), cur = new Uint8Array(st);
    for (let x = 0; x < st; x++) { const a = x >= 4 ? cur[x - 4] : 0, bb = prev[x], c = x >= 4 ? prev[x - 4] : 0; let v = line[x];
      if (ft === 1) v += a; else if (ft === 2) v += bb; else if (ft === 3) v += (a + bb) >> 1; else if (ft === 4) { const p = a + bb - c, pa = Math.abs(p - a), pb = Math.abs(p - bb), pc = Math.abs(p - c); v += pa <= pb && pa <= pc ? a : pb <= pc ? bb : c; }
      cur[x] = v & 255; }
    px.set(cur, y * st); prev = cur;
  }
  return { w, h, px };
}
const A = readPng(path.join(dir, 'sprites_preview.png'));
const spr = new Map(fs.readFileSync(path.join(dir, 'sprites_preview.txt'), 'utf8').trim().split('\n').map(l => l.split(' ')).map(a => [a[0], a.slice(1).map(Number)]));
const place = [...fs.readFileSync(path.join(__dirname, '..', 'src', 'mag_place.h'), 'utf8').matchAll(/\{ "(\w+)", (\d), \{ \{ (-?\d+), (-?\d+), (\d+) \}, \{ (-?\d+), (-?\d+), (\d+) \} \} \}/g)]
  .map(m => ({ key: m[1], n: +m[2], p: [[+m[3], +m[4], +m[5]], [+m[6], +m[7], +m[8]]] })).filter(m => !only || only.split(',').includes(m.key));
const CW = 120, CH = 110, OW = (CW * 8 + 90) * S, OH = CH * place.length * S, img = new Uint8Array(OW * OH * 4);
for (let i = 0; i < OW * OH; i++) img.set([64, 100, 52, 255], i * 4);
const blit = (name, x, y, flip) => {   // x, y = anchor in output px (unscaled)
  const s = spr.get(name); if (!s) return; const [sx, sy, w, h, ax, ay] = s;
  for (let yy = 0; yy < h; yy++) for (let xx = 0; xx < w; xx++) {
    const o = ((sy + yy) * A.w + sx + xx) * 4, c = [A.px[o], A.px[o + 1], A.px[o + 2]]; if (c[0] === 255 && c[1] === 0 && c[2] === 255) continue;
    const X = flip ? x + ax - xx : x - ax + xx, Y = y - ay + yy;
    for (let k = 0; k < S * S; k++) { const px = X * S + (k % S), py = Y * S + (k / S | 0); if (px >= 0 && py >= 0 && px < OW && py < OH) img.set([...c, 255], (py * OW + px) * 4); }
  }
};
// key labels: tiny dots instead of text (row order = mag_place.h order, printed below)
place.forEach((m, r) => {
  for (let d = 0; d < 8; d++) {
    const a = d * Math.PI / 4, fx = Math.sin(a), fy = Math.cos(a), sd = d > 4 ? 8 - d : d, flip = d > 4;
    const ox = 90 + d * CW + CW / 2, oy = r * CH + 92, items = [{ y: 0, f: () => blit(`pl_${cls}_${d}`, ox, oy, false) }];
    for (let pc = 0; pc < m.n; pc++) {
      const [side, back, height] = m.p[pc], gx = -fx * back + -fy * side, gy = -fy * back * 0.6 + fx * side * 0.6;
      const tail = m.key === 'panzer' || m.key === 'devtail';
      // asymmetric looks have their own sprites for facings 5-7 (game.c draw_mag): drawn as they are
      const ownName = `${pc ? 'mag2' : 'mag'}_${m.key}_${d}`, own = d > 4 && spr.has(ownName);
      items.push({ y: tail ? (fy < -0.3 ? 1 : -1) : gy, f: () => own ? blit(ownName, Math.round(ox + gx), Math.round(oy + gy - height), false)
        : blit(`${(flip && m.n === 2 ? 1 - pc : pc) ? 'mag2' : 'mag'}_${m.key}_${sd}`, Math.round(ox + gx), Math.round(oy + gy - height), flip) });
    }
    items.sort((p, q) => p.y - q.y).forEach(it => it.f());
  }
  blit(`magbig_${m.key}_1`, 45, r * CH + 80, false);
});
fs.writeFileSync(out, R.png(img, OW, OH));
console.log(place.map((m, i) => i + ':' + m.key).join(' '));
