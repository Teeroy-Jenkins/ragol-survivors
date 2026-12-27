// Ultimate Dark Falz phase 5 arena mock (ULTIMATE_PLAN.md Task 10): a see-through rainbow glyph circle over a dark void
// with rain, Falz form 3 in the middle. Glyphs = map_darkfalz00 textures 9 (magic circle quarter), 41 (DARK FALZ text band),
// 49 / 50 (emblems), tinted by texture 51 (rainbow). node tools/ultglyph.js <out.png> [falz3 preview dir] [W H]
const fs = require('fs'), path = require('path'), zlib = require('zlib');
const ROOT = path.resolve(__dirname, '..', '..', '..'), R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js'));
const [out, f3dir, Wa, Ha] = process.argv.slice(2), W = +(Wa || 854), H = +(Ha || 480), CP = 0.42;
const T = R.decodeXVM(fs.readFileSync(path.join(ROOT, 'dvd', 'scene', 'map_darkfalz00.xvm')));
const samp = (t, u, v) => { const x = ((Math.floor(u * t.w) % t.w) + t.w) % t.w, y = ((Math.floor(v * t.h) % t.h) + t.h) % t.h, o = (y * t.w + x) * 4; return [t.px[o], t.px[o + 1], t.px[o + 2]]; };
const img = new Float32Array(W * H * 3);
// the void: near-black blue-violet, a faint aurora band high up, vertical rain streaks
let seed = 7; const rnd = () => (seed = (seed * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff;
for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const o = (y * W + x) * 3, k = Math.max(0, 1 - Math.abs(y / H - 0.22) * 4) * 0.35, a = samp(T[51], x / W * 0.6, y / H * 0.3);
  img[o] = 8 + a[0] * k * 0.5; img[o + 1] = 10 + a[1] * k * 0.5; img[o + 2] = 22 + a[2] * k * 0.6; }
for (let i = 0; i < 260; i++) { const x0 = rnd() * W, y0 = rnd() * H, l = 14 + rnd() * 26; for (let j = 0; j < l; j++) { const x = Math.round(x0 - j * 0.25), y = Math.round(y0 + j); if (x < 0 || y < 0 || x >= W || y >= H) continue; const o = (y * W + x) * 3; img[o] += 22; img[o + 1] += 26; img[o + 2] += 34; } }
const cx = W / 2, cy = H * 0.62;
const add = (x, y, c, a) => { if (x < 0 || y < 0 || x >= W || y >= H) return; const o = (y * W + x) * 3; img[o] += c[0] * a; img[o + 1] += c[1] * a; img[o + 2] += c[2] * a; };
// rings, in ground space (r = radius px, then squashed by CP): luminance of the glyph texture x rainbow by angle, additive
for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
  const dx = x - cx, dy = (y - cy) / CP, r = Math.hypot(dx, dy), ang = Math.atan2(dy, dx), u = (ang / (2 * Math.PI) + 1) % 1;
  const rb = samp(T[51], u * 2, r / 900);
  const lum = c => (c[0] + c[1] + c[2]) / 765;
  let g = 0;
  if (r > 300 && r < 340) g += lum(samp(T[41], u * 12, (r - 300) / 40 * 0.35)) * 1.2;          // outer text ring
  if (r > 290 && r < 296 || r > 344 && r < 350) g += 0.9;                                    // its rims
  if (r < 260) { const qx = Math.abs(dx) / 260, qy = Math.abs(dy) / 260; g += lum(samp(T[9], 1 - qx, 1 - qy)) * 1.4; }   // the magic circle (4 mirrored quarters)
  if (r > 380 && r < 470) { const k = Math.floor(u * 10); const uu = u * 10 - k, vv = (r - 380) / 90; if (k % 2 === 0) g += lum(samp(T[49], uu, vv)) * 0.9; else g += lum(samp(T[50], uu, vv)) * 0.7; }   // emblems
  if (r > 470 && r < 476) g += 0.6;
  if (g > 0.05) add(x, y, rb, Math.min(1.4, g) * 0.85);
}
// Falz form 3 (preview atlas) floating over the centre, with a soft glow under him
if (f3dir && fs.existsSync(path.join(f3dir, 'sprites_preview.txt'))) {
  const readPng = f => { const b = fs.readFileSync(f); let o = 8, w, h; const id = []; while (o < b.length) { const l = b.readUInt32BE(o), t = b.toString('latin1', o + 4, o + 8); if (t === 'IHDR') { w = b.readUInt32BE(o + 8); h = b.readUInt32BE(o + 12); } if (t === 'IDAT') id.push(b.subarray(o + 8, o + 8 + l)); o += 12 + l; }
    const raw = zlib.inflateSync(Buffer.concat(id)), st = w * 4, px = new Uint8Array(w * h * 4); let prev = new Uint8Array(st);
    for (let y = 0; y < h; y++) { const ft = raw[y * (st + 1)], line = raw.subarray(y * (st + 1) + 1, (y + 1) * (st + 1)), cur = new Uint8Array(st);
      for (let x = 0; x < st; x++) { const a = x >= 4 ? cur[x - 4] : 0, bb = prev[x], c = x >= 4 ? prev[x - 4] : 0; let v = line[x]; if (ft === 1) v += a; else if (ft === 2) v += bb; else if (ft === 3) v += (a + bb) >> 1; else if (ft === 4) { const p = a + bb - c, pa = Math.abs(p - a), pb = Math.abs(p - bb), pc = Math.abs(p - c); v += pa <= pb && pa <= pc ? a : pb <= pc ? bb : c; } cur[x] = v & 255; }
      px.set(cur, y * st); prev = cur; } return { w, h, px }; };
  const A = readPng(path.join(f3dir, 'sprites_preview.png'));
  const L = fs.readFileSync(path.join(f3dir, 'sprites_preview.txt'), 'utf8').trim().split('\n').map(l => l.split(' ')).find(a => a[0] === (process.env.F3 || 'en_falz3_wait_0_0'));
  if (L) { const [sx, sy, w, h, ax, ay] = L.slice(1).map(Number), ox = Math.round(cx - ax), oy = Math.round(cy - 70 - ay);
    for (let y = -40; y <= 40; y++) for (let x = -120; x <= 120; x++) { const d = Math.hypot(x / 120, y / 40); if (d < 1) add(Math.round(cx + x), Math.round(cy + y), [120, 90, 200], (1 - d) * 0.5); }
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) { const o = ((sy + y) * A.w + sx + x) * 4, r = A.px[o], g = A.px[o + 1], b = A.px[o + 2]; if (r === 255 && g === 0 && b === 255) continue; const X = ox + x, Y = oy + y; if (X < 0 || Y < 0 || X >= W || Y >= H) continue; const q = (Y * W + X) * 3; img[q] = r; img[q + 1] = g; img[q + 2] = b; } }
}
const o8 = new Uint8Array(W * H * 4); for (let i = 0; i < W * H; i++) o8.set([Math.min(255, img[i * 3]), Math.min(255, img[i * 3 + 1]), Math.min(255, img[i * 3 + 2]), 255], i * 4);
fs.writeFileSync(out, R.png(o8, W, H)); console.log('glyph arena mock ->', out);
