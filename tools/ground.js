// Bakes the Forest floor from the PSO Forest 1 map textures (personal use only).
//   node tools/ground.js [--dvd <dir>] [--out assets] [--preview]
// Output: assets/ground_forest.bmp, one seamless 1024x1024 tile. Grass base, with dirt, moss
// and leaf-litter patches blended in by periodic noise (so the tile wraps without seams),
// soft canopy shade, and scattered leaves / plants from the map's alpha textures.
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.resolve(__dirname, '..', '..', '..');
const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const DVD = opt('--dvd', path.join(ROOT, 'dvd'));
const OUT = opt('--out', path.join(__dirname, '..', 'assets'));
const R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js'));

const tex = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_forest01.xvm')));
const N = 1024;

// ---- seeded rng + periodic value noise (period = N, so the tile wraps)
let seed = 12345;
const rnd = () => { seed ^= seed << 13; seed >>>= 0; seed ^= seed >>> 17; seed ^= seed << 5; seed >>>= 0; return seed / 4294967296; };
function noiseLayer(cells) {
  const g = new Float32Array(cells * cells).map(() => rnd());
  const at = (x, y) => g[((y % cells + cells) % cells) * cells + ((x % cells + cells) % cells)];
  const s = t => t * t * (3 - 2 * t);
  return (px, py) => {
    const fx = px * cells / N, fy = py * cells / N, x0 = Math.floor(fx), y0 = Math.floor(fy), tx = s(fx - x0), ty = s(fy - y0);
    const a = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * tx, b = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * tx;
    return a + (b - a) * ty;
  };
}
function fbm(oct) { const ls = oct.map(([c]) => noiseLayer(c)); const tot = oct.reduce((a, [, w]) => a + w, 0); return (x, y) => ls.reduce((a, f, i) => a + f(x, y) * oct[i][1], 0) / tot; }
const ramp = (v, lo, hi) => { const t = Math.min(1, Math.max(0, (v - lo) / (hi - lo))); return t * t * (3 - 2 * t); };

// texel lookup, wrapping; scale = screen px per texel
const samp = (t, x, y, scale = 1) => { const u = Math.floor(x / scale) % t.w, v = Math.floor(y / scale) % t.h; const k = (((v + t.h) % t.h) * t.w + ((u + t.w) % t.w)) * 4; return [t.px[k], t.px[k + 1], t.px[k + 2], t.px[k + 3]]; };

// layers (indices into map_forest01.xvm): base grass, mossy grass, dirt, leaf litter, sand path
const GRASS = tex[0], MOSS = tex[44], DIRT = tex[39], LITTER = tex[40], SAND = tex[36], GRASS2 = tex[45];
const nMoss = fbm([[4, 1], [8, 0.5], [16, 0.25]]), nDirt = fbm([[3, 1], [6, 0.6], [24, 0.3]]);
const nLit = fbm([[5, 1], [10, 0.5], [32, 0.25]]), nShade = fbm([[4, 1], [8, 0.6]]), nPath = fbm([[2, 1], [4, 0.5], [16, 0.2]]), nG2 = fbm([[6, 1], [12, 0.5]]);

const img = new Float32Array(N * N * 3);
for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {
  let c = samp(GRASS, x, y).slice(0, 3);
  const mix = (t, w) => { if (w <= 0) return; const s = samp(t, x, y); for (let k = 0; k < 3; k++) c[k] += (s[k] - c[k]) * w; };
  mix(GRASS2, ramp(nG2(x, y), 0.5, 0.7) * 0.7);
  mix(MOSS, ramp(nMoss(x, y), 0.55, 0.7) * 0.5);
  mix(LITTER, ramp(nLit(x, y), 0.6, 0.72) * 0.85);
  mix(DIRT, ramp(nDirt(x, y), 0.62, 0.72));
  // winding sand path: a band where the path noise crosses 0.5
  const pv = Math.abs(nPath(x, y) - 0.5);
  mix(SAND, ramp(0.05 - pv, 0, 0.025) * 0.9);
  const sh = 0.78 + 0.32 * nShade(x, y);
  const o = (y * N + x) * 3; img[o] = c[0] * sh; img[o + 1] = c[1] * sh; img[o + 2] = c[2] * sh;
}

