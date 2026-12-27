// Ruins field (user 2026-12-14, 0.9.0): one seamless T x T tile traced from the user's sketch (tools/ruins_sketch.png).
//   node tools/ruinsmap.js [--dvd <dir>] [--preview <dir>] [--out <dir>]
// Sketch: orange = wall, white = floor, blue = the crystal monument (PSO sekihi01), green = optional scenery, black = filler.
// Look (user refs: PSO Ruins 1-3): dark blue-grey hex flagstones and carved stone walls, overgrown by flesh, veins and
// webs that creep out from the walls and gather in some rooms; the monument's plaza is the one clean, lit place.
// Textures: PSO Ruins 3 (scene/map_ancient03.xvm), which holds both the stone and the stone-to-flesh transitions.
// The camera looks down 40 deg: ground textures are read squashed (SYG), walls stay upright (FACE_H tall faces).
// Output (with --out): ruins_map.dat = RSM1 (+ props) + RSW1, like mine_map.dat. Personal use only.
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.resolve(__dirname, '..', '..', '..');
const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const DVD = opt('--dvd', path.join(ROOT, 'dvd'));
const PREVIEW = opt('--preview', null), OUT = opt('--out', null);
const R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js'));

const T = 2560, C = T / 2, CELL = 16, G = T / CELL;
const FH = +(process.env.RM_FACE || 104);     // wall face height on screen (px)
const SYG = 1.6;
// DENS (default since 2026-12-15 density pass; RS_DENS=0 = the old look): no texture pixel drawn bigger than a screen pixel, as the characters
const DENS = process.env.RS_DENS !== '0', dm = s => DENS ? Math.max(s, 1) : s;
const SKW = 792, SKH = 734;                     // the sketch's drawn area (the rest is black filler)
const SNAP = 16;

let tex = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_ancient03.xvm')));
// Ultimate (env ULT=1, ULTIMATE_PLAN.md Task 5): PSO's Ultimate Ruins banks (map_aancientNN: teal stone, violet flesh), except
// the plaza's grate / rim / inner tiles (68 / 95 / 92), which that bank fills with speckled junk: those keep the normal tiles,
// tinted teal. The drawn veins turn violet to match the Ultimate flesh (user 2026-12-20 preview pass).
const ULT = !!process.env.ULT;
const ultBank = (n, keep) => { const u = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_a' + n + '.xvm'))), nb = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_' + n + '.xvm')));
  const teal = t => { const px = new Uint8Array(t.px); for (let i = 0; i < px.length; i += 4) { px[i] *= 0.7; px[i + 1] *= 0.95; px[i + 2] *= 1.0; } return { ...t, px }; };
  return u.map((t, i) => keep.includes(i) ? teal(nb[i]) : t); };
if (ULT) tex = ultBank('ancient03', [68, 95, 92]);
let seed = 20261215;
const rnd = () => { seed ^= seed << 13; seed >>>= 0; seed ^= seed >>> 17; seed ^= seed << 5; seed >>>= 0; return seed / 4294967296; };
const ramp = (v, lo, hi) => { const t = Math.min(1, Math.max(0, (v - lo) / (hi - lo))); return t * t * (3 - 2 * t); };
const wrap = v => ((v % T) + T) % T;
const wd = d => { d = ((d % T) + T) % T; return d > C ? d - T : d; };
const samp = (t, x, y) => { const u = ((Math.floor(x) % t.w) + t.w) % t.w, v = ((Math.floor(y) % t.h) + t.h) % t.h, k = (v * t.w + u) * 4; return [t.px[k], t.px[k + 1], t.px[k + 2], t.px[k + 3]]; };
const lerp3 = (c, s, w) => { if (w > 0) for (let k = 0; k < 3; k++) c[k] += (s[k] - c[k]) * Math.min(1, w); return c; };
const mul3 = (c, k) => { for (let q = 0; q < 3; q++) c[q] *= Array.isArray(k) ? k[q] : k; return c; };
const desat = (c, k) => { const l = (c[0] * 3 + c[1] * 6 + c[2]) / 10; for (let q = 0; q < 3; q++) c[q] += (l - c[q]) * k; return c; };
const hash2 = (px, py) => { let h = (px * 73856093) ^ (py * 19349663) ^ 0x5bd1e995; h = Math.imul(h ^ (h >>> 13), 0x5bd1e995); return ((h ^ (h >>> 15)) >>> 0) / 4294967296; };
function noiseLayer(cells) {
  const cy = Math.max(1, Math.round(cells / SYG)), g = new Float32Array(cells * cy).map(() => rnd());
  const at = (x, y) => g[((y % cy + cy) % cy) * cells + ((x % cells + cells) % cells)];
  const s = t => t * t * (3 - 2 * t);
  return (px, py) => { const fx = px * cells / T, fy = py * cy / T, x0 = Math.floor(fx), y0 = Math.floor(fy), tx = s(fx - x0), ty = s(fy - y0);
    const a = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * tx, b = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * tx; return a + (b - a) * ty; };
}
function fbm(oct) { const ls = oct.map(([c]) => noiseLayer(c)); const tot = oct.reduce((a, [, w]) => a + w, 0); return (x, y) => ls.reduce((a, f, i) => a + f(x, y) * oct[i][1], 0) / tot; }

