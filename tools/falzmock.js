// Dark Falz arena MOCKUPS (user 2026-12-14, preview only): a round arena seen by the game's 40 deg camera, four phases.
//   node tools/falzmock.js <outdir>
// P1 peaceful flower field + grave + obelisk (sky, birds) / P2 night, a floor of moving faces, Darvants / P3 Falz form 1
// with telegraphed blasts (red) and freezing slows (ice blue) / P4 form 2 circling just outside the rim, aurora sky.
// Textures: scene/map_darkfalz00.xvm; models: gsl_boss04 darkfalz_dat.bml (form parts drawn at one origin, as
// TBoss4Type1::draw_parts does) + bm_o_boss4.bml (bird); obelisk/grave = map_darkfalz00n.rel section 0 objects.
// (not strict: helpers are eval'd out of sprites.js into this scope)
const fs = require('fs'), path = require('path');
const ROOT = path.resolve(__dirname, '..', '..', '..'), DVD = path.join(ROOT, 'dvd');
const R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js')), L = require(path.join(ROOT, '_modtools', 'lib.js'));
const mapObj = require('./mapobj.js'), A = require('./atlaslib.js');
const OUTD = process.argv[2] || path.join(__dirname, '..', 'shots', 'ruins_preview');
const src = fs.readFileSync(path.join(__dirname, 'sprites.js'), 'utf8');
eval(src.slice(src.indexOf('function chunk('), src.indexOf('function afsTextures')));
eval(src.slice(src.indexOf('function nodeList('), src.indexOf('// ------------------------------------------------------------------ rasterizer')).replace(/^const (T|S|Rx|Rz) =/gm, 'var $1 ='));
const gsl = (g, n) => { const b = fs.readFileSync(path.join(DVD, g)), e = L.gslRead(b).find(x => x.name === n); return b.subarray(e.off, e.off + e.size); };
function bml(buf) { const n = buf.readUInt32LE(4), f = {}; let o = (0x40 + n * 0x40 + 0x7FF) & ~0x7FF;
  for (let i = 0; i < n; i++) { const h = 0x40 + i * 0x40, nm = buf.toString('latin1', h, h + 0x20).replace(/\0.*$/s, ''); const cs = buf.readUInt32LE(h + 0x20), ts = buf.readUInt32LE(h + 0x2C);
    f[nm] = L.prsDecompress(buf.subarray(o, o + cs)); o = (o + cs + 0x1F) & ~0x1F; if (ts) { f[nm.replace(/\.\w+$/, '') + '.xvm'] = L.prsDecompress(buf.subarray(o, o + ts)); o = (o + ts + 0x1F) & ~0x1F; } } return f; }
const DF = bml(gsl('gsl_boss04.gsl', 'darkfalz_dat.bml')), OB = bml(gsl('gsl_boss04.gsl', 'bm_o_boss4.bml'));
const TX = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_darkfalz00.xvm')));
const samp = (t, x, y) => { const u = ((Math.floor(x) % t.w) + t.w) % t.w, v = ((Math.floor(y) % t.h) + t.h) % t.h, k = (v * t.w + u) * 4; return [t.px[k], t.px[k + 1], t.px[k + 2], t.px[k + 3]]; };
const sampBil = (t, x, y) => { const x0 = Math.floor(x - 0.5), y0 = Math.floor(y - 0.5), fx = x - 0.5 - x0, fy = y - 0.5 - y0, a = samp(t, x0, y0), b = samp(t, x0 + 1, y0), c = samp(t, x0, y0 + 1), d = samp(t, x0 + 1, y0 + 1);
  return a.map((v, k) => (v * (1 - fx) + b[k] * fx) * (1 - fy) + (c[k] * (1 - fx) + d[k] * fx) * fy); };
