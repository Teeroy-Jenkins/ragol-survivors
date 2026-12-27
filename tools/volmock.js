// Vol Opt arena MOCKUPS (user 2026-12-14, preview only): a cramped flat-top hexagon seen by the game's 40 deg camera,
// PSO's monitors on the three back walls, Phase 1 pillars / screens and the dark Phase 2.
//   node tools/volmock.js <outdir>
// (not strict: the helpers below are eval'd out of sprites.js into this scope)
const fs = require('fs'), path = require('path');
const ROOT = path.resolve(__dirname, '..', '..', '..'), DVD = path.join(ROOT, 'dvd');
const R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js')), L = require(path.join(ROOT, '_modtools', 'lib.js'));
const mapObj = require('./mapobj.js'), A = require('./atlaslib.js');
const OUTD = process.argv[2] || path.join(__dirname, '..', 'shots', 'mine_preview');
const src = fs.readFileSync(path.join(__dirname, 'sprites.js'), 'utf8');
eval(src.slice(src.indexOf('function chunk('), src.indexOf('function afsTextures')));
eval(src.slice(src.indexOf('function nodeList('), src.indexOf('// ------------------------------------------------------------------ rasterizer')).replace(/^const (T|S|Rx|Rz) =/gm, 'var $1 ='));
const gsl = (g, n) => { const b = fs.readFileSync(path.join(DVD, g)), e = L.gslRead(b).find(x => x.name === n); return b.subarray(e.off, e.off + e.size); };
function bml(buf) { const n = buf.readUInt32LE(4), f = {}; let o = (0x40 + n * 0x40 + 0x7FF) & ~0x7FF;
  for (let i = 0; i < n; i++) { const h = 0x40 + i * 0x40, nm = buf.toString('latin1', h, h + 0x20).replace(/\0.*$/s, ''); const cs = buf.readUInt32LE(h + 0x20), ts = buf.readUInt32LE(h + 0x2C);
    f[nm] = L.prsDecompress(buf.subarray(o, o + cs)); o = (o + cs + 0x1F) & ~0x1F; if (ts) { f[nm.replace(/\.\w+$/, '') + '.xvm'] = L.prsDecompress(buf.subarray(o, o + ts)); o = (o + ts + 0x1F) & ~0x1F; } } return f; }
const VO = bml(gsl('gsl_boss03.gsl', 'bm_boss3_volopt.bml'));
const MON = R.decodeXVM(gsl('gsl_boss03.gsl', 'fe_obj_vo_momitor.xvm')), B3 = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_boss03.xvm')));
const M1 = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_machine01.xvm')));

// model -> RGBA sprite of a given height (px) at a pitch; background keyed out
function sprite(model, tex, { njm, frame = 0, pitch = 40, yaw = 0, h = 100, texMap, triMap } = {}) {
  let tris;
  if (model.endsWith('.xj')) tris = mapObj.tris(chunk(VO[model], 'NJCM'), 0);
  else { let c = chunk(VO[model], 'NJCM'); if (njm) c = posed(c, readMotion(VO[njm]), frame); tris = R.buildTriangles(c, 0); }
  if (texMap) tris = tris.map(t => ({ ...t, tex: texMap(t.tex) }));
  if (triMap) tris = tris.map(triMap);
  const p = pitch * Math.PI / 180, cc = Math.cos(p), s = Math.sin(p), ya = yaw * Math.PI / 180, cy = Math.cos(ya), sy = Math.sin(ya);
  let tt = tris.map(t => ({ ...t, p: t.p.map(v => { let x = v[0], y = v[1], z = v[2]; [x, z] = [x * cy - z * sy, x * sy + z * cy]; return [x, y * cc - z * s, y * s + z * cc]; }) }));
  let mn = [1e9, 1e9], mx = [-1e9, -1e9]; for (const t of tt) for (const v of t.p) for (let i = 0; i < 2; i++) { mn[i] = Math.min(mn[i], v[i]); mx[i] = Math.max(mx[i], v[i]); }
  const cx = (mn[0] + mx[0]) / 2, cyy = (mn[1] + mx[1]) / 2, SC = Math.max(mx[0] - mn[0], mx[1] - mn[1]) / 2 * 1.02;
  tt = tt.map(t => ({ ...t, p: t.p.map(v => [v[0] - cx, v[1] - cyy, v[2]]) }));
  tt.push({ p: [[-SC, -SC, -9999], [-SC + 0.01, -SC, -9999], [-SC, -SC + 0.01, -9999]], uv: [null, null, null], tex: -1 }, { p: [[SC, SC, -9999], [SC - 0.01, SC, -9999], [SC, SC - 0.01, -9999]], uv: [null, null, null], tex: -1 });
  const W = Math.round(h * 2 * SC / (mx[1] - mn[1])), img = R.render(tt, tex, W, W, 0), bg = [img[0], img[1], img[2]];
  for (let i = 0; i < W * W; i++) if (img[i * 4] === bg[0] && img[i * 4 + 1] === bg[1] && img[i * 4 + 2] === bg[2]) img[i * 4 + 3] = 0;
  return { w: W, h: W, px: img };
}
const samp = (t, x, y) => { const u = ((Math.floor(x) % t.w) + t.w) % t.w, v = ((Math.floor(y) % t.h) + t.h) % t.h, k = (v * t.w + u) * 4; return [t.px[k], t.px[k + 1], t.px[k + 2], t.px[k + 3]]; };

