// Bakes the Dark Falz arena (user-approved mocks, tools/falzmock.js rounds 1-4) into assets/falz_arena.dat.
//   node tools/falzbake.js [--out <dir>] [--preview <dir>]
// The arena is wider than the screen (RX 560): the camera follows the player both ways inside the image. Layers:
//   day      phase 1: flower field, grave slab, low wall, hills + day sky                 8-bit + own palette
//   night    phases 2-3: tall wall, junk horizon, night sky (its floor is drawn by the game: moving faces)
//   p4       phase 4: the floating platform's lit lip + rock drop (index 0 = see-through), cropped
//   backdrop phase 4: aurora sky + junk skyline, fixed to the screen (a little parallax)
//   faces    the face-floor animation frames (map_darkfalz00 tex 31-35), graded for the night, one palette
// File "RSF1": u16 W, H, s16 ox, oy (image top-left minus the arena centre), u16 RX, RY, CPx1000, WH;
//   day: 768 pal + W*H; night: same; p4: u16 w, h, s16 ox, oy, 768 pal + w*h; backdrop: u16 w, h, 768 pal + w*h;
//   faces: u16 n, tw, th, 768 pal + n*tw*th.
const fs = require('fs'), path = require('path');
const args = process.argv.slice(2), opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const OUT = opt('--out', null), PREVIEW = opt('--preview', null);
if (!OUT && !PREVIEW) { console.error('usage: node tools/falzbake.js [--out dir] [--preview dir]'); process.exit(1); }
const msrc = fs.readFileSync(path.join(__dirname, 'falzmock.js'), 'utf8');
const vars = s => s.replace(/^const /gm, 'var ');
// the mock's loaders + helpers (no model renders), then its arena code with a resizable canvas
eval(vars(msrc.slice(msrc.indexOf("const fs = require('fs')"), msrc.indexOf('// form 1: body'))).replace("var fs = require('fs'), path = require('path');", ''));
eval(vars(msrc.slice(msrc.indexOf('// ------------------------------------------------------------------ the arena'), msrc.indexOf('function blit(')))
  .replace('var W = 854, H = 480, CP', 'var W = 854, H = 480; var CP').replace('sampBil(TX[20], x * 0.35, y * 0.5)', 'sampBil(TX[20], x * 0.35, (y + SKYOFF) * 0.5)'));
var SKYOFF = 0;
eval(vars(msrc.slice(msrc.indexOf('function graveSlab('), msrc.indexOf('// sprite list helper'))));
const clamp = v => Math.max(0, Math.min(255, Math.round(v)));

