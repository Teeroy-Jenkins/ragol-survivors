// Bakes the Vol Opt arena (user-approved mock, tools/volmock.js) into assets/volopt_arena.dat.
//   node tools/volbake.js [--out <dir>] [--preview <dir>]
// The room is one screen wide (fixed camera across, scrolls a little up/down). Layers, so the game can switch states:
//   bg1  phase 1 room: floor + back walls with every screen set BLUE (idle)          8-bit + own palette
//   bg2  phase 2 room: dark, every screen broken and dimmed                            8-bit + own palette
//   overlays: per back wall (0 NW, 1 N, 2 NE) the screen set RED with the face / BROKEN  ARGB, cropped
//   sprites: pillar, red pillar, phase 2 body                                         ARGB, bottom-centre anchor
// File "RSV1": u16 W, H, s16 ox, oy (image top-left minus the hex centre), u16 RX (hex half width, ground px),
//   u16 CPx1000 (depth squash), u16 WH (back wall height), u16 pad; bg1: 768 palette + W*H; bg2: same;
//   u16 n; n x { u8 id, u8 pad, u16 w, h, s16 ox, oy (top-left: from the hex centre for overlays, from the anchor
//   for sprites), w*h u32 ARGB }.  ids: 0-2 red wall 0-2, 3-5 broken wall 0-2, 6 pillar, 7 red pillar, 8 body.
const fs = require('fs'), path = require('path');
const args = process.argv.slice(2), opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const OUT = opt('--out', null), PREVIEW = opt('--preview', null);
if (!OUT && !PREVIEW) { console.error('usage: node tools/volbake.js [--out dir] [--preview dir]'); process.exit(1); }
let src = fs.readFileSync(path.join(__dirname, 'volmock.js'), 'utf8');
src = src.slice(0, src.indexOf('// Phase 1, pillar state'));
src = src.replace('const W = 854, H = 480,', 'const W = 854, H = 600,');   // the hex's near half too (bottom at CY + 192)
src = src.replace("process.argv[2] ||", "null ||");
const __dirname_ = __dirname;
const api = new Function('require', '__dirname', 'process', src + `;return { W, H, CX, CY, RX, CP, WH, V, base, screens, pillar, pillarRed, body, player, blit, glowDisc, setDim: v => { SCREEN_DIM = v; } };`)(require, __dirname_, process);
const { W, H, CX, CY, RX, CP, WH } = api;
const clamp = v => Math.max(0, Math.min(255, Math.round(v)));

