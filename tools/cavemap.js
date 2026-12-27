// Bakes the Cave field (user 2026-12-11, from the user's sketch): one seamless T x T tile the game repeats forever.
//   node tools/cavemap.js [--dvd <dir>] [--out <dir>] [--preview <dir>]
// Layout: big round rock masses sit on the tile corners (four quarter circles join into one mass across tiles),
// two island walls stand inside the tile, and worn stone walkways wind between them, meeting the tile edges at
// matching points so neighbouring tiles join up. Walls are drawn as a mossy top plus a south-facing cliff face
// (seen from the game's camera); the whole drawn wall blocks movement, so a sprite never stands "on" rock.
// Textures: PSO Cave 2 (pale cracked stone, moss, rock walls, bushes) + Cave 3 (dark blue stone, yellow moss)
// for darker patches. Personal use only.
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.resolve(__dirname, '..', '..', '..');
const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const DVD = opt('--dvd', path.join(ROOT, 'dvd'));
const PREVIEW = opt('--preview', null);
const R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js'));

const T = 2560, C = T / 2;
const FACE_H = 112;          // cliff face height on screen (px)
const PATH_HALF = 34;       // walkway half width

let tex2 = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_cave02.xvm')));
let tex3 = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_cave03.xvm')));
// Ultimate (env ULT=1, ULTIMATE_PLAN.md Task 5): PSO's Ultimate Cave banks (map_acave02/03) for the moss, rock and walls,
// but that bank has no pale walkway stone (its 151 / 157 are yellow rock chunks / dark mud: user 2026-12-20 "the path looks
// terrible"), so the walkway keeps the normal stone (157 floor, 151 edge), re-lit damp and dim green-grey to sit in the moss.
if (process.env.ULT) {
  const u2 = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_acave02.xvm'))), u3 = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_acave03.xvm')));
  const relit = (t, m) => { const px = new Uint8Array(t.px); for (let i = 0; i < px.length; i += 4) { const l = (px[i] * 3 + px[i + 1] * 6 + px[i + 2]) / 10;
    for (let k = 0; k < 3; k++) px[i + k] = Math.min(255, (px[i + k] * 0.45 + l * 0.55) * m[k]); } return { ...t, px }; };
  const keep = { 157: relit(tex2[157], [0.6, 0.7, 0.62]), 151: relit(tex2[151], [0.56, 0.66, 0.6]) };
  tex2 = u2.map((t, i) => keep[i] || t); tex3 = u3;
}
let seed = 20261211;
const rnd = () => { seed ^= seed << 13; seed >>>= 0; seed ^= seed >>> 17; seed ^= seed << 5; seed >>>= 0; return seed / 4294967296; };
function noiseLayer(cells) {   // periodic over the tile
  const g = new Float32Array(cells * cells).map(() => rnd());
  const at = (x, y) => g[((y % cells + cells) % cells) * cells + ((x % cells + cells) % cells)];
  const s = t => t * t * (3 - 2 * t);
  return (px, py) => {
    const fx = px * cells / T, fy = py * cells / T, x0 = Math.floor(fx), y0 = Math.floor(fy), tx = s(fx - x0), ty = s(fy - y0);
    const a = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * tx, b = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * tx;
    return a + (b - a) * ty;
  };
}
function fbm(oct) { const ls = oct.map(([c]) => noiseLayer(c)); const tot = oct.reduce((a, [, w]) => a + w, 0); return (x, y) => ls.reduce((a, f, i) => a + f(x, y) * oct[i][1], 0) / tot; }
const ramp = (v, lo, hi) => { const t = Math.min(1, Math.max(0, (v - lo) / (hi - lo))); return t * t * (3 - 2 * t); };
const wrap = v => ((v % T) + T) % T;
const wd = d => { d = ((d % T) + T) % T; return d > C ? d - T : d; };   // wrapped signed delta
const mir = (a, n) => { a = ((Math.floor(a) % (2 * n)) + 2 * n) % (2 * n); return a < n ? a : 2 * n - 1 - a; };
// 40 deg camera (as forestmap2.js / ruinsmap.js): ground layers (floor, walkway, moss, wall tops) are read squashed in depth
// (y * SYG); cliff faces stay upright. Missing here until the 2026-12-20 texture-angle audit (user: "remember our angled
// perspective"): the Cave read every ground texture straight top-down. CAVE_SYG=1 = the old flat look.
const SYG = +(process.env.CAVE_SYG || 1.6);
const samp = (t, x, y) => { const u = mir(x, t.w), v = mir(y, t.h), k = (v * t.w + u) * 4; return [t.px[k], t.px[k + 1], t.px[k + 2], t.px[k + 3]]; };
// DENS (default since 2026-12-15 density pass; CAVE_DENS=0 = the old baked look): no texture pixel bigger than a screen pixel, as the character sprites
const DENS = process.env.CAVE_DENS !== '0', dk = s => DENS ? Math.min(s, 1) : s, dm = s => DENS ? Math.max(s, 1) : s;
// at 1:1 the mirror repeats show twice as often: every detail layer is then read through bombed() (each patch its own
// offset + quarter turn, as the floor), one instance per texture
const bombCache = new Map();
// 1:1 patches read PSO's tiles wrapped (as the game tiled them), not mirrored: no mirror shapes
const sampW = (t, x, y) => { const u = ((Math.floor(x) % t.w) + t.w) % t.w, v = ((Math.floor(y) % t.h) + t.h) % t.h, k = (v * t.w + u) * 4; return [t.px[k], t.px[k + 1], t.px[k + 2], t.px[k + 3]]; };
// ... but only textures whose opposite edges match (seam step about the same as a step inside); the rest (some moss and
// rock layers end in a hard edge) stay mirrored
const tiles = t => { if (t.tiles === undefined) { const g = (x, y) => (y * t.w + x) * 4, d = (a, b) => Math.abs(t.px[a] - t.px[b]) + Math.abs(t.px[a + 1] - t.px[b + 1]) + Math.abs(t.px[a + 2] - t.px[b + 2]);
  let e = 0, i = 0, ev = 0, iv = 0; for (let y = 0; y < t.h; y++) { e += d(g(0, y), g(t.w - 1, y)); i += d(g(0, y), g(1, y)); } for (let x = 0; x < t.w; x++) { ev += d(g(x, 0), g(x, t.h - 1)); iv += d(g(x, 0), g(x, 1)); }
  t.tiles = e / (i + 1) < 1.55 && ev / (iv + 1) < 1.55; } return t.tiles; };