const ramp = (v, lo, hi) => { const t = Math.min(1, Math.max(0, (v - lo) / (hi - lo))); return t * t * (3 - 2 * t); };
const lerp3 = (c, s, w) => { w = Math.max(0, Math.min(1, w)); for (let k = 0; k < 3; k++) c[k] += (s[k] - c[k]) * w; return c; };
const mul3 = (c, k) => { for (let q = 0; q < 3; q++) c[q] *= Array.isArray(k) ? k[q] : k; return c; };
let seed = 4041; const rnd = () => { seed ^= seed << 13; seed >>>= 0; seed ^= seed >>> 17; seed ^= seed << 5; seed >>>= 0; return seed / 4294967296; };
const vnoise = (() => { const g = new Float32Array(64 * 64).map(() => rnd()), at = (x, y) => g[(((y % 64) + 64) % 64) * 64 + (((x % 64) + 64) % 64)], s = t => t * t * (3 - 2 * t);
  return (x, y) => { const x0 = Math.floor(x), y0 = Math.floor(y), tx = s(x - x0), ty = s(y - y0); const a = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * tx, b = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * tx; return a + (b - a) * ty; }; })();
const fbm = (x, y) => (vnoise(x, y) + 0.5 * vnoise(x * 2.1, y * 2.1) + 0.25 * vnoise(x * 4.3, y * 4.3)) / 1.75;

// ------------------------------------------------------------------ model -> sprite (one camera for every part)
function trisOf(F, model, njm, frame = 0) { if (model.endsWith('.xj')) return mapObj.tris(chunk(F[model], 'NJCM'), 0); let c = chunk(F[model], 'NJCM'); if (njm && F[njm]) c = posed(c, readMotion(F[njm]), frame); return R.buildTriangles(c, 0); }
function merged(F, list) {   // [[model, motion]] -> one triangle list over one texture list
  let tex = [], tris = [];
  for (const [m, mot, skip = []] of list) { const t = R.decodeXVM(F[m.replace(/\.\w+$/, '.xvm')]), off = tex.length; tex = tex.concat(t);
    for (const q of trisOf(F, m, mot)) if (!skip.includes(q.tex)) tris.push({ ...q, tex: q.tex < 0 ? q.tex : Math.min(q.tex, t.length - 1) + off }); }
  return { tris, tex };
}
// render tris at pitch/yaw with ppu px per unit; anchor = model origin (feet) on screen
function render(tris, tex, { pitch = 40, yaw = 0, ppu = 1 } = {}) {
  const p = pitch * Math.PI / 180, c = Math.cos(p), s = Math.sin(p), ya = yaw * Math.PI / 180, cy = Math.cos(ya), sy = Math.sin(ya);
  const xf = v => { let x = v[0], y = v[1], z = v[2]; [x, z] = [x * cy - z * sy, x * sy + z * cy]; return [x, y * c - z * s, y * s + z * c]; };
  const tt = tris.map(t => ({ ...t, p: t.p.map(xf) }));
  let mn = [1e9, 1e9], mx = [-1e9, -1e9]; for (const t of tt) for (const v of t.p) for (let i = 0; i < 2; i++) { mn[i] = Math.min(mn[i], v[i]); mx[i] = Math.max(mx[i], v[i]); }
  const cx = (mn[0] + mx[0]) / 2, cyy = (mn[1] + mx[1]) / 2, SC = Math.max(mx[0] - mn[0], mx[1] - mn[1]) / 2 * 1.02, W = Math.round(SC * 2 * ppu) + 8;
  const o = xf([0, 0, 0]), ax = Math.round(W / 2 + (o[0] - cx) * ppu), ay = Math.round(W / 2 - (o[1] - cyy) * ppu);
  const t2 = tt.map(t => ({ ...t, p: t.p.map(v => [v[0] - cx, v[1] - cyy, v[2]]) }));
  t2.push({ p: [[-SC, -SC, -1e6], [-SC + 0.01, -SC, -1e6], [-SC, -SC + 0.01, -1e6]], uv: [null, null, null], tex: -1 }, { p: [[SC, SC, -1e6], [SC - 0.01, SC, -1e6], [SC, SC - 0.01, -1e6]], uv: [null, null, null], tex: -1 });
  const img = R.render(t2, tex, W, W, 0), bg = [img[0], img[1], img[2]];
  for (let i = 0; i < W * W; i++) if (img[i * 4] === bg[0] && img[i * 4 + 1] === bg[1] && img[i * 4 + 2] === bg[2]) img[i * 4 + 3] = 0;
  return { w: W, h: W, ax, ay, px: img };
}
// form 1: body + waist + base + three heads (heads share the da motion); form 2: body + base, its wing membranes
// (untextured env shimmer in PSO) get the arena's aurora texture
const F1 = merged(DF, [['df1_s_body.nj', 'wait_df1_s_body.njm'], ['df1_s_waist.nj', 'wait_df1_s_waist.njm'], ['df1_s_dodai.nj', 'wait_df1_s_dodai.njm'],
  ['df1_s_da_heada.nj', 'wait_df1_s_da_heada.njm'], ['df1_s_db_heada.nj', 'wait_df1_s_da_heada.njm'], ['df1_s_dc_heada.nj', 'wait_df1_s_da_heada.njm']]);