// ------------------------------------------------------------------ the room
const W = 854, H = 480, RX = 345, CP = 0.643, HY = RX * Math.sqrt(3) / 2 * CP;   // hex: pointy left/right, flat top/bottom
const CX = 427, CY = 372, WH = 175;   // round 3 (user): taller walls - a big screen with three small ones under it                                               // centre on screen, back wall height
const V = [[-RX, 0], [-RX / 2, -HY], [RX / 2, -HY], [RX, 0], [RX / 2, HY], [-RX / 2, HY]].map(([x, y]) => [CX + x, CY + y]);
const inHex = (x, y) => { const dx = Math.abs(x - CX), dy = Math.abs(y - CY) / CP; return dy <= RX * Math.sqrt(3) / 2 && dx * Math.sqrt(3) / 2 + dy / 2 <= RX * Math.sqrt(3) / 2; };
const hexD = (x, y) => { const dx = Math.abs(x - CX), dy = Math.abs(y - CY) / CP, s = RX * Math.sqrt(3) / 2; return Math.min(s - dy, s - (dx * Math.sqrt(3) / 2 + dy / 2)); };   // >0 inside, ground units
function base(dark) {
  const img = new Float32Array(W * H * 3);
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    let c = [8, 12, 14];
    if (inHex(x, y)) {
      const d = hexD(x, y), dx = x - CX, dy = (y - CY) / CP, r = Math.hypot(dx, dy), a = Math.atan2(dy, dx);
      const sector = Math.round(a / (Math.PI / 3)), sa = a - sector * Math.PI / 3;   // radial spokes between the six pillars
      c = samp(B3[3], x * 1.2, y * 1.9).slice(0, 3).map(v => v * 0.55);                  // tex 3 dark steel
      const pl = samp(B3[25] ? B3[25] : B3[24], x * 1.0, y * 1.6); c = c.map((v, i) => v * 0.5 + pl[i] * 0.45);
      if (Math.abs(sa) * r < 14 && r > 70) { const s = samp(B3[12], r * 2, sa * r * 3); c = s.slice(0, 3).map(v => v * 0.9); }   // brass spoke
      if (d < 70 && d > 28) { const s = samp(B3[22], x * 0.9, y * 1.5); c = s.slice(0, 3).map((v, i) => v * [0.7, 0.85, 0.85][i]); }               // orange machinery ring
      if (d <= 28 && d > 22) c = [40, 46, 48];
      if (r < 86) { const t = samp(B3[2], x * 1.0, y * 1.6); c = t.slice(0, 3).map(v => v * 0.85); }                            // centre hex plate
      const hr = Math.max(Math.abs(dx) * Math.sqrt(3) / 2 + Math.abs(dy) / 2, Math.abs(dy));
      if (Math.abs(hr - 92) < 4) c = [150, 120, 60];
      if (d < 4) c = [140, 150, 150];
      c = c.map((v, i) => v * [0.8, 1.0, 1.0][i]);
      const lit = 0.75 + 0.35 * Math.max(0, 1 - r / RX);
      c = c.map(v => v * lit * (dark ? 0.35 : 1));
    }
    img.set(c, (y * W + x) * 3);
  }
  // back walls (NW, N, NE): upright faces rising from the hex's far edges
  for (const [a, b] of [[0, 1], [1, 2], [2, 3]]) {
    const [x0, y0] = V[a], [x1, y1] = V[b];
    for (let x = Math.floor(Math.min(x0, x1)); x <= Math.max(x0, x1); x++) {
      const t = (x - x0) / (x1 - x0), yb = y0 + (y1 - y0) * t;
      for (let v = 0; v < WH; v++) { const y = Math.round(yb - v); if (y < 0) continue;
        const along = t * Math.hypot(x1 - x0, y1 - y0);
        // round 4 (user: the wall behind the screens looked off; ref = PSO's teal machinery wall): PSO panel texture at
        // 1:1 (no stretch), a steel cornice, a lit skirting strip, and a dark recessed bay that holds the screen set
        const len = Math.hypot(x1 - x0, y1 - y0);
        let c = samp(B3[16], along, WH - v).slice(0, 3).map((q, i) => q * [0.62, 0.86, 0.84][i]);
        if (v > WH - 10) c = v > WH - 3 ? [150, 165, 165] : [70, 82, 84];
        else if (v < 7) c = [26, 32, 34]; else if (v < 10) c = [70, 190, 180];
        const r0 = len * 0.15, r1 = len * 0.85;
        if (along > r0 && along < r1 && v > 12 && v < WH - 14) { c = c.map(q => q * 0.42); if (v > WH - 17 || along < r0 + 3) c = [95, 108, 110]; else if (v < 15 || along > r1 - 3) c = [20, 24, 26]; }
        const sh = [0.75, 1.0, 0.75][a] * (0.6 + 0.4 * v / WH);
        img.set(c.map((q, i) => q * sh * [0.85, 1.05, 1.0][i] * (dark ? 0.3 : 1)), (y * W + x) * 3); } }
  }
  return img;
}
// a monitor image mapped onto a back wall (wall a->b), centred, 60% of its width, raised mid-wall
function wallBlit(img, spr, a, b, frac = 0.55, lift = 76, tc = 0.5) {
  const [x0, y0] = V[a], [x1, y1] = V[b], len = Math.hypot(x1 - x0, y1 - y0);
  let mw = len * frac, mh = spr.h * mw / spr.w;
  if (lift + mh > WH - 8) { mh = WH - 8 - lift; mw = spr.w * mh / spr.h; frac = mw / len; }   // never over the wall's top (user round 3)
  for (let j = 0; j < mh; j++) for (let i = 0; i < mw; i++) {
    const t = (tc - frac / 2) + frac * i / mw, X = Math.round(x0 + (x1 - x0) * t), Y = Math.round(y0 + (y1 - y0) * t - lift - mh + j);
    const u = Math.floor(i * spr.w / mw), v = Math.floor(j * spr.h / mh), k = (v * spr.w + u) * 4; if (spr.px[k + 3] < 128 || Y < 0) continue;
    img.set([spr.px[k], spr.px[k + 1], spr.px[k + 2]], (Y * W + X) * 3);
  }
}
function blit(img, spr, cx, by, { alpha = 1, tint, add } = {}) {   // bottom-centre anchor
  for (let j = 0; j < spr.h; j++) for (let i = 0; i < spr.w; i++) { const k = (j * spr.w + i) * 4; if (spr.px[k + 3] < 128) continue;
    const X = Math.round(cx - spr.w / 2 + i), Y = Math.round(by - spr.h + j); if (X < 0 || Y < 0 || X >= W || Y >= H) continue;
    const o = (Y * W + X) * 3; let c = [spr.px[k], spr.px[k + 1], spr.px[k + 2]]; if (tint) c = c.map((v, q) => v * tint[q]);
    for (let q = 0; q < 3; q++) img[o + q] = add ? img[o + q] + c[q] * alpha : img[o + q] * (1 - alpha) + c[q] * alpha; }
}
const trimmed = s => { let y1 = 0; for (let y = 0; y < s.h; y++) for (let x = 0; x < s.w; x++) if (s.px[(y * s.w + x) * 4 + 3]) y1 = y; return { ...s, h: y1 + 1, px: s.px.subarray(0, (y1 + 1) * s.w * 4) }; };
function glowDisc(img, cx, cy, rx, ry, col, k) { for (let y = Math.floor(cy - ry); y <= cy + ry; y++) for (let x = Math.floor(cx - rx); x <= cx + rx; x++) {
  if (x < 0 || y < 0 || x >= W || y >= H) continue; const e = ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2; if (e > 1) continue; const a = (1 - e) * (1 - e) * k, o = (y * W + x) * 3; for (let q = 0; q < 3; q++) img[o + q] += col[q] * a; } }