const sampS = (t, x, y, s) => { if (!DENS) return samp(t, x / s, y * SYG / s);
  return bombCache.get(t)(x, y); };

// ------------------------------------------------------------------ wall shapes (signed distance, px; < 0 = rock)
const capsule = (ax, ay, bx, by, r) => (x, y) => {
  const px = wd(x - ax), py = wd(y - ay), vx = bx - ax, vy = by - ay;
  const h = Math.max(0, Math.min(1, (px * vx + py * vy) / (vx * vx + vy * vy)));
  return Math.hypot(px - vx * h, py - vy * h) - r * (1 - 0.25 * h);   // tapers toward b
};
const ellipse = (cx, cy, rx, ry, rot) => (x, y) => {
  const dx = wd(x - cx), dy = wd(y - cy), c = Math.cos(rot), s = Math.sin(rot);
  const u = (c * dx + s * dy) / rx, v = (-s * dx + c * dy) / ry, l = Math.hypot(u, v);
  return (l - 1) * Math.min(rx, ry);
};
const SHAPES = [
  ellipse(0, 0, 0.205 * T, 0.19 * T, 0.3),                                             // corner mass (all four corners)
  capsule(0.315 * T, 0.50 * T, 0.43 * T, 0.19 * T, 0.068 * T),                         // island A: long, diagonal
  ellipse(0.665 * T, 0.655 * T, 0.072 * T, 0.105 * T, -0.25),                          // island B: kidney ...
  ellipse(0.700 * T, 0.590 * T, 0.050 * T, 0.060 * T, 0.4),                            // ... its upper lobe
];
const nWall = fbm([[10, 1], [20, 0.55], [40, 0.3], [80, 0.15]]);
const sdfRaw = (x, y) => { let d = 1e9; for (const f of SHAPES) d = Math.min(d, f(x, y)); return d; };
const sdf = (x, y) => sdfRaw(x, y) + (nWall(x, y) - 0.5) * 130;

