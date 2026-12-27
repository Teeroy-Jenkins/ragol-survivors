// Ultimate Dark Falz phase 5 floor: PSO's own glyph (map_darkfalz00 textures 9 magic circle quarter, 41 DARK FALZ text
// band, 49 / 50 emblems), laid out on the ground, projected (VO_CP squash) and baked 1:1 to screen pixels: sharp, still.
// Small PSO textures are upscaled (Catmull-Rom + unsharp mask) before sampling; every pixel = 4x4 supersamples.
//   node tools/fz5glyph.js --preview <out.png> [sx sy]   the glyph over the phase-4 sky, arena centre at screen (sx, sy)
//   node tools/fz5glyph.js --bake <out.dat>              assets/falz_glyph.dat (intensity image, see gfx.c fz5_glyph_load)
const fs = require('fs'), path = require('path'), zlib = require('zlib');
const ROOT = path.resolve(__dirname, '..', '..', '..'), R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js'));
const HERE = path.resolve(__dirname, '..');
const T = R.decodeXVM(fs.readFileSync(path.join(ROOT, 'dvd', 'scene', 'map_darkfalz00.xvm')));
const SW = 854, SH = 480;
// arena geometry (falz_arena.dat header): walk ellipse rx 560 ground px, cp = ry / rx
const AR = fs.readFileSync(process.env.FZ_ARENA || path.join(HERE, 'assets', 'falz_arena.dat')), s16 = o => AR.readInt16LE(o);
const RX = s16(12), CP = s16(16) / 1000;
// layout, ground px from the centre (the walk rim is RX = 560)
const L = { magic: +(process.env.G_MAGIC || 520),                  // magic circle quarter: texture extent
            text0: 505, text1: 565, textN: 13,                     // DARK FALZ band (inside the rim, at it)
            emb0: 605, emb1: 735, embN: 24, line: [578, 584, 745, 750] };
const OUT = L.line[3] + 4;   // the glyph's outer radius

// ---- textures -> luminance, upscaled
function lumTex(t, rows) { const h = rows || t.h, a = new Float32Array(t.w * h); for (let i = 0; i < t.w * h; i++) a[i] = (t.px[i * 4] * 0.3 + t.px[i * 4 + 1] * 0.59 + t.px[i * 4 + 2] * 0.11) / 255; return { w: t.w, h, a }; }
function cr(p0, p1, p2, p3, t) { return p1 + 0.5 * t * (p2 - p0 + t * (2 * p0 - 5 * p1 + 4 * p2 - p3 + t * (3 * (p1 - p2) + p3 - p0))); }
function upscale(m, k, wrapX) {
  const W = m.w * k, H = m.h * k, o = new Float32Array(W * H);
  const at = (x, y) => { x = wrapX ? ((x % m.w) + m.w) % m.w : Math.max(0, Math.min(m.w - 1, x)); y = Math.max(0, Math.min(m.h - 1, y)); return m.a[y * m.w + x]; };
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    const fx = (x + 0.5) / k - 0.5, fy = (y + 0.5) / k - 0.5, ix = Math.floor(fx), iy = Math.floor(fy), tx = fx - ix, ty = fy - iy, r = [];
    for (let j = -1; j <= 2; j++) r.push(cr(at(ix - 1, iy + j), at(ix, iy + j), at(ix + 1, iy + j), at(ix + 2, iy + j), tx));
    o[y * W + x] = Math.max(0, Math.min(1, cr(r[0], r[1], r[2], r[3], ty)));
  }
  // unsharp mask (gaussian-ish box blur radius ~k/2): crisper line edges after the upscale
  const rad = Math.max(1, Math.round(k * 0.6)), b = new Float32Array(W * H), b2 = new Float32Array(W * H);
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { let s = 0, n = 0; for (let d = -rad; d <= rad; d++) { const xx = wrapX ? ((x + d) % W + W) % W : x + d; if (xx < 0 || xx >= W) continue; s += o[y * W + xx]; n++; } b[y * W + x] = s / n; }
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { let s = 0, n = 0; for (let d = -rad; d <= rad; d++) { const yy = y + d; if (yy < 0 || yy >= H) continue; s += b[yy * W + x]; n++; } b2[y * W + x] = s / n; }
  for (let i = 0; i < W * H; i++) o[i] = Math.max(0, Math.min(1, o[i] + 0.9 * (o[i] - b2[i])));
  return { w: W, h: H, a: o };
}
function bil(m, u, v, wrapX) {   // u, v in 0..1
  const fx = u * m.w - 0.5, fy = v * m.h - 0.5, ix = Math.floor(fx), iy = Math.floor(fy), tx = fx - ix, ty = fy - iy;
  const at = (x, y) => { x = wrapX ? ((x % m.w) + m.w) % m.w : Math.max(0, Math.min(m.w - 1, x)); y = Math.max(0, Math.min(m.h - 1, y)); return m.a[y * m.w + x]; };
  return (at(ix, iy) * (1 - tx) + at(ix + 1, iy) * tx) * (1 - ty) + (at(ix, iy + 1) * (1 - tx) + at(ix + 1, iy + 1) * tx) * ty;
}
const MAGIC = upscale(lumTex(T[9]), 4), TEXT = upscale(lumTex(T[41], 62), 2, true), E49 = upscale(lumTex(T[49]), 3), E50 = upscale(lumTex(T[50]), 3);
const black = v => Math.max(0, (v - 0.16) / 0.84);   // the textures' black is lifted and noisy: cut it

