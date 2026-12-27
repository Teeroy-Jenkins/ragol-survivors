// Bakes the Forest field (user 2026-12-09): one seamless T x T tile that the game repeats forever.
//   node tools/forestmap.js [--dvd <dir>] [--out assets] [--preview]
// Inside each tile a winding dirt path makes a closed loop; four connector paths leave the loop and meet the
// tile edges at their midpoints, so neighbouring tiles join up into one path network. Scenery obstacles
// (tools/props.json from tools/sprites.js PROP_DEFS) are placed off the paths with room to walk between them,
// with a soft shadow baked into the ground under each. Textures = PSO Forest 1 map textures (personal use only).
//
// Output assets/forest_map.dat ("RSM1"):
//   u32 magic, u32 T, u32 cell (path-distance grid cell px), u32 nprops
//   256 x 3 palette (RGB)
//   T*T u8 pixel indices
//   (T/cell)^2 u8 distance from the cell centre to the nearest path centre line, in px / 2 (255 = far)
//   nprops x { u16 kind (g_prop_kinds index), u16 x, u16 y }   (tile coordinates of the sprite anchor)
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.resolve(__dirname, '..', '..', '..');
const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const DVD = opt('--dvd', path.join(ROOT, 'dvd'));
const OUT = opt('--out', path.join(__dirname, '..', 'assets'));
const R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js'));
const PROPS = JSON.parse(fs.readFileSync(path.join(__dirname, 'props.json'), 'utf8'));

const T = 2560, CELL = 16;
const PATH_HALF = 52, PATH_EDGE = 22;   // dirt core half width, then a soft grassy edge

const tex = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_forest01.xvm')));
let seed = 20261209;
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
const samp = (t, x, y) => { const u = ((Math.floor(x) % t.w) + t.w) % t.w, v = ((Math.floor(y) % t.h) + t.h) % t.h, k = (v * t.w + u) * 4; return [t.px[k], t.px[k + 1], t.px[k + 2], t.px[k + 3]]; };

// ------------------------------------------------------------------ path centre lines
const C = T / 2, pts = [];
const loopR = th => 700 + 150 * Math.sin(2 * th + 0.7) + 95 * Math.sin(3 * th + 2.1) + 45 * Math.sin(5 * th + 0.3);
for (let i = 0; i < 2400; i++) { const th = i / 2400 * 2 * Math.PI, r = loopR(th); pts.push([C + Math.cos(th) * r, C + Math.sin(th) * r]); }
// connectors: from the loop at angle 0 / 90 / 180 / 270 deg out to the tile edge midpoint, wiggling (0 at both ends)
for (const [th, ex, ey, amp] of [[0, T, C, 70], [Math.PI, 0, C, -60], [Math.PI / 2, C, T, 80], [-Math.PI / 2, C, 0, -65]]) {
  const sx = C + Math.cos(th) * loopR(th), sy = C + Math.sin(th) * loopR(th), len = Math.hypot(ex - sx, ey - sy), n = Math.ceil(len / 2);
  const nx = -(ey - sy) / len, ny = (ex - sx) / len;
  for (let i = 0; i <= n; i++) { const t = i / n, w = Math.sin(Math.PI * t) * amp * Math.sin(Math.PI * t * 1.5 + 0.4); pts.push([sx + (ex - sx) * t + nx * w, sy + (ey - sy) * t + ny * w]); }
}
// distance field to the nearest centre line point (stamped, wrapping), px
const MAXD = 400;
const dist = new Float32Array(T * T).fill(MAXD);
const BR = PATH_HALF + PATH_EDGE + 70;
for (const [px, py] of pts) {
  const x0 = Math.floor(px - BR), y0 = Math.floor(py - BR);
  for (let y = y0; y <= py + BR; y++) { const Y = wrap(y), dy = y + 0.5 - py, row = Y * T;
    for (let x = x0; x <= px + BR; x++) { const dx = x + 0.5 - px, d = dx * dx + dy * dy; if (d > BR * BR) continue; const i = row + wrap(x); const q = Math.sqrt(d); if (q < dist[i]) dist[i] = q; } }
}
// coarse grid for the game (crates, props, portal, spawn spots), computed exactly at cell centres
const G = T / CELL, grid = new Uint8Array(G * G);
for (let gy = 0; gy < G; gy++) for (let gx = 0; gx < G; gx++) {
  const cx = gx * CELL + CELL / 2, cy = gy * CELL + CELL / 2; let best = 1e9;
  for (const [px, py] of pts) { let dx = Math.abs(cx - px), dy = Math.abs(cy - py); dx = Math.min(dx, T - dx); dy = Math.min(dy, T - dy); if (dx < 520 && dy < 520) best = Math.min(best, dx * dx + dy * dy); }
  grid[gy * G + gx] = Math.min(255, Math.round(Math.sqrt(best) / 2));
}
const pathDist = (x, y) => grid[Math.floor(wrap(y) / CELL) * G + Math.floor(wrap(x) / CELL)] * 2;