function room(dark, st) {   // st = [state per wall]
  const img = api.base(dark);
  if (dark) api.setDim(0.3);
  st.forEach((s, w) => api.screens(img, w, w + 1, s));
  api.setDim(1);
  if (dark) { for (let i = 0; i < W * H * 3; i++) img[i] *= 0.6; api.glowDisc(img, CX, CY - 40, 260, 150, [30, 50, 80], 0.6); }
  // Ultimate (env ULT=1, user 2026-12-20): the original room's textures, lit as if a red light were the only light:
  // brightness kept (a little lifted in the darks), every surface red, deep shadow near black
  // one red lamp above the hex (user 2026-12-20 "mind the angle"): pool of light on the floor round the middle, the far
  // walls in falloff, so the room keeps its depth instead of an even red wash; contrast kept (ultflat.js: was 60%)
  if (process.env.ULT) for (let j = 0; j < H; j++) for (let x = 0; x < W; x++) { const i = j * W + x, r = img[i * 3], g = img[i * 3 + 1], b = img[i * 3 + 2];
    const l = Math.max(r, g, b) * 0.55 + (r * 3 + g * 6 + b) / 10 * 0.45, d = Math.hypot((x - CX) / (RX * 1.15), (j - CY) / (RX * 1.15 * CP));
    const lamp = 0.55 + 0.95 * Math.exp(-d * d * 1.6), v = Math.pow(Math.min(1, l * lamp / 255), 0.8) * 255;
    img[i * 3] = v * 1.2; img[i * 3 + 1] = v * 0.24 + Math.max(0, v - 200) * 0.6; img[i * 3 + 2] = v * 0.16 + Math.max(0, v - 200) * 0.4; }
  return img;
}
function quant(img) {   // median cut + Bayer dither (as arenabake.js)
  const sample = []; for (let i = 0; i < W * H; i += 7) sample.push([clamp(img[i * 3]), clamp(img[i * 3 + 1]), clamp(img[i * 3 + 2])]);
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
  const BAYER = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5], idx = new Uint8Array(W * H);
  for (let j = 0; j < H; j++) for (let i = 0; i < W; i++) { const p = j * W + i, d = (BAYER[(j & 3) * 4 + (i & 3)] / 16 - 0.47) * 4;
    idx[p] = nearest(clamp(img[p * 3] + d), clamp(img[p * 3 + 1] + d), clamp(img[p * 3 + 2] + d)); }
  return { pal, idx };
}
const bg1 = room(false, ['blue', 'blue', 'blue']), bg2 = room(true, ['broke', 'broke', 'broke']);
const layers = [];
for (const [base, st] of [[0, 'red'], [3, 'broke']]) for (let w = 0; w < 3; w++) {   // overlay = the pixels that differ from bg1
  const s = ['blue', 'blue', 'blue']; s[w] = st; const img = room(false, s);
  let x0 = W, y0 = H, x1 = -1, y1 = -1;
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const o = (y * W + x) * 3; if (Math.abs(img[o] - bg1[o]) + Math.abs(img[o + 1] - bg1[o + 1]) + Math.abs(img[o + 2] - bg1[o + 2]) > 3) { x0 = Math.min(x0, x); y0 = Math.min(y0, y); x1 = Math.max(x1, x); y1 = Math.max(y1, y); } }
  const lw = x1 - x0 + 1, lh = y1 - y0 + 1, px = new Uint32Array(lw * lh);
  for (let y = 0; y < lh; y++) for (let x = 0; x < lw; x++) { const o = ((y + y0) * W + x + x0) * 3;
    if (Math.abs(img[o] - bg1[o]) + Math.abs(img[o + 1] - bg1[o + 1]) + Math.abs(img[o + 2] - bg1[o + 2]) > 3) px[y * lw + x] = (255 << 24 | clamp(img[o]) << 16 | clamp(img[o + 1]) << 8 | clamp(img[o + 2])) >>> 0; }
  layers.push({ id: base + w, w: lw, h: lh, ox: x0 - CX, oy: y0 - CY, px });
}
for (const [id, sp] of [[6, api.pillar], [7, api.pillarRed], [8, api.body]]) {
  const px = new Uint32Array(sp.w * sp.h);
  for (let k = 0; k < sp.w * sp.h; k++) if (sp.px[k * 4 + 3] >= 128) px[k] = (255 << 24 | sp.px[k * 4] << 16 | sp.px[k * 4 + 1] << 8 | sp.px[k * 4 + 2]) >>> 0;
  layers.push({ id, w: sp.w, h: sp.h, ox: -Math.round(sp.w / 2), oy: -sp.h, px });
}
const q1 = quant(bg1), q2 = quant(bg2);
console.log('room', W, 'x', H, 'layers', layers.map(l => `${l.id}:${l.w}x${l.h}`).join(' '));
if (OUT) {
  const hdr = Buffer.alloc(20); hdr.write('RSV1'); hdr.writeUInt16LE(W, 4); hdr.writeUInt16LE(H, 6); hdr.writeInt16LE(-CX, 8); hdr.writeInt16LE(-CY, 10);
  hdr.writeUInt16LE(RX, 12); hdr.writeUInt16LE(Math.round(CP * 1000), 14); hdr.writeUInt16LE(WH, 16);
  const bgb = q => { const p = Buffer.alloc(768); q.pal.forEach((c, i) => p.set(c, i * 3)); return Buffer.concat([p, Buffer.from(q.idx)]); };
  const parts = [hdr, bgb(q1), bgb(q2)], n = Buffer.alloc(2); n.writeUInt16LE(layers.length); parts.push(n);
  for (const l of layers) { const h = Buffer.alloc(10); h[0] = l.id; h.writeUInt16LE(l.w, 2); h.writeUInt16LE(l.h, 4); h.writeInt16LE(l.ox, 6); h.writeInt16LE(l.oy, 8);
    parts.push(h, Buffer.from(l.px.buffer, l.px.byteOffset, l.px.byteLength)); }
  fs.mkdirSync(OUT, { recursive: true }); const buf = Buffer.concat(parts); fs.writeFileSync(path.join(OUT, 'volopt_arena.dat'), buf);
  console.log('wrote', path.join(OUT, 'volopt_arena.dat'), (buf.length / 1048576).toFixed(2), 'MB');
}
if (PREVIEW) {   // the two rooms as quantised + every layer on a sheet
  const R = require(path.join(__dirname, '..', '..', '..', '_npc_previews', 'tools', 'render.js'));
  fs.mkdirSync(PREVIEW, { recursive: true });
  for (const [q, nm] of [[q1, 'vobake_bg1.png'], [q2, 'vobake_bg2.png']]) { const px = new Uint8Array(W * H * 4); for (let i = 0; i < W * H; i++) px.set([...q.pal[q.idx[i]], 255], i * 4); fs.writeFileSync(path.join(PREVIEW, nm), R.png(px, W, H)); }
  const SW = 1100, rows = []; let x = 0, y = 0, rh = 0; for (const l of layers) { if (x + l.w > SW) { x = 0; y += rh + 8; rh = 0; } rows.push([l, x, y]); x += l.w + 8; rh = Math.max(rh, l.h); }
  const SH = y + rh, px = new Uint8Array(SW * SH * 4); for (let i = 0; i < SW * SH; i++) px.set([60, 60, 70, 255], i * 4);
  for (const [l, ox, oy] of rows) for (let j = 0; j < l.h; j++) for (let i = 0; i < l.w; i++) { const c = l.px[j * l.w + i]; if (c >>> 24) px.set([c >> 16 & 255, c >> 8 & 255, c & 255, 255], ((oy + j) * SW + ox + i) * 4); }
  fs.writeFileSync(path.join(PREVIEW, 'vobake_layers.png'), R.png(px, SW, SH));
  console.log('previews in', PREVIEW);
}