// decals: leaves and plant clumps (alpha textures), rotated, wrapped around the tile edges
const DECALS = [[tex[6], 0.25, 0.45, 30], [tex[7], 0.25, 0.4, 30], [tex[31], 0.3, 0.5, 14], [tex[47], 0.35, 0.55, 14]];
for (const [t, s0, s1, count] of DECALS) for (let n = 0; n < count; n++) {
  const cx = rnd() * N, cy = rnd() * N, sc = s0 + (s1 - s0) * rnd(), a = rnd() * Math.PI * 2, co = Math.cos(a), si = Math.sin(a);
  const half = Math.ceil(Math.max(t.w, t.h) * sc * 0.75), dark = 0.65 + 0.35 * rnd();
  for (let dy = -half; dy <= half; dy++) for (let dx = -half; dx <= half; dx++) {
    const u = (co * dx + si * dy) / sc + t.w / 2, v = (-si * dx + co * dy) / sc + t.h / 2;
    if (u < 0 || v < 0 || u >= t.w || v >= t.h) continue;
    const k = (Math.floor(v) * t.w + Math.floor(u)) * 4, al = t.px[k + 3] / 255;
    if (al < 0.1) continue;
    const X = ((Math.round(cx + dx) % N) + N) % N, Y = ((Math.round(cy + dy) % N) + N) % N, o = (Y * N + X) * 3;
    // a soft drop shadow first, offset down-right
    const Y2 = (Y + 2) % N, X2 = (X + 2) % N, o2 = (Y2 * N + X2) * 3;
    for (let q = 0; q < 3; q++) img[o2 + q] *= 1 - 0.25 * al;
    for (let q = 0; q < 3; q++) img[o + q] += (t.px[k + q] * dark - img[o + q]) * al;
  }
}

// calm it down: pull each channel 30% toward the tile mean, then darken
{ const m = [0, 0, 0]; for (let i = 0; i < N * N; i++) for (let k = 0; k < 3; k++) m[k] += img[i * 3 + k] / (N * N);
  for (let i = 0; i < N * N; i++) for (let k = 0; k < 3; k++) img[i * 3 + k] = (m[k] + (img[i * 3 + k] - m[k]) * 0.7) * 0.78; }

// write BMP (bottom-up BGR)
const row = (N * 3 + 3) & ~3, bmp = Buffer.alloc(54 + row * N);
bmp.write('BM'); bmp.writeUInt32LE(bmp.length, 2); bmp.writeUInt32LE(54, 10); bmp.writeUInt32LE(40, 14);
bmp.writeInt32LE(N, 18); bmp.writeInt32LE(N, 22); bmp.writeUInt16LE(1, 26); bmp.writeUInt16LE(24, 28); bmp.writeUInt32LE(row * N, 34);
const rgba = new Uint8Array(N * N * 4);
for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {
  const s = (y * N + x) * 3, d = 54 + (N - 1 - y) * row + x * 3;
  const r = Math.min(255, Math.max(0, img[s])), g = Math.min(255, Math.max(0, img[s + 1])), b = Math.min(255, Math.max(0, img[s + 2]));
  bmp[d] = b; bmp[d + 1] = g; bmp[d + 2] = r;
  rgba.set([r, g, b, 255], (y * N + x) * 4);
}
fs.mkdirSync(OUT, { recursive: true });
fs.writeFileSync(path.join(OUT, 'ground_forest.bmp'), bmp);
if (args.includes('--preview')) fs.writeFileSync(path.join(OUT, 'ground_preview.png'), R.png(rgba, N, N));
console.log('ground_forest.bmp', N, 'x', N);