const F2 = merged(DF, [['df2_s_body.nj', 'wait_df2_s_body.njm', [4, 5, 9, 11]], ['df2_s_dodai1.nj', 'wait_df2_s_dodai1.njm', [2]]]);   // skip = alpha vein overlay layers
const auroraWing = (() => {   // 256 px smooth membrane: tex 51 upscaled bilinear, pulled toward the game's green/cyan/violet streaks
  const t = TX[51], N = 256, px = new Uint8Array(N * N * 4);
  for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) { const c = sampBil(t, x / 4, y / 4).slice(0, 3), b = 0.5 + 0.5 * Math.sin(x / 26 + y / 40 + 2 * Math.sin(y / 33));
    const band = b > 0.5 ? lerp3([60, 230, 190], [190, 240, 230], (b - 0.5) * 2) : lerp3([120, 90, 220], [60, 230, 190], b * 2);
    lerp3(c, band, 0.72); px.set([...c.map(v => Math.min(255, v * 1.15)), 255], (y * N + x) * 4); }
  return { w: N, h: N, px };
})();
{ const ai = F2.tex.length; F2.tex.push(auroraWing); F2.tris = F2.tris.map(t => t.tex >= 0 ? t : { ...t, tex: ai, unlit: 1, uv: t.p.map(v => [v[0] / 260 + 0.5, v[1] / 220]) }); }
const falz1 = render(F1.tris, F1.tex, { pitch: 30, ppu: 1.1 });
const falz2 = render(F2.tris, F2.tex, { pitch: 35, ppu: 1.0 });
const darvT = R.decodeXVM(DF['df1_s_simobe.xvm']);
const darv = render(trisOf(DF, 'df1_s_simobe.nj'), darvT, { pitch: 40, ppu: 2.6 });
const bird = render(trisOf(OB, 'df_obj_bird.xj'), R.decodeXVM(OB['df_obj_bird.xvm']), { pitch: 60, ppu: 1.1 });
// obelisk + its stair base, grave slab + flowers: map_darkfalz00n.rel section 0 objects (section origin at x -10000)
const relB = fs.readFileSync(path.join(DVD, 'scene', 'map_darkfalz00n.rel'));
function sectionTris(s, keep) { const root = L.relRoot(relB), so = relB.readUInt32LE(root + 16), o = so + s * 0x34, st = relB.readUInt32LE(o + 32), out = [];
  for (const k of keep) { const e = st + k * 16; for (const q of mapObj.tris(relB, relB.readUInt32LE(e))) out.push(q); } return out; }