function bolt(img, x0, y0, x1, y1, col) { let st = 7; const r = () => { st = (st * 1103515245 + 12345) & 0x7fffffff; return st / 0x7fffffff; };
  const pts = [[x0, y0]]; for (let i = 1; i < 12; i++) { const t = i / 12; pts.push([x0 + (x1 - x0) * t + (r() - 0.5) * 26, y0 + (y1 - y0) * t + (r() - 0.5) * 16]); } pts.push([x1, y1]);
  for (let i = 0; i + 1 < pts.length; i++) { const [ax, ay] = pts[i], [bx, by] = pts[i + 1], n = Math.ceil(Math.hypot(bx - ax, by - ay));
    for (let s = 0; s <= n; s++) { const x = ax + (bx - ax) * s / n, y = ay + (by - ay) * s / n; glowDisc(img, x, y, 6, 6, col, 0.25); const o = (Math.round(y) * W + Math.round(x)) * 3; img[o] = img[o + 1] = img[o + 2] = 255; } } }
const atlas = A.read(fs.readFileSync(path.join(__dirname, '..', 'assets', 'sprites.dat')));
const spr = n => { const s = atlas.sprites.find(q => q.name === n); return s ? { w: s.w, h: s.h, px: A.rgba(atlas, s), ay: s.ay } : null; };
const player = spr('pl_A_0');
function save(img, name) { const px = new Uint8Array(W * H * 4); for (let i = 0; i < W * H; i++) { for (let q = 0; q < 3; q++) px[i * 4 + q] = Math.max(0, Math.min(255, img[i * 3 + q])); px[i * 4 + 3] = 255; }
  fs.mkdirSync(OUTD, { recursive: true }); fs.writeFileSync(path.join(OUTD, name), R.png(px, W, H)); console.log(name); }