// ------------------------------------------------------------------ walls, measured off the sketch (sketch px, inclusive)
// v2 (user 2026-12-15): every wall the same thin WT px (the seam's frame walls straddle the seam, one wall not two),
// the bottom edge's stub between its two doors removed (one wide door), and the edge wall west of that door joined to
// the bottom-right room's west wall. World px, [x0, y0, x1, y1) (x1/y1 exclusive; negative = across the seam).
const WT = 64, H = WT / 2;
const SX = T / SKW, SY = T / SKH, snap = v => Math.round(v / SNAP) * SNAP;
const GAPS_X = [[784, 1360]];                                    // doors in the seam's horizontal frame wall (x)
const GAPS_Y = [[208, 464], [1072, 1392], [1984, 2336]];          // doors in the seam's vertical frame wall (y)
const segs = (gaps, len) => { const out = []; let s = 0; for (const [a, b] of gaps) { out.push([s, a]); s = b; } out.push([s, len]); return out; };
const WALLS = [];
for (const [a, b] of segs(GAPS_X, T)) WALLS.push([a, -H, b, H]);
for (const [a, b] of segs(GAPS_Y, T)) WALLS.push([-H, a, H, b]);
WALLS.push(
  [0, 640, 1088, 704], [1392, 640, 1808, 704], [1744, 0, 1808, 704],   // top-left room / top-right room
  [720, 1696, 1088, 1760], [1424, 1696, T, 1760],                       // bottom-right room's north wall (door 1088-1424)
  [720, 1696, 784, 1984], [720, 2256, 784, T]);                         // its west wall (door 1984-2256), down to the seam
const foot = new Uint8Array(T * T);
for (const [x0, y0, x1, y1] of WALLS) for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) foot[wrap(y) * T + wrap(x)] = 1;
const MON = [snap(383 * SX), snap(337 * SY)];                                // the crystal monument (sketch blue)
const GREEN = [[580, 42], [500, 158], [34, 245], [757, 436], [264, 703]].map(([x, y]) => [x * SX, y * SY]);

// screen classes: a wall foot rises FH px; its top surface is the foot shifted up by FH, the face is what lies between
const down = new Int16Array(T * T), up = new Int16Array(T * T);
for (let x = 0; x < T; x++) {
  let d = 9999; for (let k = 2 * T - 1; k >= 0; k--) { const y = k % T, i = y * T + x; d = foot[i] ? 0 : Math.min(9999, d + 1); if (k < T) down[i] = d; }
}
const isTop = (x, y) => foot[wrap(y + FH) * T + wrap(x)] === 1;
for (let x = 0; x < T; x++) {
  let d = 9999; for (let k = 0; k < 2 * T; k++) { const y = k % T, i = y * T + x; d = isTop(x, y) ? 0 : Math.min(9999, d + 1); if (k >= T) up[i] = d; }
}
const TOP = 1, FACE = 2;
const scr = new Uint8Array(T * T);
for (let y = 0; y < T; y++) for (let x = 0; x < T; x++) { const i = y * T + x; scr[i] = isTop(x, y) ? TOP : down[i] <= FH ? FACE : 0; }
const solidAt = (x, y) => scr[wrap(Math.round(y)) * T + wrap(Math.round(x))] !== 0;

function chamfer(seedFn) {
  const INF = 1 << 20, dt = new Int32Array(T * T);
  for (let y = 0; y < T; y++) for (let x = 0; x < T; x++) dt[y * T + x] = seedFn(y * T + x) ? 0 : INF;
  for (let round = 0; round < 2; round++) {
    for (let y = 0; y < T; y++) for (let x = 0; x < T; x++) { const i = y * T + x; let v = dt[i]; if (!v) continue;
      const xl = wrap(x - 1), xr = wrap(x + 1), yu = wrap(y - 1);
      v = Math.min(v, dt[y * T + xl] + 3, dt[yu * T + x] + 3, dt[yu * T + xl] + 4, dt[yu * T + xr] + 4); dt[i] = v; }
    for (let y = T - 1; y >= 0; y--) for (let x = T - 1; x >= 0; x--) { const i = y * T + x; let v = dt[i]; if (!v) continue;
      const xl = wrap(x - 1), xr = wrap(x + 1), yd = wrap(y + 1);
      v = Math.min(v, dt[y * T + xr] + 3, dt[yd * T + x] + 3, dt[yd * T + xl] + 4, dt[yd * T + xr] + 4); dt[i] = v; }
  }
  const out = new Float32Array(T * T); for (let i = 0; i < T * T; i++) out[i] = dt[i] / 3; return out;
}
const dSolid = chamfer(i => scr[i] !== 0);                 // floor: distance to anything not walkable
const dTopEdge = chamfer(i => scr[i] !== TOP);             // inside a wall top: distance to its outline
const solidD = (x, y) => { const i = wrap(Math.round(y)) * T + wrap(Math.round(x)); return scr[i] ? -1 : dSolid[i]; };