// ------------------------------------------------------------------ scenery placement
// jittered grid; clearings (low-frequency noise) stay empty so fights have room; no prop on or near a path;
// gaps between props at least GAP px so you (and the horde) can pass between them
const nClear = fbm([[3, 1], [6, 0.5]]), GAP = 70, placed = [];
const kinds = PROPS.map((p, i) => ({ ...p, i })).filter(p => p.col);
const big = kinds.filter(k => k.rx >= 40), small = kinds.filter(k => k.rx < 40);
const fits = (k, x, y) => {
  const r = Math.max(k.rx, k.ry);
  // the footprint and a margin stay off the path (check the ellipse edge points too)
  for (const [ox, oy] of [[0, 0], [k.rx, 0], [-k.rx, 0], [0, k.ry], [0, -k.ry]]) if (pathDist(x + k.ox + ox, y + k.oy + oy) < PATH_HALF + PATH_EDGE + 26) return false;
  for (const p of placed) {
    let dx = Math.abs(x + k.ox - (p.x + p.k.ox)), dy = Math.abs(y + k.oy - (p.y + p.k.oy)); dx = Math.min(dx, T - dx); dy = Math.min(dy, T - dy);
    const need = r + Math.max(p.k.rx, p.k.ry) + GAP; if (dx * dx + dy * dy < need * need) return false;
  }
  return true;
};
const STEP = 230;
for (let gy = 0; gy < T / STEP; gy++) for (let gx = 0; gx < T / STEP; gx++) {
  const x = gx * STEP + rnd() * STEP, y = gy * STEP + rnd() * STEP;
  if (nClear(x, y) > 0.56 || rnd() < 0.3) continue;
  const pool = rnd() < 0.55 ? big : small, k = pool[Math.floor(rnd() * pool.length)];
  if (fits(k, x, y)) placed.push({ k, x: wrap(x), y: wrap(y) });
}
// a few small rocks hugging the bigger props (looks grown, still passable)
for (const p of [...placed]) if (rnd() < 0.35) {
  const k = small[Math.floor(rnd() * small.length)], a = rnd() * 2 * Math.PI, d = Math.max(p.k.rx, p.k.ry) + Math.max(k.rx, k.ry) + GAP + 8;
  const x = p.x + Math.cos(a) * d, y = p.y + Math.sin(a) * d * 0.8;
  if (fits(k, x, y)) placed.push({ k, x: wrap(x), y: wrap(y) });
}
// the monument is unique (one per tile), then half of the rest go, picked at random so the spread stays even
// (user 2026-12-10: half as many obstacles)
{ const n0 = placed.length; let mon = 0;
  for (let i = 0; i < placed.length; i++) if (/monument/.test(placed[i].k.name) && mon++) placed.splice(i--, 1);
  const keep = Math.round(n0 / 2);
  while (placed.length > keep) { const i = Math.floor(rnd() * placed.length); if (/monument/.test(placed[i].k.name)) continue; placed.splice(i, 1); }
  if (!mon) console.log('warning: no monument placed'); }
console.log('props placed', placed.length, placed.filter(p => /monument/.test(p.k.name)).length, 'monument');

