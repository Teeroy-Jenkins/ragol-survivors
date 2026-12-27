// node tools/ultflat.js <normal.png> <ult.png>  -> depth cues normal vs Ultimate: luminance spread (global), local
// contrast (8 px), vertical light gradient (top third vs bottom third), per 4x3 cell, so flat regions show up
const fs = require('fs'), zlib = require('zlib');
function rd(f) { const b = fs.readFileSync(f); let o = 8, w, h; const id = []; while (o < b.length) { const l = b.readUInt32BE(o), t = b.toString('latin1', o + 4, o + 8); if (t === 'IHDR') { w = b.readUInt32BE(o + 8); h = b.readUInt32BE(o + 12); } if (t === 'IDAT') id.push(b.subarray(o + 8, o + 8 + l)); o += 12 + l; }
  const bpp = b[25] === 6 ? 4 : 3, raw = zlib.inflateSync(Buffer.concat(id)), st = w * bpp, L = new Float32Array(w * h); let prev = new Uint8Array(st);
  for (let y = 0; y < h; y++) { const ft = raw[y * (st + 1)], line = raw.subarray(y * (st + 1) + 1, (y + 1) * (st + 1)), cur = new Uint8Array(st);
    for (let x = 0; x < st; x++) { const a = x >= bpp ? cur[x - bpp] : 0, bb = prev[x], c = x >= bpp ? prev[x - bpp] : 0; let v = line[x]; if (ft === 1) v += a; else if (ft === 2) v += bb; else if (ft === 3) v += (a + bb) >> 1; else if (ft === 4) { const p = a + bb - c, pa = Math.abs(p - a), pb = Math.abs(p - bb), pc = Math.abs(p - c); v += pa <= pb && pa <= pc ? a : pb <= pc ? bb : c; } cur[x] = v & 255; }
    for (let x = 0; x < w; x++) L[y * w + x] = (cur[x * bpp] * 3 + cur[x * bpp + 1] * 6 + cur[x * bpp + 2]) / 10; prev = cur; } return { w, h, L }; }
const st = (im, x0, y0, x1, y1) => { let s = 0, s2 = 0, n = 0, loc = 0, ln = 0;
  for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) { const v = im.L[y * im.w + x]; s += v; s2 += v * v; n++; if (x + 8 < x1) { loc += Math.abs(v - im.L[y * im.w + x + 8]); ln++; } }
  const m = s / n; return { m, sd: Math.sqrt(s2 / n - m * m), loc: loc / ln }; };
const [fa, fb] = process.argv.slice(2), A = rd(fa), B = rd(fb);
const g = im => st(im, 0, 0, im.w, im.h);
const ga = g(A), gb = g(B);
console.log(`mean ${ga.m.toFixed(0)} -> ${gb.m.toFixed(0)}   spread ${ga.sd.toFixed(1)} -> ${gb.sd.toFixed(1)} (${(gb.sd / ga.sd * 100).toFixed(0)}%)   local ${ga.loc.toFixed(1)} -> ${gb.loc.toFixed(1)} (${(gb.loc / ga.loc * 100).toFixed(0)}%)`);
let flat = []; const CX = 4, CY = 3;
for (let j = 0; j < CY; j++) for (let i = 0; i < CX; i++) { const r = [Math.floor(i * A.w / CX), Math.floor(j * A.h / CY), Math.floor((i + 1) * A.w / CX), Math.floor((j + 1) * A.h / CY)];
  const a = st(A, ...r), b = st(B, ...r); const k = (b.sd / a.sd) / (gb.m / ga.m || 1); flat.push(`${i},${j}:${(b.sd / a.sd * 100).toFixed(0)}%`); }
console.log('  cell spread (Ult / normal):', flat.join(' '));