// ------------------------------------------------------------------ walkway centre lines (Catmull-Rom through points)
const P = (a, b) => [a * T, b * T];
const LINES = [
  [P(-0.02, 0.46), P(0.06, 0.465), P(0.16, 0.45), P(0.215, 0.33), P(0.30, 0.17), P(0.375, 0.07), P(0.40, -0.02)],   // left edge -> up around island A
  [P(0.16, 0.45), P(0.22, 0.56), P(0.31, 0.655), P(0.40, 0.66), P(0.455, 0.61)],                                    // under island A to the middle
  [P(0.52, -0.02), P(0.535, 0.10), P(0.52, 0.27), P(0.49, 0.42), P(0.455, 0.61), P(0.445, 0.76), P(0.455, 0.86)],  // top -> middle -> down
  [P(0.455, 0.86), P(0.415, 0.94), P(0.40, 1.02)],                                                                  // bottom left fork
  [P(0.455, 0.86), P(0.50, 0.94), P(0.52, 1.02)],                                                                   // bottom right fork
  [P(0.50, 0.40), P(0.62, 0.395), P(0.76, 0.42), P(0.88, 0.50), P(0.96, 0.47), P(1.02, 0.46)],                     // middle -> right edge
];
const pts = [];
for (const L of LINES) {
  const q = [L[0], ...L, L[L.length - 1]];
  for (let i = 1; i < q.length - 2; i++) {
    const [p0, p1, p2, p3] = [q[i - 1], q[i], q[i + 1], q[i + 2]], n = Math.ceil(Math.hypot(p2[0] - p1[0], p2[1] - p1[1]) / 2);
    for (let s = 0; s < n; s++) {
      const t = s / n, t2 = t * t, t3 = t2 * t;
      const f = k => 0.5 * (2 * p1[k] + (-p0[k] + p2[k]) * t + (2 * p0[k] - 5 * p1[k] + 4 * p2[k] - p3[k]) * t2 + (-p0[k] + 3 * p1[k] - 3 * p2[k] + p3[k]) * t3);
      pts.push([f(0), f(1)]);
    }
  }
}
const MAXD = 300, dist = new Float32Array(T * T).fill(MAXD), BR = PATH_HALF + 90;
for (const [px, py] of pts) {
  for (let y = Math.floor(py - BR); y <= py + BR; y++) { const Y = wrap(y), dy = y + 0.5 - py, row = Y * T;
    for (let x = Math.floor(px - BR); x <= px + BR; x++) { const dx = x + 0.5 - px, d = dx * dx + dy * dy; if (d > BR * BR) continue; const i = row + wrap(x), q = Math.sqrt(d); if (q < dist[i]) dist[i] = q; } }
}

// ------------------------------------------------------------------ rock masks
// foot = rock footprint on the ground; top = the footprint lifted FACE_H px (the wall's top as the camera sees it);
// solid = foot or top (everything drawn as rock blocks movement)
const foot = new Float32Array(T * T);
for (let y = 0; y < T; y++) for (let x = 0; x < T; x++) foot[y * T + x] = sdf(x, y);
const footAt = (x, y) => foot[wrap(y) * T + wrap(x)];
const topD = (x, y) => footAt(x, y + FACE_H);   // < 0 = wall top here
let warn = 0; for (const [px, py] of pts) if (footAt(Math.round(px), Math.round(py)) < PATH_HALF || topD(Math.round(px), Math.round(py)) < PATH_HALF) warn++;
console.log('walkway points inside/near rock:', warn, 'of', pts.length);