// ------------------------------------------------------------------ infestation: where the flesh has taken the ruins
// 0 = clean stone .. 1 = solid flesh. Rooms carry a base level (sketch thirds), it creeps out from every wall, the
// monument's plaza pushes it back. Ground-space distances (y * SYG) so blobs squash like the floor.
const nInf = fbm([[6, 1], [13, 0.6], [27, 0.3]]), nFine = fbm([[60, 1], [120, 0.5]]);
const ZONES = [   // [cx, cy, rx, ry (sketch px), level]
  [510, 615, 300, 130, 0.62],   // bottom-right room: the nest
  [90, 60, 140, 90, 0.40],      // top-left room, north-west corner
  [110, 620, 120, 120, 0.42],   // bottom-left corridor
  [680, 90, 110, 80, 0.30],     // top-right nook
].map(([x, y, rx, ry, l]) => [x * SX, y * SY, rx * SX, ry * SY, l]);
const PLAZA_R = 330;   // octagon apothem (ground px) around the monument
const octD = (dx, dy) => { const ax = Math.abs(dx), ay = Math.abs(dy); return Math.max(ax, ay, (ax + ay) / Math.SQRT2); };
function infAt(x, y, ds) {
  let z = 0; for (const [cx, cy, rx, ry, l] of ZONES) { const e = (wd(x - cx) / rx) ** 2 + (wd(y - cy) / ry) ** 2; z = Math.max(z, l * Math.exp(-e * 1.4)); }
  const wall = 0.34 * Math.exp(-ds / 70);
  const pd = octD(wd(x - MON[0]), wd(y - MON[1]) * SYG);
  const clean = ramp(pd, PLAZA_R + 40, PLAZA_R + 380);
  const [tk, tw] = themeAt(x, y), tm = tk ? 1 - tw * (1 - THEMES[tk].inf) : 1, cw = corrAt(x, y);
  return Math.max((z + wall + (nInf(x, y) - 0.5) * 0.55 + (nFine(x, y) - 0.5) * 0.12) * tm, cw * (0.5 + (nInf(x, y) - 0.5) * 1.5 + (nFine(x, y) - 0.5) * 0.5) + cw * 0.25 * Math.exp(-ds / 60)) * clean;
}

// ------------------------------------------------------------------ colours (PSO Ruins 3)
const STONE = [tex[87], tex[47]], RUBBLE = [tex[91], tex[92]], TRANS = [tex[48], tex[49], tex[50], tex[51]], FLESH = tex[26], FLESH2 = tex[52];
const GRATE = tex[68], RIM = tex[95], INNER = tex[92];
const PANELS = [tex[72], tex[95], tex[96]], PANELS_F = [tex[89], tex[90], tex[5], tex[19]], PILASTER = tex[81], PIL_F = tex[80];
const WEB = [tex[98], tex[99]], VEINS = tex[35], TOPT = tex[91];
const nShade = fbm([[4, 1], [8, 0.6]]), nVar = fbm([[3, 1]]);
// ------------------------------------------------------------------ room themes (user 2026-12-15: "a bit plain")
// Two rooms wear the other Ruins areas' looks: the top-left room = Ruins 2 (cold blue machine plating, cyan lights),
// the top-right room = Ruins 1 (pale carved temple stone, olive hex tiles, amber lights). Little flesh in either.
const tex1 = ULT ? ultBank('ancient01', []) : R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_ancient01.xvm'))), tex2 = ULT ? ultBank('ancient02', []) : R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_ancient02.xvm')));
const THEMES = [null,
  { name: 'tech', rect: [-32, -32, 1088, 640], fade: 40, floor: [tex2[82], tex2[83], tex2[26]], rubble: [tex2[85], tex2[5]], floorK: [0.8, 0.9, 1.05], panels: [tex2[33], tex2[34], tex2[52]], pil: tex2[95], top: tex2[11], lamp: [90, 230, 255], lampL: [0.35, 0.95, 1.3], inf: 0.3 }];
// weight of a theme at a point: 1 inside its room (rect = wall centre lines), fading over th.fade ground px past them
const themeW = (th, x, y) => { const [x0, y0, x1, y1] = th.rect, hw = (x1 - x0) / 2, hh = (y1 - y0) / 2;
  const dx = Math.max(0, Math.abs(wd(x - (x0 + hw))) - hw), dy = Math.max(0, Math.abs(wd(y - (y0 + hh))) - hh); return 1 - ramp(Math.hypot(dx, dy * SYG), 0, th.fade); };
