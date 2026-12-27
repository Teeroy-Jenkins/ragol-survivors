// Forest boss arena touch-up MOCK (user 2026-12-12): previews only, nothing is written to assets.
//   node tools/arenamock.js <outdir>
// Same round pit (ARENA_R 540, game.c) and camera, rebuilt with the Cave/Forest-v2 tricks: an organic rim
// (collision stays the circle, the drawn rim only bulges outward), PSO's Dragon room textures (map_boss01:
// tex 10 pale sand floor with grass flecks, tex 8 rock with its sandy foot for the cliff face), a stone lip,
// a grassy forest plateau above with bushes along the edge, contact shadow + scattered grass on the floor rim.
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.resolve(__dirname, '..', '..', '..');
const R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js'));
const OUTD = process.argv[2] || path.join(__dirname, '..', 'shots', 'arena_preview');
const tb = R.decodeXVM(fs.readFileSync(path.join(ROOT, 'dvd', 'scene', 'map_boss01.xvm')));
const tf = R.decodeXVM(fs.readFileSync(path.join(ROOT, 'dvd', 'scene', 'map_forest01.xvm')));
const N = 1800, C = N / 2, RA = 540, H = +(process.env.AM_H || 150);   // cliff face height on screen
let seed = 99;
const rnd = () => { seed ^= seed << 13; seed >>>= 0; seed ^= seed >>> 17; seed ^= seed << 5; seed >>>= 0; return seed / 4294967296; };
function noise(cells) { const g = new Float32Array(cells * cells).map(() => rnd()); const at = (x, y) => g[((y % cells + cells) % cells) * cells + ((x % cells + cells) % cells)]; const s = t => t * t * (3 - 2 * t);
  return (px, py) => { const fx = px * cells / N, fy = py * cells / N, x0 = Math.floor(fx), y0 = Math.floor(fy), tx = s(fx - x0), ty = s(fy - y0);
    const a = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * tx, b = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * tx; return a + (b - a) * ty; }; }
