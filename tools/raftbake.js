// Bakes the De Rol Le raft fight's art (user-approved mockup 2026-12-11, tools/raftmock.js) into assets/cave_raft.dat.
//   node tools/raftrender.js <tmp>/raft.png 40 0   (with FOLD=A WATER_Y=-6: PSO's raft cut at the waterline)
//   node tools/raftbake.js <tmp>/raft.png [--out assets]
// Layers, so the game can scroll and animate them:
//   raft   ARGB: PSO's raft above the water (opaque), its submerged part as a faint green ghost, its shadow on the
//          water, a dim line where the hull meets the water. Anchor = the deck's centre.
//   water  29 frames of obj_boss2_common's animated sewer water (textures 32..60, the frames PSO swaps into the
//          water planes' slot 0), 128 x 128 texels quantised to 6 greens with a 4x4 Bayer dither: the game draws
//          each texel as a 2 x 2 block (the mockup's pixel look).
//   walls  the round pipe's wall left and right of the water: WALL_W x STRIP_H RGB strips indexed by (screen x,
//          world y + the wall's height there), so they scroll with the water. Ribs every STRIP_H / 6 px.
// File "RSR1": u16 raft w, h, s16 anchor x, y; raft w*h u32 ARGB; u16 water w, h, frames; 6 x u8 RGB palette;
//   frames * w * h u8; u16 wall w, strip h; left strip w*h u32 RGB; right strip w*h u32 RGB.
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.resolve(__dirname, '..', '..', '..'), DVD = path.join(ROOT, 'dvd');
const R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js'));
const args = process.argv.slice(2), opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const RAW = args[0], OUT = opt('--out', path.join(__dirname, '..', 'assets'));
if (!RAW) { console.error('usage: node tools/raftbake.js <raftrender out.png> [--out dir]'); process.exit(1); }
const ob = R.decodeXVM(fs.readFileSync(path.join(DVD, 'obj_boss2_common.xvm')));
const mir = (a, n) => { a = ((Math.floor(a) % (2 * n)) + 2 * n) % (2 * n); return a < n ? a : 2 * n - 1 - a; };
const samp = (t, x, y) => { const k = (mir(y, t.h) * t.w + mir(x, t.w)) * 4; return [t.px[k], t.px[k + 1], t.px[k + 2]]; };
const mul = (c, k) => c.map(v => v * k), mix = (a, b, t) => a.map((v, i) => v + (b[i] - v) * t);
const cl = v => Math.max(0, Math.min(255, Math.round(v)));

// ---- raft layer (as the mockup composited it)
const RW = 640, raw = fs.readFileSync(RAW + '.raw'), full = fs.readFileSync(RAW + '.full.raw');
const on = (b, x, y) => x >= 0 && y >= 0 && x < RW && y < RW && b[(y * RW + x) * 4 + 3];
const lay = new Uint32Array(RW * RW);   // ARGB
let x0 = RW, y0 = RW, x1 = 0, y1 = 0, dx0 = RW, dx1 = 0, dy0 = RW, dy1 = 0;
for (let y = 0; y < RW; y++) for (let x = 0; x < RW; x++) {
  const k = (y * RW + x) * 4; let a = 0, c = [0, 0, 0];
  if (raw[k + 3]) { a = 255; c = [raw[k], raw[k + 1], raw[k + 2]]; dx0 = Math.min(dx0, x); dx1 = Math.max(dx1, x); dy0 = Math.min(dy0, y); dy1 = Math.max(dy1, y); }
  else if (full[k + 3]) { a = 77; c = [full[k] * 0.4, full[k + 1] * 0.55, full[k + 2] * 0.3]; }
  else if (on(full, x - 6, y - 6)) { a = 77; c = [0, 0, 0]; }
  if (on(raw, x, y - 1) && !raw[k + 3] && full[k + 3]) { a = 204; c = [104, 138, 50]; }   // waterline under the hull
  if (a) { lay[y * RW + x] = (a << 24 | cl(c[0]) << 16 | cl(c[1]) << 8 | cl(c[2])) >>> 0; x0 = Math.min(x0, x); x1 = Math.max(x1, x); y0 = Math.min(y0, y); y1 = Math.max(y1, y); }
}
const rw = x1 - x0 + 1, rh = y1 - y0 + 1;
// anchor: the middle of the above-water part, a little up (its front face shows below the deck)
const ax = Math.round((dx0 + dx1) / 2) - x0, ay = Math.round(dy0 + (dy1 - dy0) * 0.47) - y0;
console.log('raft', rw, 'x', rh, 'deck bbox', dx1 - dx0 + 1, 'x', dy1 - dy0 + 1, 'anchor', ax, ay, '(deck top', dy0 - y0 - ay, 'bottom', dy1 - y0 - ay, 'half width', (dx1 - dx0 + 1) / 2, ')');