// sprites
const monTex = { ao: i => i, aka: i => (i >= 0 && i < 16 ? 16 + (i % 8) : i) };
// round 2 (user): the grey text / red reticle textures are PSO's intro sequence; in the fight the screens are BLUE
// (map_boss03 tex 11, the blue Vol Opt pattern) or RED with the face. Screen texels (the monitor's slots 0-15) swapped.
// the screen texture: tex 11 tiled 4 x 4 (it is 64 px; one copy stretched over the monitor read as giant pixels)
// inside a dark steel bezel; blue = PSO's purple-blue screens, red = the same pattern in alarm red
// round 3 (user): the fight screens are PSO's plain grey SCANLINE screen tinted - blue while empty, red with the
// face. The grey scanline is the alarm texture (monitor slot 16) with its red reticle painted out row by row.
const scan = (() => { const t = MON[16], px = Uint8Array.from(t.px);
  for (let y = 0; y < t.h; y++) { const row = []; for (let x = 0; x < t.w; x++) { const k = (y * t.w + x) * 4; if (!(px[k] > px[k + 1] + 40)) row.push([px[k], px[k + 1], px[k + 2]]); }
    const m = row.length ? row[row.length >> 1] : [128, 128, 128];
    for (let x = 0; x < t.w; x++) { const k = (y * t.w + x) * 4; if (px[k] > px[k + 1] + 40) { px[k] = m[0]; px[k + 1] = m[1]; px[k + 2] = m[2]; } } }
  return { ...t, px }; })();
