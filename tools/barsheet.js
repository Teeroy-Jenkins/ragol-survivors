// node tools/barsheet.js <assetsDir> <out.png> <classLetter> [scale] [frame]
// contact sheet of the class's body sprite with each barrier overlay drawn on top (rows = barriers, cols = dirs)
// reads sprites_preview.png/.txt (node tools/sprites.js --only pl_<L> --preview --out <dir>)
const fs = require('fs'), path = require('path'), zlib = require('zlib');
const R = require(path.resolve(__dirname, '../../../_npc_previews/tools/render.js'));
const [dir, out, L, sc, frame] = process.argv.slice(2); const S = +(sc || 3);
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
const T = new Map(fs.readFileSync(path.join(dir, 'sprites_preview.txt'), 'utf8').trim().split('\n').map(l => l.split(' ')).map(a => [a[0], a.slice(1).map(Number)]));
const looks = [...new Set([...T.keys()].filter(n => n.startsWith('br_')).map(n => n.split('_')[1]))];
const fs_ = frame === undefined ? '' : '_' + frame;
const CW = 90, CH = 100, OW = CW * 5, OH = CH * (looks.length + 1);
const img = new Uint8Array(OW * OH * 4); for (let i = 0; i < OW * OH; i++) img.set([64, 100, 52, 255], i * 4);
const blit = (name, cx, cy) => { const e = T.get(name); if (!e) return; const [x, y, w, h, ax, ay] = e;
  for (let yy = 0; yy < h; yy++) for (let xx = 0; xx < w; xx++) { const o = ((y + yy) * A.w + x + xx) * 4; if (A.px[o] === 255 && A.px[o + 1] === 0 && A.px[o + 2] === 255) continue;
    const X = cx - ax + xx, Y = cy - ay + yy; if (X < 0 || Y < 0 || X >= OW || Y >= OH) continue; img.set([A.px[o], A.px[o + 1], A.px[o + 2], 255], (Y * OW + X) * 4); } };
for (let r = 0; r <= looks.length; r++) for (let d = 0; d < 5; d++) {
  const cx = d * CW + CW / 2, cy = r * CH + CH - 12;
  blit(`pl_${L}_${d}${fs_}`, cx, cy);
  if (r) blit(`br_${looks[r - 1]}_${L}_${d}${fs_}`, cx, cy);
}
const big = new Uint8Array(OW * S * OH * S * 4);
for (let y = 0; y < OH * S; y++) for (let x = 0; x < OW * S; x++) big.set(img.subarray(((y / S | 0) * OW + (x / S | 0)) * 4, ((y / S | 0) * OW + (x / S | 0)) * 4 + 4), (y * OW * S + x) * 4);
fs.writeFileSync(out, R.png(big, OW * S, OH * S)); console.log('rows: plain,', looks.join(', '));
