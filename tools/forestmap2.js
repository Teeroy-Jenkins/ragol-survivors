// Forest field v2 (user 2026-12-12, refinement pass): rebuilt with the Cave's tools (tools/cavemap.js) from the
// user's layout sketch: orange = wall, blue = path, green = natural scenery, yellow = tech scenery, white = floor.
//   node tools/forestmap2.js [--dvd <dir>] [--preview <dir>] [--out <dir>]
// One seamless T x T tile. A single big raised ledge (PSO Forest's pale sand stone, grass on top) straddles the
// top/bottom tile seam, so it is one long wall across neighbouring tiles. Dirt paths (the approved 2026-12-10 look)
// follow the sketch and meet the tile edges at matching points. Scenery sits on the sketch's green / yellow spots;
// the monument stands in a secluded grove on the left/right seam, off every path.
// Output (only with --out): forest_map.dat = RSM1 (palette, indices, path grid, props) + RSW1 wall grid, the same
// layout as cave_map.dat, so the game's wall collision + enemy flow field work in the Forest too.
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.resolve(__dirname, '..', '..', '..');
const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const DVD = opt('--dvd', path.join(ROOT, 'dvd'));
const PREVIEW = opt('--preview', null), OUT = opt('--out', null);
const R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js'));
const PROPS = JSON.parse(fs.readFileSync(path.join(__dirname, 'props.json'), 'utf8'));

const T = 2560, C = T / 2, CELL = 16;
const FACE_H = +(process.env.FM_FACE || 92);   // ledge face height on screen (px): lower than the Cave's 112
const PATH_HALF = 52, PATH_EDGE = 22;
// 40 deg camera (game.c CP/SP): ground depth shows at x0.643 on screen. Ground textures are read stretched by SYG
// down the screen, so they look squashed like the ground they are; 1.6 (= x0.625) keeps them seamless over T
// (T * 1.6 = 4096, a multiple of every texture height). Flat decals squash the same way; walls stay upright.
const SYG = 1.6;
// DENS (default since 2026-12-15 density pass; RS_DENS=0 = the old look): no texture pixel drawn bigger than a screen pixel, as the characters
const DENS = process.env.RS_DENS !== '0', dm = s => DENS ? Math.max(s, 1) : s;

const tex = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_forest01.xvm')));
let seed = 20261212;
const rnd = () => { seed ^= seed << 13; seed >>>= 0; seed ^= seed >>> 17; seed ^= seed << 5; seed >>>= 0; return seed / 4294967296; };
function noiseLayer(cells) {
  const cy = Math.max(1, Math.round(cells / SYG)), g = new Float32Array(cells * cy).map(() => rnd());
  const at = (x, y) => g[((y % cy + cy) % cy) * cells + ((x % cells + cells) % cells)];
  const s = t => t * t * (3 - 2 * t);
  return (px, py) => {
    const fx = px * cells / T, fy = py * cy / T, x0 = Math.floor(fx), y0 = Math.floor(fy), tx = s(fx - x0), ty = s(fy - y0);
    const a = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * tx, b = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * tx;
    return a + (b - a) * ty;
  };
}
function fbm(oct) { const ls = oct.map(([c]) => noiseLayer(c)); const tot = oct.reduce((a, [, w]) => a + w, 0); return (x, y) => ls.reduce((a, f, i) => a + f(x, y) * oct[i][1], 0) / tot; }
const ramp = (v, lo, hi) => { const t = Math.min(1, Math.max(0, (v - lo) / (hi - lo))); return t * t * (3 - 2 * t); };
const wrap = v => ((v % T) + T) % T;
const wd = d => { d = ((d % T) + T) % T; return d > C ? d - T : d; };
const samp = (t, x, y) => { const u = ((Math.floor(x) % t.w) + t.w) % t.w, v = ((Math.floor(y) % t.h) + t.h) % t.h, k = (v * t.w + u) * 4; return [t.px[k], t.px[k + 1], t.px[k + 2], t.px[k + 3]]; };
const mir = (a, n) => { a = ((Math.floor(a) % (2 * n)) + 2 * n) % (2 * n); return a < n ? a : 2 * n - 1 - a; };
const sampM = (t, x, y) => { const u = mir(x, t.w), v = mir(y, t.h), k = (v * t.w + u) * 4; return [t.px[k], t.px[k + 1], t.px[k + 2], t.px[k + 3]]; };
const lerp3 = (c, s, w) => { if (w > 0) for (let k = 0; k < 3; k++) c[k] += (s[k] - c[k]) * w; };

