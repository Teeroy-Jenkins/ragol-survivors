// Mine field (user 2026-12-14, 0.8.0): one seamless T x T tile built from the user's sketch (tools/mine_sketch.png).
//   node tools/minemap.js [--dvd <dir>] [--preview <dir>] [--out <dir>]
// Sketch colours: orange = wall / no floor, white = floor, blue = tech decor on walls, green = optional decor.
// User pick "Mix": the sketch's outer frame is a PIT (PSO Mine's dark drop under the floor plates); where the frame
// has gaps the floor runs across as short bridges, so neighbouring tiles join over the pit. Interior orange walls are
// raised steel BULKHEADS (top + south face, as the Cave's rock); sketch blue under a wall = blue neon panels on its
// face, blue along a pit edge = a neon guard strip. Green = tech props (existing prop kinds, no bake).
// Textures: PSO Mine 1 (scene/map_machine01.xvm). The camera looks down 40 deg: ground textures are read squashed
// (SYG, as forestmap2.js), walls stay upright. Output (with --out): mine_map.dat = RSM1 (+ props) + RSW1, like
// forest_map.dat, so wall collision + the enemy flow field work unchanged. Personal use only.
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.resolve(__dirname, '..', '..', '..');
const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const DVD = opt('--dvd', path.join(ROOT, 'dvd'));
const PREVIEW = opt('--preview', null), OUT = opt('--out', null);
const R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js'));
const { readPng } = require('./appgallery_png.js');
const PROPS = JSON.parse(fs.readFileSync(path.join(__dirname, 'props.json'), 'utf8'));

const T = 2560, C = T / 2, CELL = 16, G = T / CELL;
const FACE_H = +(process.env.MM_FACE || 96);   // bulkhead face height on screen (px)
const DROP_H = +(process.env.MM_DROP || 44);   // a floor plate's side face seen over the pit (px)
const SYG = 1.6;
const SKW = 790, SKH = 712;                     // the sketch's drawn area (the rest is black filler)
const SNAP = 32;                                // walls snap to a 32 px grid: crisp machine edges

const tex = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_machine01.xvm')));
let seed = 20261214;
const rnd = () => { seed ^= seed << 13; seed >>>= 0; seed ^= seed >>> 17; seed ^= seed << 5; seed >>>= 0; return seed / 4294967296; };
const ramp = (v, lo, hi) => { const t = Math.min(1, Math.max(0, (v - lo) / (hi - lo))); return t * t * (3 - 2 * t); };
const wrap = v => ((v % T) + T) % T;
const wd = d => { d = ((d % T) + T) % T; return d > C ? d - T : d; };
const samp = (t, x, y) => { const u = ((Math.floor(x) % t.w) + t.w) % t.w, v = ((Math.floor(y) % t.h) + t.h) % t.h, k = (v * t.w + u) * 4; return [t.px[k], t.px[k + 1], t.px[k + 2], t.px[k + 3]]; };
const lerp3 = (c, s, w) => { if (w > 0) for (let k = 0; k < 3; k++) c[k] += (s[k] - c[k]) * w; };
const mul3 = (c, k) => { for (let q = 0; q < 3; q++) c[q] *= Array.isArray(k) ? k[q] : k; return c; };
function noiseLayer(cells) {
  const cy = Math.max(1, Math.round(cells / SYG)), g = new Float32Array(cells * cy).map(() => rnd());
  const at = (x, y) => g[((y % cy + cy) % cy) * cells + ((x % cells + cells) % cells)];
  const s = t => t * t * (3 - 2 * t);
  return (px, py) => { const fx = px * cells / T, fy = py * cy / T, x0 = Math.floor(fx), y0 = Math.floor(fy), tx = s(fx - x0), ty = s(fy - y0);
    const a = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * tx, b = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * tx; return a + (b - a) * ty; };
}
function fbm(oct) { const ls = oct.map(([c]) => noiseLayer(c)); const tot = oct.reduce((a, [, w]) => a + w, 0); return (x, y) => ls.reduce((a, f, i) => a + f(x, y) * oct[i][1], 0) / tot; }

// ------------------------------------------------------------------ the sketch -> cell classes
const SK = readPng(path.join(__dirname, 'mine_sketch.png'));
const skCls = (x, y) => {
  x = Math.min(SKW, Math.max(0, Math.floor(x))); y = Math.min(SKH, Math.max(0, Math.floor(y)));
  const k = (y * SK.w + x) * 4, r = SK.px[k], g = SK.px[k + 1], b = SK.px[k + 2];
  if (r > 200 && g > 200 && b > 200) return '.';
  if (r > 190 && g > 80 && g < 190 && b < 90) return 'O';
  if (b > 170 && r < 110) return 'B';
  if (g > 130 && r < 110 && b < 130) return 'G';
  return r < 40 && g < 40 && b < 40 ? 'K' : '.';
};
const SX = SKW / T, SY = SKH / T, NC = T / SNAP;
// frame band (sketch px): the outer wall ring. Its gaps must line up across the seam, so a gap on one edge opens the
// opposite edge too (union of the two).
const FR = 24;
const openLR = new Uint8Array(NC), openTB = new Uint8Array(NC);
for (let c = 0; c < NC; c++) {
  const sy = (c + 0.5) * SNAP * SY, sx = (c + 0.5) * SNAP * SX;
  const fl = (x, y) => skCls(x, y) !== 'O';
  openLR[c] = fl(8, sy) || fl(SKW - 6, sy) ? 1 : 0;
  openTB[c] = fl(sx, 6) || fl(sx, SKH - 6) ? 1 : 0;
}
// majority vote per snap cell
const cellWall = new Uint8Array(NC * NC), cellBand = new Uint8Array(NC * NC);
for (let cy = 0; cy < NC; cy++) for (let cx = 0; cx < NC; cx++) {
  let o = 0, n = 0;
  for (let j = 0; j < 4; j++) for (let i = 0; i < 4; i++) { n++; if (skCls((cx * SNAP + (i + 0.5) * SNAP / 4) * SX, (cy * SNAP + (j + 0.5) * SNAP / 4) * SY) === 'O') o++; }
  const bx = (cx + 0.5) * SNAP * SX, by = (cy + 0.5) * SNAP * SY;
  const inBandX = bx < FR || bx > SKW - FR, inBandY = by < FR || by > SKH - FR;
  let w = 0;   // round 2 (user): nothing but the frame comes from the sketch; the stubs at the pit edge are gone
  if (inBandX && !inBandY) w = openLR[cy] ? 0 : 1;
  if (inBandY && !inBandX) w = openTB[cx] ? 0 : 1;
  if (inBandX && inBandY) w = 1;
  cellWall[cy * NC + cx] = w; cellBand[cy * NC + cx] = (inBandX || inBandY) ? 1 : 0;
}
// a frame-band wall cell is pit; an interior one is a bulkhead. Bulkhead cells touching the band stay bulkhead
// (the interior walls that run out to the frame end at the pit's edge).
const PIT = 1, BULK = 2;
const kindAt = new Uint8Array(T * T);   // 0 floor, 1 pit, 2 bulkhead foot
for (let y = 0; y < T; y++) { const cy = Math.floor(y / SNAP);
  for (let x = 0; x < T; x++) { const ci = cy * NC + Math.floor(x / SNAP); if (cellWall[ci]) kindAt[y * T + x] = PIT; } }