// glyph intensity at ground (gx, gy) px from the centre (0..~1.4)
function glyph(gx, gy) {
  const r = Math.hypot(gx, gy);
  if (r > OUT) return 0;
  let g = 0;
  const u = (Math.atan2(gy, gx) / (2 * Math.PI) + 1) % 1;
  if (r < L.magic) { const qx = Math.abs(gx) / L.magic, qy = Math.abs(gy) / L.magic; if (qx < 1 && qy < 1) g += black(bil(MAGIC, 1 - qx, qy)) * 1.25; }   // centre = the texture's top-right corner
  if (r >= L.text0 && r < L.text1) g += black(bil(TEXT, u * L.textN, (L.text1 - r) / (L.text1 - L.text0), true)) * 1.3;   // texture top = outside
  for (let i = 0; i < 4; i += 2) if (r >= L.line[i] && r < L.line[i + 1]) g += 0.8;
  if (r >= L.emb0 && r < L.emb1) { const k = Math.floor(u * L.embN), uu = u * L.embN - k, vv = (L.emb1 - r) / (L.emb1 - L.emb0); g += black(bil(k % 2 ? E50 : E49, uu, vv)) * 0.9; }
  return g;
}
// PSO's real form 3 floor (2026-12-20, user refs): map_darkfalz00n.rel section 2, all centred on the arena; additive
// textured pieces. Floor layer (y 0): 14 glow band (tex 10), 15 + 16 DARK FALZ rings (tex 41), 17 / 18 emblem tiles
// (tex 8 / 50), 19 small band bits; raised layer (y 156): 11 ring + 2 / 3 bars (tex 41). The middle stays empty.
const L2 = require(path.join(ROOT, '_modtools', 'lib.js')), mapObj = require('./mapobj.js');
const REL = fs.readFileSync(path.join(ROOT, 'dvd', 'scene', 'map_darkfalz00n.rel'));
const PPU = +(process.env.G_PPU || 2.1), UPF = 0.77;   // px per PSO unit (outer ring r 284 -> ~600 px); height -> screen up
const KEYS = (process.env.G_KEYS || '14,15,16,17,18,19').split(',').map(Number);
function pieces() { const root = L2.relRoot(REL), so = REL.readUInt32LE(root + 16), o = so + 2 * 0x34, st = REL.readUInt32LE(o + 32), out = [];
  for (const k of KEYS) for (const q of mapObj.tris(REL, REL.readUInt32LE(st + k * 16))) { if (q.p.some(v => v[1] > 100)) q.gain = +(process.env.G_RAISED_K || 0.6); out.push(q); } return out; }
