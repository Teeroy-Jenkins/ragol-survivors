// Bakes the Forest boss arena (PSO's Dragon room, map_boss01) into one image the game draws like the field maps
// (user 2026-12-12: bake the background; keep the original's dark dirt + rock look; mind the 40 deg perspective).
//   node tools/arenabake.js [--dvd <dir>] [--preview <dir>] [--out <dir>]    env AR_RX / AR_RY = pit radii (screen px; the game's oval, also on Ultimate, unless given)
// The pit: an organic rim that only bulges OUTWARD from the collision ellipse (RX, RY; the game clamps to that),
// the far half rises as a cliff face ARENA_WALL_H px tall, the plateau around it is rock seen from above with a lit
// lip and a dark seam. Ground (floor, plateau) is read squashed by the camera (depth x0.643 on screen); the cliff
// face is upright. Image covers everything the arena camera can show (game.c clamps the camera to the pit's box).
// Output assets/arena_map.dat: "RSA1", u16 W, u16 H, i16 ox, i16 oy (image origin minus the pit centre),
//   u16 RX, u16 RY, u16 wallH, u16 pad, 256 x RGB palette, W*H u8 indices.
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.resolve(__dirname, '..', '..', '..');
const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const DVD = opt('--dvd', path.join(ROOT, 'dvd'));
const PREVIEW = opt('--preview', null), OUT = opt('--out', null);
const R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js'));
let tb = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_boss01.xvm')));
// Ultimate (env ULT=1, ULTIMATE_PLAN.md Task 5): Sil Dragon's room is PSO's snowfield (map_aboss01): rock = ice cliff (tex 10), floor = snow ice (tex 6)
if (process.env.ULT) { const u = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_aboss01.xvm'))); tb = tb.slice(); tb[1] = u[10]; tb[10] = u[6]; tb.top = u[6]; }   // tb.top: the plateau seen from above is snow, not the ice-cliff face (user 2026-12-20: mind the angle)
const RX = +(process.env.AR_RX || 673), RY = +(process.env.AR_RY || 433), H = 130;   // H = common.h ARENA_WALL_H
const SYG = 1 / 0.643;
// camera reach (game.c: x0 - 60 .. x0 + 2RX + 60, y0 - H - 30 .. y0 + 2RY + 50) + the 854x480 view... the camera's
// top-left is clamped there, so the image spans [cx - RX - 60, cx + RX + 60] x [cy - RY - H - 30, cy + RY + 50]
const OX = -RX - 64, OY = -RY - H - 34, W = 2 * RX + 128, HH = 2 * RY + H + 34 + 54;
let seed = 777;
const rnd = () => { seed ^= seed << 13; seed >>>= 0; seed ^= seed >>> 17; seed ^= seed << 5; seed >>>= 0; return seed / 4294967296; };
function noise(cells) { const g = new Float32Array(cells * cells).map(() => rnd()); const at = (x, y) => g[((y % cells + cells) % cells) * cells + ((x % cells + cells) % cells)]; const s = t => t * t * (3 - 2 * t);
  return (px, py) => { const fx = px * cells / 2048, fy = py * cells / 2048 * SYG, x0 = Math.floor(fx), y0 = Math.floor(fy), tx = s(fx - x0), ty = s(fy - y0);
    const a = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * tx, b = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * tx; return a + (b - a) * ty; }; }
const fbm = oct => { const l = oct.map(([c]) => noise(c)), t = oct.reduce((a, [, w]) => a + w, 0); return (x, y) => l.reduce((a, f, i) => a + f(x, y) * oct[i][1], 0) / t; };
const ramp = (v, lo, hi) => { const t = Math.min(1, Math.max(0, (v - lo) / (hi - lo))); return t * t * (3 - 2 * t); };
const sw = (t, x, y) => { const u = ((Math.floor(x) % t.w) + t.w) % t.w, v = ((Math.floor(y) % t.h) + t.h) % t.h, k = (v * t.w + u) * 4; return [t.px[k], t.px[k + 1], t.px[k + 2]]; };
const rock2 = (x, y) => { const a = sw(tb[1], x * 2, y * 2), b = sw(tb[1], x * 2 + 1, y * 2 + 1), c = sw(tb[1], x * 2, y * 2 + 1), d = sw(tb[1], x * 2 + 1, y * 2);
  const m = a.map((v, i) => (v + b[i] + c[i] + d[i]) / 4), l = (m[0] * 3 + m[1] * 6 + m[2]) / 10; return m.map(v => v * 0.55 + l * 0.45); };   // the original's half-scale rock, greyed as gfx did
const lerp3 = (c, s, w) => { if (w > 0) for (let k = 0; k < 3; k++) c[k] += (s[k] - c[k]) * w; };
// rim: scale factor on the ellipse by angle, >= 1 (+ a few px of give), so the drawn wall never cuts into the play area
const nr = [...Array(5)].map(() => [rnd() * 6.28, 3 + Math.floor(rnd() * 8)]);
const rimK = a => 1 + (6 + nr.reduce((s, [p, f], i) => s + (Math.sin(a * f + p) + 1) * (10 / (i + 1)), 0)) / Math.min(RX, RY);
const footD = (x, y) => {   // approx screen px from the rim, < 0 = pit floor (x, y relative to the pit centre)
  const u = x / RX, v = y / RY, rho = Math.hypot(u, v) + 1e-6, g = Math.hypot(x / (RX * RX), y / (RY * RY)) / rho;
  return (rho - rimK(Math.atan2(v, u))) / g;
};
// wall height along the rim (user 2026-12-12: seams at the sides): full H across the far side, tapering smoothly
// around the left/right ends to nothing on the near side (a crater rim sloping down toward the camera), so the far
// face, the side walls and the near edge are one continuous rim. hAt = the height for a screen pixel (its ground point
// found by lifting it once and re-reading the angle).
const hAng = (x, y) => H * ramp(-Math.sin(Math.atan2(y / RY, x / RX)), -0.25, 0.6);
const hAt = (x, y) => { const h1 = hAng(x, y); return hAng(x, y + h1); };
const nS = fbm([[6, 1], [12, 0.6], [40, 0.25]]), nF = fbm([[40, 1], [80, 0.5]]), nT = fbm([[10, 1], [20, 0.6]]), nC = fbm([[4, 1]]);
const img = new Float32Array(W * HH * 3);
for (let j = 0; j < HH; j++) for (let i = 0; i < W; i++) {
  const x = i + OX, y = j + OY, f = footD(x, y); let c;
  if (f < 0) {   // floor: the original dirt (tex 10), squashed, soft shade; cliff shade over the far part; contact shadow
    c = sw(tb[10], x, y * SYG);
    let k = 0.8 + 0.25 * nS(x, y) + 0.08 * nS(x * 4, y * 4);
    k *= 1 - 0.5 * Math.exp(f / 22);
    if (y < 0) k *= 1 - 0.38 * ramp(-f, 130, 0) * Math.min(1, -y / (RY * 0.5));   // the wall's shadow over the far part
    for (let q = 0; q < 3; q++) c[q] *= k;
    c = process.env.ULT ? c.map((v, q) => v * 0.78 * [0.92, 0.98, 1.08][q])       // Ultimate: cool, brighter snow
                        : c.map((v, q) => v * 0.5 * [1.08, 1.0, 0.86][q]);    // the original's dark warm grade
  } else if (hAt(x, y) > 0.5 && footD(x, y + hAt(x, y)) < 0) {   // cliff face (upright): rock strata, dark toward the foot, lit lip
    const hh = hAt(x, y);
    let v = 0; while (v < hh + 2 && footD(x, y - v + hAt(x, y - v)) < 0) v++;    // rows below the lip
    v = Math.min(v, hh); const ft = v / Math.max(hh, 1), sx = x + (nF(x, y) - 0.5) * 24;
    c = rock2(sx * 0.9, v * 0.5 + sx * 0.25);                                  // stretched down the face: strata
    const streak = 0.88 + 0.24 * (nF(x * 6, 9) - 0.5);
    let k = v < 3 ? 1.35 : 1.08 - 0.5 * Math.pow(ft, 0.9) * Math.min(1, hh / 60);   // low side walls: less dark at the foot
    const moss = ramp(nT(x * 3, v * 2), 0.6, 0.72) * (1 - ft) * 0.35;           // a little moss in the upper cracks
    for (let q = 0; q < 3; q++) c[q] = c[q] * k * streak;
    lerp3(c, [c[0] * 0.7, c[1] * 1.05, c[2] * 0.6], moss);
    c = c.map(v => v * 0.62);
  } else {   // plateau: rock from above (squashed), darker; bright lip at the pit's edge, then a dark seam
    const wx = (nC(x * 3, y * 3) - 0.5) * 90, wy = (nC(x * 3 + 700, y * 3 + 300) - 0.5) * 90;   // warped: no blocky repeat
    c = tb.top ? sw(tb.top, (x + wx) * 1.4, (y + wy) * SYG * 1.4).map((v, q) => v * 0.82 * [0.9, 0.96, 1.06][q]) : rock2(x + wx, (y + wy) * SYG);
    const hp = hAt(x, y), d = footD(x, y + hp);
    let k = 0.62 * (0.85 + 0.25 * nC(x, y));
    const lipW = 4 + 3 * nF(x * 3, y * 3);
    if (d <= lipW) k *= 1.7 - 0.3 * (d / lipW); else if (d <= lipW + 4) k *= 0.55; else if (d < 70) k *= 1 - (70 - d) / 220;
    const low = 1 - ramp(hp, 10, 50);                                            // where the rim is low it drops away into the pit
    if (f < 10) k *= 1 - low * (0.4 - 0.04 * Math.max(0, f));
    c = c.map(v => v * k);
  }
  const o = (j * W + i) * 3; img[o] = c[0]; img[o + 1] = c[1]; img[o + 2] = c[2];
}
// a few fallen rocks along the foot of the wall (flat decals of the rock texture, squashed, with a shadow)
for (let n = 0, got = 0; n < 4000 && got < 16; n++) {
  const a = rnd() * 6.28, x = Math.cos(a) * RX * rimK(a), y = Math.sin(a) * RY * rimK(a), f = footD(x, y), r = 7 + rnd() * 10;
  const px = x - Math.cos(a) * (r + 6 + rnd() * 20), py = y - Math.sin(a) * (r * 0.643 + 6 + rnd() * 14); if (footD(px, py) > -r) continue; got++;
  for (let dy = -r; dy <= r; dy++) for (let dx = -r; dx <= r; dx++) {
    const e = (dx * dx + (dy * SYG) * (dy * SYG)) / (r * r); if (e > 1) continue;
    const i = Math.round(px + dx - OX), j = Math.round(py + dy - OY); if (i < 0 || j < 0 || i >= W || j >= HH) continue;
    const s = rock2(px * 3 + dx, py * 3 + dy), sh = 0.95 + 0.5 * (-dx - dy * SYG) / r, o = (j * W + i) * 3;   // lit from the upper left
    for (let q = 0; q < 3; q++) img[o + q] = s[q] * 0.62 * Math.max(0.45, sh) * (e > 0.85 ? 0.75 : 1);
    const so = ((j + 3) * W + i + 4) * 3; if (j + 3 < HH && i + 4 < W && footD(px + dx + 4, py + dy + 3) < 0 && (dx + 4) ** 2 + ((dy + 3) * SYG) ** 2 > r * r) for (let q = 0; q < 3; q++) img[so + q] *= 0.75;
  }
}
const clamp = v => v < 0 ? 0 : v > 255 ? 255 : v;
// palette (median cut) + Bayer-dithered indices (as the field maps)
const sample = []; for (let i = 0; i < W * HH; i += 13) sample.push([clamp(img[i * 3]), clamp(img[i * 3 + 1]), clamp(img[i * 3 + 2])]);
let boxes = [sample];
while (boxes.length < 256) {
  boxes.sort((a, b) => b.length - a.length); const bx = boxes.shift(); if (bx.length < 2) { boxes.push(bx); break; }
  const rg = [0, 1, 2].map(k => { let lo = 255, hi = 0; for (const p of bx) { if (p[k] < lo) lo = p[k]; if (p[k] > hi) hi = p[k]; } return hi - lo; });
  const ax = rg.indexOf(Math.max(...rg)); bx.sort((a, b) => a[ax] - b[ax]); boxes.push(bx.slice(0, bx.length >> 1), bx.slice(bx.length >> 1));
}
const pal = boxes.map(b => [0, 1, 2].map(k => Math.round(b.reduce((a, p) => a + p[k], 0) / b.length))); while (pal.length < 256) pal.push([0, 0, 0]);
const lut = new Int16Array(32768).fill(-1);
const nearest = (r, g, b) => { const key = (r >> 3) << 10 | (g >> 3) << 5 | (b >> 3); if (lut[key] >= 0) return lut[key];
  let bi = 0, bd = 1e9; for (let i = 0; i < 256; i++) { const d = (pal[i][0] - r) ** 2 * 3 + (pal[i][1] - g) ** 2 * 4 + (pal[i][2] - b) ** 2 * 2; if (d < bd) { bd = d; bi = i; } } return (lut[key] = bi); };
const BAYER = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5], idx = new Uint8Array(W * HH);
for (let j = 0; j < HH; j++) for (let i = 0; i < W; i++) { const p = j * W + i, d = (BAYER[(j & 3) * 4 + (i & 3)] / 16 - 0.47) * 5;
  idx[p] = nearest(clamp(img[p * 3] + d) | 0, clamp(img[p * 3 + 1] + d) | 0, clamp(img[p * 3 + 2] + d) | 0); }