// the machine room's plating is not a new floor but what lies UNDER the stone (user 2026-12-15): ragged holes where the
// flagstones broke away, bigger toward the room's middle, a lighter broken lip round each hole and a shadow inside it
const nTech = fbm([[7, 1], [15, 0.6], [31, 0.3]]);
const exposedAt = (th, x, y) => { const [x0, y0, x1, y1] = th.rect, hw = (x1 - x0) / 2, hh = (y1 - y0) / 2;
  const dx = Math.max(0, Math.abs(wd(x - (x0 + hw))) - hw + 140), dy = Math.max(0, Math.abs(wd(y - (y0 + hh))) - hh + 90);
  const p = 1 - ramp(Math.hypot(dx, dy * SYG), 0, 420); return p * 0.8 + ((nTech(x, y) - 0.5) * 1.1 + 0.12) * Math.min(1, p * 2.5); };
const themeAt = (x, y) => { let best = [0, 0]; for (let k = 1; k < THEMES.length; k++) { const w = themeW(THEMES[k], x, y); if (w > best[1]) best = [k, w]; } return best; };
// the corruption (user 2026-12-15, PSO Ruins ref): the room west of the seam is taken by flesh, purple-lit; the patch
// spills out through its doors into the hall with a ragged, noise-warped edge (no straight borders)
const CORR = [2184, 300, 640, 470, 1800];   // centre, radii (ground px; ry north, ry south: it reaches far down the hall, user 2026-12-15)
const nCorr = fbm([[5, 1], [11, 0.7], [23, 0.35]]);
const corrAt = (x, y) => { const dy = wd(y - CORR[1]), e = Math.hypot(wd(x - CORR[0]) / CORR[2], dy / (dy > 0 ? CORR[4] : CORR[3])); return 1 - ramp(e + (nCorr(x, y) - 0.5) * 1.1, 0.62, 0.95); };

const sampBil = (t, x, y) => { const x0 = Math.floor(x - 0.5), y0 = Math.floor(y - 0.5), fx = x - 0.5 - x0, fy = y - 0.5 - y0, a = samp(t, x0, y0), b = samp(t, x0 + 1, y0), c = samp(t, x0, y0 + 1), d = samp(t, x0 + 1, y0 + 1);
  return a.map((v, k) => (v * (1 - fx) + b[k] * fx) * (1 - fy) + (c[k] * (1 - fx) + d[k] * fx) * fy); };
// floor texture bombing (as forestmap.js): jittered cells, each with its own texture offset / mirror, soft seams
const BOMB = 220;
function bombed(set, x, y, sc) {
  const gx = x / BOMB, gy = y * SYG / BOMB, cx = Math.floor(gx), cy = Math.floor(gy);
  let best = [1e9, 0, 0], sec = [1e9, 0, 0];
  for (let j = -1; j <= 1; j++) for (let i = -1; i <= 1; i++) { const qx = cx + i, qy = cy + j, wx = ((qx % 12) + 12) % 12, wy = ((qy % 19) + 19) % 19;   // 12 x 19 cells per tile: T/220, T*1.6/220
    const px = qx + hash2(wx, wy), py = qy + hash2(wy + 50, wx + 50), d = (gx - px) ** 2 + (gy - py) ** 2;
    if (d < best[0]) { sec = best; best = [d, wx, wy]; } else if (d < sec[0]) sec = [d, wx, wy]; }
  const one = (b) => { const h = hash2(b[1] + 7, b[2] + 3), t = set[Math.floor(h * set.length)], ox = h * 977, oy = hash2(b[2], b[1]) * 613, mir = h > 0.5;
    return sampBil(t, (mir ? -x : x) * sc + ox, y * SYG * sc + oy).slice(0, 3); };
  const w = ramp(Math.sqrt(sec[0]) - Math.sqrt(best[0]), 0, 0.14);   // cross-fade ~30 px either side of a cell border
  const a = one(best); if (w >= 1) return a; const b = one(sec); return a.map((v, k) => b[k] + (v - b[k]) * (0.5 + 0.5 * w));
}