const fbm = oct => { const l = oct.map(([c]) => noise(c)), t = oct.reduce((a, [, w]) => a + w, 0); return (x, y) => l.reduce((a, f, i) => a + f(x, y) * oct[i][1], 0) / t; };
const ramp = (v, lo, hi) => { const t = Math.min(1, Math.max(0, (v - lo) / (hi - lo))); return t * t * (3 - 2 * t); };
const mir = (a, n) => { a = ((Math.floor(a) % (2 * n)) + 2 * n) % (2 * n); return a < n ? a : 2 * n - 1 - a; };
const sw = (t, x, y) => { const u = ((Math.floor(x) % t.w) + t.w) % t.w, v = ((Math.floor(y) % t.h) + t.h) % t.h, k = (v * t.w + u) * 4; return [t.px[k], t.px[k + 1], t.px[k + 2], t.px[k + 3]]; };
const sm = (t, x, y) => { const u = mir(x, t.w), v = mir(y, t.h), k = (v * t.w + u) * 4; return [t.px[k], t.px[k + 1], t.px[k + 2], t.px[k + 3]]; };
const lerp3 = (c, s, w) => { if (w > 0) for (let k = 0; k < 3; k++) c[k] += (s[k] - c[k]) * w; };
// rim radius by angle: never inside the collision circle (+ 6 px of give)
const nr = [...Array(5)].map(() => [rnd() * 6.28, 2 + Math.floor(rnd() * 9)]);
const rimR = a => RA + 6 + nr.reduce((s, [p, f], i) => s + (Math.sin(a * f + p) + 1) * (11 / (i + 1)), 0);
const footD = (x, y) => Math.hypot(x - C, y - C) - rimR(Math.atan2(y - C, x - C));   // < 0 = pit floor
const topD = (x, y) => -footD(x, y + H);     // > 0 = plateau above the far wall
const nS = fbm([[6, 1], [12, 0.6], [40, 0.25]]), nG = fbm([[14, 1], [28, 0.5]]), nF = fbm([[40, 1], [80, 0.5]]), nT = fbm([[10, 1], [20, 0.6]]);
const FLOOR = tb[10], ROCK = tb[8], ROCK1 = tb[1], GRASS = tf[0], GRASSY = tf[46], STONE = tf[3], STONEG = tf[4];
const img = new Float32Array(N * N * 3);
for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {
  const f = footD(x, y), dy = y - C; let c;
  if (f < 0) {   // pit floor: PSO's pale sand, grass creeping in from the rim, the cliff's shade at the far edge
    c = sw(FLOOR, x * 0.9, y * 0.9).slice(0, 3);
    lerp3(c, sm(GRASS, x, y), ramp(-f, 70, 10) * ramp(nG(x, y), 0.4, 0.6) * 0.8);
    lerp3(c, sw(FLOOR, x * 0.6 + 200, -y * 0.6 + 90), ramp(nS(x, y), 0.55, 0.7) * 0.4);
    let k = 0.95 + 0.2 * nS(x * 2, y * 2);
    k *= 1 - 0.45 * Math.exp(f / 24);                                 // contact shadow at the wall foot
    if (dy < 0) k *= 1 - 0.35 * ramp(-f, 110, 0);                     // the far wall's shade
    for (let q = 0; q < 3; q++) c[q] *= k;
  } else if (dy < 0 && footD(x, y + H) < 0) {   // far cliff face: rock strata, sandy foot (tex 8 has its own), grass hanging over the lip
    let v = 0; while (v < H + 3 && footD(x, y - v) >= 0 && footD(x, y - v + H) < 0) v++;   // v = rows below the lip
    v = Math.min(v, H); const ft = v / H, sx = x + (nF(x, y) - 0.5) * 30;
    c = sm(ROCK, sx * 0.9, 256 + (ft - 1) * 250 + (sx % 7)).slice(0, 3);   // texture's bottom (sand) at the foot
    lerp3(c, sm(ROCK1, sx * 0.7, v * 0.6), 0.3 * (1 - ft));
    const hang = (1 - ramp(v, 6, 20 + 30 * nF(x * 3, 0))) * ramp(nT(x, 0), 0.3, 0.55);
    lerp3(c, sm(STONEG, sx, 255 - v * 1.7), hang * 0.8);
    const k = (v < 3 ? 1.35 : 1.15 - 0.45 * Math.pow(ft, 1.2)) * (0.9 + 0.2 * (nF(x * 6, 3) - 0.5));
    for (let q = 0; q < 3; q++) c[q] *= k;
  } else {   // plateau: the forest above, a pale stone lip around the pit
    c = sw(GRASS, y, -x).slice(0, 3);
    lerp3(c, sm(GRASSY, x, y), ramp(nT(x, y), 0.45, 0.6) * 0.6);
    const d = dy < 0 ? footD(x, y + H) : f, lipW = 12 + 12 * nF(x * 2, y * 2), lip = 1 - ramp(d, lipW - 3, lipW + 3);
    for (let q = 0; q < 3; q++) c[q] *= 0.95;
    if (lip > 0) { const s = sm(STONE, x, y).slice(0, 3); for (let q = 0; q < 3; q++) s[q] *= 1.2 - 0.3 * Math.max(0, 1 - d / 4); lerp3(c, s, lip); }
    if (dy >= 0) { const drop = 1 - ramp(f, 0, 8); for (let q = 0; q < 3; q++) c[q] *= 1 - 0.4 * drop; }   // near-side edge drops away
  }
  const o = (y * N + x) * 3; img[o] = c[0]; img[o + 1] = c[1]; img[o + 2] = c[2];
}
// bushes along the plateau edge, a few tufts on the floor rim
function stamp(t, cx, cy, sc, a, dark) {
  const co = Math.cos(a), si = Math.sin(a), half = Math.ceil(Math.max(t.w, t.h) * sc * 0.75);
  for (let dy = -half; dy <= half; dy++) for (let dx = -half; dx <= half; dx++) {
    const u = (co * dx + si * dy) / sc + t.w / 2, v = (-si * dx + co * dy) / sc + t.h / 2;
    if (u < 0 || v < 0 || u >= t.w || v >= t.h) continue;
    const k = (Math.floor(v) * t.w + Math.floor(u)) * 4, al = t.px[k + 3] / 255 * Math.min(1, Math.min(u, v, t.w - u, t.h - v) / (t.w * 0.15)); if (al < 0.1) continue;
    const X = Math.round(cx + dx), Y = Math.round(cy + dy); if (X < 0 || Y < 0 || X >= N || Y >= N) continue;
    const o = (Y * N + X) * 3; for (let q = 0; q < 3; q++) img[o + q] += (t.px[k + q] * dark - img[o + q]) * al;
  }
}
for (let i = 0; i < 160; i++) {
  const a = rnd() * 6.28, far = Math.sin(a) < 0, r = rimR(a) + 22 + rnd() * 60, x = C + Math.cos(a) * r, y = C + Math.sin(a) * r - (far ? H : 0);
  stamp(rnd() < 0.7 ? tf[32] : tf[47], x, y, 0.3 + 0.25 * rnd(), rnd() * 6.28, 0.75 + 0.2 * rnd());
}
for (let i = 0; i < 40; i++) { const a = rnd() * 6.28, r = rimR(a) - 20 - rnd() * 50; if (Math.sin(a) < -0.2) continue; stamp(tf[31], C + Math.cos(a) * r, C + Math.sin(a) * r, 0.2 + 0.1 * rnd(), (rnd() - 0.5), 0.7); }
// calm + darken like the old arena floor (it was x0.5) but lighter: the PSO room is bright
{ const m = [0, 0, 0]; for (let i = 0; i < N * N; i++) for (let k = 0; k < 3; k++) m[k] += img[i * 3 + k] / (N * N);
  for (let i = 0; i < N * N; i++) for (let k = 0; k < 3; k++) img[i * 3 + k] = (m[k] + (img[i * 3 + k] - m[k]) * 0.78) * 0.62 * [1.04, 1.0, 0.92][k]; }