const obTris = sectionTris(0, [9, 6, 19, 21]), grTris = sectionTris(0, [4, 7, 8, 17, 18, 20]);
const centre = (tris) => { let mn = [1e9, 1e9, 1e9], mx = [-1e9, -1e9, -1e9]; for (const t of tris) for (const v of t.p) for (let q = 0; q < 3; q++) { mn[q] = Math.min(mn[q], v[q]); mx[q] = Math.max(mx[q], v[q]); }
  const cx = (mn[0] + mx[0]) / 2, cz = (mn[2] + mx[2]) / 2; return tris.map(t => ({ ...t, p: t.p.map(v => [v[0] - cx, v[1] - mn[1], v[2] - cz]) })); };
const AR_PPU = 1.4;   // arena scale: PSO's flower floor (r 400 units) -> RX 560 px
const obelisk = render(centre(obTris), TX, { pitch: 40, ppu: AR_PPU });
const grave = render(centre(grTris), TX, { pitch: 40, ppu: AR_PPU });

// ------------------------------------------------------------------ the arena
const W = 854, H = 480, CP = 0.643, RX = 560, RY = Math.round(RX * CP), WH = 110;   // wider than the screen: the camera follows the player both ways
const HZ = 250, JS = 1.6;   // P4 backdrop horizon (screen y) + junk scale
function bg4(x, y) {
  const ty = (y - (HZ - 0.32 * 128 * JS)) / JS;   // junk tops start ~ row 0.25 of the texture
  if (ty >= 0) { const seg = Math.floor(x / (128 * JS)), j = sampBil(TX[29 + (seg & 1)], (x / JS) % 128, Math.min(127, ty));
    if (j[3] >= 100 || ty >= 127) { const c = ty >= 127 ? [30, 26, 40] : j.slice(0, 3); mul3(c, 0.35); const mist = ramp(y, HZ - 20, H); lerp3(c, [40, 26, 70], 0.3 + 0.4 * mist);
      if (ty < 127 && j[3] >= 100) { const up = sampBil(TX[29 + (seg & 1)], (x / JS) % 128, Math.max(0, ty - 2.5)); if (up[3] < 100) lerp3(c, [170, 140, 230], 0.6); }   // aurora-lit edge
      return c; } }
  // as in the game: a dark teal-black sky, purple-lit cloud banks low over the horizon
  const c = sampBil(TX[39], x * 0.4, y * 0.6 + 20).slice(0, 3); mul3(c, [0.35, 0.55, 0.5]);
  const low = ramp(y, HZ - 190, HZ - 10), cl = sampBil(TX[38], x * 0.55 + 40, y * 1.4), cl2 = sampBil(TX[38], x * 0.8 + 130, y * 2.2 + 60);
  lerp3(c, [20, 30, 32], cl[3] / 255 * 0.7 * (1 - low));                                   // dark clouds up high
  lerp3(c, [110, 60, 200], (cl[3] / 255 * 0.8 + 0.25) * low); lerp3(c, [170, 120, 240], cl2[3] / 255 * 0.5 * low);   // violet banks near the horizon

  return c;
}
function frame(phase, camY) {
  const CX = W / 2, CY = camY;   // arena centre on screen
  const img = new Float32Array(W * H * 3);
  const night = phase >= 2;
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    const gx = (x - CX) / RX, gy = (y - CY) / RY, r = Math.hypot(gx, gy), ang = Math.atan2(gy, gx);
    // the rim: a wall WH tall along the far half (tapers to 0 at the sides), the floor ends at r = 1
        let c;
    if (r <= 1) {   // floor
      const u = x * 1.0, v = y / CP;   // ground texel space (squashed)
      if (!night) {
        c = sampBil(TX[24], u * (process.env.RS_DENS !== '0' ? 1 : 0.8), v * 0.8).slice(0, 3);                                  // dirt
        const m = ramp(fbm(x / 90, y / 60), 0.5, 0.62); if (m > 0) lerp3(c, sampBil(TX[21], u * (process.env.RS_DENS !== '0' ? 1 : 0.9), v * 0.9), m);   // meadow patches
        const gr = ramp(fbm(x / 40 + 9, y / 28), 0.55, 0.7); if (gr > 0) lerp3(c, sampBil(TX[27], u, v), gr * 0.8);
        const pv = Math.hypot(gx + 0.42, (gy - 0.25) * 1.2); if (pv < 0.32) lerp3(c, mul3(sampBil(TX[25], u * 2.2, v * 2.2).slice(0, 3), 0.85), ramp(0.32 - pv, 0, 0.1) * (0.25 + 0.35 * fbm(x / 20, y / 14)));   // old paving, front left
        mul3(c, 0.95);
      } else {
        const fr = 31 + (phase % 5);   // face floor (5 frames); slow drift so it 'moves'
        c = sampBil(TX[fr], u * 1.5 + phase * 13, v * 1.5).slice(0, 3); const l = (c[0] + c[1] + c[2]) / 3; c = c.map(q => l + (q - l) * 0.6); c = c.map(q => 40 + (q - 40) * 0.55); mul3(c, [0.62, 0.66, 0.88]);
        const n = fbm(x / 70, y / 50); mul3(c, 0.8 + 0.3 * n);
      }
      const edge = 1 - r; mul3(c, 0.7 + 0.3 * ramp(edge, 0, 0.12));                                  // darker toward the rim
    } else if (phase >= 4) {
      const drop = (() => { for (let k = 2; k <= 22; k += 2) if (Math.hypot(gx, (y - k - CY) / RY) <= 1) return k; return 0; })();
      if (y > CY && drop) { c = sampBil(TX[36], x * 1.5, y * 3).slice(0, 3); mul3(c, 0.55 - drop / 60); if (drop <= 3) mul3(c, 1.8); }
      else c = bg4(x, y);
      if (r < 1.012 && y <= CY) lerp3(c, [190, 160, 255], 0.55);   // lit platform lip
    } else {
      // per column: the far rim's screen y, the wall standing on it (full WH at the back, 0 at the sides)
      const dx = (x - CX) / RX, inCol = Math.abs(dx) < 1, yTop = inCol ? CY - Math.sqrt(1 - dx * dx) * RY : CY;
      const h = inCol ? (night ? WH : 60) * Math.pow(Math.sqrt(1 - dx * dx), 0.8) : 0, above = yTop - y;
      if (y < CY && above >= 0 && above < h) {   // wall face
        const t = above / Math.max(1, h);
        c = night ? sampBil(TX[36], x * 1.2, above * 2).slice(0, 3) : sampBil(TX[12], x * 1.0, (h - above) * 256 / WH).slice(0, 3);
        mul3(c, night ? 0.5 + 0.3 * t : 0.62 + 0.4 * t);
        if (above > h - 3) mul3(c, 1.3);                                          // lit lip along the top
      } else if (y < CY) {   // beyond the far rim: low hills / the junk horizon, then sky
        const hy = (yTop - h) - y;
        if (!night) {
          const hill = 18 + 10 * Math.sin(x / 90) + 6 * Math.sin(x / 37 + 1);
          if (hy < hill) { c = sampBil(TX[21], x * 1.4, hy * 4).slice(0, 3); lerp3(c, [150, 175, 200], 0.35 + 0.3 * hy / hill); }   // far hills, hazy
          else { c = sampBil(TX[20], x * 0.35, y * 0.5).slice(0, 3); const cl = sampBil(TX[19], x * 0.5 + 40, y * 0.9); lerp3(c, cl, cl[3] / 255 * 0.85); }
        } else {
          const junk = 30 + 8 * Math.sin(x / 61);
          if (hy < junk) { const j = sampBil(TX[29 + ((x >> 8) & 1)], x * 0.9, (junk - hy) * 256 / junk); if (j[3] >= 100) { c = j.slice(0, 3); mul3(c, 0.45); } }
          if (!c) { if (phase >= 4) { c = sampBil(TX[51], x * 0.45 + 30, y * 0.8).slice(0, 3); mul3(c, 0.62); const d = sampBil(TX[38], x * 0.6, y); lerp3(c, [10, 8, 20], d[3] / 255 * 0.6); }
            else { c = sampBil(TX[39], x * 0.4, y * 0.9 + 20).slice(0, 3); const cl = sampBil(TX[38], x * 0.6 + 70, y * 1.1); lerp3(c, [18, 16, 30], cl[3] / 255 * 0.7); } }
        }
      } else {   // near side, outside the floor: the ground beyond the near rim, a lip at the rim
        c = night ? mul3(sampBil(TX[37], x, y / CP).slice(0, 3), 0.42) : mul3(sampBil(TX[16], x, y / CP).slice(0, 3), 0.8);
        if (r < 1.03) mul3(c, night ? 1.6 : 0.6);
      }
    }
    img.set(c, (y * W + x) * 3);
  }
  return { img, CX, CY };
}
function blit(f, spr, x, y, { alpha = 1, tint, add, scale = 1 } = {}) {   // anchor (ax, ay) at x, y
  const { img } = f;
  for (let j = 0; j < spr.h * scale; j++) for (let i = 0; i < spr.w * scale; i++) {
    const si = Math.floor(i / scale), sj = Math.floor(j / scale), k = (sj * spr.w + si) * 4, a = spr.px[k + 3] / 255; if (a < 0.08) continue;
    const X = Math.round(x - spr.ax * scale + i), Y = Math.round(y - spr.ay * scale + j); if (X < 0 || Y < 0 || X >= W || Y >= H) continue;
    const o = (Y * W + X) * 3; let c = [spr.px[k], spr.px[k + 1], spr.px[k + 2]]; if (tint) c = c.map((v, q) => v * tint[q]);
    for (let q = 0; q < 3; q++) img[o + q] = add ? img[o + q] + c[q] * a * alpha : img[o + q] * (1 - a * alpha) + c[q] * a * alpha; }
}
function disc(f, cx, cy, rx, ry, col, k, ring) { const { img } = f;
  for (let y = Math.floor(cy - ry - 2); y <= cy + ry + 2; y++) for (let x = Math.floor(cx - rx - 2); x <= cx + rx + 2; x++) {
    if (x < 0 || y < 0 || x >= W || y >= H) continue; const e = Math.sqrt(((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2);
    let a = ring ? Math.max(0, 1 - Math.abs(e - 1) * rx / 2.5) + (e < 1 ? 0.22 : 0) : (e < 1 ? (1 - e * e) : 0);
    if (a <= 0) continue; const o = (y * W + x) * 3; for (let q = 0; q < 3; q++) img[o + q] = img[o + q] * (1 - a * k) + col[q] * a * k; } }
function shadow(f, x, y, rx) { disc(f, x, y, rx, rx * 0.45, [0, 0, 0], 0.45); }
function cone(f, x0, y0, ang, len, half, col, k) { const { img } = f;
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const dx = x - x0, dy = (y - y0) / CP, r = Math.hypot(dx, dy); if (r > len || r < 8) continue;
    let da = Math.atan2(dy, dx) - ang; da = Math.atan2(Math.sin(da), Math.cos(da)); if (Math.abs(da) > half) continue;
    const edge = Math.min(half - Math.abs(da), 0.05) / 0.05, stripe = 0.6 + 0.4 * ((Math.floor(r / 14) & 1));
    const a = (Math.abs(da) > half - 0.03 || r > len - 3 ? 1 : 0.35 * stripe) * k; const o = (y * W + x) * 3; for (let q = 0; q < 3; q++) img[o + q] = img[o + q] * (1 - a) + col[q] * a; } }
function orb(f, x, y, col, r = 7) { disc(f, x, y, r * 2.4, r * 2.4, col, 0.35); disc(f, x, y, r, r, [255, 255, 255], 0.9); disc(f, x, y, r * 1.4, r * 1.4, col, 0.6); }
function grade(f, k, tint = [1, 1, 1]) { const { img } = f; for (let i = 0; i < W * H; i++) for (let q = 0; q < 3; q++) img[i * 3 + q] *= k * tint[q]; }
function vignette(f, k) { const { img } = f; for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const d = Math.hypot((x - W / 2) / (W / 2), (y - H / 2) / (H / 2)); const m = 1 - k * ramp(d, 0.55, 1.25); for (let q = 0; q < 3; q++) img[(y * W + x) * 3 + q] *= m; } }
function save(f, name) { const px = new Uint8Array(W * H * 4); for (let i = 0; i < W * H; i++) { for (let q = 0; q < 3; q++) px[i * 4 + q] = Math.max(0, Math.min(255, f.img[i * 3 + q])); px[i * 4 + 3] = 255; }
  fs.mkdirSync(OUTD, { recursive: true }); fs.writeFileSync(path.join(OUTD, name), R.png(px, W, H)); console.log(name); }