// ---- water frames
const WPAL = [[10, 20, 8], [20, 38, 12], [34, 58, 16], [52, 82, 22], [78, 112, 32], [120, 156, 60]];
const BAY = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5];
const DENS = process.env.RS_DENS !== '0';
// RS_DENS=1 (2026-12-15 density pass, drawn 1 px per texel): a 256 px tile, the 128 px PSO frames read through a
// smooth periodic warp (no visible 128 px grid, the mirror symmetry bent away), 16 greens instead of 6 (no hard flat
// bands); file "RSR2" = 16-colour palette
const NF = 29, TW = DENS ? 256 : 128, NL = DENS ? 16 : 6, water = Buffer.alloc(NF * TW * TW);
const PAL = DENS ? [...Array(NL)].map((_, i) => { const p = i / (NL - 1) * 5, a = Math.floor(Math.min(4, p)), f = p - a; return WPAL[a].map((v, k) => Math.round(v + (WPAL[a + 1][k] - v) * f)); }) : WPAL;
const TAU = Math.PI * 2, warp = (x, y) => [   // periodic over TW in both directions (whole cycles only)
  14 * Math.sin(TAU * y / TW + 0.7) + 9 * Math.sin(TAU * (x + 2 * y) / TW + 1.9) + 5 * Math.sin(TAU * 3 * (x - y) / TW + 4.1),
  14 * Math.sin(TAU * x / TW + 2.3) + 9 * Math.sin(TAU * (2 * x - y) / TW + 0.4) + 5 * Math.sin(TAU * 3 * (x + y) / TW + 5.2)];
// 2026-12-20 texture-angle audit (user: "remember our angled perspective"): the water lay straight top-down; it is the
// ground plane too, so its ripples are read squashed in depth. 1.5 (not the camera's 1.56): 256 x 1.5 = 3 x PSO's 128 px
// water tile, so the baked 256 tile still wraps (read wrapped, as PSO tiles it). RAFT_WFLAT=1 = the old look.
const WSYG = process.env.RAFT_WFLAT === '1' ? 1 : 1.5;
const sampWrap = (t, x, y) => { const u = ((Math.floor(x) % t.w) + t.w) % t.w, v = ((Math.floor(y) % t.h) + t.h) % t.h, k = (v * t.w + u) * 4; return [t.px[k], t.px[k + 1], t.px[k + 2]]; };
for (let f = 0; f < NF && DENS; f++) { const t = ob[32 + f];
  for (let y = 0; y < TW; y++) for (let x = 0; x < TW; x++) {
    const [wx, wy] = warp(x, y), c = WSYG === 1 ? samp(t, x + wx + 37, y + wy + 11) : sampWrap(t, x + wx + 37, (y + wy) * WSYG + 11), lum = (c[0] * 0.3 + c[1] * 0.59 + c[2] * 0.11) / 255, d = (BAY[(y & 3) * 4 + (x & 3)] / 16 - 0.47) / NL;
    water[f * TW * TW + y * TW + x] = Math.max(0, Math.min(NL - 1, Math.floor((Math.pow(Math.min(1, lum * 1.1), 1.3) + d) * NL)));
  } }