// ------------------------------------------------------------------ colours
const FLOOR = tex2[157], FLOOR2 = tex2[99], GREY = tex2[151], ROCKW = tex2[158], ROCKM = tex2[133], MOSS = tex2[156], MOSS2 = tex2[155], MOSSY = tex2[153];
const DARK = tex3[79], DARKM = tex3[71], YMOSS = tex3[81];
const nPatch = fbm([[4, 1], [8, 0.5], [16, 0.25]]), nDark = fbm([[3, 1], [6, 0.6], [12, 0.3]]), nMoss = fbm([[6, 1], [12, 0.5], [24, 0.25]]);
const nShade = fbm([[4, 1], [8, 0.6]]), nEdge = fbm([[50, 1], [100, 0.5]]), nTopMoss = fbm([[8, 1], [16, 0.6], [32, 0.3]]), nFace = fbm([[30, 1], [60, 0.5]]);
// break up the texture repeat (as the Forest grass): jittered Voronoi regions, periodic over T, each reading the
// texture at its own offset and quarter turn, cross-faded over a short band (own RNG)
function bombed(t, cells, sd, sc) {
  if (DENS) cells = Math.max(cells, Math.ceil(T / (0.75 * Math.min(t.w, t.h))));   // 1:1: patches smaller than the texture, so no mirror seam shows inside one
  let st = sd >>> 0; const r = () => { st ^= st << 13; st >>>= 0; st ^= st >>> 17; st ^= st << 5; st >>>= 0; return st / 4294967296; };
  const sz = T / cells, pt = [];
  for (let i = 0; i < cells * cells; i++) pt.push({ x: (i % cells + 0.15 + 0.7 * r()) * sz, y: (Math.floor(i / cells) + 0.15 + 0.7 * r()) * sz,
    ox: Math.floor(r() * t.w * 2), oy: Math.floor(r() * t.h * 2), rot: Math.floor(r() * 4) });
  const wx = fbm([[24, 1], [48, 0.5]]), wy = fbm([[24, 1], [48, 0.5]]), BAND = 30;
  const at = (p, x, y) => { const u = x / dk(sc), v = y * SYG / dk(sc); const [a, b] = [[u, v], [-v, u], [-u, -v], [v, -u]][p.rot]; return (DENS && tiles(t) ? sampW : samp)(t, a + p.ox, b + p.oy); };
  return (x, y) => {
    const qx = x + (wx(x, y) - 0.5) * 90, qy = y + (wy(x, y) - 0.5) * 90, cx = Math.floor(qx / sz), cy = Math.floor(qy / sz);
    let d1 = 1e9, d2 = 1e9, p1 = null, p2 = null;
    for (let j = -1; j <= 1; j++) for (let i = -1; i <= 1; i++) {
      const gx = cx + i, gy = cy + j, mx = ((gx % cells) + cells) % cells, my = ((gy % cells) + cells) % cells, p = pt[my * cells + mx];
      const d = Math.hypot(p.x + (gx - mx) * sz - qx, p.y + (gy - my) * sz - qy);
      if (d < d1) { d2 = d1; p2 = p1; d1 = d; p1 = p; } else if (d < d2) { d2 = d; p2 = p; }
    }
    const s1 = at(p1, x, y), w = 0.5 * (1 - ramp(d2 - d1, 0, BAND));
    if (w <= 0.001) return s1;
    const s2 = at(p2, x, y); return [0, 1, 2, 3].map(k => s1[k] + (s2[k] - s1[k]) * w);
  };
}
if (DENS) { const sv = seed;   // built up front, the map's own random numbers put back: layout and bushes stay where they are
  [ROCKM, MOSS, YMOSS, FLOOR2, DARKM, MOSS2, GREY].forEach((t, i) => bombCache.set(t, bombed(t, 9, 0x1d3a5 + i * 0x9e37, 1))); seed = sv; }