const atlas = A.read(fs.readFileSync(path.join(__dirname, '..', 'assets', 'sprites.dat')));
const spr = n => { const s = atlas.sprites.find(q => q.name === n); return s ? { w: s.w, h: s.h, px: A.rgba(atlas, s), ax: s.ax, ay: s.ay } : null; };
const player = spr('pl_A_0');
const g2s = (f, gx, gy) => [f.CX + gx * RX, f.CY + gy * RY];   // ground fraction of the radius -> screen

function graveSlab(f, cx, cy) {   // a stone slab ~150 x 70 ground px, engraved plaque on top (tex 22), front edge, grass round it
  const hw = 75, hd = 35 * CP, th = 7;
  for (let y = Math.floor(cy - hd - 10); y <= cy + hd + th + 10; y++) for (let x = Math.floor(cx - hw - 12); x <= cx + hw + 12; x++) {
    if (x < 0 || y < 0 || x >= W || y >= H) continue; const o = (y * W + x) * 3; let c = null;
    const u = (x - cx + hw) / (2 * hw), v = (y - cy + hd) / (2 * hd);
    if (u >= 0 && u <= 1 && v >= 0 && v <= 1) { c = sampBil(TX[22], u * 255, v * 255).slice(0, 3); mul3(c, 0.95); }
    else if (u >= 0 && u <= 1 && y > cy + hd && y <= cy + hd + th) { c = sampBil(TX[5], x * 2, y * 4).slice(0, 3); mul3(c, 0.55); }
    else { const e = Math.max(Math.abs(x - cx) - hw, Math.abs(y - cy - th / 2) - hd - th / 2); if (e > 0 && e < 10) { const g = sampBil(TX[45 + ((x >> 4) & 1)], x * 3, (y - cy) * 5); if (g[3] > 120 && fbm(x / 6, y / 4) > 0.45) c = mul3(g.slice(0, 3), 0.8); } }
    if (c) f.img.set(c, o); }
}
// sprite list helper: draw in y order
function draw(f, list) { list.sort((a, b) => a[2] - b[2]); for (const [s, x, y, o] of list) { if (o && o.shadow) shadow(f, x, y, o.shadow); blit(f, s, x, y, o || {}); } }