// THE BUILDING (user round 2, traced from the blue lines on the round-1 tile): one stepped outline in the middle of
// the yard, three entrances (west, east, south). Wall centre lines in tile fractions; walls WALL_T thick.
const WALL_T = 96;
const BWALLS = [   // [x0, y0, x1, y1] (horizontal or vertical runs)
  [0.44, 0.18, 0.81, 0.18],                                  // north
  [0.44, 0.18, 0.44, 0.34], [0.32, 0.34, 0.44, 0.34],        // north-west steps
  [0.32, 0.34, 0.32, 0.49], [0.205, 0.49, 0.32, 0.49],
  [0.205, 0.49, 0.205, 0.59], [0.205, 0.745, 0.205, 0.79],   // west (entrance 0.59-0.705 on screen: the wall below starts FACE_H lower, its lifted top would close the gap)
  [0.205, 0.79, 0.64, 0.79], [0.75, 0.79, 0.81, 0.79],       // south (entrance 0.64-0.75)
  [0.81, 0.18, 0.81, 0.30], [0.81, 0.465, 0.81, 0.79],       // east (entrance 0.30-0.425 on screen, as the west)
];
const OUTLINE = [[0.44, 0.18], [0.81, 0.18], [0.81, 0.79], [0.205, 0.79], [0.205, 0.49], [0.32, 0.49], [0.32, 0.34], [0.44, 0.34]].map(([a, b]) => [a * T, b * T]);
const DOORS = [[0.205, 0.59, 0.205, 0.745], [0.64, 0.79, 0.75, 0.79], [0.81, 0.30, 0.81, 0.465]].map(d => d.map(v => v * T));
const snap = v => Math.round(v / SNAP) * SNAP;
for (const [a, b, c, d] of BWALLS) {
  const x0 = snap(Math.min(a, c) * T) - WALL_T / 2, x1 = snap(Math.max(a, c) * T) + WALL_T / 2, y0 = snap(Math.min(b, d) * T) - WALL_T / 2, y1 = snap(Math.max(b, d) * T) + WALL_T / 2;
  for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) kindAt[wrap(y) * T + wrap(x)] = BULK;
}
const inside = (x, y) => { let c = false; for (let i = 0, j = OUTLINE.length - 1; i < OUTLINE.length; j = i++) { const [xi, yi] = OUTLINE[i], [xj, yj] = OUTLINE[j];
  if ((yi > y) !== (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) c = !c; } return c; };
// doorway: -1 = not in one, else the distance across it from its centre line (px)
const doorAt = (x, y) => { for (const [a, b, c, d] of DOORS) { if (a === c ? Math.abs(x - a) < WALL_T / 2 + 2 && y > b && y < d : Math.abs(y - b) < WALL_T / 2 + 2 && x > a && x < c) return a === c ? Math.abs(x - a) : Math.abs(y - b); } return -1; };
// the yard's ring road + spurs to the bridges and the three entrances (centre lines, tile fractions)
const LANES = [[0.12, 0.09, 0.90, 0.09], [0.12, 0.89, 0.90, 0.89], [0.12, 0.09, 0.12, 0.89], [0.90, 0.09, 0.90, 0.89],   // ring
  [0, 0.275, 0.12, 0.275], [0, 0.88, 0.12, 0.88], [0.90, 0.275, 1, 0.275], [0.90, 0.88, 1, 0.88],                      // to the side bridges
  [0.255, 0, 0.255, 0.09], [0.755, 0, 0.755, 0.09], [0.255, 0.89, 0.255, 1], [0.755, 0.89, 0.755, 1],                 // to the top/bottom bridges
].map(l => l.map(v => v * T));
const doorSeen = (a, b) => (snap(a * T) + WALL_T / 2 + snap(b * T) - WALL_T / 2 - FACE_H) / 2;   // centre of a side door's visible gap
LANES.push([0.12 * T, doorSeen(0.59, 0.745), 0.205 * T, doorSeen(0.59, 0.745)], [0.81 * T, doorSeen(0.30, 0.465), 0.90 * T, doorSeen(0.30, 0.465)],
  [(snap(0.64 * T) + snap(0.75 * T)) / 2, 0.79 * T, (snap(0.64 * T) + snap(0.75 * T)) / 2, 0.89 * T]);   // to the entrances
const LANE_HW = 56;
const laneD = (x, y) => { let d = 1e9; for (const [a, b, c, e] of LANES) { const dx = Math.max(Math.min(a, c) - x, 0, x - Math.max(a, c)), dy = Math.max(Math.min(b, e) - y, 0, y - Math.max(b, e)); d = Math.min(d, Math.hypot(dx, dy)); } return d; };
const K = (x, y) => kindAt[wrap(Math.round(y)) * T + wrap(Math.round(x))];
const footB = (x, y) => K(x, y) === BULK;
const topB = (x, y) => footB(x, y + FACE_H);   // bulkhead top as the camera sees it
// sketch decor marks in tile space
const blue = [], green = [];
for (let y = 0; y < SKH; y += 2) for (let x = 0; x < SKW; x += 2) { const c = skCls(x, y); if (c === 'B') blue.push([x / SX, y / SY]); else if (c === 'G') green.push([x / SX, y / SY]); }

// ------------------------------------------------------------------ distance fields (chamfer 3-4, periodic)
function chamfer(seedFn) {
  const INF = 1 << 20, dt = new Int32Array(T * T);
  for (let y = 0; y < T; y++) for (let x = 0; x < T; x++) dt[y * T + x] = seedFn(x, y) ? 0 : INF;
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
const isSolid = (x, y) => kindAt[y * T + x] !== 0 || topB(x, y);
const dSolid = chamfer(isSolid);                                         // floor: distance to anything not walkable
const dFloor = chamfer((x, y) => !isSolid(x, y));                        // inside solids: distance to the floor
const dTopEdge = chamfer((x, y) => !topB(x, y));                         // inside a bulkhead top: distance to its outline
const solidD = (x, y) => { const i = wrap(Math.round(y)) * T + wrap(Math.round(x)); return isSolid(wrap(Math.round(x)), wrap(Math.round(y))) ? -dFloor[i] : dSolid[i]; };

// blue marks -> face neon columns (a wall face within reach above the mark) or pit guard strips (a pit edge near it)
const neonCol = new Uint8Array(T);   // not used per column alone: neon[x] holds wall-foot y ranges
const neon = new Map();              // key = wall foot row (y of the face bottom) * T + x  -> true
const guard = new Uint8Array(T * T);
for (const [bx, by] of blue) for (let dx = -6; dx <= 6; dx++) {
  const x = wrap(Math.round(bx + dx)); let hit = false;
  for (let k = 0; k < 130 && !hit; k++) { const y = wrap(Math.round(by - k));
    if (footB(x, y)) { neon.set(y * T + x, 1); hit = true; } }
  if (!hit) for (let k = -70; k < 70; k++) { const y = wrap(Math.round(by + k)); if (K(x, y) === PIT) { guard[y * T + x] = 1; break; } }
}
// per face pixel: is its wall foot (bottom row of the face in this column) tagged neon?
// a face pixel framing a doorway: the end cap of a wall beside it, or the last 64 px of a wall run next to it.
// Returns { edge: px to the nearest frame edge, mid: px from the frame's centre, side } or null.
const doorFrame = (x, fb) => {   // walls are snapped and run WALL_T / 2 past their line ends
  const H = WALL_T / 2;
  for (const [a, b, c, d] of DOORS) {
    if (a === c) { const l = snap(a) - H, bot = snap(b) + H; if (x >= l && x < l + WALL_T && fb > bot - 12 && fb <= bot + 1) return { edge: Math.min(x - l, l + WALL_T - 1 - x), mid: x - snap(a), side: 0 }; }
    else if (Math.abs(fb - (snap(b) + H - 1)) < 3) {
      const e1 = snap(a) + H, e2 = snap(c) - H;
      if (x >= e1 - 64 && x < e1) return { edge: Math.min(x - (e1 - 64), e1 - 1 - x), mid: x - (e1 - 32), side: 0 };
      if (x >= e2 && x < e2 + 64) return { edge: Math.min(x - e2, e2 + 63 - x), mid: x - (e2 + 32), side: 1 }; } }
  return null; };
const faceNeon = (x, y) => (Math.floor(wrap(x) / 128) & 1) === 0;   // round 2: every other bay on every face

// ------------------------------------------------------------------ props on the sketch's green (existing tech kinds)
const kinds = PROPS.map((p, i) => ({ ...p, i })), KP = n => kinds.find(k => k.name === n);
const TECH = ['prop_tank_0', 'prop_tank_1', 'prop_container_0', 'prop_container_1'].map(KP);
const placed = [];
{ // round 2: fixed spots - machinery in two inner corners of the building and a few in the yard, off the lanes
  const SPOTS = [[0.74, 0.27, 0], [0.70, 0.30, 2], [0.29, 0.72, 3], [0.33, 0.745, 1], [0.04, 0.47, 0], [0.96, 0.62, 2], [0.45, 0.06, 3], [0.58, 0.955, 1], [0.06, 0.06, 1]];
  for (const [fx, fy, ki] of SPOTS) { const k = TECH[ki];
    for (let t = 0; t < 40; t++) { const X = fx * T + (t ? (rnd() - 0.5) * 120 : 0), Y = fy * T + (t ? (rnd() - 0.5) * 90 : 0);
      if (solidD(X + k.ox, Y + k.oy) < Math.max(k.rx, k.ry) + 40 || laneD(wrap(X), wrap(Y)) < LANE_HW + Math.max(k.rx, k.ry) + 20) continue;
      if (placed.some(p => Math.hypot(wd(p.x - X), wd(p.y - Y)) < 100)) continue;
      placed.push({ k, x: wrap(X), y: wrap(Y) }); break; } }
}
console.log('props', placed.length, 'blue marks', blue.length, 'neon wall px', neon.size);

// ------------------------------------------------------------------ colours (PSO Mine 1)
const PANEL = [tex[86], tex[86], tex[95], tex[15]], HEX = tex[16], HAZ = tex[5], GRATE = tex[53];
const INNER = [tex[94], tex[89], tex[94]];
const TOP = tex[111], TOP2 = tex[2], FACES = [tex[88], tex[93], tex[87], tex[92]], NEON = tex[18], NEON2 = tex[10];
const nShade = fbm([[4, 1], [8, 0.6]]), nDirt = fbm([[10, 1], [20, 0.5], [40, 0.25]]), nRoom = fbm([[3, 1]]);
const TEAL = [0.72, 0.98, 1.0];
const PW = 192, PH = Math.round(192 / SYG);
const desat = (c, k) => { const l = (c[0] * 3 + c[1] * 6 + c[2]) / 10; for (let q = 0; q < 3; q++) c[q] += (l - c[q]) * k; return c; };
const hazard = (s, d) => ((Math.floor((s + d) / 9) & 1) ? [205, 130, 30] : [38, 34, 30]);   // floor plate size on screen
const plateHash = (px, py) => { let h = (px * 73856093) ^ (py * 19349663) ^ 0x5bd1e995; h = Math.imul(h ^ (h >>> 13), 0x5bd1e995); return ((h ^ (h >>> 15)) >>> 0) / 4294967296; };
// round 2 floors (user: the room styles looked random): two zones only. INSIDE the building = bright hex tiles
// (Mine 1 tex 16) with a darker steel band along its walls and one big neon emblem in the hall; the YARD around
// it = darker steel plates with a lit ring road whose spurs run to every bridge and every entrance. Entrances get
// a hazard threshold.
const HALL = [0.585 * T, 0.50 * T], EMB_R = 210;
const sampBil = (t, x, y) => { const x0 = Math.floor(x - 0.5), y0 = Math.floor(y - 0.5), fx = x - 0.5 - x0, fy = y - 0.5 - y0, a = samp(t, x0, y0), b = samp(t, x0 + 1, y0), c = samp(t, x0, y0 + 1), d = samp(t, x0 + 1, y0 + 1);
  return a.map((v, k) => (v * (1 - fx) + b[k] * fx) * (1 - fy) + (c[k] * (1 - fx) + d[k] * fx) * fy); };
// round 3 (user: the hall floor looked rough and repeating, the glyph incomplete): the hall is a clean procedural hex
// floor (ground space, so the hexes squash like the ground) and the emblem is drawn whole: two hex rings, six spokes,
// a lit core. The lanes are smooth brushed plates instead of a repeating texture.
const HEX_SZ = process.env.MINE_V2 === '0' ? 46 : 32;   // V2: smaller hexes (user 2026-12-18: too large)
function hexCell(x, y, HEX_S = HEX_SZ, screen = false) {   // screen: regular hexes on screen (not squashed with the ground);   // pointy-top hex grid in ground units -> { id, d: distance to the cell edge (0 = edge, ~1 = centre), nx, ny }
  const gx = x, gy = screen ? y : y * SYG, q = (Math.sqrt(3) / 3 * gx - gy / 3) / HEX_S, r = (2 / 3 * gy) / HEX_S;
  let rx = Math.round(q), rz = Math.round(r), ry = Math.round(-q - r); const dx = Math.abs(rx - q), dz = Math.abs(rz - r), dy = Math.abs(ry + q + r);
  if (dx > dy && dx > dz) rx = -ry - rz; else if (dy > dz) ry = -rx - rz; else rz = -rx - ry;
  const cx = HEX_S * Math.sqrt(3) * (rx + rz / 2), cy = HEX_S * 1.5 * rz, ox = (gx - cx) / HEX_S, oy = (gy - cy) / HEX_S;
  const e = Math.max(Math.abs(ox) * Math.sqrt(3) / 2 + Math.abs(oy) / 2, Math.abs(oy));   // 0 centre .. 1 edge (pointy top)
  if (process.env.MINE_V2 !== '0') { const e2 = Math.max(Math.abs(ox), Math.abs(ox) / 2 + Math.abs(oy) * Math.sqrt(3) / 2) / (Math.sqrt(3) / 2); return { id: plateHash(rx + 1000, rz + 1000), d: 1 - e2, ox, oy }; }   // V2: the true pointy-top edge distance (the line above is the flat-top one: only the corners came out, as dots)
  return { id: plateHash(rx + 1000, rz + 1000), d: 1 - e, ox, oy };
}
const hexR = (dx, dy) => Math.max(Math.abs(dy), Math.abs(dx) * Math.sqrt(3) / 2 + Math.abs(dy) / 2);   // flat-top hex apothem
function emblem(x, y) {   // glow amount 0..1 of the hall emblem at (x, y)
  const dx = x - HALL[0], dy = (y - HALL[1]) * SYG, hr = hexR(dx, dy), a = Math.atan2(dy, dx);
  let g = 0; const line = (v, w) => Math.max(0, 1 - Math.abs(v) / w);
  g = Math.max(g, line(hr - 200, 7), line(hr - 172, 3.5), line(hr - 70, 5));
  if (hr > 70 && hr < 172) { const sa = ((a + Math.PI / 6) % (Math.PI / 3) + Math.PI / 3) % (Math.PI / 3) - Math.PI / 6; g = Math.max(g, line(Math.sin(sa) * Math.hypot(dx, dy), 4)); }
  if (hr < 40) g = Math.max(g, 0.55 + 0.45 * line(hr - 40, 6));
  const halo = Math.max(0, 1 - Math.abs(hr - 200) / 40) * 0.25 + (hr < 70 ? 0.15 : 0);
  return Math.min(1, g + halo);
}
const nBrush = fbm([[160, 1], [320, 0.5]]);
const embAt = (x, y) => { const dx = x - HALL[0], dy = (y - HALL[1]) * SYG; if (Math.abs(dx) >= EMB_R || Math.abs(dy) >= EMB_R) return null;
  const t = sampBil(tex[0], (dx + EMB_R) * 128 / (2 * EMB_R), (dy + EMB_R) * 128 / (2 * EMB_R)); return t[3] > 30 ? t : null; };
// ---- V2 floor (user 2026-12-18: the Mine's floors looked too large and too clean, dark dots at plate crossings):
// yard = small worn steel plates (64 px, tone per plate, grain, scratches, tiny rivets, grime in the seams, oil
// stains, the odd vent / tread plate) instead of texture 86 stretched over 192 px (its bolt crosses were the dots);
// lanes = fine diamond tread plate, worn smooth down the middle, scuffed, chipped yellow paint, seams kept clear of
// crossings (the old rule left single dark pixels at lane corners). MINE_V2=0 = the old floor.
const V2 = process.env.MINE_V2 !== '0';
// hash value noise that does NOT touch rnd() (the layout / props draw from it): wraps every T px
function hnoise(cells, salt) { const cy = Math.max(1, Math.round(cells / SYG)), at = (x, y) => plateHash(((x % cells) + cells) % cells + salt, ((y % cy) + cy) % cy + salt * 7), sm = t => t * t * (3 - 2 * t);
  return (px, py) => { const fx = px * cells / T, fy = py * cy / T, x0 = Math.floor(fx), y0 = Math.floor(fy), tx = sm(fx - x0), ty = sm(fy - y0);
    const a = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * tx, b = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * tx; return a + (b - a) * ty; }; }
const nGritA = hnoise(320, 11), nGritB = hnoise(640, 23), nStain = hnoise(24, 37), nStain2 = hnoise(60, 41), nWear = hnoise(110, 53), nPaint = hnoise(900, 67);
const grit = (x, y) => 0.6 * nGritA(x, y) + 0.4 * nGritB(x, y);                                         // 0..1, 4-8 px mottling
const speck = (x, y) => plateHash(x * 3 + 17, y * 5 + 3);                                             // per pixel 0..1
const YP = 64, YPH = Math.round(64 / SYG);
function segD(px, py, ax, ay, bx, by) { const dx = bx - ax, dy = by - ay, t = Math.max(0, Math.min(1, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy || 1))); return Math.hypot(px - ax - dx * t, py - ay - dy * t); }
function yardV2(x, y) {
  const pxI = Math.floor(x / YP), pyI = Math.floor(y / YPH), h = plateHash(pxI + 500, pyI + 900), h2 = plateHash(pxI + 77, pyI + 3);
  const lx = x - pxI * YP, ly = y - pyI * YPH, ex = Math.min(lx, YP - 1 - lx), ey = Math.min(ly, YPH - 1 - ly);
  const tone = 0.86 + 0.2 * h;
  let c = [92 * tone, 110 * tone, 114 * tone];
  if (h2 < 0.05 && ex > 8 && ey > 6) {   // a vent: fine slats (the grate texture's slots read as big black holes)
    const sl = ((lx % 4) + 4) % 4; mul3(c, sl === 0 ? 0.42 : sl === 1 ? 0.62 : sl === 3 ? 1.05 : 0.9);
  } else if (h2 < 0.05 && (ex > 6 && ey > 4)) { mul3(c, 0.7);   // its sunk frame
  } else if (h2 > 0.9 && ex > 3 && ey > 2) {   // a tread plate
    const u = x, v = y * SYG, d = (Math.abs(((u + v) % 10 + 10) % 10 - 5) + Math.abs(((u - v) % 10 + 10) % 10 - 5));
    mul3(c, d < 2.2 ? 1.12 : d > 7 ? 0.9 : 1);
  }
  mul3(c, 0.9 + 0.2 * grit(x, y));                                                                     // mottling
  mul3(c, 0.96 + 0.08 * speck(x, y));                                                                  // grain
  for (let k = 0; k < 3; k++) { const a = plateHash(pxI * 3 + k, pyI + 11); if (a > 0.55) continue;    // scratches: short light strokes
    const ax = pxI * YP + plateHash(pxI, pyI * 3 + k) * YP, ay = pyI * YPH + plateHash(pxI + k, pyI) * YPH, an = a * 11, L = 10 + 26 * plateHash(k, pxI + pyI);
    if (segD(x, y, ax, ay, ax + Math.cos(an) * L, ay + Math.sin(an) * L / SYG) < 0.6) mul3(c, 1.18); }
  const near = Math.min(ex, ey * SYG); if (near < 4) mul3(c, 0.88 + 0.03 * near);                    // grime gathers in the seams
  if (lx === 0 || ly === 0) mul3(c, 0.55); else if (lx === 1 || ly === 1) mul3(c, 1.1);              // seam + its lit lip
  for (const [rx, ry] of [[4, 3], [YP - 5, 3], [4, YPH - 4], [YP - 5, YPH - 4]])                     // tiny rivets (lit top-left, shadow bottom-right)
    { if (lx === rx && ly === ry) mul3(c, 1.3); else if (lx === rx + 1 && ly === ry + 1) mul3(c, 0.65); }
  const st = nStain(x, y) * 0.65 + nStain2(x, y) * 0.35;                                              // oil / rust stains
  if (st > 0.62) lerp3(c, [44, 40, 34], ramp(st, 0.62, 0.8) * 0.45);
  if (speck(x + 9, y) > 0.997) lerp3(c, [120, 80, 50], 0.5);                                           // rust flecks
  return c;
}
function laneV2(x, y, alongX, nNear) {
  const across = alongX ? y * SYG : x, along = alongX ? x : y * SYG;
  const u = x, v = y * SYG, d = (Math.abs(((u + v) % 12 + 12) % 12 - 6) + Math.abs(((u - v) % 12 + 12) % 12 - 6));   // diamond tread
  const wear = Math.max(0, 1 - Math.abs(laneMid(x, y)) / (LANE_HW * 0.55)) * (0.55 + 0.45 * nWear(x, y));        // worn smooth down the middle
  let c = [76, 86, 90];   // a dark walkway channel between the light floors (PSO)
  const bump = d < 2.4 ? 1.12 : d < 3.2 ? 0.86 : 1;                                                    // a raised diamond, shadowed below
  mul3(c, 1 + (bump - 1) * (1 - 0.75 * wear));
  mul3(c, 0.9 + 0.18 * grit(x, y)); mul3(c, 0.96 + 0.08 * speck(x, y));
  if (wear > 0.35) mul3(c, 1 + 0.06 * (wear - 0.35));
  const sc = nStain2(x * 3.3, y * 3.3); if (sc > 0.7) lerp3(c, [64, 68, 66], ramp(sc, 0.7, 0.9) * 0.2);  // scuffs
  if (nNear === 1 && ((along % 128) + 128) % 128 < 1.5) mul3(c, 0.6);                                   // seams, clear of crossings
  else if (nNear === 1 && ((along % 128) + 128) % 128 < 3) mul3(c, 1.08);
  return c;
}
// signed distance across the nearest lane's centre line
const laneMid = (x, y) => { let best = 1e9, s = 0; for (const [a, b, c, e] of LANES) { const d = segD(x, y, a, b, c, e); if (d < best) { best = d; s = d; } } return s; };
// ---- V2 round 2 (user 2026-12-18 with PSO Mine screenshots): light glossy hex floors like PSO (big brushed hexes in
// the yard, small white hexes with gold seams in the hall), dark walkway channels, and PSO's ORANGE TRIM (map_machine01
// tex 5, 1:1, always running along its edge) wherever the yellow/black caution stripes were (they were slanted / straight /
// thick / thin by place)
const TRIM = tex[5];
// round 3 (user 2026-12-18): the white hall hexes were too bright / busy -> a Mine texture at 1:1, toned to the hall's
// teal (MINE_HALL = A: map_machine02 tex 54 octagon tiles, B: map_machine01 tex 15 brushed plates, C: tex 108 panel seams);
// doorway / bridge grates: map_machine02 tex 6 (64 px vent) at 1:1 instead of tex 53's big chain links at 1.4x
const tex2 = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_machine02.xvm')));
const HALL_T = { A: tex2[54], B: tex[15], C: tex[108] }[process.env.MINE_HALL || 'A'];
const VENT = tex2[6];
// round 4 (user 2026-12-18): the hall gets the yard's hex floor; the yard gets a Mine plate texture at 1:1 (screen px):
// MINE_YARD = A: map_machine01 tex 86 (the original plates, half the old size), B: map_machine02 tex 41 (the same plates
// cracked / worn), C: A and B mixed per 256 px tile. The dark bolt crosses (the black dots) -> a small faint bolt head.
const YARD_MODE = process.env.MINE_YARD || 'C';
const yardTile = (x, y) => YARD_MODE === 'A' ? tex[86] : YARD_MODE === 'B' ? tex2[41] : plateHash(Math.floor(x / 256) + 31, Math.floor(y / 256) + 5) < 0.55 ? tex2[41] : tex[86];
// C (user's pick 2026-12-18): clean and cracked blended through soft noise (no hard tile seams). Both textures share
// the same plate layout (tex 41 = tex 86 cracked), so the plates line up through the blend.
const nMix = hnoise(18, 83), nMix2 = hnoise(46, 89);
const CRACK_LO = +(process.env.MINE_CRACK || 0.6);   // round 6 (user: cracks a bit too common): cracked plates only where the mix noise is above this (was 0.42, ~half)
// 2026-12-20 texture-angle audit (user: "remember our angled perspective"): the plates were read straight top-down (1:1
// screen px); they now lie on the ground like every other floor: texture y = ground y * SYG (MINE_FLAT=1 = the old look).
// Only the texture reads move (ty); the mix / stain noise stays in map space, so the tile still wraps.
const MINE_TSYG = process.env.MINE_FLAT === '1' ? 1 : SYG;
function yardTex(x, y) {
  const ty = y * MINE_TSYG;
  let t = yardTile(x, ty), c = samp(t, x, ty).slice(0, 3);
  if (YARD_MODE === 'C') { t = tex[86]; const m = ramp(nMix(x, y) * 0.7 + nMix2(x, y) * 0.3, CRACK_LO, CRACK_LO + 0.12), a = samp(tex[86], x, ty), b = samp(tex2[41], x, ty); c = [0, 1, 2].map(k => a[k] + (b[k] - a[k]) * m); }
  const u = ((x % 128) + 128) % 128, v = ((ty % 128) + 128) % 128, bd = Math.hypot(u - 64, v - 64);
  if (bd < 19) {   // bolt cross -> what lies 24 px further along the same row / column: the seams run on through it (round 5:
    // the plain patch + bolt head left the seams stopping short at every plate corner)
    const du = u - 64, dv = v - 64, q = Math.abs(du) < Math.abs(dv) ? [x, ty + (dv >= 0 ? 24 : -24)] : [x + (du >= 0 ? 24 : -24), ty];
    const r = YARD_MODE === 'C' ? (() => { const m = ramp(nMix(x, y) * 0.7 + nMix2(x, y) * 0.3, CRACK_LO, CRACK_LO + 0.12), a = samp(tex[86], q[0], q[1]), b = samp(tex2[41], q[0], q[1]); return [0, 1, 2].map(k => a[k] + (b[k] - a[k]) * m); })() : samp(t, q[0], q[1]).slice(0, 3);
    lerp3(c, r, bd < 15 ? 1 : (19 - bd) / 4); }
  desat(c, 0.35); mul3(c, [0.5, 0.62, 0.64].map(k => k * (0.95 + 0.08 * plateHash(Math.floor(x / 128), Math.floor(ty / 128)))));
  mul3(c, 0.95 + 0.08 * grit(x, y));
  return c;
}
// the grate (tex 53) at HALF its old size (user: keep it, just smaller): 2x2 averaged so the links stay clean
const grateHalf = (x, y) => { const a = [0, 0, 0]; for (const [dx, dy] of [[0, 0], [0.7, 0], [0, 0.56], [0.7, 0.56]]) { const g = samp(GRATE, (x + dx) * 1.4, (y + dy) * SYG * 1.4); for (let k = 0; k < 3; k++) a[k] += g[k] / 4; } return mul3(a, [0.5, 0.62, 0.66]); };
const vent = (x, y) => mul3(samp(VENT, x, y).slice(0, 3), [0.62, 0.72, 0.76]);
const trimC = (along, across, w) => { const v = 3 + Math.min(1, Math.max(0, across / w)) * 44; const p = samp(TRIM, along, v); return [Math.min(255, p[0] * 1.15 + 8), Math.min(255, p[1] * 1.1 + 4), p[2]]; };
// a trim corner (round 5): where an edge turns, a ribbed orange cap without the dark links (they were cut / smeared)
const capC = (x, y, across, w) => { let u = x + y; for (let k = 0; k < 4; k++) { const p = trimC(u, across, w); if (p[0] + p[1] + p[2] > 240) return p; u += 11; } return [215, 140, 25]; };
const cornerOf = (arr, x, y) => { const gx = Math.abs(arr[y * T + wrap(x + 1)] - arr[y * T + wrap(x - 1)]), gy = Math.abs(arr[wrap(y + 1) * T + x] - arr[wrap(y - 1) * T + x]); return Math.min(gx, gy) > 0.4 * Math.max(gx, gy); };
const alongOf = (arr, i, x, y) => { const gx = arr[y * T + wrap(x + 1)] - arr[y * T + wrap(x - 1)], gy = arr[wrap(y + 1) * T + x] - arr[wrap(y - 1) * T + x]; return Math.abs(gx) > Math.abs(gy) ? y * SYG : x; };
const doorVert = (x, y) => { for (const [a, b, c, d] of DOORS) { if (a === c ? Math.abs(x - a) < WALL_T / 2 + 2 && y > b && y < d : Math.abs(y - b) < WALL_T / 2 + 2 && x > a && x < c) return a === c; } return false; };
function yardHex(x, y) {   // the yard: PSO's big light brushed hexes (tex 16's look), bevelled seams, a soft gloss, a little wear
  const hc = hexCell(x, y, 30, process.env.MINE_FLAT === '1'), id = hc.id;   // ground hexes (flattened by the camera) since the 2026-12-20 angle audit; MINE_FLAT=1 = regular screen hexes
  const c = [168, 190, 194].map(v => v * (0.93 + 0.1 * id));
  mul3(c, 0.95 + 0.07 * plateHash(y, Math.floor(id * 9973)));                                       // brushed: per-row streaks inside each hex
  mul3(c, 1 + 0.07 * Math.sin((x - y * 1.6) / 95));                                                  // broad gloss bands (PSO's shiny floors)
  if (hc.d < 0.045) c.splice(0, 3, 72, 88, 94); else if (hc.d < 0.1) mul3(c, 1 + 0.1 * Math.sign(-hc.ox - hc.oy));
  if (id > 0.975 && hc.d > 0.12 && hc.d < 0.2) c.splice(0, 3, 175, 45, 45);                           // the odd red-marked hex (tex 16 / your 2nd screenshot)
  mul3(c, 0.95 + 0.08 * grit(x, y)); mul3(c, 0.98 + 0.04 * speck(x, y));
  const st = nStain(x, y) * 0.65 + nStain2(x, y) * 0.35; if (st > 0.66) lerp3(c, [80, 92, 96], ramp(st, 0.66, 0.85) * 0.25);
  return c;
}
function hallTex(x, y) {
  const p = samp(HALL_T, x, y).slice(0, 3); desat(p, 0.45);
  const l = (p[0] * 3 + p[1] * 6 + p[2]) / 10, k = 118 / 175;   // tone: bright PSO tiles brought down to the hall's mid teal
  const c = [(l + (p[0] - l) * 0.6) * k * 0.82, (l + (p[1] - l) * 0.6) * k * 0.96, (l + (p[2] - l) * 0.6) * k];
  mul3(c, 0.96 + 0.06 * grit(x, y)); return c;
}
function hallHex(x, y) {   // the hall: small white hexes with gold seams (the tiled floor in your 1st screenshot)
  const hc = hexCell(x, y, 19), c = [206, 214, 210].map(v => v * (0.95 + 0.06 * hc.id));
  if (hc.d < 0.075) c.splice(0, 3, 170, 145, 80); else if (hc.d < 0.16) mul3(c, 1 + 0.07 * Math.sign(-hc.ox - hc.oy));
  mul3(c, 1 + 0.05 * Math.sin((x - y * 1.6) / 80)); mul3(c, 0.96 + 0.06 * grit(x, y));
  return c;
}
const img = new Float32Array(T * T * 3);
// room centres (for the floor emblem): flood-fill the 3x3 grid by the sketch's thirds
for (let y = 0; y < T; y++) for (let x = 0; x < T; x++) {
  const i = y * T + x, k = kindAt[i], tb = topB(x, y);
  let c;
  if (tb) {   // bulkhead top (round 4: must read as solid roof, not floor): neutral grey roof plates, a raised bright
    // lip all round with a dark groove inside it, diagonal warning hatching along the lip
    const e = dTopEdge[i];
    const p = samp(tex[86], x * 0.9, y * SYG * 0.9).slice(0, 3); desat(p, 0.85); c = mul3(p, 0.62);
    if (V2) { const g = 0.62 * 150 * (0.9 + 0.2 * grit(x, y)) * (0.96 + 0.08 * speck(x, y)); c = [g, g * 1.02, g * 1.04]; }   // no bolt crosses on the roofs either (V2)
    if (((x + y) & 15) < 1) mul3(c, 0.85);
    if (e < 3) c = topB(x, y - 3) ? [175, 182, 185] : [195, 202, 205];
    else if (e < 6) c = [28, 32, 34];
    else if (e < 14) c = V2 ? (cornerOf(dTopEdge, x, y) ? capC(x, y, e - 6, 8) : trimC(alongOf(dTopEdge, i, x, y), e - 6, 8)) : (Math.floor((x - y) / 7) & 1) ? [92, 98, 100] : [62, 66, 68];
  } else if (k === BULK) {   // bulkhead face: PSO wall panels in 128 px bays split by steel pilasters; neon bays where the sketch is blue
    let v = 0; while (v < FACE_H + 4 && !topB(x, y - v)) v++;   // v = px below the top's south rim
    const ft = Math.min(1, v / FACE_H), sc = 256 / FACE_H, bx = wrap(x) % 128, bay = Math.floor(wrap(x) / 128);
    // round 3 (user): which side the face looks onto decides its panels - the yard side keeps PSO's steel bays with
    // neon, the hall side gets warm lab panels (tex 94 / 89), the faces framing a doorway get a door frame
    let fb = y; while (fb < y + 400 && footB(x, fb + 1)) fb++;
    const inner = inside(x, fb + 30), frame = doorFrame(x, fb);
    const f = inner ? INNER[Math.floor(plateHash(bay, 9) * INNER.length)] : FACES[Math.floor(plateHash(bay, 7) * FACES.length)];
    c = samp(f, bx * sc, v * sc).slice(0, 3); desat(c, inner ? 0.15 : 0.3);
    if (frame) {   // door frame: steel jamb, hazard chevrons up both edges, a green status lamp under the lintel
      const p = samp(TOP2, x * 2, v * 2); c = [p[0] * 0.45 + 55, p[1] * 0.45 + 60, p[2] * 0.45 + 64];
      const ex = frame.edge; if (ex < 12) c = V2 ? trimC(v * 1.6, ex, 12) : hazard(v * 1.4 + (frame.side ? -x : x), 0);
      if (v > 14 && v < 24 && Math.abs(frame.mid) < 10) c = [80, 240, 140];
      if (v < 6) c = [150, 160, 165];
    } else if (!inner && faceNeon(x, y) && v > 12 && v < FACE_H - 10 && bx > 14 && bx < 114) {   // neon panel: the glowing half of tex 18
      const n = samp(NEON, 64 + (bx - 14) * 0.63, (v - 12) * 128 / (FACE_H - 22));
      const edge = Math.min(v - 12, FACE_H - 10 - v, bx - 14, 114 - bx); c = edge < 2 ? [60, 80, 90] : [n[0] * 1.05, n[1] * 1.1, n[2] * 1.15];
    }
    if (bx < 6 || bx > 121) { const p = samp(TOP2, bx * 4, v * 3); c = [p[0] * 0.5 + 40, p[1] * 0.5 + 45, p[2] * 0.5 + 50]; if (bx < 2 || bx > 125) mul3(c, 0.6); }
    const kk = v < 3 ? 1.3 : 1.0 - 0.45 * Math.pow(ft, 1.2); mul3(c, kk);
  } else if (k === PIT) {   // pit: a floor plate's side face right under its edge, then dark depth with a faint blue glow
    let up = 0; while (up < DROP_H + 2 && kindAt[wrap(y - up - 1) * T + x] === PIT && !topB(x, y - up - 1)) up++;
    const aboveFloor = up < DROP_H && kindAt[wrap(y - up - 1) * T + x] === 0;
    const depth = dFloor[i];
    if (aboveFloor) {   // side face of the plate above: hazard lip, then dark machinery
      const s = samp(tex[110], x * 0.8, up * 2.5).slice(0, 3);
      c = V2 ? (up < 7 ? trimC(x, up, 7) : mul3(s, 0.7 - 0.5 * up / DROP_H)) : up < 5 ? hazard(x, up) : mul3(s, 0.7 - 0.5 * up / DROP_H);
    } else {
      const g = 0.5 + 0.5 * Math.sin(x * 0.045 + Math.sin(y * 0.02) * 2);
      const glow = Math.exp(-depth / 60) * 0.45 + 0.12 * g * Math.exp(-depth / 140);
      c = [5 + 15 * glow, 8 + 60 * glow, 14 + 110 * glow];
    }
    if (guard[i] || guard[wrap(y - 1) * T + x] || guard[wrap(y + 1) * T + x]) c = [90, 220, 255];
  } else {   // floor
    const ds = dSolid[i], door = doorAt(x, y), inB = door < 0 && inside(x, y);
    const px = Math.floor(x / PW), py = Math.floor(y / PH), h = plateHash(px, py);
    const lane = inB ? 1e9 : laneD(x, y);
    const gx = Math.min(x - px * PW, (px + 1) * PW - x), gy = y - py * PH, gy2 = (py + 1) * PH - y;
    if (inB && ds >= 70) {   // the hall: clean hex tiles, a soft bevel (light from the upper left), a few lit tiles
      const hc = hexCell(x, y), base = 124 + 10 * hc.id;
      c = [base * 0.78, base * 0.96, base];
      if (V2) { if (hc.d < 0.05) mul3(c, 0.7); else if (hc.d < 0.11) mul3(c, 1 + 0.09 * Math.sign(-hc.ox - hc.oy)); }   // continuous seams (the thin ones only showed at the corners: dots)
      else if (hc.d < 0.035) c = [52, 64, 68]; else if (hc.d < 0.09) mul3(c, 1 + 0.12 * Math.sign(-hc.ox - hc.oy));
      if (hc.id > 0.985 && hc.d > 0.09) lerp3(c, [110, 200, 210], 0.2);
      mul3(c, 0.97 + 0.06 * nBrush(x, y));
      if (V2) c = yardHex(x, y);   // round 4: the hex floor moved in here
      if (false) { mul3(c, 0.93 + 0.12 * grit(x, y)); mul3(c, 0.97 + 0.06 * speck(x, y)); const sc = nStain2(x * 3.1, y * 3.1); if (sc > 0.72) lerp3(c, [70, 80, 82], ramp(sc, 0.72, 0.9) * 0.18); }
    } else if (!inB && lane < LANE_HW) {   // lanes: smooth brushed light plates, seams across every 160 px
      const alongX = (() => { for (const [a, b, c2, e] of LANES) if (b === e && Math.abs(y - b) < LANE_HW + 2 && x >= Math.min(a, c2) - LANE_HW && x <= Math.max(a, c2) + LANE_HW) return true; return false; })();
      const along = alongX ? x : y * SYG, k = 0.94 + 0.08 * nBrush(alongX ? 0 : x * 6, alongX ? y * 6 : 0);
      c = [128 * k, 142 * k, 144 * k];
      if (V2) { let nn = 0; for (const [a, b, c2, e] of LANES) if (segD(x, y, a, b, c2, e) < LANE_HW + 28) nn++; c = laneV2(x, y, alongX, nn); }
      let n = 0; for (const [a, b, c2, e] of LANES) { const ddx = Math.max(Math.min(a, c2) - x, 0, x - Math.max(a, c2)), ddy = Math.max(Math.min(b, e) - y, 0, y - Math.max(b, e)); if (ddx * ddx + ddy * ddy < LANE_HW * LANE_HW) n++; }
      if (!V2 && n === 1 && ((along % 160) + 160) % 160 < 2) c = [70, 80, 82];   // seams only on a single lane: crossings stay one clean plate (round 4)
    } else {
      const pt = inB ? tex[86] : tex[86], u = (x - px * PW) * 256 / PW, v = (y - py * PH) * 256 / PH;
      c = samp(pt, u * pt.w / 256, v * pt.h / 256).slice(0, 3); desat(c, 0.35);
      if (inB) mul3(c, [0.55, 0.68, 0.7]); else mul3(c, [0.42, 0.52, 0.54].map(v => v * (0.92 + 0.16 * h)));
      if (gx < 1.2 || gy2 < 1.2) mul3(c, 0.5); else if (gy < 1.2) mul3(c, 1.12);
      if (V2) c = inB ? laneV2(x, y, true, 0) : yardTex(x, y);   // hall border band = dark walkway steel
    }
    if (V2 && !inB && lane < LANE_HW && lane >= LANE_HW - 12) { let ax = false, bd2 = 1e9; for (const [a, b, c2, e] of LANES) { const d = segD(x, y, a, b, c2, e); if (d < bd2) { bd2 = d; ax = b === e; } }  c = trimC(ax ? x : y * SYG, LANE_HW - lane, 12); }   // orientation of the nearest lane: perpendicular trims meet on a diagonal (mitre)
    else if (!V2 && !inB && Math.abs(lane - LANE_HW) < 3) { const p = [215, 170, 40]; if (V2) { mul3(p, 0.85 + 0.2 * grit(x, y)); const ch = nPaint(x, y) * 0.6 + speck(x, y + 5) * 0.4; if (ch > 0.7) lerp3(p, c, ramp(ch, 0.7, 0.8) * 0.75); } c = p; }                  // the lane's yellow edge lines
    if (inB && Math.abs(ds - 70) < 2) c = [60, 140, 150];                         // the hall's teal border line
    if (!(inB && ds >= 70)) lerp3(c, [40, 55, 58], ramp(nDirt(x, y), 0.62, 0.8) * 0.12);
    if (inB) { const g = emblem(x, y); if (g > 0) lerp3(c, [120, 235, 245], g * 0.9); }
    if (door >= 0 && V2 && door > WALL_T / 2 - 10) c = trimC(doorVert(x, y) ? y * SYG : x, door - (WALL_T / 2 - 10), 10);
    else if (door >= 0) c = door > WALL_T / 2 - 10 ? hazard(x + y, 0) : V2 ? grateHalf(x, y) : mul3(samp(GRATE, x * 0.7, y * SYG * 0.7).slice(0, 3), [0.5, 0.62, 0.66]);   // grated threshold, hazard strips at both ends
    else if (ds >= 5 && ds < 13) c = V2 ? (cornerOf(dSolid, x, y) ? capC(x, y, ds - 5, 8) : trimC(alongOf(dSolid, i, x, y), ds - 5, 8)) : hazard(x + y, ds);
    const cellI = Math.floor(y / SNAP) * NC + Math.floor(x / SNAP);
    if (cellBand[cellI] && ds >= 13) { if (V2) c = grateHalf(x, y); else { const g = samp(GRATE, x * 0.7, y * SYG * 0.7); c = mul3(g.slice(0, 3), [0.5, 0.62, 0.66]); } }
    if (ds < 5) c = ds < 2.5 ? [135, 145, 150] : [55, 62, 66];   // steel lip at the edge
    const ao = 1 - 0.4 * Math.exp(-ds / 18); mul3(c, ao);
    const sx = wrap(x - 18), sy = wrap(y - 24); if (topB(sx, sy) || footB(sx, sy)) mul3(c, 0.72);
  }
  const sh = 0.88 + 0.2 * nShade(x, y), o = i * 3;
  img[o] = c[0] * sh; img[o + 1] = c[1] * sh; img[o + 2] = c[2] * sh;
}
for (const p of placed) {   // prop shadows
  const cx = p.x + p.k.ox + 6, cy = p.y + p.k.oy + 5, rx = p.k.rx * 1.25 + 10, ry = p.k.ry * 1.35 + 8;
  for (let y = Math.floor(cy - ry); y <= cy + ry; y++) for (let x = Math.floor(cx - rx); x <= cx + rx; x++) {
    const e = Math.pow((x - cx) / rx, 2) + Math.pow((y - cy) / ry, 2); if (e >= 1) continue;
    const kk = 1 - 0.5 * ramp(1 - e, 0, 0.6), o = (wrap(y) * T + wrap(x)) * 3; for (let q = 0; q < 3; q++) img[o + q] *= kk;
  }
}
// mood: Mine teal, a little darker and calmer
{ const m = [0, 0, 0]; for (let i = 0; i < T * T; i++) for (let k = 0; k < 3; k++) m[k] += img[i * 3 + k] / (T * T);
  const tint = [0.86, 0.98, 1.02];
  for (let i = 0; i < T * T; i++) for (let k = 0; k < 3; k++) img[i * 3 + k] = (m[k] + (img[i * 3 + k] - m[k]) * 0.85) * 0.82 * tint[k]; }

// ------------------------------------------------------------------ previews
const clamp = v => v < 0 ? 0 : v > 255 ? 255 : v;
if (PREVIEW) {
  fs.mkdirSync(PREVIEW, { recursive: true });
  const A = require('./atlaslib.js'), atlas = A.read(fs.readFileSync(path.join(__dirname, '..', 'assets', 'sprites.dat')));
  const spr = {}; for (const s of atlas.sprites) if (/^prop_|^pl_A_0$|^en_booma_0_0$/.test(s.name)) spr[s.name] = { s, px: A.rgba(atlas, s) };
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
  view(0, 0, T, T, 4, 'mine_tile.png');
  view(-C, -C, 2 * T, 2 * T, 8, 'mine_tiled_2x2.png', { grid: true });
  const v = (fx, fy, name) => { const x0 = Math.round(fx * T - 427), y0 = Math.round(fy * T - 240);
    const free = (x, y) => { for (let r = 0; r < 400; r += 8) for (let a = 0; a < 6.28; a += 0.4) { const X = x + Math.cos(a) * r, Y = y + Math.sin(a) * r; if (solidD(X, Y) > 24) return [X, Y]; } return [x, y]; };
    const [px1, py1] = free(x0 + 427, y0 + 260), [px2, py2] = free(x0 + 300, y0 + 330);
    view(x0, y0, 854, 480, 1, name, { extra: [{ sp: spr.pl_A_0, x: px1, y: py1 }, { sp: spr.en_booma_0_0, x: px2, y: py2 }] }); };
  for (const s of (process.env.MM_VIEWS || '0.205,0.66,mine_view_west_door;0.0,0.28,mine_view_bridge;0.60,0.86,mine_view_south;0.58,0.42,mine_view_hall;0.38,0.30,mine_view_steps;0.86,0.37,mine_view_east_door').split(';')) {
    const [a, b, n] = s.split(','); v(+a, +b, n + '.png'); }
  console.log('previews in', PREVIEW);
}

// ------------------------------------------------------------------ game file: RSM1 (+ props) + RSW1, as forest_map.dat
if (OUT) {
  const wall = new Uint8Array(G * G), pgrid = new Uint8Array(G * G).fill(255);
  for (let gy = 0; gy < G; gy++) for (let gx = 0; gx < G; gx++) { const i = (gy * CELL + CELL / 2) * T + gx * CELL + CELL / 2;
    wall[gy * G + gx] = isSolid(gx * CELL + CELL / 2, gy * CELL + CELL / 2) ? 0 : Math.min(255, Math.round(dSolid[i] / 2)); }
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
  fs.writeFileSync(path.join(OUT, 'mine_map.dat'), Buffer.concat([hdr, pb, Buffer.from(idx), Buffer.from(pgrid), pr, Buffer.from('RSW1'), Buffer.from(wall)]));
  let open = 0; for (const v of wall) if (v * 2 >= 16) open++;
  console.log('mine_map.dat', T, 'props', placed.length, 'open cells', open, 'of', G * G);
}