const scanMean = (() => { let m = 0; for (let k = 0; k < scan.px.length; k += 4) m += (scan.px[k] + scan.px[k + 1] + scan.px[k + 2]) / 3; return m / (scan.px.length / 4); })();
const tinted = (t, mulc, add) => ({ ...t, px: Uint8Array.from(t.px, (v, i) => { const q = i & 3; if (q === 3) return v; const k = i - q, l0 = (t.px[k] + t.px[k + 1] + t.px[k + 2]) / 3, l = Math.max(0, scanMean * 0.8 + (l0 - scanMean) * 2.6); return Math.min(255, add[q] + l * mulc[q]); }) });
const blueScr = tinted(scan, [0.32, 0.5, 1.15], [8, 14, 40]), redScr = tinted(scan, [1.05, 0.22, 0.24], [40, 4, 6]);
const MON_B = MON.map((t, i) => (i < 16 ? blueScr : t)), MON_R = MON.map((t, i) => (i < 16 ? redScr : t));
const MONB = MON.map((t, i) => (i < 16 ? B3[32] : t));   // broken: the round-1 look the user liked
const big = (m) => trimmed(sprite('fe_obj_vo_mo_dai_ao.xj', m, { pitch: 0, h: 110 }));
const small = (m, n) => trimmed(sprite('fe_obj_vo_mo_sho0' + n + '_ao.xj', m, { pitch: 0, h: 60 }));
const monBlue = big(MON_B), monRed = big(MON_R), monBroke = big(MONB);
const smBlue = [1, 2, 3].map(n => small(MON_B, n)), smRed = [1, 2, 3].map(n => small(MON_R, n)), smBroke = [1, 2, 3].map(n => small(MONB, n));
// one wall's screen set: the big screen + three small ones under it, all in the same state
let SCREEN_DIM = 1;   // phase 2: the room and its screens go dark
function onWall(img, a, b, t0, t1, v0, v1, fn) {   // paint fn(u, w) (0..1 across the rect) on a wall's plane
  const [x0, y0] = V[a], [x1, y1] = V[b];
  for (let x = Math.floor(Math.min(x0, x1)); x <= Math.max(x0, x1); x++) {
    const t = (x - x0) / (x1 - x0); if (t < t0 || t > t1) continue; const yb = y0 + (y1 - y0) * t;
    const pw = Math.abs(x1 - x0) * (t1 - t0), ph = v1 - v0;
    for (let v = Math.floor(v0); v < v1; v++) { const c = fn((t - t0) / (t1 - t0), 1 - (v - v0) / (v1 - v0), pw, ph); if (!c) continue; const y = Math.round(yb - v); if (y >= 0) img.set(c.map(q => q * SCREEN_DIM), (y * W + x) * 3); } }
}
const fromSprite = sp => (u, w) => { const k = (Math.min(sp.h - 1, Math.floor(w * sp.h)) * sp.w + Math.min(sp.w - 1, Math.floor(u * sp.w))) * 4; return sp.px[k + 3] < 128 ? null : [sp.px[k], sp.px[k + 1], sp.px[k + 2]]; };
let SCAN_K = 1;   // scanline texels per screen pixel on the big screen (set once it is drawn)
function smallScreen(st) {   // round 5: no light outline - the big screen's dark frame; scanlines at the big screen's pitch
  const tx = st === 'red' ? redScr : st === 'broke' ? B3[32] : blueScr;
  return (u, w, pw, ph) => { const px = u * pw, py = w * ph, e = Math.min(px, pw - px, py, ph - py);
    if (e < 1 && Math.min(px, pw - px) + Math.min(py, ph - py) < 3) return null;
    if (e < 3) return [16, 18, 20];
    if (st === 'broke') { const t = samp(tx, 30 + u * 196, 90 + w * 60); return t[3] > 100 ? [t[0] * 0.8, t[1] * 0.85, t[2] * 0.9] : [8, 10, 12]; }
    const t = samp(tx, (px - 3) * SCAN_K, (py - 3) * SCAN_K); return [t[0], t[1], t[2]]; };
}
const SCR_LIFT = 8;   // round 7 (user 2026-12-14): screens raised; 15 px was too much, halfway between (user)
function screens(img, a, b, st) {
  SCAN_K = blueScr.h / ((WH - 22 - 64) * 0.8);
  onWall(img, a, b, 0.25, 0.75, 64 + SCR_LIFT, WH - 22 + SCR_LIFT, fromSprite(st === 'red' ? redFace : st === 'broke' ? monBroke : monBlue));
  const L0 = 0.22, L1 = 0.78, gap = 0.014, w1 = (L1 - L0 - 2 * gap) / 3.3, w2 = w1 * 1.3;   // middle one 30% wider
  [[L0, L0 + w1], [L0 + w1 + gap, L0 + w1 + gap + w2], [L1 - w1, L1]].forEach(([t0, t1]) => onWall(img, a, b, t0, t1, 18 + SCR_LIFT, 50 + SCR_LIFT, smallScreen(st)));
}
const pilTex = R.decodeXVM(VO['me5p01_y_all.xvm']);
const pillar = trimmed(sprite('me5p01_y_all.nj', pilTex, { h: 104, njm: 'wait_me5p01_y_all.njm' }));
// the red pillar (user round 3): its blue glowing parts turn red, as the screens do - not a glow on top
// (its centre is a plain blue material, not a texture: so the rendered sprite's blue pixels are recoloured)
const pillarRed = { ...pillar, px: Uint8Array.from(pillar.px) };
for (let k = 0; k < pillarRed.px.length; k += 4) { const r = pillarRed.px[k], g = pillarRed.px[k + 1], b = pillarRed.px[k + 2];
  if (b > r + 25) { const l = Math.max(g, b); pillarRed.px[k] = Math.min(255, l * 1.1 + 25); pillarRed.px[k + 1] = l * 0.2; pillarRed.px[k + 2] = l * 0.16; } }