const TRIS = pieces();
// the glow band (14, tex 10) twice (user 2026-12-20): PSO's own, fading inward from the outer ring, + a flipped copy
// fading outward from the inner DARK FALZ ring (r 163)
for (const t of TRIS.slice()) if (t.tex === 10) TRIS.push({ ...t, uv: t.uv.map(([u, v]) => [u, 1 - v]) });
// + the animated list (section 2 at 0x700, 0x20 each): 7-14 = the 8 small magic circles round the middle (tex 9, mirrored
// quarters); PSO spins each in place (10 s a turn) - held still here (user). 0-3 sky circles, 4-6 gyroscope rings: not floor.
for (const i of (process.env.G_ANIM || '7,8,9,10,11,12,13,14').split(',').filter(Boolean).map(Number)) for (const q of mapObj.tris(REL, REL.readUInt32LE(0x700 + i * 0x20))) TRIS.push(q);
const MG = +(process.env.G_MAGIC || 0);   // PSO units: tex 9 quarter extent (the magic circle in the middle; the boss draws it, not the map)
if (MG) for (const [sx2, sz2] of [[1, 1], [-1, 1], [1, -1], [-1, -1]]) {   // texture top-right corner = the centre
  const q = [[0, 0, 1, 0], [sx2 * MG, 0, 0, 0], [sx2 * MG, sz2 * MG, 0, 1], [0, sz2 * MG, 1, 1]];
  for (const [a, b, c] of [[0, 1, 2], [0, 2, 3]]) TRIS.push({ p: [q[a], q[b], q[c]].map(v => [v[0], 0, v[1]]), uv: [q[a], q[b], q[c]].map(v => [v[2], v[3]]), tex: 9, alpha: false, add: true, gain: +(process.env.G_MAGIC_K || 0.8) });
}
let OUTR = 0, TOPH = 0; for (const t of TRIS) for (const v of t.p) { OUTR = Math.max(OUTR, Math.hypot(v[0], v[2])); TOPH = Math.max(TOPH, v[1]); }
const IW = Math.ceil(OUTR * PPU) * 2 + 4, IH = Math.ceil(OUTR * PPU * CP + TOPH * PPU * UPF) + Math.ceil(OUTR * PPU * CP) + 4;
const ICX = IW / 2, ICY = Math.ceil(OUTR * PPU * CP + TOPH * PPU * UPF) + 2;
const UPT = {};   // upscaled RGBA textures (x2, Catmull-Rom per channel)
function texUp(i) { if (UPT[i]) return UPT[i]; const t = T[i], ch = [0, 1, 2, 3].map(c => { const m = { w: t.w, h: t.h, a: new Float32Array(t.w * t.h) }; for (let p = 0; p < t.w * t.h; p++) m.a[p] = t.px[p * 4 + c] / 255; return upscale(m, 2, true); });
  return (UPT[i] = { w: ch[0].w, h: ch[0].h, ch }); }
function sampT(tx, u, v, mir) {
  const wrap = (q, m) => { if (m) { const f = ((q % 2) + 2) % 2; return f > 1 ? 2 - f : f; } return ((q % 1) + 1) % 1; };
  u = wrap(u, mir & 1); v = wrap(v, mir & 2);
  return tx.ch.map(c => bil(c, u, v, true));
}
function bakeImage() {   // RGB, additive; 3x3 supersampled
  const SS = 3, W = IW * SS, H = IH * SS, acc = new Float32Array(W * H * 3);
  for (const t of TRIS) {
    if (t.tex < 0) continue; const tx = texUp(t.tex);
    const P = t.p.map(v => [(ICX + v[0] * PPU) * SS, (ICY + v[2] * PPU * CP - v[1] * PPU * UPF) * SS]);
    const x0 = Math.max(0, Math.floor(Math.min(P[0][0], P[1][0], P[2][0]))), x1 = Math.min(W - 1, Math.ceil(Math.max(P[0][0], P[1][0], P[2][0])));
    const y0 = Math.max(0, Math.floor(Math.min(P[0][1], P[1][1], P[2][1]))), y1 = Math.min(H - 1, Math.ceil(Math.max(P[0][1], P[1][1], P[2][1])));
    const d = (P[1][0] - P[0][0]) * (P[2][1] - P[0][1]) - (P[2][0] - P[0][0]) * (P[1][1] - P[0][1]); if (Math.abs(d) < 1e-6) continue;
    for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) {
      const px = x + 0.5, py = y + 0.5;
      const w1 = ((px - P[0][0]) * (P[2][1] - P[0][1]) - (P[2][0] - P[0][0]) * (py - P[0][1])) / d, w2 = ((P[1][0] - P[0][0]) * (py - P[0][1]) - (px - P[0][0]) * (P[1][1] - P[0][1])) / d, w0 = 1 - w1 - w2;
      if (w0 < 0 || w1 < 0 || w2 < 0) continue;
      const u = w0 * t.uv[0][0] + w1 * t.uv[1][0] + w2 * t.uv[2][0], v = w0 * t.uv[0][1] + w1 * t.uv[1][1] + w2 * t.uv[2][1];
      const c = sampT(tx, u, v, t.mir || 0), a = (t.alpha ? c[3] : 1) * (t.gain || 1), o = (y * W + x) * 3;
      acc[o] += c[0] * a; acc[o + 1] += c[1] * a; acc[o + 2] += c[2] * a;
    }
  }
  const img = new Float32Array(IW * IH * 3);
  for (let y = 0; y < IH; y++) for (let x = 0; x < IW; x++) for (let q = 0; q < 3; q++) { let s2 = 0; for (let j = 0; j < SS; j++) for (let i = 0; i < SS; i++) s2 += acc[((y * SS + j) * W + x * SS + i) * 3 + q]; img[(y * IW + x) * 3 + q] = Math.min(1.5, s2 / (SS * SS)); }
  return img;
}
function hue(a) { const h6 = ((a % 1) + 1) % 1 * 6, k = Math.floor(h6), f = h6 - k, q = 1 - f;
  return [[1, f, 0], [q, 1, 0], [0, 1, f], [0, q, 1], [f, 0, 1], [1, 0, q]][k]; }