// ------------------------------------------------------------------ ground colours
const GRASS = tex[0], MOSS = tex[44], DIRT = tex[39], LITTER = tex[40], SAND = tex[36], GRASS2 = tex[45];
const nMoss = fbm([[4, 1], [8, 0.5], [16, 0.25]]), nDirt = fbm([[3, 1], [6, 0.6], [24, 0.3]]);
const nLit = fbm([[5, 1], [10, 0.5], [32, 0.25]]), nShade = fbm([[4, 1], [8, 0.6]]), nG2 = fbm([[6, 1], [12, 0.5]]);
const nEdge = fbm([[40, 1], [80, 0.5]]), nPathMix = fbm([[10, 1], [20, 0.5]]);
// path look (user 2026-12-10): ~30% thinner than PATH_HALF, the width varying along the way but never wide, rough
// edges everywhere (rougher in stretches) with grass tufts breaking in, and leaves + litter strewn over the edges
const PATH_THIN = 0.7, nWidth = fbm([[7, 1], [14, 0.5]]), nRag = fbm([[6, 1], [12, 0.4]]), nTuft = fbm([[160, 1], [320, 0.6]]);
const halfAt = (x, y) => PATH_HALF * PATH_THIN * (0.8 + 0.35 * ramp(nWidth(x, y), 0.25, 0.75));
const ragAt = (x, y) => 0.45 + 0.55 * ramp(nRag(x, y), 0.35, 0.65);
// the grass textures carry baked brown clumps lit from one side: turned a quarter so they read lit from the top
// (user 2026-12-10 picked this turn from the four)
const sampTurned = (t, x, y) => samp(t, -1 - Math.floor(y), Math.floor(x));
// break up the 256 px grass repeat (user 2026-12-10): the tile is cut into wavy jittered regions (Voronoi, periodic
// over T); each region reads the grass at its own random offset, some mirrored left/right (keeps the top light),
// and neighbouring regions cross-fade over a short band. Own RNG so prop and decal placement stay as they were.
function bombed(t, cells, sd) {
  let st = sd >>> 0; const r = () => { st ^= st << 13; st >>>= 0; st ^= st >>> 17; st ^= st << 5; st >>>= 0; return st / 4294967296; };
  const sz = T / cells, pt = [];
  for (let i = 0; i < cells * cells; i++) pt.push({ x: (i % cells + 0.15 + 0.7 * r()) * sz, y: (Math.floor(i / cells) + 0.15 + 0.7 * r()) * sz,
    ox: Math.floor(r() * t.w), oy: Math.floor(r() * t.h), m: r() < 0.5 });
  const wx = fbm([[24, 1], [48, 0.5]]), wy = fbm([[24, 1], [48, 0.5]]), BAND = 26;
  const at = (p, x, y) => sampTurned(t, (p.m ? -x : x) + p.ox, y + p.oy);
  return (x, y) => {
    const qx = x + (wx(x, y) - 0.5) * 70, qy = y + (wy(x, y) - 0.5) * 70, cx = Math.floor(qx / sz), cy = Math.floor(qy / sz);
    let d1 = 1e9, d2 = 1e9, p1 = null, p2 = null;
    for (let j = -1; j <= 1; j++) for (let i = -1; i <= 1; i++) {
      const gx = cx + i, gy = cy + j, p = pt[(((gy % cells) + cells) % cells) * cells + (((gx % cells) + cells) % cells)];
      const dx = p.x + (gx - (((gx % cells) + cells) % cells)) * sz - qx, dy = p.y + (gy - (((gy % cells) + cells) % cells)) * sz - qy, d = Math.hypot(dx, dy);
      if (d < d1) { d2 = d1; p2 = p1; d1 = d; p1 = p; } else if (d < d2) { d2 = d; p2 = p; }
    }
    const s1 = at(p1, x, y), w = 0.5 * (1 - ramp(d2 - d1, 0, BAND));
    if (w <= 0.001) return s1;
    const s2 = at(p2, x, y); return [0, 1, 2, 3].map(k => s1[k] + (s2[k] - s1[k]) * w);
  };
}
const grassB = bombed(GRASS, 14, 0x6a5e1), grass2B = bombed(GRASS2, 11, 0x2b77c3);
const img = new Float32Array(T * T * 3);
for (let y = 0; y < T; y++) for (let x = 0; x < T; x++) {
  let c = grassB(x, y).slice(0, 3);
  const mix = (t, w, smp = samp) => { if (w <= 0) return; const s = smp(t, x, y); for (let k = 0; k < 3; k++) c[k] += (s[k] - c[k]) * w; };
  mix(GRASS2, ramp(nG2(x, y), 0.5, 0.7) * 0.7, (t, X, Y) => grass2B(X, Y));
  mix(MOSS, ramp(nMoss(x, y), 0.55, 0.7) * 0.5);
  mix(LITTER, ramp(nLit(x, y), 0.6, 0.72) * 0.6);
  mix(DIRT, ramp(nDirt(x, y), 0.66, 0.76) * 0.6);
  // the path: packed dirt + sand, ragged grassy edge, a darker rut line along each side
  const half = halfAt(x, y), rag = ragAt(x, y);
  const d = dist[y * T + x] + (nEdge(x, y) - 0.5) * (10 + 30 * rag) + (nTuft(x, y) - 0.5) * 46 * rag;
  const pw = 1 - ramp(d, half - 2 - 4 * rag, half + 5 + PATH_EDGE * rag);
  if (pw > 0) {
    const pm = nPathMix(x, y), sand = samp(SAND, x, y), dirt = samp(DIRT, x, y), lit = samp(LITTER, x, y);
    const pc = [0, 1, 2].map(k => sand[k] * (0.45 + 0.3 * pm) + dirt[k] * (0.55 - 0.3 * pm));
    const leaf = ramp(nLit(x * 1.7, y * 1.7), 0.62, 0.7) * 0.35;
    for (let k = 0; k < 3; k++) pc[k] += (lit[k] - pc[k]) * leaf;
    const rut = Math.exp(-Math.pow((d - (half - 9)) / 5, 2)) * 0.16;
    for (let k = 0; k < 3; k++) c[k] += (pc[k] * (1 - rut) - c[k]) * pw;
  }
  { const e = Math.exp(-Math.pow((d - half - 4) / 14, 2)) * ramp(nLit(x * 3.1, y * 3.1), 0.4, 0.62) * 0.55;
    if (e > 0) { const lit = samp(LITTER, x * 1.3, y * 1.3); for (let k = 0; k < 3; k++) c[k] += (lit[k] * 0.85 - c[k]) * e; } }
  const sh = 0.8 + 0.3 * nShade(x, y);
  const o = (y * T + x) * 3; img[o] = c[0] * sh; img[o + 1] = c[1] * sh; img[o + 2] = c[2] * sh;
}
// decals (leaves, plants) off the path, wrapped
const DECALS = [[tex[6], 0.25, 0.45, 160], [tex[7], 0.25, 0.4, 160], [tex[31], 0.3, 0.5, 70], [tex[47], 0.35, 0.55, 70]];
function stamp(t, cx, cy, sc, a, dark) {
  const co = Math.cos(a), si = Math.sin(a), half = Math.ceil(Math.max(t.w, t.h) * sc * 0.75);
  for (let dy = -half; dy <= half; dy++) for (let dx = -half; dx <= half; dx++) {
    const u = (co * dx + si * dy) / sc + t.w / 2, v = (-si * dx + co * dy) / sc + t.h / 2;
    if (u < 0 || v < 0 || u >= t.w || v >= t.h) continue;
    const k = (Math.floor(v) * t.w + Math.floor(u)) * 4, al = t.px[k + 3] / 255; if (al < 0.1) continue;
    const X = wrap(Math.round(cx + dx)), Y = wrap(Math.round(cy + dy)), o = (Y * T + X) * 3, o2 = (wrap(Y + 2) * T + wrap(X + 2)) * 3;
    for (let q = 0; q < 3; q++) img[o2 + q] *= 1 - 0.25 * al;
    for (let q = 0; q < 3; q++) img[o + q] += (t.px[k + q] * dark - img[o + q]) * al;
  }
}
for (const [t, s0, s1, count] of DECALS) for (let n = 0; n < count; n++) {
  const cx = rnd() * T, cy = rnd() * T; if (pathDist(cx, cy) < PATH_HALF + 10) continue;
  const sc = s0 + (s1 - s0) * rnd(), a = rnd() * Math.PI * 2;
  stamp(t, cx, cy, sc, a, 0.65 + 0.35 * rnd());
}
// path edge clutter: small leaves and plants hugging both edges (some lying on the dirt), a few leaves mid-path.
// Own RNG so the scenery placement above stays as it was.
{ let st = 0x51ed27; const r = () => { st ^= st << 13; st >>>= 0; st ^= st >>> 17; st ^= st << 5; st >>>= 0; return st / 4294967296; };
  const EDGE = [[tex[6], 0.12, 0.26, 5], [tex[7], 0.12, 0.24, 5], [tex[31], 0.14, 0.26, 1], [tex[47], 0.16, 0.3, 1]], tot = EDGE.reduce((a, e) => a + e[3], 0);
  let placedN = 0;
  for (let n = 0; n < 9000 && placedN < 950; n++) {
    const p = pts[Math.floor(r() * pts.length)], cx = p[0] + (r() - 0.5) * 110, cy = p[1] + (r() - 0.5) * 110;
    const X = wrap(Math.round(cx)), Y = wrap(Math.round(cy)), dd = dist[Y * T + X], h = halfAt(X, Y);
    const mid = r() < 0.05;
    if (mid ? dd > h - 6 : Math.abs(dd - h - 5) > 6 + 8 * ragAt(X, Y)) continue;
    let pick = r() * tot, e = EDGE[0]; for (const c of EDGE) { if ((pick -= c[3]) < 0) { e = c; break; } }
    if (mid && e[3] < 2) continue;
    stamp(e[0], cx, cy, e[1] + (e[2] - e[1]) * r(), r() * Math.PI * 2, 0.75 + 0.3 * r());
    placedN++;
  }
  console.log('path edge clutter', placedN); }