const floorB = bombed(FLOOR, 8, 0x3c1a7, 1.5), darkB = bombed(DARK, 7, 0x91e2d, 1.4), rockB = bombed(ROCKW, 9, 0x5b0f3, 1.3);
const img = new Float32Array(T * T * 3);
const lerp3 = (c, s, w) => { for (let k = 0; k < 3; k++) c[k] += (s[k] - c[k]) * w; };
for (let y = 0; y < T; y++) for (let x = 0; x < T; x++) {
  const i = y * T + x, fd = foot[i], td = topD(x, y);
  let c;
  if (td < 0) {   // wall top: rock with moss carpets, brighter toward the lit north rim
    c = rockB(x, y).slice(0, 3);
    lerp3(c, sampS(ROCKM, x + 37, y + 11, 1.4), 0.3);
    const m = ramp(nTopMoss(x, y), 0.45, 0.62);
    lerp3(c, sampS(MOSS, x, y, 1.3), m * 0.75);
    lerp3(c, sampS(YMOSS, x, y, 1.3), ramp(nTopMoss(x * 1.7, y * 1.7), 0.6, 0.75) * 0.5);
    const rim = Math.max(0, 1 + td / 16);   // close to the top's outline
    const k = 0.85 + 0.3 * rim; for (let q = 0; q < 3; q++) c[q] *= k;
  } else if (fd < 0) {   // cliff face: vertical rock, dark toward the floor, a lit lip under the top's rim
    // v = how far below the top's south rim this pixel is
    let v = 0; while (v < FACE_H + 4 && topD(x, y - v) >= 0) v++;
    const ft = Math.min(1, v / FACE_H);
    const sx = x + (nFace(x, y) - 0.5) * 40;
    c = samp(ROCKW, sx * dm(0.9), v * dm(0.45) + sx * 0.2).slice(0, 3);   // texture stretched down the face = vertical strata
    lerp3(c, samp(ROCKM, sx * dm(0.8) + 90, v * dm(0.5)), 0.35);
    const hang = ramp(nTopMoss(x, 0), 0.5, 0.66) * (1 - ramp(v, 10, 30 + 50 * nFace(x * 2, 0)));   // moss hanging over the lip
    lerp3(c, sampS(MOSS, x, v, 1.2), hang * 0.8);
    const streak = 0.85 + 0.3 * (nFace(x * 6, 7) - 0.5);
    const k = (v < 3 ? 1.25 : 1.0 - 0.62 * Math.pow(ft, 0.8)) * streak; for (let q = 0; q < 3; q++) c[q] *= k * 0.9;
  } else {   // floor
    c = floorB(x, y).slice(0, 3);
    lerp3(c, sampS(FLOOR2, x + 300, y + 70, 1.5), ramp(nPatch(x, y), 0.5, 0.68) * 0.55);
    const dk = ramp(nDark(x, y), 0.55, 0.68);   // darker Cave 3 ground
    if (dk > 0) { const s = darkB(x, y); lerp3(c, s, dk * 0.85); lerp3(c, sampS(DARKM, x, y, 1.4), dk * ramp(nMoss(x, y), 0.5, 0.65) * 0.6); }
    lerp3(c, sampS(MOSS2, x, y, 1.3), ramp(nMoss(x, y), 0.62, 0.74) * 0.6);
    // walkway: smoother grey stone, worn darker in the middle, ragged edge
    const d = dist[i] + (nEdge(x, y) - 0.5) * 18;
    const pw = 1 - ramp(d, PATH_HALF - 6, PATH_HALF + 6);
    if (pw > 0) {
      const s = sampS(GREY, x, y, 1.3).slice(0, 3); for (let q = 0; q < 3; q++) s[q] *= 0.9 - 0.08 * Math.exp(-Math.pow(d / (PATH_HALF * 0.6), 2));
      lerp3(c, s, pw * 0.7);
    }
    // contact shadow along every wall base + a longer drop shadow to the south-east
    const ao = 1 - 0.45 * Math.exp(-Math.max(0, fd) / 26) - 0.25 * Math.exp(-Math.max(0, footAt(x - 14, y - 18)) / 40);
    for (let q = 0; q < 3; q++) c[q] *= ao;
  }
  const sh = 0.82 + 0.3 * nShade(x, y), o = i * 3;
  img[o] = c[0] * sh; img[o + 1] = c[1] * sh; img[o + 2] = c[2] * sh;
}
// greenery (sketch's green): bushes and ferns at wall bases, a few moss tufts out on the floor
// 0.7.92: plants respect the walls (user: bushes overlapped the lip, worst on the left/right sides). Painter's rule per
// pixel: a ground plant (wall foot / floor) is hidden by rock whose foot in that screen column lies lower on screen
// than the plant's base (that rock stands in front of it); a rim plant (on the ledge top) only draws on the top,
// the face, or just behind the top's edge, so it no longer hangs off the sides onto the floor.
const isWall = (x, y) => footAt(x, y) < 0 || topD(x, y) < 0;
const wallFootY = (x, y) => { let k = y; while (k < y + 1400 && isWall(x, k)) k++; return k; };
function plantHidden(X, Y, cy, rim) {
  if (rim) { if (isWall(X, Y)) return false; for (let k = 1; k <= 10; k++) if (topD(X, Y + k) < 0) return false; return true; }
  return isWall(X, Y) && wallFootY(X, Y) > cy + 2;
}
function stamp(t, cx, cy, sc, a, dark, rim) {
  const co = Math.cos(a), si = Math.sin(a), half = Math.ceil(Math.max(t.w, t.h) * sc * 0.75);
  for (let dy = -half; dy <= half; dy++) for (let dx = -half; dx <= half; dx++) {
    const u = (co * dx + si * dy) / sc + t.w / 2, v = (-si * dx + co * dy) / sc + t.h / 2;
    if (u < 0 || v < 0 || u >= t.w || v >= t.h) continue;
    const k = (Math.floor(v) * t.w + Math.floor(u)) * 4, ed = Math.min(u, v, t.w - u, t.h - v) / (t.w * 0.18), al = t.px[k + 3] / 255 * Math.min(1, ed); if (al < 0.1) continue;
    const X = wrap(Math.round(cx + dx)), Y = wrap(Math.round(cy + dy)), o = (Y * T + X) * 3, o2 = (wrap(Y + 3) * T + wrap(X + 2)) * 3;
    if (plantHidden(Math.round(cx + dx), Math.round(cy + dy), cy, rim)) continue;
    for (let q = 0; q < 3; q++) img[o2 + q] *= 1 - 0.3 * al;
    for (let q = 0; q < 3; q++) img[o + q] += (t.px[k + q] * dark - img[o + q]) * al;
  }
}
const BUSH = [tex2[0], tex2[0], tex2[160]], FERN = tex2[159];
let nb = 0;
for (let n = 0; n < 40000 && nb < 150; n++) {
  const x = rnd() * T, y = rnd() * T, fd = footAt(Math.round(x), Math.round(y));
  if (fd < 4 || fd > 22 || topD(Math.round(x), Math.round(y)) < 6 || dist[wrap(Math.round(y)) * T + wrap(Math.round(x))] < PATH_HALF + 10) continue;
  const t = rnd() < 0.3 ? FERN : BUSH[Math.floor(rnd() * BUSH.length)];
  stamp(t, x, y, t === FERN ? 0.22 + 0.12 * rnd() : 0.28 + 0.2 * rnd(), t === FERN ? (rnd() - 0.5) * 1.2 : rnd() * 6.28, 0.7 + 0.25 * rnd());
  nb++;
}
let nt = 0;
for (let n = 0; n < 20000 && nt < 70; n++) {
  const x = rnd() * T, y = rnd() * T;
  if (footAt(Math.round(x), Math.round(y)) < 60 || topD(Math.round(x), Math.round(y)) < 60 || dist[wrap(Math.round(y)) * T + wrap(Math.round(x))] < PATH_HALF + 20) continue;
  stamp(BUSH[0], x, y, 0.18 + 0.12 * rnd(), rnd() * 6.28, 0.6 + 0.2 * rnd()); nt++;
}
console.log('bushes at walls', nb, 'floor tufts', nt);
// mood (user: Cave 2 + darker Cave 3): calmer, darker, a touch blue
{ const m = [0, 0, 0]; for (let i = 0; i < T * T; i++) for (let k = 0; k < 3; k++) m[k] += img[i * 3 + k] / (T * T);
  const tint = [0.86, 0.92, 1.04];
  for (let i = 0; i < T * T; i++) for (let k = 0; k < 3; k++) img[i * 3 + k] = (m[k] + (img[i * 3 + k] - m[k]) * 0.8) * 0.78 * tint[k]; }