// ------------------------------------------------------------------ lights
const LIGHTS = [];   // [x, y, r (ground px), colour, strength]
LIGHTS.push([MON[0], MON[1], 420, [0.55, 0.85, 1.25], 0.85]);
// red lamps on the wall faces (PSO Ruins' red orbs): every third bay of a face whose foot is >= 3 bays long
const LAMPS = [];
for (let y = 0; y < T; y += 2) for (let x = 64; x < T; x += 384) {
  const i = y * T + x; if (scr[i] !== FACE || up[i] !== Math.round(FH * 0.45)) continue;
  if (solidAt(x - 128, y) && solidAt(x + 128, y) && scr[wrap(y) * T + wrap(x - 128)] === FACE) { const [tk, tw] = themeAt(x, y + down[i]), th = tw > 0.5 ? THEMES[tk] : null; LAMPS.push([x, y, th ? th.lamp : [255, 60, 40]]); LIGHTS.push([x, y + down[i] + 30, 90, th ? th.lampL : [1.2, 0.3, 0.22], th ? 0.4 : 0.32]); }
}
LIGHTS.push([CORR[0], CORR[1] + 80, 620, [0.45, 0.2, 0.85], 0.42]);   // corruption: purple wash
for (const [x, y] of [[1990, 180], [2380, 430], [2100, 700], [2250, 1050], [2050, 1400]]) LIGHTS.push([x, y, 150, [0.7, 0.3, 0.9], 0.3]);   // violet pools
for (const [x, y] of [[250, 250], [700, 180], [500, 520], [900, 470]]) LIGHTS.push([x, y, 160, [0.3, 0.85, 1.2], 0.38]);   // tech: cyan
// faint warm glows on the thickest flesh
const nGlow = fbm([[18, 1]]);
// procedural veins: thin ridges of two warped noise fields (branching, never repeating like a texture would)
const nV1 = fbm([[22, 1], [44, 0.5]]), nV2 = fbm([[40, 1], [80, 0.5]]), nWx = fbm([[9, 1], [19, 0.5]]), nWy = fbm([[9, 1], [19, 0.5]]), nMix = fbm([[5, 1]]);
const veinAt = (x, y) => { const a = 1 - Math.abs(nV1(x, y) - 0.5) / 0.022, b = 1 - Math.abs(nV2(x + 700, y + 300) - 0.5) / 0.014; return Math.max(0, a, b * 0.45); };
const lightAt = (x, y) => { const L = [0.74, 0.76, 0.84];
  for (const [lx, ly, r, c, s] of LIGHTS) { const dx = wd(x - lx), dy = wd(y - ly) * SYG; if (Math.abs(dx) > r * 2.2 || Math.abs(dy) > r * 2.2) continue; const a = s * Math.exp(-(dx * dx + dy * dy) / (r * r)); for (let q = 0; q < 3; q++) L[q] += c[q] * a; }
  return L; };