// ------------------------------------------------------------------ the ledge (sketch orange): one mass on the top/bottom seam
const ellipse = (cx, cy, rx, ry, rot) => (x, y) => {
  const dx = wd(x - cx), dy = wd(y - cy), c = Math.cos(rot), s = Math.sin(rot);
  const u = (c * dx + s * dy) / rx, v = (-s * dx + c * dy) / ry;
  return (Math.hypot(u, v) - 1) * Math.min(rx, ry);
};
const smin = (a, b, k) => { const h = Math.max(0, Math.min(1, 0.5 + 0.5 * (b - a) / k)); return b + (a - b) * h - k * h * (1 - h); };
const SHAPES = [
  ellipse(0.50 * T, 0.975 * T, 0.235 * T, 0.115 * T, 0),        // body
  ellipse(0.34 * T, 0.925 * T, 0.115 * T, 0.090 * T, -0.25),    // south-west lobe (sketch: bottom wall's left bulge)
  ellipse(0.66 * T, 1.035 * T, 0.125 * T, 0.085 * T, 0.2),      // north-east lobe (sketch: top wall's right part)
  ellipse(0.53 * T, 0.885 * T, 0.140 * T, 0.060 * T, 0.05),     // the bottom wall's flat top
  ellipse(0.42 * T, 1.075 * T, 0.130 * T, 0.050 * T, -0.08),    // the top wall's flat underside
];
const nWall = fbm([[10, 1], [20, 0.55], [40, 0.3], [80, 0.15]]);
const sdfRaw = (x, y) => SHAPES.reduce((d, f) => smin(d, f(x, y), 60), 1e9);
const sdf = (x, y) => sdfRaw(x, y) + (nWall(x, y) - 0.5) * 110;

