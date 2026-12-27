// De Rol Le raft fight mockup v2, drawn with the game's camera convention: ground at screen y = world y,
// height h lifts a point h px up the screen (like the cave cliff faces). node raftmock2.js out.png [t]
const fs = require('fs');
const ROOT = require('path').resolve(__dirname, '..', '..', '..').replace(/\\/g, '/'), DVD = ROOT + '/dvd';
const R = require(ROOT + '/_npc_previews/tools/render.js'), A = require(ROOT + '/homebrew/ragol-survivors/tools/atlaslib.js');
const S = process.env.RAFT_DIR || '.';   // the folder with raftrender.js's output and a drl/ sprite bake
const W = 854, H = 480, img = new Float32Array(W * H * 3), zb = new Float32Array(W * H).fill(-1e9);
const ob = R.decodeXVM(fs.readFileSync(DVD + '/obj_boss2_common.xvm'));
const mir = (a, n) => { a = ((Math.floor(a) % (2 * n)) + 2 * n) % (2 * n); return a < n ? a : 2 * n - 1 - a; };
const samp = (t, x, y) => { const k = (mir(y, t.h) * t.w + mir(x, t.w)) * 4; return [t.px[k], t.px[k + 1], t.px[k + 2]]; };
const put = (x, y, c, a = 1) => { x |= 0; y |= 0; if (x < 0 || y < 0 || x >= W || y >= H) return; const o = (y * W + x) * 3; for (let k = 0; k < 3; k++) img[o + k] += (c[k] - img[o + k]) * a; };
const mul = (c, k) => c.map(v => v * k), mix = (a, b, t) => a.map((v, i) => v + (b[i] - v) * t);
const scroll = +(process.argv[3] || 0);   // the raft rushes north: world y scrolls

// ---- sewer pipe: circle in x/h, axis along y. Water at h = 0 between x = CX +- WH.
const CX = 427, WH = 350, RP = 470, HC = Math.sqrt(RP * RP - WH * WH), RIB = 170;
const L = [-0.5, 0.75]; // light from upper left (x, h)
for (let sy = 0; sy < H; sy++) for (let sx = 0; sx < W; sx++) {
  const dx = sx - CX; let c;
  if (Math.abs(dx) > WH) {   // pipe wall below its centre: h(x), world y = sy + h
    const h = HC - Math.sqrt(RP * RP - dx * dx), wy = sy + h + scroll;
    const nx = -dx / RP, nh = (HC - h) / RP;                  // normal toward the pipe centre
    const lit = Math.max(0, nx * L[0] + nh * L[1]) * 0.7 + 0.3;
    const u = Math.atan2(h - HC, dx) * RP;                    // arc length around the pipe
    c = mul(samp(ob[26], u * 0.5, wy * 0.5), 0.9);
    c = mix(c, samp(ob[31], u * 0.5, wy * 0.5), 0.2 + 0.25 * Math.max(0, 1 - h / 50));   // grime / moss low down
    const rib = ((wy % RIB) + RIB) % RIB;                     // ring ribs: a raised band, lit top edge, shadow below it
    if (rib < 18) c = mul([120, 130, 140], rib < 4 ? 1.6 : 1.05 - rib * 0.012);
    else if (rib < 30) c = mul(c, 0.35 + (rib - 18) * 0.05);
    if (rib >= 5 && rib < 13 && ((Math.floor(u / 28) % 2) === 0) && Math.abs((u % 28) - 14) < 3) c = [200, 205, 210];   // bolts
    c = mul(c, lit * (0.55 + 0.45 * Math.min(1, h / 40)));
    const wet = Math.max(0, 1 - h / 26); c = mix(c, [20, 40, 15], wet * 0.6);   // wet band at the waterline
  } else {                   // water
    const wy = sy + scroll, bx = sx >> 1, by = Math.floor(wy / 2);
    const t = samp(ob[32 + ((scroll / 6) | 0) % 29], bx / 0.92, by / 0.92), lum = (t[0] * 0.3 + t[1] * 0.59 + t[2] * 0.11) / 255;
    const BAY = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5], d = (BAY[(by & 3) * 4 + (bx & 3)] / 16 - 0.47) / 5;
    const WPAL = [[10, 20, 8], [20, 38, 12], [34, 58, 16], [52, 82, 22], [78, 112, 32], [120, 156, 60]];
    c = WPAL[Math.max(0, Math.min(5, Math.floor((Math.pow(Math.min(1, lum * 1.1), 1.3) + d * 0.6) * 6)))];
    const edge = WH - Math.abs(dx); if (edge < 40) c = mul(c, 0.55 + 0.45 * edge / 40);   // shade under the pipe wall
    const qx = sx & ~1, st = Math.sin(qx * 0.29) * Math.sin(qx * 0.071 + 1.3); if (st > 0.9 && (((wy & ~1) + qx * 13) % 140 + 140) % 140 < 14) c = WPAL[4];
  }
  const o = (sy * W + sx) * 3; img[o] = c[0]; img[o + 1] = c[1]; img[o + 2] = c[2];
}
// ---- the raft: deck square 288 x 288 (world), floating HD px above the water, raised rim, corner posts
const RS = 288, HD = 26, RIM = 7, RX = CX - RS / 2, RY = 120;   // RY = world y of the north edge
const deckY = y => y - HD;                                       // screen y of a deck point
// wake (PSO: TObjBoss2RaftSplash particles at the stern): churned foam in 2x2 blocks behind the raft that
// spreads out and breaks up with distance; ragged edges from a hash, not lines
const hash = (x, y) => { let h = (x * 374761393 + y * 668265263) ^ 0x5bd1e995; h = Math.imul(h ^ (h >>> 13), 1274126177); return ((h ^ (h >>> 16)) >>> 0) / 4294967296; };
const foamBlock = (bx, by, dens) => { if (dens <= 0) return; const r = hash(bx, by + (scroll >> 1));
  if (r < dens) { const c = r < dens * 0.3 ? [104, 138, 50] : [78, 112, 32]; for (let j = 0; j < 2; j++) for (let i = 0; i < 2; i++) put(bx * 2 + i, by * 2 + j, c, 0.75); } };