const clamp = v => v < 0 ? 0 : v > 255 ? 255 : v;
fs.mkdirSync(OUTD, { recursive: true });
const A = require('./atlaslib.js'), atlas = A.read(fs.readFileSync(path.join(__dirname, '..', 'assets', 'sprites.dat')));
const find = n => { const s = atlas.sprites.find(q => q.name === n); return s && { s, px: A.rgba(atlas, s) }; };
const pl = find('pl_A_4'), drag = find(atlas.sprites.find(q => /^en_dragon/.test(q.name)).name);
const view = (x0, y0, W, Hh, S, name, ents) => {
  const w = Math.floor(W / S), h = Math.floor(Hh / S), px = new Uint8Array(w * h * 4);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) { const X = x0 + x * S, Y = y0 + y * S, o = (y * w + x) * 4;
    if (X < 0 || Y < 0 || X >= N || Y >= N) { px.set([20, 30, 20, 255], o); continue; } const i = (Y * N + X) * 3; px.set([clamp(img[i]), clamp(img[i + 1]), clamp(img[i + 2]), 255], o); }
  for (const [sp, wx, wy] of ents || []) { if (!sp) continue; const { s, px: q } = sp;
    for (let j = 0; j < s.h; j += S) for (let i = 0; i < s.w; i += S) { const k = (j * s.w + i) * 4; if (q[k + 3] < 128) continue;
      const X = Math.floor((wx - s.ax + i - x0) / S), Y = Math.floor((wy - s.ay + j - y0) / S); if (X >= 0 && Y >= 0 && X < w && Y < h) px.set([q[k], q[k + 1], q[k + 2], 255], (Y * w + X) * 4); } }
  fs.writeFileSync(path.join(OUTD, name), R.png(px, w, h));
};
view(0, 0, N, N, 2, 'arena_overview.png', [[drag, C, C - RA + 200], [pl, C, C + RA - 120]]);
view(C - 427, C - RA - 120, 854, 480, 1, 'arena_view_far_wall.png', [[drag, C, C - RA + 200], [pl, C + 60, C - RA + 300]]);
view(C - 427 - 300, C - 60, 854, 480, 1, 'arena_view_side.png', [[pl, C - 300, C + 160]]);
console.log('arena mock previews in', OUTD);
