// node tools/sheet.js <assetsDir> <out.png> <prefix,...> [scale]  -> contact sheet of matching sprites on grass
// reads sprites_preview.png/.txt, written by `node tools/sprites.js --preview`
const fs = require('fs'), path = require('path'), zlib = require('zlib');
const R = require(path.resolve(__dirname, '../../../_npc_previews/tools/render.js'));
const [dir, out, pre, sc] = process.argv.slice(2); const S = +(sc || 2);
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
const px = (x, y) => { const o = (y * A.w + x) * 4; return [A.px[o], A.px[o + 1], A.px[o + 2]]; };
const ps = pre.split(',');
const hit = (n, p) => p.endsWith('$') ? n === p.slice(0, -1) : n.startsWith(p);   // trailing $ = exact name
const list = fs.readFileSync(path.join(dir, 'sprites_preview.txt'), 'utf8').trim().split('\n').map(l => l.split(' ')).filter(a => ps.some(p => hit(a[0], p)))
  .sort((a, b) => { const ia = ps.findIndex(p => hit(a[0], p)), ib = ps.findIndex(p => hit(b[0], p)); return ia - ib || (a[0] < b[0] ? -1 : 1); });
const cw = Math.max(...list.map(a => +a[3])) * S + 8, ch = Math.max(...list.map(a => +a[4])) * S + 8, cols = Math.min(+(process.env.COLS || 8), list.length), rows = Math.ceil(list.length / cols);
const OW = cols * cw, OH = rows * ch, img = new Uint8Array(OW * OH * 4);
for (let i = 0; i < OW * OH; i++) img.set([64, 100, 52, 255], i * 4);
list.forEach((a, i) => { const [x, y, w, h] = [+a[1], +a[2], +a[3], +a[4]]; const ox = (i % cols) * cw + 4, oy = Math.floor(i / cols) * ch + 4;
  for (let yy = 0; yy < h * S; yy++) for (let xx = 0; xx < w * S; xx++) { const p = px(x + Math.floor(xx / S), y + Math.floor(yy / S)); if (p[0] === 255 && p[1] === 0 && p[2] === 255) continue; img.set([...p, 255], ((oy + yy) * OW + ox + xx) * 4); } });
fs.writeFileSync(out, R.png(img, OW, OH)); console.log(list.length, 'sprites', OW, 'x', OH);