// P1: the flower field. Camera on the player, south of the centre; obelisk mound at the back, the grave mid-left
{ const f = frame(1, 440);
  const [ox, oy] = g2s(f, 0.0, -0.6), [gx, gy] = g2s(f, -0.45, -0.12), [px, py] = g2s(f, 0.1, -0.18);
  graveSlab(f, gx, gy); draw(f, [[obelisk, ox, oy], [player, px, py, { shadow: 16 }]]);
  for (let i = 0; i < 4; i++) blit(f, bird, 200 + i * 140 + (i & 1) * 40, 40 + (i % 3) * 22, { scale: 0.5 + 0.1 * (i & 1) });
  // a soft "!" glow on the obelisk: walk close to start the fight
  disc(f, ox, oy - 20, 70, 26, [255, 240, 180], 0.18);
  grade(f, 1.0, [1.02, 1.0, 0.96]); save(f, 'falz_p1_field.png'); }
// P2: night, faces, Darvants from every side
{ const f = frame(2, 300);
  const [px, py] = g2s(f, 0, 0.1); const list = [[player, px, py, { shadow: 16 }]];
  seed = 77; for (let i = 0; i < 26; i++) { const a = rnd() * Math.PI * 2, r = 0.32 + rnd() * 0.75; const [x, y] = [px + Math.cos(a) * r * RX * 0.8, py + Math.sin(a) * r * RY * 0.8]; if (y < 30 || y > H + 20) continue; list.push([darv, x, y, { shadow: 12 }]); }
  draw(f, list); vignette(f, 0.55); save(f, 'falz_p2_darvants.png'); }
