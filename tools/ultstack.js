// node tools/ultstack.js <out.png> <maxW> a.png b.png ...  -> images stacked top to bottom (each scaled down to maxW), dark gaps
const fs = require('fs'), path = require('path'), zlib = require('zlib');
const R = require(path.resolve(__dirname, '../../../_npc_previews/tools/render.js'));
const [out, mw, ...files] = process.argv.slice(2), MW = +mw;
function rd(f) { const b = fs.readFileSync(f); let o = 8, w, h; const id = []; while (o < b.length) { const l = b.readUInt32BE(o), t = b.toString('latin1', o + 4, o + 8); if (t === 'IHDR') { w = b.readUInt32BE(o + 8); h = b.readUInt32BE(o + 12); } if (t === 'IDAT') id.push(b.subarray(o + 8, o + 8 + l)); o += 12 + l; }
  const bpp = b[25] === 6 ? 4 : 3, raw = zlib.inflateSync(Buffer.concat(id)), st = w * bpp, px = new Uint8Array(w * h * 4); let prev = new Uint8Array(st);
  for (let y = 0; y < h; y++) { const ft = raw[y * (st + 1)], line = raw.subarray(y * (st + 1) + 1, (y + 1) * (st + 1)), cur = new Uint8Array(st);
    for (let x = 0; x < st; x++) { const a = x >= bpp ? cur[x - bpp] : 0, bb = prev[x], c = x >= bpp ? prev[x - bpp] : 0; let v = line[x]; if (ft === 1) v += a; else if (ft === 2) v += bb; else if (ft === 3) v += (a + bb) >> 1; else if (ft === 4) { const p = a + bb - c, pa = Math.abs(p - a), pb = Math.abs(p - bb), pc = Math.abs(p - c); v += pa <= pb && pa <= pc ? a : pb <= pc ? bb : c; } cur[x] = v & 255; }
    for (let x = 0; x < w; x++) px.set([cur[x * bpp], cur[x * bpp + 1], cur[x * bpp + 2], 255], (y * w + x) * 4); prev = cur; } return { w, h, px }; }
const ims = files.map(rd).map(im => { const s = Math.min(1, MW / im.w); return { im, s, w: Math.round(im.w * s), h: Math.round(im.h * s) }; });
const OW = Math.max(...ims.map(i => i.w)), OH = ims.reduce((a, i) => a + i.h + 10, 0), img = new Uint8Array(OW * OH * 4);
for (let i = 0; i < OW * OH; i++) img.set([12, 12, 16, 255], i * 4);
let y0 = 0; for (const { im, s, w, h } of ims) { for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) { const sx = Math.min(im.w - 1, Math.floor(x / s)), sy = Math.min(im.h - 1, Math.floor(y / s)); img.set(im.px.subarray((sy * im.w + sx) * 4, (sy * im.w + sx) * 4 + 4), ((y0 + y) * OW + x) * 4); } y0 += h + 10; }
fs.writeFileSync(out, R.png(img, OW, OH)); console.log(out, OW + 'x' + OH);
