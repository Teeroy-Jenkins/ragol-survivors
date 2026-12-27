// node tools/ultside.js <out.png> <a.png> <b.png> [maxW maxH]  -> normal | Ultimate side by side (crops each to maxW x maxH)
const fs = require('fs'), path = require('path'), zlib = require('zlib');
const R = require(path.resolve(__dirname, '../../../_npc_previews/tools/render.js'));
const [out, fa, fb, mw, mh] = process.argv.slice(2), MW = +(mw || 640), MH = +(mh || 360);
function rd(f) { const b = fs.readFileSync(f); let o = 8, w, h; const id = []; while (o < b.length) { const l = b.readUInt32BE(o), t = b.toString('latin1', o + 4, o + 8); if (t === 'IHDR') { w = b.readUInt32BE(o + 8); h = b.readUInt32BE(o + 12); } if (t === 'IDAT') id.push(b.subarray(o + 8, o + 8 + l)); o += 12 + l; }
  const bpp = b[25] === 6 ? 4 : 3, raw = zlib.inflateSync(Buffer.concat(id)), st = w * bpp, px = new Uint8Array(w * h * 4); let prev = new Uint8Array(st);
  for (let y = 0; y < h; y++) { const ft = raw[y * (st + 1)], line = raw.subarray(y * (st + 1) + 1, (y + 1) * (st + 1)), cur = new Uint8Array(st);
    for (let x = 0; x < st; x++) { const a = x >= bpp ? cur[x - bpp] : 0, bb = prev[x], c = x >= bpp ? prev[x - bpp] : 0; let v = line[x]; if (ft === 1) v += a; else if (ft === 2) v += bb; else if (ft === 3) v += (a + bb) >> 1; else if (ft === 4) { const p = a + bb - c, pa = Math.abs(p - a), pb = Math.abs(p - bb), pc = Math.abs(p - c); v += pa <= pb && pa <= pc ? a : pb <= pc ? bb : c; } cur[x] = v & 255; }
    for (let x = 0; x < w; x++) px.set([cur[x * bpp], cur[x * bpp + 1], cur[x * bpp + 2], 255], (y * w + x) * 4); prev = cur; } return { w, h, px }; }
const A = rd(fa), B = rd(fb), W = Math.min(MW, A.w, B.w), H = Math.min(MH, A.h, B.h), OW = W * 2 + 8, img = new Uint8Array(OW * H * 4).fill(255);
for (const [im, ox] of [[A, 0], [B, W + 8]]) { const sx = (im.w - W) >> 1, sy = (im.h - H) >> 1; for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) img.set(im.px.subarray(((sy + y) * im.w + sx + x) * 4, ((sy + y) * im.w + sx + x) * 4 + 4), (y * OW + ox + x) * 4); }
fs.writeFileSync(out, R.png(img, OW, H)); console.log(out, OW + 'x' + H);