for (let f = 0; f < NF && !DENS; f++) { const t = ob[32 + f];
  for (let y = 0; y < TW; y++) for (let x = 0; x < TW; x++) {
    const c = samp(t, x, y), lum = (c[0] * 0.3 + c[1] * 0.59 + c[2] * 0.11) / 255, d = (BAY[(y & 3) * 4 + (x & 3)] / 16 - 0.47) / 5;
    water[f * TW * TW + y * TW + x] = Math.max(0, Math.min(5, Math.floor((Math.pow(Math.min(1, lum * 1.1), 1.3) + d * 0.6) * 6)));
  } }

// ---- pipe wall strips (mockup: pipe radius RP, water half width WH, light from the upper left)
const WH = 350, RP = 470, HC = Math.sqrt(RP * RP - WH * WH), WALL_W = 427 - WH, STRIP_H = 1024, RIB = STRIP_H / 6;
const L = [-0.5, 0.75];
function strip(side) {   // side -1 = left wall (screen x 0..WALL_W-1), +1 = right
  const out = new Uint32Array(WALL_W * STRIP_H);
  for (let x = 0; x < WALL_W; x++) {
    const dx = side < 0 ? -(WH + WALL_W - x) : WH + 1 + x, adx = Math.min(Math.abs(dx), RP - 1);
    const h = HC - Math.sqrt(RP * RP - adx * adx), nx = -dx / RP, nh = (HC - h) / RP;
    const lit = Math.max(0, nx * L[0] + nh * L[1]) * 0.7 + 0.3, u = Math.atan2(h - HC, dx) * RP;
    for (let wy = 0; wy < STRIP_H; wy++) {
      const dk = process.env.RS_DENS !== '0' ? 1 : 0.5;   // RS_DENS=1 (2026-12-15 density pass): texels 1:1, as the characters
      let c = mul(samp(ob[26], u * dk, wy * dk), 0.9);
      c = mix(c, samp(ob[31], u * dk, wy), 0.2 + 0.25 * Math.max(0, 1 - h / 50));
      const rib = wy % RIB;
      if (rib < 18) c = mul([120, 130, 140], rib < 4 ? 1.6 : 1.05 - rib * 0.012);
      else if (rib < 30) c = mul(c, 0.35 + (rib - 18) * 0.05);
      if (rib >= 5 && rib < 13 && ((Math.floor(u / 28) % 2) === 0) && Math.abs((u % 28) - 14) < 3) c = [200, 205, 210];
      c = mul(c, lit * (0.55 + 0.45 * Math.min(1, h / 40)));
      c = mix(c, [20, 40, 15], Math.max(0, 1 - h / 26) * 0.6);
      out[wy * WALL_W + x] = (cl(c[0]) << 16 | cl(c[1]) << 8 | cl(c[2])) >>> 0;
    }
  }
  return out;
}
const hdr = Buffer.alloc(12); hdr.write(DENS ? 'RSR2' : 'RSR1'); hdr.writeUInt16LE(rw, 4); hdr.writeUInt16LE(rh, 6); hdr.writeInt16LE(ax, 8); hdr.writeInt16LE(ay, 10);
const rb = Buffer.alloc(rw * rh * 4); for (let y = 0; y < rh; y++) for (let x = 0; x < rw; x++) rb.writeUInt32LE(lay[(y + y0) * RW + x + x0], (y * rw + x) * 4);
const wh = Buffer.alloc(6 + NL * 3); wh.writeUInt16LE(TW, 0); wh.writeUInt16LE(TW, 2); wh.writeUInt16LE(NF, 4); PAL.forEach((c, i) => wh.set(c, 6 + i * 3));
const sh = Buffer.alloc(4); sh.writeUInt16LE(WALL_W, 0); sh.writeUInt16LE(STRIP_H, 2);
const s2b = s => Buffer.from(s.buffer.slice(0));
fs.mkdirSync(OUT, { recursive: true });
fs.writeFileSync(path.join(OUT, 'cave_raft.dat'), Buffer.concat([hdr, rb, wh, water, sh, s2b(strip(-1)), s2b(strip(1))]));
console.log('cave_raft.dat written to', OUT);