// ------------------------------------------------------------------ the arena images (centre at CXI, CYI)
const IW = 1400, CXI = IW / 2, CYI = RY + WH + 200, IH = CYI + RY + 150;
function bake(phase) {
  W = IW; H = IH;
  SKYOFF = 230; const f = frame(phase, CYI); SKYOFF = 0;   // frame() puts the centre at x W/2; the day sky's texture seam moved out of view
  if (phase >= 2) { const top = CYI - RY - WH; for (let y = 0; y < top; y++) { const k = 0.25 + 0.75 * ramp(y, top - 320, top - 60); for (let i = y * W * 3; i < (y + 1) * W * 3; i++) f.img[i] *= k; } }   // the upper night sky fades to black (one cloud band)
  if (phase === 1) { const gx = f.CX - 0.45 * RX, gy = f.CY - 0.12 * RY; graveSlab(f, gx, gy); }
  W = 854; H = 480;
  return f.img;
}
function quant(img, w, h, skip) {   // median cut + Bayer dither (as volbake.js); skip(i) = pixel left out (index 0)
  const sample = []; for (let i = 0; i < w * h; i += 5) if (!skip || !skip(i)) sample.push([clamp(img[i * 3]), clamp(img[i * 3 + 1]), clamp(img[i * 3 + 2])]);
  let boxes = [sample]; const N = skip ? 255 : 256;
  while (boxes.length < N) {
    boxes.sort((a, b) => b.length - a.length); const bx = boxes.shift(); if (bx.length < 2) { boxes.push(bx); break; }
    const rg = [0, 1, 2].map(k => { let lo = 255, hi = 0; for (const p of bx) { if (p[k] < lo) lo = p[k]; if (p[k] > hi) hi = p[k]; } return hi - lo; });
    const ax = rg.indexOf(Math.max(...rg)); bx.sort((a, b) => a[ax] - b[ax]); boxes.push(bx.slice(0, bx.length >> 1), bx.slice(bx.length >> 1));
  }
  let pal = boxes.map(b => [0, 1, 2].map(k => Math.round(b.reduce((a, p) => a + p[k], 0) / b.length)));
  if (skip) pal.unshift([255, 0, 255]); while (pal.length < 256) pal.push([0, 0, 0]);
  const lo = skip ? 1 : 0, lut = new Int16Array(32768).fill(-1);
  const nearest = (r, g, b) => { const key = (r >> 3) << 10 | (g >> 3) << 5 | (b >> 3); if (lut[key] >= 0) return lut[key];
    let bi = lo, bd = 1e9; for (let i = lo; i < 256; i++) { const d = (pal[i][0] - r) ** 2 * 3 + (pal[i][1] - g) ** 2 * 4 + (pal[i][2] - b) ** 2 * 2; if (d < bd) { bd = d; bi = i; } } return (lut[key] = bi); };
  const BAYER = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5], idx = new Uint8Array(w * h);
  for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) { const p = j * w + i; if (skip && skip(p)) continue; const d = (BAYER[(j & 3) * 4 + (i & 3)] / 16 - 0.47) * 4;
    idx[p] = nearest(clamp(img[p * 3] + d), clamp(img[p * 3 + 1] + d), clamp(img[p * 3 + 2] + d)); }
  return { pal, idx, w, h };
}
const inFloor = (x, y) => Math.hypot((x - CXI) / RX, (y - CYI) / RY) <= 1;
const day = quant(bake(1), IW, IH);
const nightImg = bake(2), night = quant(nightImg, IW, IH, i => inFloor(i % IW, Math.floor(i / IW)));
// phase 4: only the lip + rock drop round the platform; the rest shows the backdrop (index 0)
const p4full = bake(4), PX0 = CXI - RX - 8, PY0 = CYI - RY - 8, PW = 2 * RX + 16, PH = 2 * RY + 16 + 30;
const p4img = new Float32Array(PW * PH * 3), p4keep = new Uint8Array(PW * PH);
for (let y = 0; y < PH; y++) for (let x = 0; x < PW; x++) {
  const X = x + PX0, Y = y + PY0, gx = (X - CXI) / RX, gy = (Y - CYI) / RY, r = Math.hypot(gx, gy);
  let keep = r > 1 && r < 1.012 && Y <= CYI; if (!keep && r > 1 && Y > CYI) for (let k = 2; k <= 22; k += 2) if (Math.hypot(gx, (Y - k - CYI) / RY) <= 1) { keep = true; break; }
  if (keep) { p4keep[y * PW + x] = 1; for (let q = 0; q < 3; q++) p4img[(y * PW + x) * 3 + q] = p4full[(Y * IW + X) * 3 + q]; }
}
const p4 = quant(p4img, PW, PH, i => !p4keep[i]);
// backdrop: the mock's screen-fixed bg4 (horizon at screen y 250), a bit wider than the screen for parallax
const BW = 1024, BH = 480, bimg = new Float32Array(BW * BH * 3);
// below the junk skyline the mock's backdrop ended in a hard line (hidden by the platform until Ultimate phase 5 took the
// platform away, 2026-12-20): an uneven band of violet cloud mist from just above the line down, broken up by the cloud texture
const EDGE = HZ - 0.32 * 128 * JS + 127 * JS;
function bg5(x, y) {
  const c = bg4(x, y), cl = sampBil(TX[38], x * 0.7 + 300, y * 1.1)[3] / 255, cl2 = sampBil(TX[38], x * 1.3 + 90, y * 2.0 + 40)[3] / 255;
  const n = (cl - 0.5) * 70 + (cl2 - 0.5) * 30, t = ramp(y, EDGE - 60 + n, EDGE + 30 + n);
  if (t > 0) { const m = [26, 18, 44]; lerp3(m, [78, 50, 130], cl * 0.55); lerp3(m, [120, 90, 180], cl2 * cl * 0.35); lerp3(c, m, t); }
  return c;
}
for (let y = 0; y < BH; y++) for (let x = 0; x < BW; x++) bimg.set(bg5(x, y), (y * BW + x) * 3);
const back = quant(bimg, BW, BH);
// faces: tex 31-35 graded as the mock's night floor (desaturate, flatten, blue-grey)
const FR = [31, 32, 33, 34, 35], tw = TX[31].w, th = TX[31].h, fimg = new Float32Array(FR.length * tw * th * 3);
FR.forEach((t, n) => { for (let y = 0; y < th; y++) for (let x = 0; x < tw; x++) {
  let c = samp(TX[t], x, y).slice(0, 3); const l = (c[0] + c[1] + c[2]) / 3; c = c.map(q => l + (q - l) * 0.6); c = c.map(q => 40 + (q - 40) * 0.55); mul3(c, [0.62, 0.66, 0.88]);
  fimg.set(c, ((n * th + y) * tw + x) * 3); } });