// round 7 (user: "the front of Vol Opt has no black parts"): the front pod's nodes 63 + 68 are a black/white light mask in a
// blue material (PSO adds it as glow over the red armour under it); drawn as paint it hid the armour and read black. So:
// pass 1 without them (transparent), pass 2 only their blue light with everything else as a black occluder, added on.
const body = (() => {
  const tex = R.decodeXVM(VO['me5p02_y_all.xvm']), nt = tex.length, GLOW = [63, 68];
  const clear = { w: 1, h: 1, px: new Uint8Array(4) }, black = { w: 1, h: 1, px: new Uint8Array([0, 0, 0, 255]) }, tx = tex.concat([clear, black]);
  const o = { h: 250, njm: 'wait_me5p02_y_all.njm' };
  const base = sprite('me5p02_y_all.nj', tx, { ...o, triMap: t => GLOW.includes(t.node) ? { ...t, tex: nt, alpha: true } : t });
  const glow = sprite('me5p02_y_all.nj', tx, { ...o, triMap: t => GLOW.includes(t.node) ? { ...t, alpha: false, dif: [40, 190, 255, 255] } : { ...t, tex: nt + 1, alpha: false } });
  for (let k = 0; k < base.px.length; k += 4) if (glow.px[k + 3] && base.px[k + 3]) for (let q = 0; q < 3; q++) base.px[k + q] = Math.min(255, base.px[k + q] + glow.px[k + q] * 1.15);
  return trimmed(base);
})();
const missile = trimmed(sprite('me5p02_y_missile.nj', R.decodeXVM(VO['me5p02_y_missile.xvm'] || Buffer.alloc(0)), { h: 22, pitch: 70 }));
// the red screen = the red monitor with the face centred in its lit (red) area, scaled to fit it (round 5)
const scrBox = (() => { let x0 = 1e9, y0 = 1e9, x1 = 0, y1 = 0; for (let j = 0; j < monRed.h; j++) for (let i = 0; i < monRed.w; i++) { const k = (j * monRed.w + i) * 4;
  if (monRed.px[k + 3] >= 128 && monRed.px[k] > monRed.px[k + 1] + 40) { x0 = Math.min(x0, i); y0 = Math.min(y0, j); x1 = Math.max(x1, i); y1 = Math.max(y1, j); } } return { x0, y0, x1, y1 }; })();
const faceRaw = trimmed(sprite('me5_y_all.nj', R.decodeXVM(VO['me5_y_all.xvm']), { pitch: 0, h: 200, njm: 'wait_me5_y_all.njm' }));
const fsc = Math.min((scrBox.y1 - scrBox.y0) * 0.82 / faceRaw.h, (scrBox.x1 - scrBox.x0) * 0.8 / faceRaw.w);
const face = { w: Math.round(faceRaw.w * fsc), h: Math.round(faceRaw.h * fsc) }; face.px = new Uint8Array(face.w * face.h * 4);
for (let j = 0; j < face.h; j++) for (let i = 0; i < face.w; i++) { const k = (Math.floor(j / fsc) * faceRaw.w + Math.floor(i / fsc)) * 4; face.px.set(faceRaw.px.subarray(k, k + 4), (j * face.w + i) * 4); }
const redFace = { ...monRed, px: Uint8Array.from(monRed.px) };
{ const ox = Math.round((scrBox.x0 + scrBox.x1 - face.w) / 2), oy = Math.round((scrBox.y0 + scrBox.y1 - face.h) / 2);
  for (let j = 0; j < face.h; j++) for (let i = 0; i < face.w; i++) { const k = (j * face.w + i) * 4; if (face.px[k + 3] < 128) continue; const X = ox + i, Y = oy + j;
    const d = (Y * monRed.w + X) * 4; redFace.px[d] = Math.min(255, face.px[k] * 0.9 + 30); redFace.px[d + 1] = face.px[k + 1] * 0.85; redFace.px[d + 2] = face.px[k + 2] * 0.8; } }