// Ultimate: the Ultimate banks + the re-lit walkway come out ~30% flatter than the normal Cave (tools/ultflat.js,
// user 2026-12-20 "some textures look flat"): stretch the luminance spread back round the tile's mean (colour kept)
if (process.env.ULT) { let m = 0; for (let i = 0; i < T * T; i++) m += (img[i * 3] * 3 + img[i * 3 + 1] * 6 + img[i * 3 + 2]) / 10; m /= T * T;
  for (let i = 0; i < T * T; i++) { const l = (img[i * 3] * 3 + img[i * 3 + 1] * 6 + img[i * 3 + 2]) / 10, k = Math.max(0, m + (l - m) * 1.38) / Math.max(1, l);
    for (let q = 0; q < 3; q++) img[i * 3 + q] *= k; } }

// ------------------------------------------------------------------ previews
const clamp = v => v < 0 ? 0 : v > 255 ? 255 : v;
if (PREVIEW) {
  fs.mkdirSync(PREVIEW, { recursive: true });
  const crop = (x0, y0, W, H, S, name, grid) => {   // S = shrink factor; grid = tile seams in red
    const w = Math.floor(W / S), h = Math.floor(H / S), px = new Uint8Array(w * h * 4);
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
      const X = wrap(x0 + x * S), Y = wrap(y0 + y * S), i = (Y * T + X) * 3, o = (y * w + x) * 4;
      px[o] = clamp(img[i]); px[o + 1] = clamp(img[i + 1]); px[o + 2] = clamp(img[i + 2]); px[o + 3] = 255;
      if (grid && (Math.abs(wd(x0 + x * S)) < S || Math.abs(wd(y0 + y * S)) < S)) { px[o] = 255; px[o + 1] = 40; px[o + 2] = 40; }
    }
    fs.writeFileSync(path.join(PREVIEW, name), R.png(px, w, h));
  };
  crop(0, 0, T, T, 4, 'cave_tile.png');                       // one tile at 1/4
  crop(-C, -C, 2 * T, 2 * T, 8, 'cave_tiled_2x2.png', true);  // 2x2 tiles at 1/8 (red = tile seams)
  crop(0.30 * T, 0.30 * T, 854, 480, 1, 'cave_view_a.png');   // game-size views (854x480)
  crop(0.40 * T, 0.70 * T, 854, 480, 1, 'cave_view_b.png');
  crop(0.70 * T, 0.30 * T, 854, 480, 1, 'cave_view_c.png');
  console.log('previews in', PREVIEW);
}
if (PREVIEW && process.env.CAVE_CROP) { const [x, y] = process.env.CAVE_CROP.split(',').map(Number);
  const W = 854, H = 480, px = new Uint8Array(W * H * 4);
  for (let j = 0; j < H; j++) for (let i = 0; i < W; i++) { const k = (wrap(y + j) * T + wrap(x + i)) * 3, o = (j * W + i) * 4; px[o] = clamp(img[k]); px[o + 1] = clamp(img[k + 1]); px[o + 2] = clamp(img[k + 2]); px[o + 3] = 255; }
  fs.writeFileSync(path.join(PREVIEW, 'cave_crop.png'), R.png(px, W, H)); }