// P3: form 1 at the back of the arena, a blast ring under the player, a freezing cone, Darvants
{ const f = frame(3, 390);
  const [fx, fy] = g2s(f, 0, -0.5), [px, py] = g2s(f, -0.12, 0.05);
  disc(f, px + 30, py + 6, 70, 45, [255, 60, 30], 0.55, true);                // telegraphed blast (fills, then bursts)
  disc(f, px + 30, py + 6, 40, 25, [255, 90, 40], 0.25);
  disc(f, px - 230, py - 20, 70, 45, [255, 60, 30], 0.5, true);
  cone(f, fx, fy + 10, Math.atan2((py - fy) / CP, px + 160 - fx), 420, 0.22, [140, 220, 255], 0.55);   // freezing breath lane
  const list = [[falz1, fx, fy, {}], [player, px, py, { shadow: 16 }]];
  seed = 9; for (let i = 0; i < 9; i++) { const a = rnd() * Math.PI * 2, r = 0.4 + rnd() * 0.5; const [x, y] = g2s(f, Math.cos(a) * r, Math.sin(a) * r * 0.8 + 0.15); list.push([darv, x, y, { shadow: 12 }]); }
  draw(f, list); orb(f, fx - 70, fy - 110, [255, 90, 40], 6); orb(f, fx + 80, fy - 100, [140, 220, 255], 6);
  vignette(f, 0.5); save(f, 'falz_p3_form1.png'); }