// prop shadows: a soft dark ellipse a little larger than the footprint, nudged down-right (light from the upper left)
for (const p of placed) {
  const cx = p.x + p.k.ox + 6, cy = p.y + p.k.oy + 5, rx = p.k.rx * 1.25 + 10, ry = p.k.ry * 1.35 + 8;
  for (let y = Math.floor(cy - ry); y <= cy + ry; y++) for (let x = Math.floor(cx - rx); x <= cx + rx; x++) {
    const e = Math.pow((x - cx) / rx, 2) + Math.pow((y - cy) / ry, 2); if (e >= 1) continue;
    const k = 1 - 0.5 * ramp(1 - e, 0, 0.6), o = (wrap(y) * T + wrap(x)) * 3;
    for (let q = 0; q < 3; q++) img[o + q] *= k;
  }
}
// calm it (the old tile's look): 30% toward the mean, darker
{ const m = [0, 0, 0]; for (let i = 0; i < T * T; i++) for (let k = 0; k < 3; k++) m[k] += img[i * 3 + k] / (T * T);
  for (let i = 0; i < T * T; i++) for (let k = 0; k < 3; k++) img[i * 3 + k] = (m[k] + (img[i * 3 + k] - m[k]) * 0.72) * 0.8; }

// ------------------------------------------------------------------ 256-colour palette (median cut) + dithered indices
const clamp = v => v < 0 ? 0 : v > 255 ? 255 : v;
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
const idx = new Uint8Array(T * T), rgba = args.includes('--preview') ? new Uint8Array(T * T * 4) : null;
for (let y = 0; y < T; y++) for (let x = 0; x < T; x++) {
  const i = y * T + x, dth = (BAYER[(y & 3) * 4 + (x & 3)] / 16 - 0.47) * 6;
  const q = nearest(clamp(img[i * 3] + dth) | 0, clamp(img[i * 3 + 1] + dth) | 0, clamp(img[i * 3 + 2] + dth) | 0);
  idx[i] = q; if (rgba) rgba.set([...pal[q], 255], i * 4);
}