const faces = quant(fimg, tw, th * FR.length);
console.log('arena', IW, 'x', IH, 'p4', PW, 'x', PH, 'backdrop', BW, 'x', BH, 'faces', FR.length, 'x', tw, 'x', th);

if (OUT) {
  const u16 = (...v) => { const b = Buffer.alloc(v.length * 2); v.forEach((x, i) => b.writeInt16LE(x, i * 2)); return b; };
  const img8 = q => { const p = Buffer.alloc(768); q.pal.forEach((c, i) => p.set(c, i * 3)); return Buffer.concat([p, Buffer.from(q.idx)]); };
  const buf = Buffer.concat([Buffer.from('RSF1'), u16(IW, IH, -CXI, -CYI, RX, RY, Math.round(CP * 1000), WH), img8(day), img8(night),
    u16(PW, PH, PX0 - CXI, PY0 - CYI), img8(p4), u16(BW, BH), img8(back), u16(FR.length, tw, th), img8(faces)]);
  fs.mkdirSync(OUT, { recursive: true }); fs.writeFileSync(path.join(OUT, 'falz_arena.dat'), buf);
  console.log('wrote', path.join(OUT, 'falz_arena.dat'), (buf.length / 1048576).toFixed(2), 'MB');
}
if (PREVIEW) {
  fs.mkdirSync(PREVIEW, { recursive: true });
  const png = (q, nm, scale = 1) => { const w = Math.floor(q.w / scale), h = Math.floor(q.h / scale), px = new Uint8Array(w * h * 4);
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) { const i = q.idx[Math.floor(y * scale) * q.w + Math.floor(x * scale)]; px.set([...q.pal[i], 255], (y * w + x) * 4); }
    fs.writeFileSync(path.join(PREVIEW, nm), R.png(px, w, h)); };
  png(day, 'falzbake_day.png', 2); { const cw = 854, ch = 480, x0 = 273, y0 = 560, q = { w: cw, h: ch, pal: day.pal, idx: new Uint8Array(cw * ch) }; for (let y = 0; y < ch; y++) for (let x = 0; x < cw; x++) q.idx[y * cw + x] = day.idx[(y0 + y) * day.w + x0 + x]; png(q, 'falzbake_day_floor.png'); }   // 1:1 game-size look at the field png(night, 'falzbake_night.png', 2); png(p4, 'falzbake_p4.png', 2); png(back, 'falzbake_back.png'); png(faces, 'falzbake_faces.png');
  console.log('previews in', PREVIEW);
}
