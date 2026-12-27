// node tools/seamcheck.js <tile.png> : a seamless tile's wrap step (last row/col -> first) vs ordinary neighbour steps
const fs = require('fs'), zlib = require('zlib');
const b = fs.readFileSync(process.argv[2]); let o = 8, w, h; const id = []; while (o < b.length) { const l = b.readUInt32BE(o), t = b.toString('latin1', o + 4, o + 8); if (t === 'IHDR') { w = b.readUInt32BE(o + 8); h = b.readUInt32BE(o + 12); } if (t === 'IDAT') id.push(b.subarray(o + 8, o + 8 + l)); o += 12 + l; }
const bpp = b[25] === 6 ? 4 : 3, raw = zlib.inflateSync(Buffer.concat(id)), st = w * bpp, P = new Uint8Array(w * h * 3); let prev = new Uint8Array(st);
for (let y = 0; y < h; y++) { const ft = raw[y * (st + 1)], line = raw.subarray(y * (st + 1) + 1, (y + 1) * (st + 1)), cur = new Uint8Array(st);
  for (let x = 0; x < st; x++) { const a = x >= bpp ? cur[x - bpp] : 0, bb = prev[x], c = x >= bpp ? prev[x - bpp] : 0; let v = line[x]; if (ft === 1) v += a; else if (ft === 2) v += bb; else if (ft === 3) v += (a + bb) >> 1; else if (ft === 4) { const p = a + bb - c, pa = Math.abs(p - a), pb = Math.abs(p - bb), pc = Math.abs(p - c); v += pa <= pb && pa <= pc ? a : pb <= pc ? bb : c; } cur[x] = v & 255; }
  for (let x = 0; x < w; x++) for (let k = 0; k < 3; k++) P[(y * w + x) * 3 + k] = cur[x * bpp + k]; prev = cur; }
const d = (i, j) => Math.abs(P[i] - P[j]) + Math.abs(P[i + 1] - P[j + 1]) + Math.abs(P[i + 2] - P[j + 2]);
let rw = 0, rn = 0, cw = 0, cn = 0;
for (let x = 0; x < w; x++) { rw += d(((h - 1) * w + x) * 3, x * 3); rn += d(((h >> 1) * w + x) * 3, (((h >> 1) + 1) * w + x) * 3); }
for (let y = 0; y < h; y++) { cw += d((y * w + w - 1) * 3, y * w * 3); cn += d((y * w + (w >> 1)) * 3, (y * w + (w >> 1) + 1) * 3); }
console.log(`rows: wrap ${(rw / w).toFixed(1)} vs inside ${(rn / w).toFixed(1)}   cols: wrap ${(cw / h).toFixed(1)} vs inside ${(cn / h).toFixed(1)}`);