const args = process.argv.slice(2);
if (args[0] === '--bake') {   // 'RSGL' u16 w, h, s16 cx, cy (the arena centre in the image), 768 pal (index 0 black), w*h px
  const img = bakeImage(), GAIN = +(process.env.G_GAIN || 1.6), n = IW * IH, rgb = new Uint8Array(n * 3);
  for (let i = 0; i < n * 3; i++) rgb[i] = Math.min(255, Math.round(img[i] * 255 * GAIN));
  function quant(rgb, n, skipBlack) {   // median cut -> 255 colours + black (index 0)
    const lit = []; for (let i = 0; i < n; i++) if (!skipBlack || rgb[i * 3] + rgb[i * 3 + 1] + rgb[i * 3 + 2] > 6) lit.push(i);
    let boxes = [lit];
    while (boxes.length < 255) {
      let bi = -1, bc = 0, br = -1;
      boxes.forEach((b, k) => { if (b.length < 2) return; for (let c = 0; c < 3; c++) { let lo = 255, hi = 0; for (const i of b) { const v = rgb[i * 3 + c]; if (v < lo) lo = v; if (v > hi) hi = v; } const r = (hi - lo) * Math.sqrt(b.length); if (r > br) { br = r; bi = k; bc = c; } } });
      if (bi < 0 || br <= 0) break;
      const b = boxes[bi].sort((x, y) => rgb[x * 3 + bc] - rgb[y * 3 + bc]), m = b.length >> 1;
      boxes.splice(bi, 1, b.slice(0, m), b.slice(m));
    }
    const pal = Buffer.alloc(768), px = Buffer.alloc(n);
    boxes.forEach((b, k) => { const s2 = [0, 0, 0]; for (const i of b) for (let c = 0; c < 3; c++) s2[c] += rgb[i * 3 + c]; for (let c = 0; c < 3; c++) pal[(k + 1) * 3 + c] = Math.round(s2[c] / b.length); for (const i of b) px[i] = k + 1; });
    return { pal, px, n: boxes.length };
  }
  const { pal, px, n: ncol } = quant(rgb, n, true), boxes = { length: ncol };
  // + the phase 5 sky's rainbow: PSO's sky dome texture 51 (64x64), smoothed (bilinear, wrapping) to 256x256: 'RSRB' u16 w, h, 768 pal, px
  const RBT = T[51], RW = 256, rrgb = new Uint8Array(RW * RW * 3);
  const at = (q, r, ch) => RBT.px[((((r % RBT.h) + RBT.h) % RBT.h) * RBT.w + (((q % RBT.w) + RBT.w) % RBT.w)) * 4 + ch];
  for (let y = 0; y < RW; y++) for (let x = 0; x < RW; x++) { const fu = (x + 0.5) * RBT.w / RW - 0.5, fv = (y + 0.5) * RBT.h / RW - 0.5, iu = Math.floor(fu), iv = Math.floor(fv), tu = fu - iu, tv = fv - iv;
    for (let ch = 0; ch < 3; ch++) rrgb[(y * RW + x) * 3 + ch] = Math.round((at(iu, iv, ch) * (1 - tu) + at(iu + 1, iv, ch) * tu) * (1 - tv) + (at(iu, iv + 1, ch) * (1 - tu) + at(iu + 1, iv + 1, ch) * tu) * tv); }
  const rq = quant(rrgb, RW * RW, false), rh = Buffer.alloc(8); rh.write('RSRB', 0); rh.writeInt16LE(RW, 4); rh.writeInt16LE(RW, 6);
  const hd = Buffer.alloc(12); hd.write('RSGL', 0); hd.writeInt16LE(IW, 4); hd.writeInt16LE(IH, 6); hd.writeInt16LE(ICX, 8); hd.writeInt16LE(ICY, 10);
  fs.writeFileSync(args[1], Buffer.concat([hd, pal, px, rh, rq.pal, rq.px]));
  console.log('falz glyph', IW, 'x', IH, 'centre', ICX, ICY, 'colours', boxes.length, '+ rainbow', RW, '->', args[1], ((12 + 768 + n + 8 + 768 + RW * RW) / 1048576).toFixed(2), 'MB');
} else if (args[0] === '--preview') {
  const sx = +(args[2] || SW / 2), sy = +(args[3] || SH / 2), par = 85;
  // the phase-4 sky (falz_arena.dat: day, night, p4, back)
  let o = 20; const W = s16(4), H = s16(6); o += (768 + W * H) * 2; const p4w = AR.readInt16LE(o), p4h = AR.readInt16LE(o + 2); o += 8 + 768 + p4w * p4h;
  const bw = AR.readInt16LE(o), bh = AR.readInt16LE(o + 2); o += 4; const bpal = AR.subarray(o, o + 768), bpx = AR.subarray(o + 768, o + 768 + bw * bh);
  const out = new Uint8Array(SW * SH * 4);
  for (let y = 0; y < SH; y++) for (let x = 0; x < SW; x++) { const k = bpx[Math.min(y, bh - 1) * bw + (x + par) % bw], d = (y * SW + x) * 4; const dim = +(process.env.G_DIM || 1); out[d] = bpal[k * 3] * dim; out[d + 1] = bpal[k * 3 + 1] * dim; out[d + 2] = bpal[k * 3 + 2] * dim; out[d + 3] = 255; }   // G_DIM: phase 5 darkens the sky
  if (+(process.env.G_RAINBOW_SKY || 0)) { const RBT = T[51], sc = +(process.env.G_SKY_T || 0);
    for (let y = 0; y < 250; y++) { const m = Math.pow(1 - y / 250, 1.2) * +(process.env.G_SKY_K || 0.55); for (let x = 0; x < SW; x++) {
      const fu = ((x / 520 + sc) % 1 + 1) % 1 * RBT.w - 0.5, fv = (y / 300) % 1 * RBT.h - 0.5, iu = Math.floor(fu), iv = Math.floor(fv), tu = fu - iu, tv = fv - iv, d = (y * SW + x) * 4;
      const at = (q, r, ch) => RBT.px[((((r % RBT.h) + RBT.h) % RBT.h) * RBT.w + (((q % RBT.w) + RBT.w) % RBT.w)) * 4 + ch];
      for (let ch = 0; ch < 3; ch++) { const c = (at(iu, iv, ch) * (1 - tu) + at(iu + 1, iv, ch) * tu) * (1 - tv) + (at(iu, iv + 1, ch) * (1 - tu) + at(iu + 1, iv + 1, ch) * tu) * tv; out[d + ch] = Math.min(255, out[d + ch] + c * m); } } } }
  if (+(process.env.G_ROCK || 0)) {   // PSO tex 40 rock, tiled flat (1 tile / 120 units), ellipse R ground px with a broken edge into the sky
    const RK = T[40], RR = +(process.env.G_ROCK_R || 820), TL = 120 * PPU, K = +(process.env.G_ROCK_K || 0.55);
    for (let y = 0; y < SH; y++) for (let x = 0; x < SW; x++) {
      const gx = x - sx, gz = (y - sy) / CP, r = Math.hypot(gx, gz);
      const nz = (T[38] ? 0 : 0) + (Math.sin(Math.atan2(gz, gx) * 7) * 0.5 + Math.sin(Math.atan2(gz, gx) * 17 + 1) * 0.3) * 40;
      const a = 1 - Math.min(1, Math.max(0, (r - (RR - 90 + nz)) / 90)); if (a <= 0) continue;
      const u = ((gx / TL) % 1 + 1) % 1, v = ((gz / TL) % 1 + 1) % 1, p = (Math.floor(v * RK.h) * RK.w + Math.floor(u * RK.w)) * 4, d = (y * SW + x) * 4;
      const sh = K * (1 - 0.35 * Math.min(1, r / RR));
      for (let ch = 0; ch < 3; ch++) out[d + ch] = out[d + ch] * (1 - a) + RK.px[p + ch] * sh * a;
    }
  }
  const img = bakeImage(), RB = +(process.env.G_RAINBOW || 0), GAIN = +(process.env.G_GAIN || 1.6);
  for (let y = 0; y < SH; y++) for (let x = 0; x < SW; x++) {
    const ix = Math.round(x - sx + ICX), iy = Math.round(y - sy + ICY); if (ix < 0 || iy < 0 || ix >= IW || iy >= IH) continue;
    const o = (iy * IW + ix) * 3, d = (y * SW + x) * 4; let c = [img[o], img[o + 1], img[o + 2]];
    if (RB) { const l = (c[0] + c[1] + c[2]) / 3 * 1.6, h = hue(Math.atan2((y - sy) / CP, x - sx) / (2 * Math.PI)); c = h.map(q => l * (0.25 + 0.75 * q)); }
    for (let ch = 0; ch < 3; ch++) out[d + ch] = Math.min(255, out[d + ch] + c[ch] * 255 * GAIN);
  }
  // Falz form 3 (preview atlas) where he stands (FZ5_Y = -30 ground px)
  const f3 = path.join(HERE, 'ult_stage', 'falz3');
  if (fs.existsSync(path.join(f3, 'sprites_preview.txt'))) {
    const png = fs.readFileSync(path.join(f3, 'sprites_preview.png')); let q = 8, w, h; const id = [];
    while (q < png.length) { const l = png.readUInt32BE(q), t = png.toString('latin1', q + 4, q + 8); if (t === 'IHDR') { w = png.readUInt32BE(q + 8); h = png.readUInt32BE(q + 12); } if (t === 'IDAT') id.push(png.subarray(q + 8, q + 8 + l)); q += 12 + l; }
    const raw = zlib.inflateSync(Buffer.concat(id)), st = w * 4, px = new Uint8Array(w * h * 4); let prev = new Uint8Array(st);
    for (let y = 0; y < h; y++) { const ft = raw[y * (st + 1)], line = raw.subarray(y * (st + 1) + 1, (y + 1) * (st + 1)), cur = new Uint8Array(st);
      for (let x = 0; x < st; x++) { const a = x >= 4 ? cur[x - 4] : 0, bb = prev[x], c = x >= 4 ? prev[x - 4] : 0; let v = line[x]; if (ft === 1) v += a; else if (ft === 2) v += bb; else if (ft === 3) v += (a + bb) >> 1; else if (ft === 4) { const p = a + bb - c, pa = Math.abs(p - a), pb = Math.abs(p - bb), pc = Math.abs(p - c); v += pa <= pb && pa <= pc ? a : pb <= pc ? bb : c; } cur[x] = v & 255; }
      px.set(cur, y * st); prev = cur; }
    const Ln = fs.readFileSync(path.join(f3, 'sprites_preview.txt'), 'utf8').trim().split('\n').map(l => l.split(' ')).find(a => a[0] === 'en_falz3_wait_0_0');
    if (Ln) { const [ax0, ay0, fw, fh, ax, ay] = Ln.slice(1).map(Number), ox = Math.round(sx - ax), oy = Math.round(sy - 30 * CP - ay);
      for (let y = 0; y < fh; y++) for (let x = 0; x < fw; x++) { const s = ((ay0 + y) * w + ax0 + x) * 4; if (px[s + 3] === 0 || (px[s] === 255 && px[s + 1] === 0 && px[s + 2] === 255)) continue;
        const X = ox + x, Y = oy + y; if (X < 0 || Y < 0 || X >= SW || Y >= SH) continue; const d = (Y * SW + X) * 4; out[d] = px[s]; out[d + 1] = px[s + 1]; out[d + 2] = px[s + 2]; } }
  }
  fs.writeFileSync(args[1], R.png(out, SW, SH)); console.log('preview ->', args[1], 'image', IW, 'x', IH);
}