console.log('arena', W, 'x', HH, 'pit', RX, 'x', RY);
if (PREVIEW) {
  fs.mkdirSync(PREVIEW, { recursive: true });
  const A = require('./atlaslib.js'), atlas = A.read(fs.readFileSync(path.join(__dirname, '..', 'assets', 'sprites.dat')));
  const find = n => { const s = atlas.sprites.find(q => q.name === n); return s && { s, px: A.rgba(atlas, s) }; };
  const pl = find('pl_A_4'), drag = find(atlas.sprites.find(q => /^en_dragon/.test(q.name)).name);
  const tag = process.env.AR_TAG || (RX === RY ? 'circle' : 'ellipse');
  const view = (x0, y0, w, h, S, name, ents) => {
    const ww = Math.floor(w / S), hh = Math.floor(h / S), px = new Uint8Array(ww * hh * 4);
    for (let y = 0; y < hh; y++) for (let x = 0; x < ww; x++) { const i = x0 + x * S - OX, j = y0 + y * S - OY, o = (y * ww + x) * 4;
      const c = i < 0 || j < 0 || i >= W || j >= HH ? [0, 0, 0] : pal[idx[j * W + i]]; px.set([...c, 255], o); }
    for (const [sp, wx, wy] of ents) { const { s, px: q } = sp;
      for (let j = 0; j < s.h; j += S) for (let i = 0; i < s.w; i += S) { const k = (j * s.w + i) * 4; if (q[k + 3] < 128) continue;
        const X = Math.floor((wx - s.ax + i - x0) / S), Y = Math.floor((wy - s.ay + j - y0) / S); if (X >= 0 && Y >= 0 && X < ww && Y < hh) px.set([q[k], q[k + 1], q[k + 2], 255], (Y * ww + X) * 4); } }
    fs.writeFileSync(path.join(PREVIEW, name), R.png(px, ww, hh));
  };
  view(OX, OY, W, HH, 2, `arena_${tag}_overview.png`, [[drag, 0, -RY + 200], [pl, 0, RY - 120]]);
  view(-427, -RY - H - 30, 854, 480, 1, `arena_${tag}_far_wall.png`, [[drag, 0, -RY + 200], [pl, 60, -RY + 300]]);
  view(-RX - 64, Math.round(-RY * 0.55 - 140), 854, 480, 1, `arena_${tag}_side.png`, [[pl, -RX + 120, 100]]);
  view(RX + 64 - 854, Math.round(-RY * 0.55 - 140), 854, 480, 1, `arena_${tag}_side_r.png`, []);
  view(-RX - 64, -60, 427, 240, 1, `arena_${tag}_zoom_l.png`, []);
  console.log('previews in', PREVIEW);
}
if (OUT) {
  const hdr = Buffer.alloc(20); hdr.write('RSA1'); hdr.writeUInt16LE(W, 4); hdr.writeUInt16LE(HH, 6); hdr.writeInt16LE(OX, 8); hdr.writeInt16LE(OY, 10);
  hdr.writeUInt16LE(RX, 12); hdr.writeUInt16LE(RY, 14); hdr.writeUInt16LE(H, 16);
  const pb = Buffer.alloc(768); pal.forEach((c, i) => pb.set(c, i * 3));
  fs.mkdirSync(OUT, { recursive: true }); fs.writeFileSync(path.join(OUT, 'arena_map.dat'), Buffer.concat([hdr, pb, Buffer.from(idx)]));
  console.log('wrote', path.join(OUT, 'arena_map.dat'));
}