// ------------------------------------------------------------------ game file (written unless only previews were asked)
// assets/cave_map.dat = "RSM1" like forest_map.dat (palette, T x T indices, path-distance grid, no props), then
// "RSW1" + a (T/CELL)^2 grid of distances from each cell centre to the nearest rock pixel (px / 2, 0 = in rock).
// Everything drawn as rock (footprint + the lifted wall top) counts as rock. The game collides against it and runs
// its enemy flow field on it.
const OUT = opt('--out', PREVIEW ? null : path.join(__dirname, '..', 'assets'));
if (OUT) {
  const CELL = 16, G = T / CELL;
  // chamfer distance (3-4) to rock, periodic: two rounds of forward + backward passes
  const INF = 1 << 20, dt = new Int32Array(T * T);
  for (let y = 0; y < T; y++) for (let x = 0; x < T; x++) { const i = y * T + x; dt[i] = foot[i] < 0 || topD(x, y) < 0 ? 0 : INF; }
  for (let round = 0; round < 2; round++) {
    for (let y = 0; y < T; y++) for (let x = 0; x < T; x++) { const i = y * T + x; let v = dt[i]; if (!v) continue;
      const xl = wrap(x - 1), xr = wrap(x + 1), yu = wrap(y - 1);
      v = Math.min(v, dt[y * T + xl] + 3, dt[yu * T + x] + 3, dt[yu * T + xl] + 4, dt[yu * T + xr] + 4); dt[i] = v; }
    for (let y = T - 1; y >= 0; y--) for (let x = T - 1; x >= 0; x--) { const i = y * T + x; let v = dt[i]; if (!v) continue;
      const xl = wrap(x - 1), xr = wrap(x + 1), yd = wrap(y + 1);
      v = Math.min(v, dt[y * T + xr] + 3, dt[yd * T + x] + 3, dt[yd * T + xl] + 4, dt[yd * T + xr] + 4); dt[i] = v; }
  }
  const wall = new Uint8Array(G * G), pgrid = new Uint8Array(G * G);
  for (let gy = 0; gy < G; gy++) for (let gx = 0; gx < G; gx++) {
    const i = (gy * CELL + CELL / 2) * T + gx * CELL + CELL / 2;
    wall[gy * G + gx] = Math.min(255, Math.round(dt[i] / 3 / 2));
    pgrid[gy * G + gx] = Math.min(255, Math.round(dist[i] / 2));
  }
  // palette (median cut) + Bayer-dithered indices, as forestmap.js
  const sample = []; for (let i = 0; i < T * T; i += 37) sample.push([clamp(img[i * 3]), clamp(img[i * 3 + 1]), clamp(img[i * 3 + 2])]);
  let boxes = [sample];
  while (boxes.length < 256) {
    boxes.sort((a, b) => b.length - a.length);
    const bx = boxes.shift(); if (bx.length < 2) { boxes.push(bx); break; }
    const rg = [0, 1, 2].map(k => { let lo = 255, hi = 0; for (const p of bx) { if (p[k] < lo) lo = p[k]; if (p[k] > hi) hi = p[k]; } return hi - lo; });
    const ax = rg.indexOf(Math.max(...rg)); bx.sort((a, b) => a[ax] - b[ax]);
    boxes.push(bx.slice(0, bx.length >> 1), bx.slice(bx.length >> 1));
  }
  const pal = boxes.map(b => [0, 1, 2].map(k => Math.round(b.reduce((a, p) => a + p[k], 0) / b.length)));
  while (pal.length < 256) pal.push([0, 0, 0]);
  const lut = new Int16Array(32768).fill(-1);
  const nearest = (r, g, b) => { const key = (r >> 3) << 10 | (g >> 3) << 5 | (b >> 3); if (lut[key] >= 0) return lut[key];
    let bi = 0, bd = 1e9; for (let i = 0; i < 256; i++) { const d = (pal[i][0] - r) ** 2 * 3 + (pal[i][1] - g) ** 2 * 4 + (pal[i][2] - b) ** 2 * 2; if (d < bd) { bd = d; bi = i; } } return (lut[key] = bi); };
  const BAYER = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5];
  const idx = new Uint8Array(T * T);
  for (let y = 0; y < T; y++) for (let x = 0; x < T; x++) {
    const i = y * T + x, dth = (BAYER[(y & 3) * 4 + (x & 3)] / 16 - 0.47) * 6;
    idx[i] = nearest(clamp(img[i * 3] + dth) | 0, clamp(img[i * 3 + 1] + dth) | 0, clamp(img[i * 3 + 2] + dth) | 0);
  }
  const hdr = Buffer.alloc(16); hdr.write('RSM1'); hdr.writeUInt32LE(T, 4); hdr.writeUInt32LE(CELL, 8); hdr.writeUInt32LE(0, 12);
  const pb = Buffer.alloc(768); pal.forEach((c, i) => pb.set(c, i * 3));
  fs.mkdirSync(OUT, { recursive: true });
  fs.writeFileSync(path.join(OUT, 'cave_map.dat'), Buffer.concat([hdr, pb, Buffer.from(idx), Buffer.from(pgrid), Buffer.from('RSW1'), Buffer.from(wall)]));
  let open = 0; for (const v of wall) if (v * 2 >= 16) open++;
  console.log('cave_map.dat', T, 'x', T, 'open cells', open, 'of', G * G);
  if (process.env.CAVE_WALLPNG) {   // collision check: the tile at 1/4, rock cells (< 16 px from rock) tinted red
    const S = 4, W = T / S, px = new Uint8Array(W * W * 4);
    for (let y = 0; y < W; y++) for (let x = 0; x < W; x++) { const i = (y * S) * T + x * S, c = pal[idx[i]], w = wall[Math.floor(y * S / CELL) * G + Math.floor(x * S / CELL)] * 2 < 16;
      px.set(w ? [Math.min(255, c[0] + 90), c[1] * 0.6, c[2] * 0.6, 255] : [...c, 255], (y * W + x) * 4); }
    fs.writeFileSync(process.env.CAVE_WALLPNG, R.png(px, W, W));
  }
}