// ------------------------------------------------------------------ write
const hdr = Buffer.alloc(16); hdr.write('RSM1'); hdr.writeUInt32LE(T, 4); hdr.writeUInt32LE(CELL, 8); hdr.writeUInt32LE(placed.length, 12);
const pb = Buffer.alloc(768); pal.forEach((c, i) => pb.set(c, i * 3));
const props = Buffer.alloc(placed.length * 6); placed.forEach((p, i) => { props.writeUInt16LE(p.k.i, i * 6); props.writeUInt16LE(Math.round(p.x) % T, i * 6 + 2); props.writeUInt16LE(Math.round(p.y) % T, i * 6 + 4); });
fs.mkdirSync(OUT, { recursive: true });
fs.writeFileSync(path.join(OUT, 'forest_map.dat'), Buffer.concat([hdr, pb, Buffer.from(idx), Buffer.from(grid), props]));
console.log('forest_map.dat', T, 'x', T, 'props', placed.length);
if (rgba) {   // preview at 1/4 with the props' footprints outlined
  const S = 4, W = T / S, small = new Uint8Array(W * W * 4);
  for (let y = 0; y < W; y++) for (let x = 0; x < W; x++) small.set(rgba.subarray(((y * S) * T + x * S) * 4, ((y * S) * T + x * S) * 4 + 4), (y * W + x) * 4);
  for (const p of placed) for (let a = 0; a < 64; a++) { const t = a / 64 * 2 * Math.PI, X = Math.round(wrap(p.x + p.k.ox + Math.cos(t) * p.k.rx) / S), Y = Math.round(wrap(p.y + p.k.oy + Math.sin(t) * p.k.ry) / S); if (X < W && Y < W) small.set([255, 60, 40, 255], (Y * W + X) * 4); }
  fs.writeFileSync(path.join(__dirname, '..', 'shots', 'forest_map_preview.png'), R.png(small, W, W));
}