const WX0 = 273, WX1 = 580, WB = 374;
for (let by = WB >> 1; by < H >> 1; by++) for (let bx = (WX0 - 80) >> 1; bx < (WX1 + 80) >> 1; bx++) {
  const south = by * 2 - WB, sx = bx * 2; if (south < 0) continue;
  // two churned trails behind the pontoons (PSO's two stern splash points), widening and thinning out
  let dens = 0;
  for (const px of [WX0 + 58, WX1 - 58]) {
    const w = 18 + south * 0.3 + (hash(by >> 1, px) - 0.5) * 8, d = Math.abs(sx - px + Math.sin(by * 0.35 + px) * 4);
    dens = Math.max(dens, Math.exp(-Math.max(0, d - w) / 5) * Math.exp(-south / 34) * Math.min(1, (south + 4) / 10));
  }
  foamBlock(bx, by, dens * 0.3 * (0.4 + 0.6 * hash(bx >> 2, (by + (scroll >> 2)) >> 2)));
}
// drop shadow of the raft on the water (offset by the light)

// PSO's raft (map_boss02n.rel objects 0+1) rendered at the game camera (raftrender.js), water through the middle
{ const RW = 640, raw = fs.readFileSync(S + '/raft_pso_40.png.raw'), full = fs.readFileSync(S + '/raft_pso_40.png.full.raw'), ox = CX - 320, oy = RY - 205 + 14;
  const on = (b, x, y) => x >= 0 && y >= 0 && x < RW && y < RW && b[(y * RW + x) * 4 + 3];
  for (let y = 0; y < RW; y++) for (let x = 0; x < RW; x++) { const k = (y * RW + x) * 4;
    if (raw[k + 3]) put(ox + x, oy + y, [raw[k], raw[k + 1], raw[k + 2]]);
    else if (full[k + 3]) put(ox + x, oy + y, [full[k] * 0.4, full[k + 1] * 0.55, full[k + 2] * 0.3], 0.3);
    else if (on(full, x - 6, y - 6)) put(ox + x, oy + y, [0, 0, 0], 0.3);   // shadow on the water
    if (raw[k + 3] && !on(raw, x, y + 1) && on(full, x, y + 1)) { put(ox + x, oy + y + 1, [104, 138, 50], 0.8); } }
  // object 2: additive sheen over the open middle (water under the beams)
  for (let y = RY + 20; y < RY + 260; y++) for (let x = CX - 60; x < CX + 60; x++) put(x, y, [120, 200, 140], 0.08); }
// ---- sprites (from the atlases)
const at = A.read(fs.readFileSync(ROOT + '/homebrew/ragol-survivors/assets/sprites.dat')), da = A.read(fs.readFileSync(S + '/drl/sprites.dat'));
const blit = (atlas, name, x, y, f) => { const s = atlas.sprites.find(q => q.name === name); if (!s) throw new Error(name); const px = A.rgba(atlas, s);
  for (let j = 0; j < s.h; j++) for (let i = 0; i < s.w; i++) { const k = (j * s.w + i) * 4; if (!px[k + 3]) continue; let c = [px[k], px[k + 1], px[k + 2]]; let a = 1; if (f) [c, a] = f(c, j / s.h, i, j); put(x - s.ax + i, y - s.ay + j, c, a); } };