// ------------------------------------------------------------------ paint
const img = new Float32Array(T * T * 3);
const INFG = new Float32Array(T * T);
for (let y = 0; y < T; y++) for (let x = 0; x < T; x++) {
  const i = y * T + x, s = scr[i];
  let c;
  if (s === TOP) {   // wall top: dark weathered stone, a worn bright lip, a groove inside it; flesh veins over infested tops
    const e = dTopEdge[i], fy = wrap(y + FH), inf = infAt(x, fy, 0);
    const [tk, tw] = themeAt(x, fy), tt = tw > 0.5 ? THEMES[tk].top : TOPT;
    c = mul3(desat(samp(tt, x * 1.1, y * SYG * 1.1).slice(0, 3), 0.5), 0.42);
    if (e < 3) c = mul3(desat(samp(tt, x * 2, y * SYG * 2).slice(0, 3), 0.4), isTop(x, y - 3) ? 0.9 : 1.05);   // lip: ground plane too (2026-12-20 angle audit)
    else if (e < 6) mul3(c, 0.45);
    const v = samp(VEINS, x * dm(0.8), y * SYG * dm(0.8)); if (v[3] > 60 && inf > 0.35) lerp3(c, mul3(v.slice(0, 3), 0.7), (v[3] / 255) * ramp(inf, 0.35, 0.7));
    mul3(c, [0.9, 0.92, 1.0]);
  } else if (s === FACE) {   // wall face: carved panels in 128 px bays split by spine pilasters; flesh panels where infested
    const v = up[i], ft = Math.min(1, v / FH), fy = wrap(y + down[i]), bx = wrap(x) % 128, bay = Math.floor(wrap(x) / 128);
    const inf = infAt(x, fy + 20, 0), fl = inf > 0.5 || (inf > 0.32 && hash2(bay, fy >> 7) < (inf - 0.32) * 3);
    const [tk, tw] = themeAt(x, fy + 20), th = tw > 0.5 && !fl ? THEMES[tk] : null;
    const set = fl ? PANELS_F : th ? th.panels : PANELS, sc = 128 / FH;
    c = samp(set[Math.floor(hash2(bay, 5) * set.length)], bx, v * sc).slice(0, 3); desat(c, fl ? 0.1 : 0.25);
    if (bx < 12 || bx > 115) { const p = samp(fl ? PIL_F : th ? th.pil : PILASTER, (bx < 12 ? bx : bx - 104) * 5, v * sc); c = p.slice(0, 3); if (bx < 2 || bx > 125) mul3(c, 0.55); }
    if (v > FH - 10) { const p = samp(tex[74], x, (v - (FH - 10)) * 6); c = mul3(p.slice(0, 3), 0.7); }   // skirting ledge
    const w = samp(WEB[bay & 1], bx * 1.2, v * 1.2); if (w[3] > 80 && hash2(bay, 77) < 0.35 + inf * 0.6) lerp3(c, [190, 185, 200], (w[3] / 255) * 0.45);
    const kk = v < 3 ? 1.35 : 1.0 - 0.5 * Math.pow(ft, 1.3); mul3(c, kk);
    for (const [lx, ly, lc] of LAMPS) { const dx = x - lx, dy = y - ly; if (Math.abs(dx) < 20 && Math.abs(dy) < 20) { const r = Math.hypot(dx, dy);
      if (r < 7) c = lerp3(lc.slice(), [255, 255, 240], 0.6 * (1 - r / 7)); else if (r < 9) c = [30, 24, 24]; else lerp3(c, lc, 0.5 * Math.exp(-(r - 9) / 5)); } }
  } else {   // floor
    const ds = dSolid[i], inf = infAt(x, y, ds); INFG[i] = inf;
    const cwf = corrAt(x, y);
    const pd = octD(wd(x - MON[0]), wd(y - MON[1]) * SYG);
    c = bombed(STONE, x, y, 1.0); desat(c, 0.4); mul3(c, [0.8, 0.84, 0.92]);
    const rb = ramp(nVar(x, y), 0.55, 0.75); if (rb > 0) lerp3(c, mul3(desat(bombed(RUBBLE, x, y, 1.1), 0.4), [0.78, 0.8, 0.88]), rb * 0.7);
    if (cwf > 0) mul3(c, [1 - 0.16 * cwf, 1 - 0.3 * cwf, 1 + 0.08 * cwf]);   // corruption: purple-lit stone
    { const th = THEMES[1], m = exposedAt(th, x, y); if (m > 0.4) {
      if (m < 0.47) lerp3(c, mul3(c.slice(), 1.3), ramp(m, 0.4, 0.47));   // the broken lip: worn bright stone
      else { let f = mul3(desat(bombed(th.floor, x, y, 1.0), 0.3), th.floorK);
        if (rb > 0) lerp3(f, mul3(desat(bombed(th.rubble, x, y, 1.1), 0.3), th.floorK), rb * 0.4);
        const mu = exposedAt(th, x + 10, y + 16);   // light from the upper left: the hole's upper-left side is in the lip's shadow
        mul3(f, 0.45 + 0.55 * ramp(m, 0.47, 0.6) * (0.6 + 0.4 * ramp(mu, 0.47, 0.62)));
        lerp3(c, f, ramp(m, 0.47, 0.49)); } } }
    if (inf > 0.2) { const v = veinAt(x, y) * ramp(inf, 0.2, 0.42); if (v > 0) lerp3(c, ULT ? (v > 0.6 ? [112, 44, 150] : [48, 18, 70]) : v > 0.6 ? [150, 40, 46] : [70, 18, 26], Math.min(1, v * 1.3) * 0.9); }   // veins creep ahead
    if (inf > 0.4) { const wx = x + (nWx(x, y) - 0.5) * 160, wy = y + (nWy(x + 999, y) - 0.5) * 100;   // warped: no visible repeat
      const t1 = sampBil(FLESH, wx * dm(0.8), wy * SYG * dm(0.8)), t2 = sampBil(FLESH2, wx * dm(0.9) + 40, wy * SYG * dm(0.9)), mm = ramp(nMix(x, y), 0.4, 0.6), t = t1.map((v, k) => v + (t2[k] - v) * mm);
      const l = (t[0] + t[1] + t[2]) / 765, f = inf + (l - 0.5) * 0.16;
      const cw = corrAt(x, y), m = desat([t[0] * (0.7 - 0.12 * cw), t[1] * (0.3 + 0.06 * cw), t[2] * (0.36 + 0.06 * cw)], 0.3 * cw);   // corruption: darker, browner flesh
      if (f > 0.5) { lerp3(c, m, ramp(f, 0.5, 0.56));
        const g = ramp(nGlow(x, y), 0.66, 0.78) * ramp(inf, 0.68, 0.85); if (g > 0) lerp3(c, [255, 110, 50], g * 0.6); }
      else if (f > 0.47) mul3(c, 0.55); }   // dark wet rim where the flesh meets the stone
    if (pd < PLAZA_R + 30) {   // the plaza: carved rim, then lit grate tiles round the monument's stone dais
      if (pd >= PLAZA_R) c = mul3(desat(samp(RIM, x * 1.2, y * SYG * 1.2).slice(0, 3), 0.2), pd < PLAZA_R + 4 ? 1.15 : 0.8);
      else if (pd > 120) { const g = sampBil(GRATE, x * 2.2, y * SYG * 2.2); c = mul3(desat(g.slice(0, 3), 0.3), [0.34, 0.42, 0.55]); }
      else c = mul3(desat(samp(INNER, x * 1.2, y * SYG * 1.2).slice(0, 3), 0.3), pd > 112 ? 1.25 : 0.75);
      if (Math.abs(pd - 120) < 3 || Math.abs(pd - PLAZA_R) < 2) c = [150, 200, 220];
    }
    const ao = 1 - 0.5 * Math.exp(-ds / 22); mul3(c, ao);
    const sx = wrap(x - 14), sy = wrap(y - 30); if (scr[sy * T + sx]) mul3(c, 0.7);   // shade under the walls (light from the upper left)
    mul3(c, lightAt(x, y));
  }
  const sh = 0.9 + 0.18 * nShade(x, y), o = i * 3;
  img[o] = c[0] * sh; img[o + 1] = c[1] * sh; img[o + 2] = c[2] * sh;
}
console.log('lamps', LAMPS.length);