// ------------------------------------------------------------------ paths (sketch blue), Catmull-Rom through points
// Edge crossings that must match: left/right y 0.10 and 0.965, top/bottom x 0.05.
const P = (a, b) => [a * T, b * T];
const LINES = [
  [P(-0.02, 0.10), P(0.012, 0.085), P(0.035, 0.05), P(0.05, -0.02)],                                         // top-left corner bend
  [P(0.05, 1.02), P(0.07, 0.95), P(0.13, 0.86), P(0.18, 0.75), P(0.20, 0.64), P(0.24, 0.565), P(0.32, 0.515),
   P(0.40, 0.50), P(0.47, 0.51), P(0.52, 0.495), P(0.575, 0.47)],                                            // bottom-left, up and east to the fork
  [P(-0.02, 0.965), P(0.03, 0.962), P(0.072, 0.945)],                                                         // left edge into the bottom-left path
  [P(0.20, 0.64), P(0.195, 0.56), P(0.18, 0.51), P(0.155, 0.49)],                                            // west spur (sketch curl) -> tech
  [P(0.575, 0.47), P(0.67, 0.355), P(0.78, 0.25), P(0.87, 0.20), P(0.95, 0.135), P(1.02, 0.10)],             // fork -> north-east -> right edge
  [P(0.575, 0.47), P(0.63, 0.48), P(0.70, 0.53), P(0.76, 0.64), P(0.83, 0.76), P(0.88, 0.83), P(0.94, 0.925), P(1.02, 0.965)],   // fork -> south-east
  [P(0.87, 0.20), P(0.85, 0.30), P(0.846, 0.45), P(0.855, 0.65), P(0.88, 0.83)],                              // east connector
  [P(0.70, 0.53), P(0.715, 0.49), P(0.725, 0.465)],                                                           // east spur -> tech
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
const MAXD = 400, dist = new Float32Array(T * T).fill(MAXD), BR = PATH_HALF + PATH_EDGE + 70;
for (const [px, py] of pts) {
  for (let y = Math.floor(py - BR); y <= py + BR; y++) { const Y = wrap(y), dy = (y + 0.5 - py) / 0.643, row = Y * T;   // width is ground depth: x0.643 on screen across an east-west path
    for (let x = Math.floor(px - BR); x <= px + BR; x++) { const dx = x + 0.5 - px, d = dx * dx + dy * dy; if (d > BR * BR) continue; const i = row + wrap(x), q = Math.sqrt(d); if (q < dist[i]) dist[i] = q; } }
}
const G = T / CELL, pgrid = new Uint8Array(G * G);
for (let gy = 0; gy < G; gy++) for (let gx = 0; gx < G; gx++) pgrid[gy * G + gx] = Math.min(255, Math.round(dist[(gy * CELL + CELL / 2) * T + gx * CELL + CELL / 2] / 2));
const pathDist = (x, y) => pgrid[Math.floor(wrap(y) / CELL) * G + Math.floor(wrap(x) / CELL)] * 2;

// ------------------------------------------------------------------ rock masks (as cavemap.js)
const foot = new Float32Array(T * T);
for (let y = 0; y < T; y++) for (let x = 0; x < T; x++) foot[y * T + x] = sdf(x, y);
const footAt = (x, y) => foot[wrap(Math.round(y)) * T + wrap(Math.round(x))];
const topD = (x, y) => footAt(x, y + FACE_H);
const solidD = (x, y) => Math.min(footAt(x, y), topD(x, y));
let warn = 0; for (const [px, py] of pts) if (solidD(px, py) < PATH_HALF) warn++;
console.log('path points inside/near the ledge:', warn, 'of', pts.length);

// ------------------------------------------------------------------ scenery (sketch green / yellow spots)
const kinds = PROPS.map((p, i) => ({ ...p, i }));
const K = n => kinds.find(k => k.name === n);
const NAT_BIG = ['prop_pillarb_0', 'prop_pillarb_1', 'prop_pillarc_0', 'prop_pillara_0', 'prop_pillara_1'].map(K);
const NAT_SMALL = ['prop_rocka_0', 'prop_rockb_0', 'prop_rockc_0'].map(K);
const TECH = ['prop_tank_0', 'prop_tank_1', 'prop_container_0', 'prop_container_1'].map(K);
const GREEN = [[0.11, 0.03], [0.26, 0.14], [0.12, 0.18], [0.03, 0.26], [0.12, 0.35], [0.29, 0.35], [0.46, 0.31], [0.42, 0.62],
  [0.36, 0.69], [0.29, 0.67], [0.73, 0.30], [0.80, 0.33], [0.81, 0.62], [0.70, 0.69], [0.96, 0.34], [0.965, 0.52], [0.975, 0.86], [0.60, 0.20]];
const YELLOW = [[0.905, 0.075], [0.91, 0.15], [0.12, 0.47], [0.09, 0.53], [0.32, 0.585], [0.755, 0.43], [0.765, 0.52]];
const MONUMENT = [0.015, 0.37];   // secluded grove on the left/right seam, between the west spur and the east connector
const placed = [], GAP = 64; let mon = null;
// 0.9.7: rockc became another PSO boulder (smaller footprint). Placement keeps the old rock's footprint so the approved
// layout stays exactly as it was; its ground shadow and the game's collision (src/props.h) use the new one.
const PLACE_FOOT = { prop_rockc_0: { rx: 46, ry: 36, ox: -16, oy: -5 } };
const pf = k => PLACE_FOOT[k.name] ? { ...k, ...PLACE_FOOT[k.name] } : k;
const fits = (k0, x, y, pathMin = PATH_HALF + PATH_EDGE + 22) => {
  const k = pf(k0);
  for (const [ox, oy] of [[0, 0], [k.rx, 0], [-k.rx, 0], [0, k.ry], [0, -k.ry]]) {
    const X = x + k.ox + ox, Y = y + k.oy + oy;
    if (pathDist(X, Y) < pathMin || solidD(X, Y) < 50) return false;
  }
  if (TECH.includes(k0) && mon) { const mx = wd(x - mon.x), my = wd(y - mon.y); if (mx * mx + my * my < 420 * 420) return false; }   // the grove stays natural
  for (const p of placed) {
    const q = pf(p.k), dx = wd(x + k.ox - p.x - q.ox), dy = wd(y + k.oy - p.y - q.oy), need = Math.max(k.rx, k.ry) + Math.max(q.rx, q.ry) + GAP;
    if (dx * dx + dy * dy < need * need) return false;
  }
  return true;
};
const put = (k, x, y, tries = 40, spread = 60, pathMin) => {
  for (let t = 0; t < tries; t++) {
    const X = x + (t ? (rnd() - 0.5) * spread * (1 + t / 10) : 0), Y = y + (t ? (rnd() - 0.5) * spread * (1 + t / 10) : 0);
    if (fits(k, X, Y, pathMin)) { placed.push({ k, x: wrap(X), y: wrap(Y) }); return placed[placed.length - 1]; }
  }
  return null;
};
mon = put(K('prop_monument_0'), MONUMENT[0] * T, MONUMENT[1] * T, 60, 40, 200);
if (!mon) console.log('warning: monument not placed');
for (const [a, b] of YELLOW) put(TECH[Math.floor(rnd() * TECH.length)], a * T, b * T);
for (const [a, b] of GREEN) {
  const p = put(NAT_BIG[Math.floor(rnd() * NAT_BIG.length)], a * T, b * T);
  if (p && rnd() < 0.6) { const ang = rnd() * 6.28; put(NAT_SMALL[Math.floor(rnd() * NAT_SMALL.length)], p.x + Math.cos(ang) * 150, p.y + Math.sin(ang) * 110, 20, 50); }
}
// the grove around the monument: a ring of trees, open toward the south so you walk in
if (mon) for (const a of [-2.6, -1.9, -1.2, -0.5, 0.25]) put(NAT_BIG[Math.floor(rnd() * NAT_BIG.length)], mon.x + Math.cos(a) * 250, mon.y + Math.sin(a) * 190, 15, 40, 120);
console.log('props', placed.length);

// ------------------------------------------------------------------ colours
const GRASS = tex[0], GRASS2 = tex[45], MOSS = tex[44], DIRT = tex[39], LITTER = tex[40], SAND = tex[36];
const STONE = tex[3], STONEG = tex[4], DGRASS = tex[35], FLOWERS = tex[22];
const nMoss = fbm([[4, 1], [8, 0.5], [16, 0.25]]), nDirt = fbm([[3, 1], [6, 0.6], [24, 0.3]]);
const nLit = fbm([[5, 1], [10, 0.5], [32, 0.25]]), nShade = fbm([[4, 1], [8, 0.6]]), nG2 = fbm([[6, 1], [12, 0.5]]);
const nEdge = fbm([[40, 1], [80, 0.5]]), nPathMix = fbm([[10, 1], [20, 0.5]]);
const PATH_THIN = 0.7, nWidth = fbm([[7, 1], [14, 0.5]]), nRag = fbm([[6, 1], [12, 0.4]]), nTuft = fbm([[160, 1], [320, 0.6]]);
const nFace = fbm([[30, 1], [60, 0.5]]), nTop = fbm([[8, 1], [16, 0.6], [32, 0.3]]), nApron = fbm([[20, 1], [40, 0.5]]);
const halfAt = (x, y) => PATH_HALF * PATH_THIN * (0.8 + 0.35 * ramp(nWidth(x, y), 0.25, 0.75));
const ragAt = (x, y) => 0.45 + 0.55 * ramp(nRag(x, y), 0.35, 0.65);
const sampTurned = (t, x, y) => samp(t, -1 - Math.floor(y), Math.floor(x));
function bombed(t, cells, sd, turned = true) {
  let st = sd >>> 0; const r = () => { st ^= st << 13; st >>>= 0; st ^= st >>> 17; st ^= st << 5; st >>>= 0; return st / 4294967296; };
  const sz = T / cells, pt = [];
  for (let i = 0; i < cells * cells; i++) pt.push({ x: (i % cells + 0.15 + 0.7 * r()) * sz, y: (Math.floor(i / cells) + 0.15 + 0.7 * r()) * sz,
    ox: Math.floor(r() * t.w), oy: Math.floor(r() * t.h), m: r() < 0.5 });
  const wx = fbm([[24, 1], [48, 0.5]]), wy = fbm([[24, 1], [48, 0.5]]), BAND = 26;
  const at = (p, x, y) => (turned ? sampTurned : samp)(t, (p.m ? -x : x) + p.ox, y * SYG + p.oy);
  return (x, y) => {
    const qx = x + (wx(x, y) - 0.5) * 70, qy = y + (wy(x, y) - 0.5) * 70, cx = Math.floor(qx / sz), cy = Math.floor(qy / sz);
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
const grassB = bombed(GRASS, 14, 0x6a5e1), grass2B = bombed(GRASS2, 11, 0x2b77c3), stoneB = bombed(STONE, 9, 0x7731d, false), topB = bombed(GRASS, 10, 0x19c3f);
const img = new Float32Array(T * T * 3);
for (let y = 0; y < T; y++) for (let x = 0; x < T; x++) {
  const i = y * T + x, fd = foot[i], td = topD(x, y);
  let c;
  if (td < 0) {   // ledge top: grass with darker clumps and flowers, sunlit; the lip right at the rim brighter
    c = topB(x, y).slice(0, 3);
    lerp3(c, samp(tex[46], x, y * SYG), ramp(nTop(x, y), 0.42, 0.6) * 0.6);
    lerp3(c, samp(FLOWERS, x * 1.2, y * 1.2 * SYG), ramp(nTop(x * 1.9, y * 1.9), 0.62, 0.72) * 0.5);
    for (let q = 0; q < 3; q++) c[q] *= [1.4, 1.42, 1.15][q];
    // the stone lip around the top (seen from above): pale sand stone, ragged where grass grows over it
    const lipW = 12 + 12 * nFace(x * 3, y * 3), lip = 1 - ramp(-td, lipW - 3, lipW + 3);
    if (lip > 0) { const st = stoneB(x, y).slice(0, 3); for (let q = 0; q < 3; q++) st[q] *= 1.45 - 0.3 * Math.max(0, 1 + td / 4); lerp3(c, st, lip); }
  } else if (fd < 0) {   // ledge face: PSO's pale sand stone, soft vertical strata, grass hanging over the lip
    let v = 0; while (v < FACE_H + 4 && topD(x, y - v) >= 0) v++;
    const ft = Math.min(1, v / FACE_H), sx = x + (nFace(x, y) - 0.5) * 30;
    c = sampM(STONE, sx * dm(0.8), v * dm(0.55) + sx * 0.15).slice(0, 3);
    // PSO's grass-to-sand edge texture (tex 4) flipped so the grass sits on top: the overhang
    const g = sampM(STONEG, sx * dm(0.9), 255 - v * 1.6);
    const hang = (1 - ramp(v, 8, 24 + 30 * nFace(x * 2, 0))) * ramp(nTop(x, 0), 0.3, 0.55);
    lerp3(c, g, hang * 0.7);
    const streak = 0.9 + 0.2 * (nFace(x * 6, 7) - 0.5);
    const k = (v < 3 ? 1.5 : 1.38 - 0.5 * Math.pow(ft, 1.1)) * streak; for (let q = 0; q < 3; q++) c[q] *= k;
  } else {   // floor: the approved grass + path, a pale sand apron where the ledge meets the ground (reference shot 1)
    c = grassB(x, y).slice(0, 3);
    lerp3(c, grass2B(x, y), ramp(nG2(x, y), 0.5, 0.7) * 0.7);
    lerp3(c, samp(MOSS, x, y * SYG), ramp(nMoss(x, y), 0.55, 0.7) * 0.5);
    lerp3(c, samp(LITTER, x, y * SYG), ramp(nLit(x, y), 0.6, 0.72) * 0.6);
    lerp3(c, samp(DIRT, x, y * SYG), ramp(nDirt(x, y), 0.66, 0.76) * 0.6);
    const ap = 1 - ramp(fd + (nApron(x, y) - 0.5) * 50, 10, 70);
    lerp3(c, stoneB(x, y), ap * 0.8);
    const half = halfAt(x, y), rag = ragAt(x, y);
    const d = dist[i] + (nEdge(x, y) - 0.5) * (10 + 30 * rag) + (nTuft(x, y) - 0.5) * 46 * rag;
    const pw = 1 - ramp(d, half - 2 - 4 * rag, half + 5 + PATH_EDGE * rag);
    if (pw > 0) {
      const pm = nPathMix(x, y), sand = samp(SAND, x, y * SYG), dirt = samp(DIRT, x, y * SYG), lit = samp(LITTER, x, y * SYG);
      const pc = [0, 1, 2].map(k => sand[k] * (0.45 + 0.3 * pm) + dirt[k] * (0.55 - 0.3 * pm));
      lerp3(pc, lit, ramp(nLit(x * 1.7, y * 1.7), 0.62, 0.7) * 0.35);
      const rut = Math.exp(-Math.pow((d - (half - 9)) / 5, 2)) * 0.16;
      for (let k = 0; k < 3; k++) c[k] += (pc[k] * (1 - rut) - c[k]) * pw;
    }
    // contact shadow at the ledge foot + the ledge's drop shadow (light from the upper left)
    const seam = topD(x, y) < 6 && footAt(x, y) > 0 ? 0.35 * (1 - ramp(topD(x, y), 0, 6)) : 0;
    for (let q = 0; q < 3; q++) c[q] *= 1 - seam;
    const ao = 1 - 0.42 * Math.exp(-Math.max(0, fd) / 22) - 0.22 * Math.exp(-Math.max(0, footAt(x - 16, y - 20)) / 36);
    for (let q = 0; q < 3; q++) c[q] *= ao;
  }
  const sh = 0.8 + 0.3 * nShade(x, y), o = i * 3;
  img[o] = c[0] * sh; img[o + 1] = c[1] * sh; img[o + 2] = c[2] * sh;
}
// stamps: bushes on the ledge rim (sketch: green on the orange), ferns at its foot, leaves + plants on the floor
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
    const gy = dy * SYG, u = (co * dx + si * gy) / sc + t.w / 2, v = (-si * dx + co * gy) / sc + t.h / 2;
    if (u < 0 || v < 0 || u >= t.w || v >= t.h) continue;
    const k = (Math.floor(v) * t.w + Math.floor(u)) * 4, ed = Math.min(u, v, t.w - u, t.h - v) / (t.w * 0.15), al = t.px[k + 3] / 255 * Math.min(1, ed); if (al < 0.1) continue;
    const X = wrap(Math.round(cx + dx)), Y = wrap(Math.round(cy + dy)), o = (Y * T + X) * 3, o2 = (wrap(Y + 3) * T + wrap(X + 3)) * 3;
    if (plantHidden(Math.round(cx + dx), Math.round(cy + dy), cy, rim)) continue;
    for (let q = 0; q < 3; q++) img[o2 + q] *= 1 - 0.3 * al;
    for (let q = 0; q < 3; q++) img[o + q] += (t.px[k + q] * dark - img[o + q]) * al;
  }
}
const BUSH = [tex[32], tex[47], tex[41]], FERN = tex[31];
let nRim = 0, nFoot = 0;
for (let n = 0; n < 60000 && nRim < 110; n++) {   // ledge rim: bushes sitting on the top's edge (both north and south rims)
  const x = rnd() * T, y = rnd() * T, td = topD(x, y);
  if (td > -4 || td < -40) continue;
  const t = BUSH[Math.floor(rnd() * 2)];
  stamp(t, x, y, 0.3 + 0.25 * rnd(), rnd() * 6.28, 0.75 + 0.25 * rnd(), true); nRim++;
}
for (let n = 0; n < 60000 && nFoot < 90; n++) {   // ledge foot: ferns + bushes on the sand apron
  const x = rnd() * T, y = rnd() * T, fd = footAt(x, y);
  if (fd < 4 || fd > 26 || topD(x, y) < 6 || pathDist(x, y) < PATH_HALF + 10) continue;
  const fern = rnd() < 0.45, t = fern ? FERN : BUSH[Math.floor(rnd() * 2)];
  stamp(t, x, y, fern ? 0.22 + 0.12 * rnd() : 0.26 + 0.18 * rnd(), fern ? (rnd() - 0.5) * 1.2 : rnd() * 6.28, 0.7 + 0.25 * rnd()); nFoot++;
}
for (const p of placed) {   // undergrowth around the natural scenery
  if (!NAT_BIG.includes(p.k)) continue;
  for (let j = 0; j < 3; j++) { const a = rnd() * 6.28, r = Math.max(p.k.rx, p.k.ry) + 20 + rnd() * 40;
    const x = p.x + p.k.ox + Math.cos(a) * r, y = p.y + p.k.oy + Math.sin(a) * r * 0.7;
    if (pathDist(x, y) < PATH_HALF + 10 || solidD(x, y) < 10) continue;
    const fern = rnd() < 0.5; stamp(fern ? FERN : BUSH[0], x, y, fern ? 0.2 + 0.1 * rnd() : 0.22 + 0.12 * rnd(), fern ? (rnd() - 0.5) : rnd() * 6.28, 0.7 + 0.2 * rnd()); }
}
for (const [t, s0, s1, count] of [[tex[6], 0.25, 0.45, 140], [tex[7], 0.25, 0.4, 140], [tex[31], 0.3, 0.5, 60], [tex[47], 0.35, 0.55, 60]]) for (let n = 0; n < count; n++) {
  const cx = rnd() * T, cy = rnd() * T; if (pathDist(cx, cy) < PATH_HALF + 10 || solidD(cx, cy) < 8) continue;
  stamp(t, cx, cy, s0 + (s1 - s0) * rnd(), rnd() * 6.28, 0.65 + 0.35 * rnd());
}
{ let st = 0x51ed27; const r = () => { st ^= st << 13; st >>>= 0; st ^= st >>> 17; st ^= st << 5; st >>>= 0; return st / 4294967296; };
  const EDGE = [[tex[6], 0.12, 0.26, 5], [tex[7], 0.12, 0.24, 5], [tex[31], 0.14, 0.26, 1], [tex[47], 0.16, 0.3, 1]], tot = 12;
  let placedN = 0;
  for (let n = 0; n < 9000 && placedN < 950; n++) {
    const p = pts[Math.floor(r() * pts.length)], cx = p[0] + (r() - 0.5) * 110, cy = p[1] + (r() - 0.5) * 110;
    const X = wrap(Math.round(cx)), Y = wrap(Math.round(cy)), dd = dist[Y * T + X], h = halfAt(X, Y);
    const mid = r() < 0.05;
    if (mid ? dd > h - 6 : Math.abs(dd - h - 5) > 6 + 8 * ragAt(X, Y)) continue;
    let pick = r() * tot, e = EDGE[0]; for (const c of EDGE) { if ((pick -= c[3]) < 0) { e = c; break; } }
    if (mid && e[3] < 2) continue;
    stamp(e[0], cx, cy, e[1] + (e[2] - e[1]) * r(), r() * 6.28, 0.75 + 0.3 * r()); placedN++;
  } }
for (const p of placed) {   // prop shadows
  const cx = p.x + p.k.ox + 6, cy = p.y + p.k.oy + 5, rx = p.k.rx * 1.25 + 10, ry = p.k.ry * 1.35 + 8;
  for (let y = Math.floor(cy - ry); y <= cy + ry; y++) for (let x = Math.floor(cx - rx); x <= cx + rx; x++) {
    const e = Math.pow((x - cx) / rx, 2) + Math.pow((y - cy) / ry, 2); if (e >= 1) continue;
    const k = 1 - 0.5 * ramp(1 - e, 0, 0.6), o = (wrap(y) * T + wrap(x)) * 3; for (let q = 0; q < 3; q++) img[o + q] *= k;
  }
}
// final look (the game used to calm the Forest palette at load: 30% toward grey, 25% darker; baked in here now)
{ const m = [0, 0, 0]; for (let i = 0; i < T * T; i++) for (let k = 0; k < 3; k++) m[k] += img[i * 3 + k] / (T * T);
  for (let i = 0; i < T * T; i++) { for (let k = 0; k < 3; k++) img[i * 3 + k] = (m[k] + (img[i * 3 + k] - m[k]) * 0.72) * 0.8;
    const r = img[i * 3], g = img[i * 3 + 1], b = img[i * 3 + 2], l = (r * 3 + g * 6 + b) / 10;
    img[i * 3] = (r * 0.7 + l * 0.3) * 0.75; img[i * 3 + 1] = (g * 0.7 + l * 0.3) * 0.75; img[i * 3 + 2] = (b * 0.7 + l * 0.3) * 0.75; } }

// Ultimate (env ULT=1, ULTIMATE_PLAN.md Task 5; user 2026-12-20: "it's the same area, but it's sunset"): low warm sun.
// Lit surfaces warm to orange-gold, shade cools to violet-blue (a multiply, so greens stay green).
if (process.env.ULT) for (let i = 0; i < T * T; i++) {
  const r = img[i * 3], g = img[i * 3 + 1], b = img[i * 3 + 2], l = (r * 3 + g * 6 + b) / 10, hi = Math.min(1, l / 110);
  const sun = [1.3, 0.98, 0.7], shade = [0.86, 0.8, 1.08];   // multiply the colour: greens stay green, lit tops warm, shade cool
  for (let k = 0; k < 3; k++) img[i * 3 + k] *= (shade[k] + (sun[k] - shade[k]) * hi) * 0.95;
}

// ------------------------------------------------------------------ previews
const clamp = v => v < 0 ? 0 : v > 255 ? 255 : v;
if (PREVIEW) {
  fs.mkdirSync(PREVIEW, { recursive: true });
  const A = require('./atlaslib.js'), atlas = A.read(fs.readFileSync(path.join(__dirname, '..', 'assets', 'sprites.dat')));
  const spr = {}; for (const s of atlas.sprites) if (/^prop_|^pl_A_0$|^en_booma_0_0$|^en_savagewolf_0_0$/.test(s.name)) spr[s.name] = { s, px: A.rgba(atlas, s) };
  const view = (x0, y0, W, H, S, name, opts = {}) => {
    const w = Math.floor(W / S), h = Math.floor(H / S), px = new Uint8Array(w * h * 4);
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
      const X = wrap(x0 + x * S), Y = wrap(y0 + y * S), i = (Y * T + X) * 3, o = (y * w + x) * 4;
      px[o] = clamp(img[i]); px[o + 1] = clamp(img[i + 1]); px[o + 2] = clamp(img[i + 2]); px[o + 3] = 255;
      if (opts.grid && (Math.abs(wd(x0 + x * S)) < S || Math.abs(wd(y0 + y * S)) < S)) { px[o] = 255; px[o + 1] = 40; px[o + 2] = 40; }
    }
    const blit = (sp, wx, wy) => { if (!sp) return; const { s, px: q } = sp;
      for (let j = 0; j < s.h; j += S) for (let i = 0; i < s.w; i += S) { const k = (j * s.w + i) * 4; if (q[k + 3] < 128) continue;
        let rx = wrap(wx - s.ax + i - x0), ry = wrap(wy - s.ay + j - y0); if (rx >= W + 300) rx -= T; if (ry >= H + 300) ry -= T;
        const X = Math.floor(rx / S), Y = Math.floor(ry / S); if (X < 0 || Y < 0 || X >= w || Y >= h) continue;
        px.set([q[k], q[k + 1], q[k + 2], 255], (Y * w + X) * 4); } };
    const list = placed.map(p => ({ sp: spr[p.k.name], x: p.x, y: p.y }));
    for (const e of opts.extra || []) list.push(e);
    const ry = y => { let r = wrap(y - y0); if (r >= H + 300) r -= T; return r; }; list.sort((a, b) => ry(a.y) - ry(b.y));
    for (const e of list) blit(e.sp, e.x, e.y);
    fs.writeFileSync(path.join(PREVIEW, name), R.png(px, w, h));
  };
  view(0, 0, T, T, 4, 'forest2_tile.png');
  view(-C, -C, 2 * T, 2 * T, 8, 'forest2_tiled_2x2.png', { grid: true });
  const v = (fx, fy, name) => { const x0 = Math.round(fx * T - 427), y0 = Math.round(fy * T - 240);
    view(x0, y0, 854, 480, 1, name, { extra: [{ sp: spr.pl_A_0, x: x0 + 427, y: y0 + 260 }, { sp: spr.en_booma_0_0, x: x0 + 300, y: y0 + 330 }] }); };
  v(0.42, 0.80, 'forest2_view_ledge_south.png');
  v(0.45, 0.12, 'forest2_view_ledge_north.png');
  v(0.02, 0.40, 'forest2_view_monument.png');
  v(0.62, 0.45, 'forest2_view_fork.png');
  v(0.86, 0.17, 'forest2_view_tech.png');
  // the sketch's colour code drawn back over the result (1/4): wall / path / props
  { const S = 4, W = T / S, px = new Uint8Array(W * W * 4);
    for (let y = 0; y < W; y++) for (let x = 0; x < W; x++) { const X = x * S, Y = y * S, o = (y * W + x) * 4;
      let c = [255, 255, 255]; if (solidD(X, Y) < 0) c = [245, 130, 40]; else if (dist[Y * T + X] < 22) c = [70, 70, 210];
      px.set([...c, 255], o); }
    for (const p of placed) { const col = /tank|container/.test(p.k.name) ? [250, 230, 0] : /monument/.test(p.k.name) ? [200, 0, 200] : [40, 170, 70];
      for (let j = -6; j <= 6; j++) for (let i = -8; i <= 8; i++) if (i * i / 64 + j * j / 36 <= 1) { const X = wrap(Math.round(p.x / S) + i) % W, Y = (Math.round(p.y / S) + j + W) % W; px.set([...col, 255], (Y * W + X) * 4); } }
    fs.writeFileSync(path.join(PREVIEW, 'forest2_layout.png'), R.png(px, W, W)); }
  console.log('previews in', PREVIEW);
}
// ------------------------------------------------------------------ game file: RSM1 (+ props) + RSW1, as cave_map.dat
if (OUT) {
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
  const wall = new Uint8Array(G * G);
  for (let gy = 0; gy < G; gy++) for (let gx = 0; gx < G; gx++) wall[gy * G + gx] = Math.min(255, Math.round(dt[(gy * CELL + CELL / 2) * T + gx * CELL + CELL / 2] / 3 / 2));
  const sample = []; for (let i = 0; i < T * T; i += 37) sample.push([clamp(img[i * 3]), clamp(img[i * 3 + 1]), clamp(img[i * 3 + 2])]);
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
  const BAYER = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5], idx = new Uint8Array(T * T);
  for (let y = 0; y < T; y++) for (let x = 0; x < T; x++) { const i = y * T + x, d = (BAYER[(y & 3) * 4 + (x & 3)] / 16 - 0.47) * 6;
    idx[i] = nearest(clamp(img[i * 3] + d) | 0, clamp(img[i * 3 + 1] + d) | 0, clamp(img[i * 3 + 2] + d) | 0); }
  const hdr = Buffer.alloc(16); hdr.write('RSM1'); hdr.writeUInt32LE(T, 4); hdr.writeUInt32LE(CELL, 8); hdr.writeUInt32LE(placed.length, 12);
  const pb = Buffer.alloc(768); pal.forEach((c, i) => pb.set(c, i * 3));
  const pr = Buffer.alloc(placed.length * 6); placed.forEach((p, i) => { pr.writeUInt16LE(p.k.i, i * 6); pr.writeUInt16LE(Math.round(p.x) % T, i * 6 + 2); pr.writeUInt16LE(Math.round(p.y) % T, i * 6 + 4); });
  fs.mkdirSync(OUT, { recursive: true });
  fs.writeFileSync(path.join(OUT, 'forest_map.dat'), Buffer.concat([hdr, pb, Buffer.from(idx), Buffer.from(pgrid), pr, Buffer.from('RSW1'), Buffer.from(wall)]));
  let open = 0; for (const v of wall) if (v * 2 >= 16) open++;
  console.log('forest_map.dat', T, 'props', placed.length, 'open cells', open, 'of', G * G);
}