const ell = (cx, cy, rx, ry, c, a, soft = 1) => { for (let y = -ry; y <= ry; y++) for (let x = -rx; x <= rx; x++) { const e = (x * x) / (rx * rx) + (y * y) / (ry * ry); if (e < 1) put(cx + x, cy + y, c, a * (soft ? 1 - e : 1)); } };
const ring = (cx, cy, rx, ry, c, a) => { for (let k = 0; k < 160; k++) { const t = k / 160 * 6.283; put(cx + Math.cos(t) * rx, cy + Math.sin(t) * ry, c, a); } };
// De Rol Le in the west lane, low in the water: foam collar, belly under the surface tinted to the water
const DX = 190, DY = 330;
ell(DX + 8, DY - 30, 70, 150, [0, 0, 0], 0.25);
blit(da, 'en_derolle_4_3', DX, DY, (c, v) => [mix(c, [40, 70, 20], Math.max(0, (v - 0.45) * 1.3)), v > 0.92 ? 0.4 : 1]);
for (let by = (DY - 70) >> 1; by < H >> 1; by++) for (let bx = (DX - 120) >> 1; bx < (DX + 120) >> 1; bx++) {
  const t = (by * 2 - (DY - 60)) / 200, w = 14 + Math.max(0, t) * 70, dx = Math.abs(bx * 2 - DX);
  foamBlock(bx, by, (t < -0.05 ? 0 : 0.18 * Math.exp(-Math.abs(dx - w) / 7) * (1 - Math.min(1, t))) * (0.5 + 0.5 * hash(bx >> 2, by >> 2))); }
for (let by = (DY - 64) >> 1; by < (DY - 40) >> 1; by++) for (let bx = (DX - 22) >> 1; bx < (DX + 22) >> 1; bx++) foamBlock(bx, by, 0.25 - Math.abs(bx * 2 - DX) / 60);
// beam warning lane at deck height across the raft and both lanes + the beam source glow at his head
const BY = RY + 100;
for (let sx = CX - WH; sx < CX + WH; sx++) { const onDeck = sx >= RX && sx < RX + RS; const yy = onDeck ? deckY(BY) : BY;
  for (let d = -13; d <= 13; d++) put(sx, yy + d, [255, 70, 60], 0.16 + (Math.abs(d) < 2 ? 0.25 : 0)); }
// mines floating 14 px over the deck, with their shadows on it
for (const [mx, my] of [[RX + 60, RY + 220], [RX + 215, RY + 60], [RX + 235, RY + 205]]) {
  ell(mx + 3, deckY(my) + 2, 11, 5, [0, 0, 0], 0.55);
  const hy = deckY(my) - 14; ell(mx, hy, 8, 8, [255, 120, 220], 0.9, 0); ell(mx - 2, hy - 2, 3, 3, [255, 240, 255], 1, 0); ring(mx, hy, 11, 11, [255, 150, 230], 0.5);
}
// falling ceiling junk: warning ellipse + shadow on the deck, the rock still high above it
{ const jx = RX + 95, jy = RY + 70; ell(jx, deckY(jy), 26, 13, [0, 0, 0], 0.5); ring(jx, deckY(jy), 30, 15, [255, 210, 80], 0.8);
  const hy = deckY(jy) - 150; for (let k = 1; k < 40; k++) for (const ox of [-9, 0, 9]) put(jx + ox, hy - 12 - k, [200, 200, 190], 0.25 * (1 - k / 40)); ell(jx, hy, 15, 12, [95, 90, 80], 1, 0); ell(jx - 4, hy - 4, 6, 4, [150, 145, 130], 1, 0); }

// player on the deck
ell(CX - 100, deckY(RY + 175) + 2, 15, 6, [0, 0, 0], 0.5); blit(at, 'pl_A_3_0', CX - 100, deckY(RY + 175));

const px = new Uint8Array(W * H * 4); for (let i = 0; i < W * H; i++) { for (let k = 0; k < 3; k++) px[i * 4 + k] = Math.max(0, Math.min(255, img[i * 3 + k])); px[i * 4 + 3] = 255; }
fs.writeFileSync(process.argv[2], R.png(px, W, H));