// ------------------------------------------------------------------ mood: dark, cold, a little desaturated
{ const m = [0, 0, 0]; for (let i = 0; i < T * T; i++) for (let k = 0; k < 3; k++) m[k] += img[i * 3 + k] / (T * T);
  const tint = [0.92, 0.95, 1.06];
  for (let i = 0; i < T * T; i++) for (let k = 0; k < 3; k++) img[i * 3 + k] = (m[k] + (img[i * 3 + k] - m[k]) * 1.05) * 0.9 * tint[k]; }

// ------------------------------------------------------------------ props (kinds = tools/props.json, src/props.h)
// the monument on the sketch's blue, pods + wreck on its green spots (nudged off walls); own seed, so preview and game agree
const PROP_SPOTS = (() => { let sd = 991; const r = () => (sd = (sd * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff;
  const out = [{ name: 'rprop_monument_0', x: MON[0], y: MON[1] }], kinds = ['rprop_pods_0', 'rprop_wreck_0', 'rprop_pods_1', 'rprop_wreck_1', 'rprop_pods_0'];
  GREEN.forEach(([gx, gy], k) => { let X = gx, Y = gy; for (let t = 0; t < 200 && solidD(X, Y) < 60; t++) { X = gx + (r() - 0.5) * 240; Y = gy + (r() - 0.5) * 200; } out.push({ name: kinds[k], x: wrap(Math.round(X)), y: wrap(Math.round(Y)) }); });
  return out; })();
// ------------------------------------------------------------------ previews
const clamp = v => v < 0 ? 0 : v > 255 ? 255 : v;
if (PREVIEW) {
  fs.mkdirSync(PREVIEW, { recursive: true });
  const A = require('./atlaslib.js'), atlas = A.read(fs.readFileSync(path.join(__dirname, '..', 'assets', 'sprites.dat')));
  const spr = {}; for (const s of atlas.sprites) if (/^pl_A_0$/.test(s.name)) spr[s.name] = { s, px: A.rgba(atlas, s) };
  const extra = PREVIEW_SPRITES();   // staged-only sprites (not in the atlas): Ruins props + a Dimenian
  const placed = [{ sp: extra.monument, x: MON[0], y: MON[1] }];
  const kinds = ['pods', 'wreck', 'pods2', 'wreck2', 'pods'];
  GREEN.forEach(([gx, gy], k) => { let X = gx, Y = gy; for (let t = 0; t < 200 && solidD(X, Y) < 60; t++) { X = gx + (rnd() - 0.5) * 240; Y = gy + (rnd() - 0.5) * 200; } placed.push({ sp: extra[kinds[k]], x: X, y: Y }); });
  const view = (x0, y0, W, H, S, name, opts = {}) => {
    const w = Math.floor(W / S), h = Math.floor(H / S), px = new Uint8Array(w * h * 4);
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
      const X = wrap(x0 + x * S), Y = wrap(y0 + y * S), i = (Y * T + X) * 3, o = (y * w + x) * 4;
      px[o] = clamp(img[i]); px[o + 1] = clamp(img[i + 1]); px[o + 2] = clamp(img[i + 2]); px[o + 3] = 255;
      if (opts.grid && (Math.abs(wd(x0 + x * S)) < S || Math.abs(wd(y0 + y * S)) < S)) { px[o] = 255; px[o + 1] = 40; px[o + 2] = 40; }
    }
    const blit = (sp, wx, wy) => { if (!sp) return; const { s, px: q } = sp;
      for (let j = 0; j < s.h; j += S) for (let i = 0; i < s.w; i += S) { const k = (j * s.w + i) * 4; const a = q[k + 3]; if (a < 20) continue;
        let rx = wrap(wx - s.ax + i - x0), ry = wrap(wy - s.ay + j - y0); if (rx >= W + 300) rx -= T; if (ry >= H + 300) ry -= T;
        const X = Math.floor(rx / S), Y = Math.floor(ry / S); if (X < 0 || Y < 0 || X >= w || Y >= h) continue;
        const o = (Y * w + X) * 4, al = a / 255; for (let c = 0; c < 3; c++) px[o + c] = px[o + c] * (1 - al) + q[k + c] * al; } };
    const list = placed.slice(); for (const e of opts.extra || []) list.push(e);
    const ry = y => { let r = wrap(y - y0); if (r >= H + 300) r -= T; return r; }; list.sort((a, b) => ry(a.y) - ry(b.y));
    for (const e of list) blit(e.sp, e.x, e.y);
    fs.writeFileSync(path.join(PREVIEW, name), R.png(px, w, h));
  };
  view(0, 0, T, T, 4, 'ruins_tile.png');
  view(-C, -C, 2 * T, 2 * T, 8, 'ruins_tiled_2x2.png', { grid: true });
  const v = (fx, fy, name) => { const x0 = Math.round(fx * T - 427), y0 = Math.round(fy * T - 240);
    const free = (x, y) => { for (let r = 0; r < 400; r += 8) for (let a = 0; a < 6.28; a += 0.4) { const X = x + Math.cos(a) * r, Y = y + Math.sin(a) * r; if (solidD(X, Y) > 24 && Math.hypot(wd(X - MON[0]), wd(Y - MON[1])) > 120) return [X, Y]; } return [x, y]; };
    const [px1, py1] = free(x0 + 427, y0 + 280), [px2, py2] = free(x0 + 260, y0 + 330), [px3, py3] = free(x0 + 600, y0 + 200);
    view(x0, y0, 854, 480, 1, name, { extra: [{ sp: spr.pl_A_0, x: px1, y: py1 }, { sp: extra.dimenian, x: px2, y: py2 }, { sp: extra.dimenian, x: px3, y: py3 }] }); };
  for (const s of (process.env.RM_VIEWS || `${MON[0] / T},${MON[1] / T + 0.04},ruins_view_plaza;0.62,0.80,ruins_view_nest;0.25,0.12,ruins_view_topleft;0.02,0.15,ruins_view_seam;0.13,0.82,ruins_view_corridor;0.82,0.10,ruins_view_nook`).split(';')) {
    const [a, b, n] = s.split(','); v(+a, +b, n + '.png'); }
  console.log('previews in', PREVIEW);
}

// staged preview sprites rendered straight from the PSO files (bake comes later, after approval)
function PREVIEW_SPRITES() {
  const SP = process.env.RM_SPRITES || path.join(__dirname, '..', 'shots', 'ruins_preview', 'ruins_sprites.json');
  const J = JSON.parse(fs.readFileSync(SP, 'utf8')), out = {};
  for (const k in J) { const e = J[k]; out[k] = { s: { w: e.w, h: e.h, ax: e.ax, ay: e.ay }, px: Buffer.from(e.px, 'base64') }; }
  return out;
}

// ------------------------------------------------------------------ game file: RSM1 (+ props) + RSW1, as mine_map.dat
if (OUT) {
  const wall = new Uint8Array(G * G), pgrid = new Uint8Array(G * G).fill(255);
  for (let gy = 0; gy < G; gy++) for (let gx = 0; gx < G; gx++) { const X = gx * CELL + CELL / 2, Y = gy * CELL + CELL / 2, i = Y * T + X;
    wall[gy * G + gx] = scr[i] ? 0 : Math.min(255, Math.round(dSolid[i] / 2)); }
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
  const PJ = JSON.parse(fs.readFileSync(path.join(__dirname, 'props.json'), 'utf8')), placed = PROP_SPOTS.map(p => ({ ...p, k: PJ.findIndex(q => q.name === p.name) }));
  if (placed.some(p => p.k < 0)) throw new Error('props.json lacks a Ruins kind: run sprites.js --only prop');
  const pr = Buffer.alloc(placed.length * 6); placed.forEach((p, i) => { pr.writeUInt16LE(p.k, i * 6); pr.writeUInt16LE(p.x % T, i * 6 + 2); pr.writeUInt16LE(p.y % T, i * 6 + 4); });
  const hdr = Buffer.alloc(16); hdr.write('RSM1'); hdr.writeUInt32LE(T, 4); hdr.writeUInt32LE(CELL, 8); hdr.writeUInt32LE(placed.length, 12);
  const pb = Buffer.alloc(768); pal.forEach((c, i) => pb.set(c, i * 3));
  fs.mkdirSync(OUT, { recursive: true });
  fs.writeFileSync(path.join(OUT, 'ruins_map.dat'), Buffer.concat([hdr, pb, Buffer.from(idx), Buffer.from(pgrid), pr, Buffer.from('RSW1'), Buffer.from(wall)]));
  console.log('ruins_map.dat written to', OUT, 'props', placed.length);
}