const PIL = [0, 1, 2, 3, 4, 5].map(i => { const a = i * Math.PI / 3 + Math.PI / 6, r = 205; return [CX + Math.cos(a) * r, CY + Math.sin(a) * r * CP]; }).sort((a, b) => a[1] - b[1]);
const PX = CX + 40, PY = CY + 60;

// Phase 1, pillar state: six pillars, one glowing red, charging its shock
{ const img = base(false);
  screens(img, 0, 1, 'blue'); screens(img, 1, 2, 'blue'); screens(img, 2, 3, 'blue');
  const red = 2;
  PIL.forEach(([x, y], i) => { if (y < PY) blit(img, i === red ? pillarRed : pillar, x, y + 6); });
  blit(img, player, PX, PY);
  PIL.forEach(([x, y], i) => { if (y >= PY) blit(img, i === red ? pillarRed : pillar, x, y + 6); });
  bolt(img, PIL[red][0], PIL[red][1] - 90, PX, PY - 30, [120, 200, 255]);
  save(img, 'volopt_p1_pillars.png'); }
// Phase 1, screen state: the face on the north screen (red), NW screen broken, NE screen idle; ceiling debris telegraph
{ const img = base(false);
  screens(img, 0, 1, 'broke'); screens(img, 1, 2, 'red'); screens(img, 2, 3, 'blue');
  glowDisc(img, CX, V[1][1] - 60, 160, 70, [90, 0, 0], 0.5);
  for (let a = 0; a < 6.28; a += 0.02) { const x = PX + Math.cos(a) * 42, y = PY + Math.sin(a) * 42 * CP; const o = (Math.round(y) * W + Math.round(x)) * 3; img[o] = 255; img[o + 1] = 80; img[o + 2] = 40; }
  glowDisc(img, PX, PY, 42, 27, [120, 20, 0], 0.4);
  blit(img, player, PX, PY);
  save(img, 'volopt_p1_screens.png'); }
// Phase 2: room dark, Vol Opt lowered over the centre, sweeping lasers + homing missiles
{ const img = base(true);
  SCREEN_DIM = 0.3; screens(img, 0, 1, 'broke'); screens(img, 1, 2, 'broke'); screens(img, 2, 3, 'broke'); SCREEN_DIM = 1;
  for (let i = 0; i < W * H * 3; i++) img[i] *= 0.6;
  glowDisc(img, CX, CY - 40, 260, 150, [30, 50, 80], 0.6);
  glowDisc(img, CX, CY, 150, 48, [-55, -55, -55], 1);   // its shadow, centred on the arena; softer now that it hovers higher (round 6)
  blit(img, body, CX, CY - 18);   // round 6: higher off the floor
  for (const ang of [0.35, 2.4]) { for (let r = 40; r < 420; r++) { const x = CX + Math.cos(ang) * r, y = CY - 55 + Math.sin(ang) * r * CP;   /* from the raised nose */ if (!inHex(x, y)) break; glowDisc(img, x, y, 7, 5, [255, 40, 60], 0.35); const o = (Math.round(y) * W + Math.round(x)) * 3; img[o] = 255; img[o + 1] = 220; img[o + 2] = 220; } }
  blit(img, player, PX, PY);
  for (const [mx, my] of [[PX - 120, PY - 90], [PX + 110, PY - 120], [PX - 40, PY - 170]]) { glowDisc(img, mx, my, 10, 8, [255, 160, 60], 0.7); blit(img, missile, mx, my + 10); }
  save(img, 'volopt_p2.png'); }