// P4: form 2 circles just outside the rim (here: back right, beyond the wall), aurora sky, shots coming in
{ const f = frame(4, 590);
  const [px, py] = g2s(f, 0.12, -0.62), ang = -1.9, [fx, fy] = [f.CX + Math.cos(ang) * RX * 1.14, f.CY + Math.sin(ang) * RY * 1.14 + 45];
  blit(f, falz2, fx, fy, {});
  for (let k = 0; k < 5; k++) { const t = 0.2 + k * 0.17, x = fx + (px - fx) * t + (k - 2) * 18, y = fy + 60 + (py - fy - 60) * t; orb(f, x, y, k & 1 ? [140, 220, 255] : [255, 90, 40], 6); }
  disc(f, px - 140, py + 30, 70, 45, [255, 60, 30], 0.5, true);
  cone(f, fx, fy + 70, Math.atan2((py - fy) / CP, px + 120 - fx), 520, 0.12, [140, 220, 255], 0.45);
  draw(f, [[player, px, py, { shadow: 16 }]]);
  vignette(f, 0.45); save(f, 'falz_p4_form2.png'); }
{ const big = render(F2.tris, F2.tex, { pitch: 10, ppu: 2.2 }); fs.writeFileSync(path.join(OUTD, 'falz2_big.png'), R.png(big.px, big.w, big.h)); }
// the forms on their own (sprite check)
{ const f = { img: new Float32Array(W * H * 3).fill(60), CX: 0, CY: 0 };
  blit(f, falz1, 200, 420); blit(f, falz2, 560, 380); blit(f, darv, 760, 300); blit(f, obelisk, 760, 470, {}); blit(f, bird, 760, 120);
  save(f, 'falz_sprites.png'); }
