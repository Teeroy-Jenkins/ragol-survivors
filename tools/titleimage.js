// The picture dashboards show for the game: 128 x 128, in the format retail games carry it in (XPR0, DXT1).
//   SDL_VIDEODRIVER=dummy RS_MENU=0 RS_MENU_HOLD=1 ./ragol_pc.exe --save none.dat --auto 2 --fast --shots 9   (the title screen, 854 x 480)
//   node tools/titleimage.js shots/final.bmp src/titleimage.xbx
// It holds PSO's font, so like ragol.ico it stays out of the repository. tools/xbetitle.js puts it into default.xbe.
'use strict';
const fs = require('fs'), [src, out] = process.argv.slice(2), N = 128;
const b = fs.readFileSync(src), off = b.readUInt32LE(10), W = b.readInt32LE(18), H0 = b.readInt32LE(22), H = Math.abs(H0), bpp = b.readUInt16LE(28) / 8, st = (W * bpp + 3) & ~3;
if (W !== 854 || H !== 480) throw new Error(`${src} is ${W} x ${H}, not 854 x 480`);
const at = (x, y, c) => b[off + (H0 > 0 ? H - 1 - y : y) * st + x * bpp + 2 - c];
// the part x0..x1, y0..y1 of the screen, averaged down so that it is as wide as the picture, with its top at `top`
function part(x0, y0, x1, y1, top) {
  const k = (x1 - x0) / N, o = new Float32Array(N * N * 3);
  for (let y = Math.max(top, 0); y < N; y++) for (let x = 0; x < N; x++) {
    const sx = x0 + x * k, sy = y0 + (y - top) * k; if (sy + k > y1) continue;
    for (let c = 0; c < 3; c++) { let s = 0; for (let j = 0; j < 8; j++) for (let i = 0; i < 8; i++) s += at(Math.floor(sx + (i + 0.5) * k / 8), Math.floor(sy + (j + 0.5) * k / 8), c); o[(y * N + x) * 3 + c] = s / 64; }
  }
  return o;
}
const logo = part(228, 80, 626, 272, 4), planet = part(520, 292, 812, 479, 46), px = logo.map((v, i) => Math.max(v, planet[i]));   // the lighter of the two: both lie on black space

// DXT1: per 4 x 4 block the two colors along the block's main axis that fit best
const to565 = (c) => Math.round(Math.min(255, Math.max(0, c[0])) * 31 / 255) << 11 | Math.round(Math.min(255, Math.max(0, c[1])) * 63 / 255) << 5 | Math.round(Math.min(255, Math.max(0, c[2])) * 31 / 255);
const from565 = (v) => [(v >> 11) * 255 / 31, (v >> 5 & 63) * 255 / 63, (v & 31) * 255 / 31];
function encode(p) {
  const m = [0, 1, 2].map((c) => p.reduce((s, q) => s + q[c], 0) / 16); let ax = [1, 1, 1];
  for (let n = 0; n < 8; n++) { const v = [0, 0, 0]; for (const q of p) { const d = q.map((x, c) => x - m[c]), k = d[0] * ax[0] + d[1] * ax[1] + d[2] * ax[2]; for (let c = 0; c < 3; c++) v[c] += d[c] * k; } const l = Math.hypot(...v); if (l < 1e-6) break; ax = v.map((x) => x / l); }
  const l = Math.hypot(...ax); ax = ax.map((x) => x / l);
  const t = p.map((q) => q.reduce((s, x, c) => s + (x - m[c]) * ax[c], 0)), lo = Math.min(...t), hi = Math.max(...t); let best = null;
  for (let i = 0; i < 5; i++) for (let j = 0; j < 5; j++) {
    let a = to565(m.map((x, c) => x + ax[c] * (hi - (hi - lo) * i * 0.06))), z = to565(m.map((x, c) => x + ax[c] * (lo + (hi - lo) * j * 0.06)));
    if (a < z) [a, z] = [z, a]; const A = from565(a), Z = from565(z), pal = a === z ? [A] : [A, Z, A.map((x, c) => (2 * x + Z[c]) / 3), A.map((x, c) => (x + 2 * Z[c]) / 3)];
    let err = 0, bits = 0; p.forEach((q, n) => { let e = Infinity, w = 0; pal.forEach((r, k) => { const d = (q[0] - r[0]) ** 2 * 0.3 + (q[1] - r[1]) ** 2 * 0.59 + (q[2] - r[2]) ** 2 * 0.11; if (d < e) { e = d; w = k; } }); err += e; bits += w * 4 ** n; });
    if (!best || err < best.err) best = { err, a, z, bits };
  }
  const o = Buffer.alloc(8); o.writeUInt16LE(best.a, 0); o.writeUInt16LE(best.z, 2); o.writeUInt32LE(best.bits, 4); return o;
}
const head = Buffer.alloc(0x800, 0xAD);   // as in PSO's own title image
[0x30525058, 0x2800, 0x800, 0x00040001, 0, 0, 0x07710C29, 0, 0xFFFFFFFF].forEach((v, i) => head.writeUInt32LE(v, i * 4));
const blocks = [];
for (let y = 0; y < N; y += 4) for (let x = 0; x < N; x += 4) { const p = []; for (let j = 0; j < 4; j++) for (let i = 0; i < 4; i++) { const k = ((y + j) * N + x + i) * 3; p.push([px[k], px[k + 1], px[k + 2]]); } blocks.push(encode(p)); }
fs.writeFileSync(out, Buffer.concat([head, ...blocks])); console.log(`${out}: ${fs.statSync(out).size} bytes`);
