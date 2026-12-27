// Renders the game's sprite atlas from the PSO Xbox disc files (personal use only).
//   node tools/sprites.js [--dvd <dir>] [--out assets] [--only booma,pl_A] [--preview]
// Output: assets/sprites.bmp (24-bit, magenta = transparent) + assets/sprites.txt
//         (name x y w h anchorX anchorY), and assets/sprites_preview.png with --preview.
// Players: body + head + hair (joint 59) with the class's default textures (names from the
// GC decomp's CharacterAppearanceTables). Enemies: area archive models posed by their own
// walk motions (.njm), 4 frames x 8 directions. Section ID emblems from the player texture bank.
'use strict';
const fs = require('fs'), path = require('path'), zlib = require('zlib');

const ROOT = path.resolve(__dirname, '..', '..', '..');          // the PSO mod folder
const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const DVD = opt('--dvd', path.join(ROOT, 'dvd'));
const OUT = opt('--out', path.join(__dirname, '..', 'assets'));
const ONLY = opt('--only', null);
const PREVIEW = args.includes('--preview');
// --packs: also write the equip packs eq_<L>.dat + src/equip_looks.h (PACKS_ONLY=1: not sprites.dat; PACK_SETS=g,g: only those pose sets)
const EQUIP_PACKS = args.includes('--packs');
const R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js'));
const L = require(path.join(ROOT, '_modtools', 'lib.js'));

// ------------------------------------------------------------------ file access
const gslCache = {};
function gslFile(gsl, name) {
  if (!gslCache[gsl]) { const b = fs.readFileSync(path.join(DVD, gsl)); gslCache[gsl] = { b, e: L.gslRead(b) }; }
  const { b, e } = gslCache[gsl];
  const x = e.find(x => x.name === name);
  if (!x) throw new Error(`${name} not in ${gsl}`);
  return b.subarray(x.off, x.off + x.size);
}
function bmlRead(buf) {
  const n = buf.readUInt32LE(4), files = {}; let o = (0x40 + n * 0x40 + 0x7FF) & ~0x7FF;   // data starts at the 2 KB boundary after the table (0x1000 past 31 entries)
  for (let i = 0; i < n; i++) {
    const h = 0x40 + i * 0x40, name = buf.toString('latin1', h, h + 0x20).replace(/\0.*$/s, '');
    const cs = buf.readUInt32LE(h + 0x20), ts = buf.readUInt32LE(h + 0x2C);
    files[name] = L.prsDecompress(buf.subarray(o, o + cs)); o = (o + cs + 0x1F) & ~0x1F;
    if (ts) { files[name.replace(/\.\w+$/, '') + '.xvm'] = L.prsDecompress(buf.subarray(o, o + ts)); o = (o + ts + 0x1F) & ~0x1F; }
  }
  return files;
}
function chunk(buf, tag) {
  let o = 0;
  while (o + 8 <= buf.length) { const t = buf.toString('latin1', o, o + 4), s = buf.readUInt32LE(o + 4); if (t === tag) return buf.subarray(o + 8, o + 8 + s); o += 8 + s; }
  throw new Error('no ' + tag);
}
function afsTextures(file) {
  const a = fs.readFileSync(path.join(DVD, file)), n = a.readUInt32LE(4), out = [];
  for (let i = 0; i < n; i++) {
    const o = a.readUInt32LE(8 + i * 8), s = a.readUInt32LE(12 + i * 8);
    const h = Buffer.alloc(16); h.write('XVMH'); h.writeUInt32LE(8, 4);
    out.push(R.decodeXVM(Buffer.concat([h, a.subarray(o, o + s)]))[0]);
  }
  return out;
}

// ------------------------------------------------------------------ decomp texture tables
const decompSrc = fs.readFileSync(path.join(ROOT, '_decomp', 'src', 'pso', 'ui', 'charcreate', 'CharacterAppearanceTables.cpp'), 'utf8');
function decompList(varName) {
  const m = decompSrc.match(new RegExp(`const char \\*${varName}\\[\\d+\\] = \\{([\\s\\S]*?)\\};`));
  if (!m) return null;
  return m[1].split(',').map(s => s.trim().replace(/^player_asset_/, '')).filter(Boolean);
}
// BODY_VARIANT: PSO's own color variants of a class's costume textures (pxt<L>?_01a_* -> _01<v>_*, the
// body colors a-y of character creation). BODY_<L>=<v> previews another one.
const BODY_VARIANT = {};
function partTextures(letter, part, archiveTex) {
  const l = letter.toLowerCase();
  const archive = decompList(`player_pl${l}_archive_texture_names`);
  const names = decompList(`player_pl${l}_${part}_textures_names`);
  if (!archive || !names) return null;
  const v = process.env['BODY_' + letter] || BODY_VARIANT[letter];
  const re = new RegExp(`^(pxt${letter}[a-z]_\\d\\d)a_`);
  const hue = process.env['HUE_' + letter] ?? BODY_HUE[letter];
  return names.map(n => {
    let t = null;
    if (v) { const alt = n.replace(re, `$1${v}_`), j = archive.indexOf(alt); if (alt !== n && j >= 0) t = archiveTex[j]; }
    if (!t) { const i = archive.indexOf(n); t = i >= 0 ? archiveTex[i] : null; }
    return t && hue != null ? hueShift(t, ...String(hue).split(',').map(Number)) : t;
  });
}
// BODY_HUE: recolor a costume's saturated reds (hue within 40 deg of red) to another hue, keeping the
// pattern (red / black / red -> purple / black / purple). HUE_<L>=deg[,value scale] previews.
const BODY_HUE = {};
const hueCache = new Map();
function hueShift(tx, deg, vs = 0.8) {
  const k = tx.px; const ck = hueCache.get(tx); if (ck) return ck;
  const px = new Uint8Array(k.length);
  for (let i = 0; i < k.length; i += 4) {
    let r = k[i] / 255, g = k[i + 1] / 255, b = k[i + 2] / 255; const mx = Math.max(r, g, b), mn = Math.min(r, g, b), d = mx - mn;
    px[i + 3] = k[i + 3];
    let h = 0; if (d > 0) { if (mx === r) h = 60 * (((g - b) / d) % 6); else if (mx === g) h = 60 * ((b - r) / d + 2); else h = 60 * ((r - g) / d + 4); }
    if (h < 0) h += 360;
    const s = mx ? d / mx : 0, near = Math.min(Math.abs(h), Math.abs(360 - h));
    if (s < 0.25 || near > 40) { px[i] = k[i]; px[i + 1] = k[i + 1]; px[i + 2] = k[i + 2]; continue; }
    const H = ((deg + h + (h > 180 ? -360 : 0)) % 360 + 360) % 360, V = mx * vs, C = V * s, X = C * (1 - Math.abs((H / 60) % 2 - 1)), m = V - C;
    const [a, bb, c] = H < 60 ? [C, X, 0] : H < 120 ? [X, C, 0] : H < 180 ? [0, C, X] : H < 240 ? [0, X, C] : H < 300 ? [X, 0, C] : [C, 0, X];
    px[i] = (a + m) * 255; px[i + 1] = (bb + m) * 255; px[i + 2] = (c + m) * 255;
  }
  const out = { ...tx, px }; hueCache.set(tx, out); return out;
}

// ------------------------------------------------------------------ motion (NJM)
function nodeList(c) {
  const out = []; const walk = p => { while (p !== null) { out.push(p); const ch = c.readUInt32LE(p + 0x2C), sb = c.readUInt32LE(p + 0x30); if (ch) walk(ch); p = sb || null; } };
  walk(0); return out;
}
function readMotion(njm) { return motionAt(chunk(njm, 'NMDM'), 0); }
// d = buffer the key/joint pointers are offsets into, h = offset of the NJS_MOTION header
function motionAt(d, h) {
  const md = d.readUInt32LE(h), frames = d.readUInt32LE(h + 4), type = d.readUInt16LE(h + 8), nel = d.readUInt16LE(h + 10) & 0xF;
  const kinds = []; if (type & 1) kinds.push('pos'); if (type & 2) kinds.push('ang'); if (type & 4) kinds.push('scl');
  // the joint table ends where the first key array starts
  let end = h > md ? h : d.length;
  for (let e = md; e + nel * 8 <= end; e += nel * 8)
    for (let k = 0; k < nel; k++) { const p = d.readUInt32LE(e + k * 4); if (p > md && p < end) end = p; }
  const count = Math.floor((end - md) / (nel * 8));
  // Angle keys are long (u32 frame, i32 x3) or short (u16 frame, i16 x3) for the WHOLE motion.
  // Decide once: long only if every angle array reads as strictly rising frames within the motion.
  // (Deciding per array misread short arrays whose 3rd key happens to look like a small u32 frame,
  // which scrambled limbs on most enemy walk frames.)
  let shortAng = false; const ai = kinds.indexOf('ang');
  if (ai >= 0) for (let i = 0; i < count && !shortAng; i++) {
    const e = md + i * nel * 8, p = d.readUInt32LE(e + ai * 4), n = d.readUInt32LE(e + nel * 4 + ai * 4);
    if (!p || !n) continue;
    if (p + n * 16 > d.length) { shortAng = true; break; }
    let last = -1;
    for (let j = 0; j < n; j++) { const f = d.readUInt32LE(p + j * 16); if (f <= last || f > frames) { shortAng = true; break; } last = f; }
  }
  return { d, md, frames, kinds, nel, count, shortAng };
}
function interp(keys, f, ang) {
  if (!keys.length) return null;
  let a = keys[0], b = keys[keys.length - 1];
  for (let i = 0; i < keys.length; i++) { if (keys[i].f <= f) a = keys[i]; if (keys[i].f >= f) { b = keys[i]; break; } }
  if (a === b || b.f === a.f) return a.v;
  const t = (f - a.f) / (b.f - a.f);
  return a.v.map((x, k) => {
    let y = b.v[k];
    if (ang) { let dd = ((y - x) % 65536 + 98304) % 65536 - 32768; y = x + dd; }
    return x + (y - x) * t;
  });
}
// returns a copy of the model with the motion's pose at frame f written into the nodes
function posed(c, mot, f) {
  const m = Buffer.from(c), nodes = nodeList(m);
  const { d, md, kinds, nel } = mot, stride = nel * 8;
  for (let i = 0; i < nodes.length && i < mot.count; i++) {
    const e = md + i * stride;
    for (let k = 0; k < kinds.length; k++) {
      const p = d.readUInt32LE(e + k * 4), n = d.readUInt32LE(e + nel * 4 + k * 4);
      if (!p || !n) continue;
      const keys = [];
      // angle keys come long (u32 frame, i32 x3) or short (u16 frame, i16 x3 = 16-bit BAMS)
      const short = kinds[k] === 'ang' && mot.shortAng;
      for (let j = 0; j < n; j++) {
        if (short) { const q = p + j * 8; keys.push({ f: d.readUInt16LE(q), v: [d.readInt16LE(q + 2), d.readInt16LE(q + 4), d.readInt16LE(q + 6)] }); continue; }
        const q = p + j * 16;
        if (kinds[k] === 'ang') keys.push({ f: d.readUInt32LE(q), v: [d.readInt32LE(q + 4), d.readInt32LE(q + 8), d.readInt32LE(q + 12)] });
        else keys.push({ f: d.readUInt32LE(q), v: [d.readFloatLE(q + 4), d.readFloatLE(q + 8), d.readFloatLE(q + 12)] });
      }
      const v = interp(keys, f, kinds[k] === 'ang').slice(); const node = nodes[i];
      // walk/run cycles carry root motion (the root slides forward over the cycle): keep the
      // vertical bob but pin x/z, or the sprite drifts off its anchor from frame to frame
      if (i === 0 && kinds[k] === 'pos' && !mot.keepRoot) { v[0] = keys[0].v[0]; v[2] = keys[0].v[2]; }
      let flags = m.readUInt32LE(node);
      if (kinds[k] === 'pos') { v.forEach((x, j) => m.writeFloatLE(x, node + 8 + j * 4)); flags &= ~1; }
      else if (kinds[k] === 'ang') { v.forEach((x, j) => m.writeInt32LE(Math.round(x), node + 20 + j * 4)); flags &= ~2; }
      else { v.forEach((x, j) => m.writeFloatLE(x, node + 32 + j * 4)); flags &= ~4; }
      m.writeUInt32LE(flags, node);
    }
  }
  return m;
}
function nodeMatrices(c) {
  const B = 2 * Math.PI / 65536, out = [];
  const walk = (p, par) => {
    while (p !== null) {
      const f = c.readUInt32LE(p); let m = par;
      if (!(f & 1)) m = R.mul(m, T(c.readFloatLE(p + 8), c.readFloatLE(p + 12), c.readFloatLE(p + 16)));
      if (!(f & 2)) { const ax = c.readInt32LE(p + 20) * B, ay = c.readInt32LE(p + 24) * B, az = c.readInt32LE(p + 28) * B;
        m = (f & 0x20) ? R.mul(R.mul(R.mul(m, R.Ry(ay)), Rx(ax)), Rz(az)) : R.mul(R.mul(R.mul(m, Rz(az)), R.Ry(ay)), Rx(ax)); }
      if (!(f & 4)) m = R.mul(m, S(c.readFloatLE(p + 32), c.readFloatLE(p + 36), c.readFloatLE(p + 40)));
      out.push(m);
      const ch = c.readUInt32LE(p + 0x2C), sb = c.readUInt32LE(p + 0x30);
      if (ch) walk(ch, m); p = sb || null;
    }
  };
  walk(0, R.I()); return out;
}
const T = (x, y, z) => { const m = R.I(); m[3] = x; m[7] = y; m[11] = z; return m; };
const S = (x, y, z) => { const m = R.I(); m[0] = x; m[5] = y; m[10] = z; return m; };
const Rx = a => { const c = Math.cos(a), s = Math.sin(a); return [1, 0, 0, 0, 0, c, -s, 0, 0, s, c, 0, 0, 0, 0, 1]; };
const Rz = a => { const c = Math.cos(a), s = Math.sin(a); return [c, -s, 0, 0, s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]; };

// ------------------------------------------------------------------ rasterizer
// ortho camera: model yaw, then tilt toward the viewer by PITCH. scale = px per model unit.
const PITCH = 40 * Math.PI / 180, SS = 2;
// CHUNK_FIX (2026-12-10 audit): Ninja chunk models' texture flip / clamp flags and unlit strips (CHUNK_FIX=0 = old look)
const CHUNK_FIX = process.env.CHUNK_FIX !== '0';
// ITEM_VCOL (2026-12-10 audit): weapon / barrier XJ vertex colours multiply the texture like the MAGs' (ITEM_VCOL=0 = old look);
// a barrier's additive strips glow in their vertex colour unless the look sets one (Invisible Guard's model is cyan)
const ITEM_VCOL = process.env.ITEM_VCOL !== '0';
const XJ_VCOL = process.env.XJ_VCOL !== '0';   // every other XJ model too (crates, props, warp: all white today, so no change)
const WEAPON_THIN = process.env.WEAPON_THIN !== '0';   // thin weapon parts keep their pixels when downsampled (WEAPON_THIN=0 = old)
// a weapon only covers the body where it is at least this far in front (model units): big guns held through bulky
// bodies (Baranz Launcher on RAcast, user 2026-12-10) poked out of the chest; 0 = plain depth test
const WEAPON_ZBIAS = +(process.env.WEAPON_ZBIAS ?? 0);
const ADD = 100;   // pixel alpha marking additive (photon light) pixels; 255 = opaque
const TRANS = 150; // pixel alpha marking translucent pixels (the game blends them 50% over the screen); opts.trans only
const TRANS_OP = +(process.env.TRANS_OP || 0.7);   // a pixel whose coverage (texture alpha) stays under this is translucent
// ov = overlay mode: tris flagged .ov (an equipped barrier) are drawn depth-tested against the rest, and only
// the pixels where they end up in front come out, anchored like the full model (the game draws it over the
// plain body sprite). The box is snapped to the SS grid so overlay and body pixels line up exactly.
// opts.trans: alpha-blended texels that stay see-through come out as TRANS pixels (MAGs); opts.lightFlip: the light
// mirrored left/right (the symmetry check renders a facing that way to compare it with the mirrored other side).
// read once: process.env lookups are slow system calls in Node (this one ran per pixel = 27% of the bake)
const OUTLINE_UNDER_LIGHT = !!process.env.OUTLINE_UNDER_LIGHT;
function raster(tris, tex, yaw, scale, ov = false, opts = {}) {
  // GEOMETRY CACHE: colour variants / overlay variants call raster() back to back with the same tris, yaw and scale and
  // only other textures; projection, box and per-triangle setup (corners, light, area) are kept from the previous call
  const gk = raster.gc;
  const G0 = gk && gk.tris === tris && gk.yaw === yaw && gk.scale === scale && gk.lf === !!opts.lightFlip && gk.pitch === opts.pitch ? gk : (raster.gc = rasterGeom(tris, yaw, scale, !!opts.lightFlip, opts.pitch));
  const { tt, x0, y0, W, H, setup } = G0;
  return rasterDraw(tris, tex, ov, opts, tt, x0, y0, W, H, setup);
}
function rasterGeom(tris, yaw, scale, lightFlip, pitch) {
  const M = R.mul(Rx(pitch ?? PITCH), R.Ry(yaw));
  const P = v => { const w = [M[0] * v[0] + M[1] * v[1] + M[2] * v[2], M[4] * v[0] + M[5] * v[1] + M[6] * v[2], M[8] * v[0] + M[9] * v[1] + M[10] * v[2]]; return [w[0] * scale * SS, -w[1] * scale * SS, w[2]]; };
  const tt = tris.map(t => ({ ...t, q: t.p.map(P) }));
  let x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
  for (const t of tt) for (const v of t.q) { x0 = Math.min(x0, v[0]); y0 = Math.min(y0, v[1]); x1 = Math.max(x1, v[0]); y1 = Math.max(y1, v[1]); }
  x0 = Math.floor((Math.floor(x0) - 6) / SS) * SS; y0 = Math.floor((Math.floor(y0) - 6) / SS) * SS; x1 = Math.ceil(x1) + 6; y1 = Math.ceil(y1) + 6;   // room for the photon halo
  const W = x1 - x0, H = y1 - y0;
  const L3 = [lightFlip ? -0.35 : 0.35, 0.75, 0.55], ln = Math.hypot(...L3); L3.forEach((v, i) => L3[i] = v / ln);
  // per-triangle setup, same expressions as before (null = degenerate, skipped)
  const setup = tt.map(t => {
    const Q = t.q.map(v => [v[0] - x0, v[1] - y0, v[2]]);
    const e1 = t.p[1].map((x, k) => x - t.p[0][k]), e2 = t.p[2].map((x, k) => x - t.p[0][k]);
    let n = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]];
    const nl = Math.hypot(...n) || 1; n = n.map(x => x / nl);
    const shade = CHUNK_FIX && t.unlit ? 1 : 0.55 + 0.5 * Math.abs(n[0] * L3[0] + n[1] * L3[1] + n[2] * L3[2]);   // unlit strips: full texture color
    const ar = (Q[1][0] - Q[0][0]) * (Q[2][1] - Q[0][1]) - (Q[2][0] - Q[0][0]) * (Q[1][1] - Q[0][1]); if (Math.abs(ar) < 1e-9) return null;
    const bx0 = Math.max(0, Math.floor(Math.min(Q[0][0], Q[1][0], Q[2][0]))), bx1 = Math.min(W - 1, Math.ceil(Math.max(Q[0][0], Q[1][0], Q[2][0])));
    const by0 = Math.max(0, Math.floor(Math.min(Q[0][1], Q[1][1], Q[2][1]))), by1 = Math.min(H - 1, Math.ceil(Math.max(Q[0][1], Q[1][1], Q[2][1])));
    return { shade, ar, bx0, bx1, by0, by1, q00: Q[0][0], q01: Q[0][1], q02: Q[0][2], q10: Q[1][0], q11: Q[1][1], q12: Q[1][2], q20: Q[2][0], q21: Q[2][1], q22: Q[2][2] };
  });
  return { tris, yaw, scale, lf: lightFlip, pitch, tt, x0, y0, W, H, setup };
}
function rasterDraw(tris, tex, ov, opts, tt, x0, y0, W, H, setup) {
  const img = new Float32Array(W * H * 4), z = new Float32Array(W * H).fill(-1e9), gl = new Float32Array(W * H * 3), own = new Uint8Array(W * H), hown = new Uint8Array(W * H), op = new Float32Array(W * H);
  const wpx = new Uint8Array(W * H);   // samples a weapon won (thin parts keep their pixel, see the downsample)
  const zw = new Uint8Array(W * H);    // z written by a weapon (WEAPON_ZBIAS only applies against the body)
  const zf = new Float32Array(W * H);  // t.zb of the weapon that wrote z (pulled toward the camera against the body, both draw orders)
  const wtc = new Uint8Array(W * H);   // samples a weapon texel was drawn on, translucent ones too (opts.trans 'wpn')
  const anyHair = tris.some(t => t.hair), anyGlow = tris.some(t => t.glow);
  const draw = (t, alphaPass, S) => {
    if (!S) return;
    const { shade, ar, bx0, bx1, by0, by1, q00, q01, q02, q10, q11, q12, q20, q21, q22 } = S;
    const mir = t.mir || (CHUNK_FIX ? t.cmir : 0), clamp = CHUNK_FIX ? t.cclamp : 0;
    const tx = t.env && !t.glow && tex[t.tex] ? envBlur(tex[t.tex]) : tex[t.tex];   // weapon env maps: blurred (a sharp one is noise at sprite size)
    for (let y = by0; y <= by1; y++) for (let x = bx0; x <= bx1; x++) {
      const px = x + 0.5, py = y + 0.5;
      const w0 = ((q10 - px) * (q21 - py) - (q20 - px) * (q11 - py)) / ar;
      const w1 = ((q20 - px) * (q01 - py) - (q00 - px) * (q21 - py)) / ar;
      const w2 = 1 - w0 - w1; if (w0 < 0 || w1 < 0 || w2 < 0) continue;
      const zz = w0 * q02 + w1 * q12 + w2 * q22, i = y * W + x;
      // t.zb (thin held weapons, user 2026-12-11: Agito hid behind the body at quarter angles): the weapon counts as zb nearer
      // than it is against the body, whichever is drawn first (WEAPON_ZBIAS only applied when the weapon came second)
      const zlim = z[i] + (t.wpn && !zw[i] && z[i] > -1e8 ? WEAPON_ZBIAS - (t.zb || 0) : !t.wpn && zw[i] ? zf[i] : 0);
      if (!t.over && zz <= zlim - (t.env && !t.glow ? ENV_ZB : 0)) continue;   // see-through env shells lie on their body: win close ties   // over: light drawn over its own weapon
      let r = 200, g = 200, b = 200, a = 255;
      if (tx && t.uv[0]) {
        let u = w0 * t.uv[0][0] + w1 * t.uv[1][0] + w2 * t.uv[2][0], v = w0 * t.uv[0][1] + w1 * t.uv[1][1] + w2 * t.uv[2][1];
        // mirrored addressing flips every other repeat; plain addressing wraps
        if (clamp & 1) u = Math.min(0.99999, Math.max(0, u)); else if (mir & 1) { u = ((u % 2) + 2) % 2; if (u > 1) u = 2 - u; if (u >= 1) u = 0.99999; } else u = ((u % 1) + 1) % 1;
        if (clamp & 2) v = Math.min(0.99999, Math.max(0, v)); else if (mir & 2) { v = ((v % 2) + 2) % 2; if (v > 1) v = 2 - v; if (v >= 1) v = 0.99999; } else v = ((v % 1) + 1) % 1;
        const k = ((Math.floor(v * tx.h) % tx.h) * tx.w + (Math.floor(u * tx.w) % tx.w)) * 4;
        r = tx.px[k]; g = tx.px[k + 1]; b = tx.px[k + 2]; a = tx.px[k + 3];
      }
      if (t.env && !t.glow) { r = Math.min(255, r * ENV_GAIN); g = Math.min(255, g * ENV_GAIN); b = Math.min(255, b * ENV_GAIN); }   // the blur took the reflection's bright streak away
      if (t.dif) { r = r * t.dif[0] / 255; g = g * t.dif[1] / 255; b = b * t.dif[2] / 255; }
      else if (t.vc) { const V = t.vc; r = r * (w0 * V[0][0] + w1 * V[1][0] + w2 * V[2][0]) / 255; g = g * (w0 * V[0][1] + w1 * V[1][1] + w2 * V[2][1]) / 255; b = b * (w0 * V[0][2] + w1 * V[1][2] + w2 * V[2][2]) / 255; }
      if (t.glow) {   // photon parts: additive in PSO. Summed into gl[] where in front of the body.
        if (!alphaPass || (ov && !t.ov)) continue;
        // texture light (rgb x alpha) tinted toward the weapon's photon color
        const k = (a / 255) * (r + g + b) / 765, o = i * 3;
        if (t.glow === true) { gl[o] += r * a / 255; gl[o + 1] += g * a / 255; gl[o + 2] += b * a / 255; continue; }   // glow = its own texture color (MAG light parts)
        gl[o] += t.glow[0] * k * 1.1; gl[o + 1] += t.glow[1] * k * 1.1; gl[o + 2] += t.glow[2] * k * 1.1;
        continue;
      }
      if (!alphaPass && a < 128) continue;
      if (alphaPass && a < 40) continue;
      const f = alphaPass ? a / 255 * (t.opac ?? 1) : 1, o = i * 4;
      img[o] = img[o] * (1 - f) + r * shade * f; img[o + 1] = img[o + 1] * (1 - f) + g * shade * f; img[o + 2] = img[o + 2] * (1 - f) + b * shade * f;
      img[o + 3] = Math.max(img[o + 3], alphaPass ? a * 0.8 : 255);
      op[i] = alphaPass ? op[i] + (1 - op[i]) * f : 1;
      if (!alphaPass || (a >= 250 && (t.opac ?? 1) >= 1)) { z[i] = zz; zw[i] = t.wpn ? 1 : 0; zf[i] = t.wpn ? t.zb || 0 : 0; }   // solid texels of alpha-blended strips depth-sort like opaque ones
      wtc[i] = t.wpn ? 1 : 0;
      if (!alphaPass || (a >= 128 && (t.opac ?? 1) >= 0.5)) { own[i] = t.ov ? 1 : 0; hown[i] = t.hair ? 1 : 0; wpx[i] = t.wpn ? 1 : 0; }
    }
  };
  for (let j = 0; j < tt.length; j++) { const t = tt[j]; if (!t.alpha && !t.glow) draw(t, false, setup[j]); }
  for (let j = 0; j < tt.length; j++) { const t = tt[j]; if (t.alpha && !t.glow) draw(t, true, setup[j]); }
  for (let j = 0; j < tt.length; j++) { const t = tt[j]; if (t.glow) draw(t, true, setup[j]); }      // after the body: its z decides what the blade covers      // after the body: its z decides what the blade covers
  // downsample SSxSS, binary alpha, dark 1px outline for readability on grass.
  // Photon light: on top of the body it is baked in; over the ground it becomes an ADDITIVE pixel
  // (alpha ADD, drawn with a saturating add by the game) plus a soft halo around the blade.
  const w = Math.ceil(W / SS), h = Math.ceil(H / SS), out = new Uint8Array(w * h * 4), G = new Float32Array(w * h * 3), body = new Uint8Array(w * h);
  const hm = anyHair ? new Uint8Array(w * h) : null;   // hair pixels: the game tints them with the chosen hair color
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    let r = 0, g = 0, b = 0, a = 0, n = 0, gr = 0, gg = 0, gb = 0, all = 0, hn = 0, os = 0, wn = 0, wt = 0, wr = 0, wg = 0, wb = 0;
    for (let sy = 0; sy < SS; sy++) for (let sx = 0; sx < SS; sx++) {
      const X = x * SS + sx, Y = y * SS + sy; if (X >= W || Y >= H) continue;
      const o = (Y * W + X) * 4; n++;
      if (img[o + 3] > 0) { all++; wt += wtc[Y * W + X]; if (!ov || own[Y * W + X]) { r += img[o]; g += img[o + 1]; b += img[o + 2]; a++; hn += hown[Y * W + X]; os += op[Y * W + X]; }
        if (!ov && wpx[Y * W + X] && img[o + 3] >= 128) { wn++; wr += img[o]; wg += img[o + 1]; wb += img[o + 2]; } }
      const q = (Y * W + X) * 3; gr += gl[q]; gg += gl[q + 1]; gb += gl[q + 2];
    }
    const o = (y * w + x) * 4, q = (y * w + x) * 3;
    G[q] = gr / n; G[q + 1] = gg / n; G[q + 2] = gb / n;
    // THIN WEAPON PARTS (2026-12-10): a sample-wide shaft (FOmar's Rod) averaged 50/50 into the robe behind it, or lost the
    // majority vote over the ground, and vanished. Any weapon sample in the block wins it: its own color, solid.
    if (wn && WEAPON_THIN) { r = wr; g = wg; b = wb; a = wn; if (a * 2 < n) { a = n; r = wr * n / wn; g = wg * n / wn; b = wb * n / wn; } os = a; }
    // opts.trans 'wpn': only weapon pixels may turn see-through (Flowen's Sword blade, 2026-12-10), never the body / hair
    if (a * 2 >= n && opts.trans && (opts.trans !== 'wpn' || ov || wt * 2 >= a) && os / a < TRANS_OP && os > 0) {   // see-through: straight color (img is premultiplied over black)
      out[o] = Math.min(255, r / os + G[q]); out[o + 1] = Math.min(255, g / os + G[q + 1]); out[o + 2] = Math.min(255, b / os + G[q + 2]); out[o + 3] = TRANS;
    } else if (a * 2 >= n) { out[o] = Math.min(255, r / a + G[q]); out[o + 1] = Math.min(255, g / a + G[q + 1]); out[o + 2] = Math.min(255, b / a + G[q + 2]); out[o + 3] = 255; if (hm && hn * 2 > a && G[q] + G[q + 1] + G[q + 2] < 30) hm[y * w + x] = 1; }
    if (ov) body[y * w + x] = all * 2 >= n && a * 2 < n ? 1 : 0;   // covered by the body / weapon instead
  }
  const ol = new Uint8Array(out);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const o = (y * w + x) * 4; if (out[o + 3] || body[y * w + x]) continue;
    const nb = (x + 1 < w && out[o + 7] === 255) || (x > 0 && out[o - 1] === 255) || (y + 1 < h && out[o + w * 4 + 3] === 255) || (y > 0 && out[o - w * 4 + 3] === 255);
    // no dark outline where photon light covers the spot (user 2026-12-10: the body's outline showed through the
    // Saber / Dagger blade): the light is drawn there instead (OUTLINE_UNDER_LIGHT=1 = old)
    const lit = (y * w + x) * 3, underLight = !OUTLINE_UNDER_LIGHT && G[lit] + G[lit + 1] + G[lit + 2] > 40;
    if (nb && !underLight) { ol[o] = 16; ol[o + 1] = 20; ol[o + 2] = 24; ol[o + 3] = 255; continue; }
    // photon light over the ground: own light + a 2px halo from the neighbours
    if (!anyGlow) continue;
    const q = (y * w + x) * 3; let hr = 0, hg = 0, hb = 0;
    for (let dy = -2; dy <= 2; dy++) for (let dx = -2; dx <= 2; dx++) {
      if (!dx && !dy) continue; const X = x + dx, Y = y + dy; if (X < 0 || Y < 0 || X >= w || Y >= h) continue;
      const k = (Y * w + X) * 3, f = (Math.abs(dx) + Math.abs(dy)) <= 1 ? 0.09 : Math.abs(dx) + Math.abs(dy) === 2 ? 0.045 : 0.018;
      hr += G[k] * f; hg += G[k + 1] * f; hb += G[k + 2] * f;
    }
    const lr = Math.min(255, G[q] + hr), lg = Math.min(255, G[q + 1] + hg), lb = Math.min(255, G[q + 2] + hb);
    if (Math.max(lr, lg, lb) >= 10) { ol[o] = lr; ol[o + 1] = lg; ol[o + 2] = lb; ol[o + 3] = ADD; }
  }
  // anchor = projected model origin (feet)
  const res = { w, h, px: ol, ax: Math.round((0 - x0) / SS), ay: Math.round((0 - y0) / SS), hm };
  return ov && !opts.nocrop ? cropSprite(res) : res;
}
// trims empty rows / columns (overlay sprites are mostly empty), keeping the anchor
function cropSprite(r) {
  let cx0 = r.w, cy0 = r.h, cx1 = -1, cy1 = -1;
  for (let y = 0; y < r.h; y++) for (let x = 0; x < r.w; x++) if (r.px[(y * r.w + x) * 4 + 3]) { cx0 = Math.min(cx0, x); cx1 = Math.max(cx1, x); cy0 = Math.min(cy0, y); cy1 = Math.max(cy1, y); }
  if (cx1 < 0) return { w: 1, h: 1, px: new Uint8Array(4), ax: 0, ay: 0 };
  const w = cx1 - cx0 + 1, h = cy1 - cy0 + 1, px = new Uint8Array(w * h * 4);
  for (let y = 0; y < h; y++) px.set(r.px.subarray(((y + cy0) * r.w + cx0) * 4, ((y + cy0) * r.w + cx0 + w) * 4), y * w * 4);
  return { w, h, px, ax: r.ax - cx0, ay: r.ay - cy0 };
}

// dir d: 0 = facing the viewer (down the screen), 2 = right, 4 = away, 6 = left.
// Only dirs 0-4 are rendered: the game draws 5/6/7 as 3/2/1 mirrored.
function yawFor(d, front) { return front + d * Math.PI / 4; }
// SYMMETRY CHECK. Groups rendered in dirs 0-4 only are drawn 5-7 as 3/2/1 mirrored by the game. That is only right for
// models that are left/right symmetric (consoles, logos, one-sided MAGs are not). mirrorDiff(a, b) = share of pixels
// where sprite a (facing d, rendered with the light mirrored) differs from sprite b (facing 8 - d) flipped about the
// anchor the way the game flips it (pixel sx lands at anchor - (sx - ax)); 1 px slack for the flip's half-pixel shift.
const SYM_MAX = +(process.env.SYM_MAX || 0.05), SYM_COLOR = +(process.env.SYM_COLOR || 60);   // share of differing px; summed RGB difference that counts
const symLog = [];
function mirrorDiff(a, b) {
  const at = (r, x, y) => x >= 0 && y >= 0 && x < r.w && y < r.h && r.px[(y * r.w + x) * 4 + 3] ? (y * r.w + x) * 4 : -1;
  let bad = 0, tot = 0;
  const cmp = (A, B, flipB) => {
    for (let y = 0; y < A.h; y++) for (let x = 0; x < A.w; x++) {
      const o = at(A, x, y); if (o < 0) continue; tot++;
      const bx = flipB ? B.ax - (x - A.ax) : B.ax + (A.ax - x), by = y - A.ay + B.ay; let best = 1e9;
      for (let dy = -1; dy <= 1; dy++) for (let dx = -1; dx <= 1; dx++) { const q = at(B, bx + dx, by + dy); if (q < 0) continue;
        best = Math.min(best, Math.abs(A.px[o] - B.px[q]) + Math.abs(A.px[o + 1] - B.px[q + 1]) + Math.abs(A.px[o + 2] - B.px[q + 2])); }
      if (best > SYM_COLOR) bad++;
    }
  };
  cmp(a, b, true); cmp(b, a, true);
  return tot ? bad / tot : 0;
}

// ------------------------------------------------------------------ sprite list
const sprites = [];   // {name, w, h, px, ax, ay}
let sink = sprites;   // where add() puts sprites (an equip pack while one is rendered)
const packs = [];     // equip packs: { L1, pack, poses }
function add(name, r) { sink.push({ name, ...r }); }
// SPRITE_AUDIT=1: log model data the renderer drops (vertex colours, material types it ignores), per calling site.
// Research only (2026-12-10); prints a table at the end.
const AUDIT = process.env.SPRITE_AUDIT ? new Map() : null, AUDIT_FAMILY = {};
function auditNote(kind, detail) {
  if (!AUDIT) return;
  const site = (new Error().stack.split('\n').map(l => +(l.match(/sprites\.js:(\d+)/) || [])[1]).find(n => n > 420)) || 0;
  const k = (AUDIT_FAMILY[site] || 'line ' + site) + ' | ' + kind, e = AUDIT.get(k) || { n: 0, d: new Map() }; e.n++; e.d.set(detail, (e.d.get(detail) || 0) + 1); AUDIT.set(k, e);
}
// Ninja chunk model scan (players, heads, hair, enemies, tails): vertex chunk types with colour, strip types with
// colour, material chunks (diffuse / ambient / specular), tiny chunks (blend, texture flags)
function chunkAudit(c) {
  if (!AUDIT) return;
  const seen = new Set(); let curTex = 0;
  const walk = p => { while (p !== null && p + 0x34 <= c.length) {
      const f = c.readUInt32LE(p), att = c.readUInt32LE(p + 4);
      if (att && !(f & 8) && att + 8 <= c.length) { const vl = c.readUInt32LE(att), pl = c.readUInt32LE(att + 4);
        if (vl) { let vp = vl; for (let g = 0; g < 64 && vp + 8 <= c.length; g++) { const t = c[vp]; if (t === 0xFF) break; const size = c.readUInt16LE(vp + 2);
            if (t >= 0x20 && t <= 0x32) { const n = c.readUInt16LE(vp + 6), stride = (size * 4 - 4) / n;
              const colOff = t === 0x23 ? 12 : (t === 0x2A || t === 0x2B) ? 24 : (t === 0x24) ? 12 : -1;
              if (colOff >= 0) { let nw = 0; const cols = new Set(); for (let i = 0; i < n; i++) { const v = c.readUInt32LE(vp + 8 + i * stride + colOff); if (v !== 0xFFFFFFFF) { nw++; cols.add(v.toString(16)); } }
                auditNote('chunk vertex colour type 0x' + t.toString(16), nw ? 'NON-WHITE ' + [...cols].slice(0, 4).join(',') : 'all white'); }
              else if (![0x20, 0x21, 0x22, 0x25, 0x29, 0x2C].includes(t)) auditNote('chunk vertex type 0x' + t.toString(16), 'other'); }
            vp += 4 + size * 4; } }
        if (pl) { let p2 = pl; for (let g = 0; g < 4096 && p2 < c.length; g++) { const t = c[p2]; if (t === 0xFF) break; if (t === 0) { p2 += 2; continue; }
            if (t < 0x08) { if (t === 0x01) { const fb = c[p2 + 1]; auditNote('chunk blend', 'src ' + ((fb >> 3) & 7) + ' dst ' + (fb & 7)); } p2 += 2; continue; }
            if (t < 0x10) { auditNote('chunk tiny 0x' + t.toString(16), 'flags 0x' + (c[p2 + 1]).toString(16)); curTex = c[p2 + 1]; p2 += 4; continue; }
            if (t < 0x40) { if (t >= 0x10 && t < 0x18) { const q = p2 + 4, k = []; if (t & 1) k.push('dif ' + c.readUInt32LE(q).toString(16)); if (t & 2) k.push('amb ' + c.readUInt32LE(q + ((t & 1) ? 4 : 0)).toString(16)); if (t & 4) k.push('spec ' + c.readUInt32LE(q + 4 * ((t & 1) + ((t >> 1) & 1))).toString(16)); auditNote('chunk material 0x' + t.toString(16), k.join(' ')); }
              else auditNote('chunk 0x' + t.toString(16), 'other'); p2 += 4 + c.readUInt16LE(p2 + 2) * 2; continue; }
            { const fl = c[p2 + 1]; if (fl) auditNote('chunk strip flags', ['ignoreLight', 'ignoreSpec', 'ignoreAmb', 'useAlpha', 'doubleSide', 'flat', 'ENV'].filter((_, b) => fl >> b & 1).join('+'));
              if (t === 0x41 || t === 0x42) { const hdr = c.readUInt16LE(p2 + 4), uo = hdr >> 14, uvs = t === 0x42 ? 1024 : 256; let q = p2 + 6, lo = 9, hi = -9;
                for (let st = 0; st < (hdr & 0x3FFF); st++) { const n = Math.abs(c.readInt16LE(q)); q += 2; for (let i = 0; i < n; i++) { const u = c.readInt16LE(q + 2) / uvs, v = c.readInt16LE(q + 4) / uvs; lo = Math.min(lo, u, v); hi = Math.max(hi, u, v); q += 6; if (i >= 2) q += uo * 2; } }
                if (lo < -0.01 || hi > 1.01) auditNote('chunk uv outside 0..1', 'tex flags 0x' + curTex.toString(16) + (curTex & 0xC0 ? ' FLIP' : '') + (curTex & 0x30 ? ' clamp' : '')); } }
            auditNote('chunk strip 0x' + t.toString(16), [0x40, 0x41, 0x42, 0x43, 0x44, 0x45].includes(t) ? 'no colour' : 'HAS COLOUR/other'); p2 += 4 + c.readUInt16LE(p2 + 2) * 2; } } }
      const ch = c.readUInt32LE(p + 0x2C), sb = c.readUInt32LE(p + 0x30); if (seen.has(p)) return; seen.add(p);
      if (ch && !(f & 0x10)) walk(ch); p = sb || null; } };
  try { walk(0); } catch (e) { auditNote('chunk scan error', e.message); }
}
if (AUDIT) { const orig = R.buildTriangles; R.buildTriangles = function (c, ...a) { chunkAudit(c); return orig.call(this, c, ...a); };
  process.on('exit', () => { console.log('\n==== SPRITE AUDIT ===='); for (const [k, e] of [...AUDIT].sort()) console.log(k.padEnd(60), e.n, [...e.d].slice(0, 6).map(([d, n]) => d + ' x' + n).join(' ; ')); }); }
const want = n => !ONLY || ONLY.split(',').some(k => n.startsWith(k));

function trianglesOf(c) { return R.buildTriangles(c, 0); }

// player motions: PlyMotionData.rlc = "RelChunkVer0.20" (big-endian count at 0x10, table of
// big-endian offset/size pairs at 0x20); each entry is a PRC (u32 size, u32 V2 cipher seed, PRS)
// holding a little REL: key arrays, joint table, NJS_MOTION header near the end (pointers are
// offsets into the entry). All player skeletons share the same 64-joint layout.
const rlcCache = {};
function plyMotion(i) {
  if (rlcCache[i]) return rlcCache[i];
  const b = fs.readFileSync(path.join(DVD, 'PlyMotionData.rlc'));
  const o = b.readUInt32BE(0x20 + i * 8), s = b.readUInt32BE(0x24 + i * 8);
  const d = L.pr2Decode(b.subarray(o, o + s)).data;
  let h = -1;
  for (let q = d.length - 0x30; q >= 0; q -= 4) {
    const md = d.readUInt32LE(q), f = d.readUInt32LE(q + 4), t = d.readUInt16LE(q + 8), ip = d.readUInt16LE(q + 10);
    if (t >= 1 && t <= 7 && ip >= 1 && ip <= 3 && f > 0 && f < 2000 && md > 0 && md < q && (q - md) % (ip * 8) === 0) { h = q; break; }
  }
  if (h < 0) throw new Error('no motion header in PlyMotionData entry ' + i);
  const mot = motionAt(d, h);
  return (rlcCache[i] = mot);
}
// motion 6 = standing idle, motion 0 = unarmed run (found with PLY_SCAN)
const PLY_IDLE = +(process.env.PLY_IDLE ?? -1), PLY_RUN = +(process.env.PLY_RUN ?? -1), PLY_FRAMES = +(process.env.PLY_FRAMES || 8);

// weapons: ItemModel.afs / ItemTexture.afs entry = the PMT "skin" (weapon group - 1 for the basic
// weapons: 0 Saber, 1 Sword, 2 Dagger, 3 Partisan, 4 Slicer, 5 Handgun, 6 Rifle, 7 Mechgun, 8 Shot,
// 9 Cane, 10 Rod, 11 Wand). Both archives hold PRS-compressed entries.
function afsEntry(file, i) {
  const a = fs.readFileSync(path.join(DVD, file)), o = a.readUInt32LE(8 + i * 8), s = a.readUInt32LE(12 + i * 8);
  return L.prsDecompress(a.subarray(o, o + s));
}
// XJ meshes (Xbox Ninja; item models use them although their chunk tag says NJCM): mesh = flags,
// vertex info ptr/count, opaque strip list ptr/count, translucent strip list ptr/count, centre, radius.
// Vertex info: type, buffer ptr, stride, count (position at +0, uv in the last 8 bytes when stride >= 0x20).
// Strip: materials ptr/count, u16 index ptr/count; materials (type, 3 values) carry over between
// strips, type 6 = texture id. base = matrix the whole model hangs on (e.g. the player's hand joint).
// opts.env: meshes with no texture coordinates but an environment map (material type 7, e.g. Tellusis's shimmer shell
// round its gold body) get coordinates from their normals (sphere map) and come out as env: true (MAGs draw them as light)
// a texture box-filtered down to ENV_BLUR texels across (cached on the texture): the sphere-mapped env parts of held weapons
// (Excalibur's gold) sample it, so they read as smooth shaded metal instead of speckles (user 2026-12-12)
const ENV_BLUR = +(process.env.ENV_BLUR || 8), ENV_GAIN = +(process.env.ENV_GAIN || 1.6), ENV_ZB = +(process.env.ENV_ZB ?? 2);
function envBlur(tx) {
  if (tx.envBlur) return tx.envBlur;
  const n = Math.max(1, Math.min(tx.w, ENV_BLUR)), m = Math.max(1, Math.round(n * tx.h / tx.w)), px = new Uint8Array(n * m * 4);
  for (let y = 0; y < m; y++) for (let x = 0; x < n; x++) { const s = [0, 0, 0, 0]; let k = 0;
    for (let yy = Math.floor(y * tx.h / m); yy < Math.floor((y + 1) * tx.h / m); yy++) for (let xx = Math.floor(x * tx.w / n); xx < Math.floor((x + 1) * tx.w / n); xx++) { const q = (yy * tx.w + xx) * 4; for (let c = 0; c < 4; c++) s[c] += tx.px[q + c]; k++; }
    for (let c = 0; c < 4; c++) px[(y * n + x) * 4 + c] = s[c] / k; }
  return (tx.envBlur = { w: n, h: m, px });
}
function xjTris(c, base, opts = {}) {
  const out = [], mats = []; let node = -1;
  const walk = (p, par) => {
    while (p !== null) {
      const f = c.readUInt32LE(p), B = 2 * Math.PI / 65536; let m = par; node++;   // pre-order node number (PSO mag color nodes)
      if (!(f & 1)) m = R.mul(m, T(c.readFloatLE(p + 8), c.readFloatLE(p + 12), c.readFloatLE(p + 16)));
      if (!(f & 2)) { const ax = c.readInt32LE(p + 20) * B, ay = c.readInt32LE(p + 24) * B, az = c.readInt32LE(p + 28) * B;
        m = (f & 0x20) ? R.mul(R.mul(R.mul(m, R.Ry(ay)), Rx(ax)), Rz(az)) : R.mul(R.mul(R.mul(m, Rz(az)), R.Ry(ay)), Rx(ax)); }
      // opts.fullScale: nodes drawn at scale 1 (the Dubswitch's 6 photon bars are stored at scale 0,1,0: PSO grows them in at run time)
      if (!(f & 4) && !(opts.fullScale && opts.fullScale.includes(node))) m = R.mul(m, S(c.readFloatLE(p + 32), c.readFloatLE(p + 36), c.readFloatLE(p + 40)));
      const mesh = c.readUInt32LE(p + 4);
      if (mesh && !(f & 8)) mats.push([mesh, m, node, mats.length]);
      const ch = c.readUInt32LE(p + 0x2C), sb = c.readUInt32LE(p + 0x30);
      if (ch && !(f & 0x10)) walk(ch, m); p = sb || null;
    }
  };
  walk(0, base || R.I());
  for (const [mesh, m, node, dnode] of mats) {
    const vi = c.readUInt32LE(mesh + 4); if (!vi) continue;
    const buf = c.readUInt32LE(vi + 4), st = c.readUInt32LE(vi + 8), cnt = c.readUInt32LE(vi + 12);
    const P = i => { const v = [0, 4, 8].map(o => c.readFloatLE(buf + i * st + o)); return [m[0] * v[0] + m[1] * v[1] + m[2] * v[2] + m[3], m[4] * v[0] + m[5] * v[1] + m[6] * v[2] + m[7], m[8] * v[0] + m[9] * v[1] + m[10] * v[2] + m[11]]; };
    const UV = i => st >= 0x20 ? [c.readFloatLE(buf + i * st + st - 8), c.readFloatLE(buf + i * st + st - 4)] : null;
    // opts.vcol: the vertex colour (ARGB at +24 when the stride is 36) multiplies the texture, as in PSO (Devil's Wing's
    // grey texture is purple only through it); null when white
    const VC = i => { if (!(opts.vcol ?? XJ_VCOL) || st !== 36) return null; const v = c.readUInt32LE(buf + i * st + 24); return v === 0xFFFFFFFF ? null : [(v >>> 16) & 255, (v >>> 8) & 255, v & 255]; };
    // sphere map from the vertex normal (position, then normal at +12 when the stride has room), turned like the mesh
    const ENV = i => { if (st < 24) return [0.5, 0.5]; const n = [12, 16, 20].map(o => c.readFloatLE(buf + i * st + o)), w = [m[0] * n[0] + m[1] * n[1] + m[2] * n[2], m[4] * n[0] + m[5] * n[1] + m[6] * n[2]], l = Math.hypot(...n) || 1; return [w[0] / l * 0.5 + 0.5, -w[1] / l * 0.5 + 0.5]; };
    let tex = -1, dst = 5, env = 0, mir = 0;
    if (AUDIT) { const vt = c.readUInt32LE(vi); if (vt & 2) { const off = 12 + (vt & 1 ? 12 : 0); let nw = 0; const cols = new Set(); for (let i = 0; i < cnt; i++) { const v = c.readUInt32LE(buf + i * st + off); if (v !== 0xFFFFFFFF) { nw++; cols.add(v.toString(16)); } } auditNote('xj vertex colour (vtype ' + vt + ' stride ' + st + ')', nw ? 'NON-WHITE ' + [...cols].slice(0, 4).join(',') : 'all white'); } else auditNote('xj vertex format', 'vtype ' + vt + ' stride ' + st); }
    for (const [po, pc, alpha] of [[0x0C, 0x10, false], [0x14, 0x18, true]]) {
      const lp = c.readUInt32LE(mesh + po), ln = c.readUInt32LE(mesh + pc);
      for (let k = 0; k < ln; k++) {
        const e = lp + k * 0x14, mp = c.readUInt32LE(e), mn = c.readUInt32LE(e + 4);
        for (let j = 0; j < mn; j++) {
          const ty = c.readUInt32LE(mp + j * 16);
          if (ty === +(process.env.XJ_TEXMAT || 3)) tex = c.readUInt32LE(mp + j * 16 + 4);   // material type 3 = texture id
          // type 4 = texture addressing (u, v): 1 = mirror (the Forest crate's corner-quarter textures build a whole face)
          if (ty === 4) { mir = (c.readUInt32LE(mp + j * 16 + 4) === 1 ? 1 : 0) | (c.readUInt32LE(mp + j * 16 + 8) === 1 ? 2 : 0); if (process.env.MIRLOG && mir) console.log('  mirror-addressed strip', mir); }
          if (ty === 7) env = c.readUInt32LE(mp + j * 16 + 4);   // type 7 = environment map on
          if (AUDIT) auditNote('xj material type ' + ty, [4, 8, 12].map(o => c.readUInt32LE(mp + j * 16 + o).toString(16)).join('/'));
          if (ty === 2) dst = c.readUInt32LE(mp + j * 16 + 8);   // type 2 = blend (src, dst): 4/5 = alpha blend, 4/1 = additive (photon light)
        }
        const ip = c.readUInt32LE(e + 8), n = c.readUInt32LE(e + 12), I = q => c.readUInt16LE(ip + q * 2);
        for (let q = 0; q + 2 < n; q++) {
          let a = q, b = q + 1, d = q + 2; if (q & 1) [b, d] = [d, b];
          if (I(a) === I(b) || I(b) === I(d) || I(a) === I(d) || I(a) >= cnt || I(b) >= cnt || I(d) >= cnt) continue;
          const envMap = opts.env && env && st < 0x20;
          // env shells carry a vertex alpha (Excalibur's 0xA5 = a 65% see-through gold shine over the detailed blade, user
          // 2026-12-12): drawn see-through at that alpha instead of solid (which hid the blade)
          const eA = envMap && st >= 28 ? Math.min(...[I(a), I(b), I(d)].map(i => c.readUInt8(buf + i * st + 27))) : 255;
          const vc = [VC(I(a)), VC(I(b)), VC(I(d))];
          out.push({ ...(vc.some(x => x) ? { vc: vc.map(x => x || [255, 255, 255]) } : {}), p: [P(I(a)), P(I(b)), P(I(d))], uv: envMap ? [ENV(I(a)), ENV(I(b)), ENV(I(d))] : [UV(I(a)), UV(I(b)), UV(I(d))], tex, alpha, add: alpha && dst === 1, dif: null, node, dnode, ...(envMap ? { env: true } : {}), ...(eA < 255 ? { alpha: true, opac: eA / 255 } : {}), ...(envMap && opts.envUnlit ? { unlit: 1 } : {}), ...(mir ? { mir } : {}) });
        }
      }
    }
  }
  return out;
}
// model = ItemModel[PMT type], texture = ItemTexture[PMT skin] (_modtools/assets.js; equal for the basic weapons, not for
// e.g. Agito = Katana model 15 + texture 199)
function weaponModel(skin, model = skin) {
  return { c: chunk(afsEntry('ItemModel.afs', model), 'NJCM'), tex: R.decodeXVM(afsEntry('ItemTexture.afs', skin)) };
}
// barriers (shields): ItemModel.afs entry = PMT model + 266, ItemTexture.afs = PMT texture + 287 (Xbox category
// bases, see _modtools/assets.js). SHIELD_SCAN=a-b renders shield types a..b standalone as sscan_<type>.
const SHIELD_MODEL_BASE = 266, SHIELD_TEX_BASE = 287;
function shieldModel(type) {
  return { c: chunk(afsEntry('ItemModel.afs', SHIELD_MODEL_BASE + type), 'NJCM'), tex: R.decodeXVM(afsEntry('ItemTexture.afs', SHIELD_TEX_BASE + type)) };
}
// equipped barriers drawn on the player like PSO (TItemProShield::render_equipped: the model hangs on the
// owner's joint 0x24, the left forearm; Red Ring and the rings on 0x22). PSO only has models for rare
// shields (the PMT model of Barrier / Freeze Barrier / Regene Gears / Invisible Guard is -1, they are
// never drawn), so the commons borrow a fitting rare's look. [key, PMT shield type, joint, scale, glow color?]
// key = the game's barrier id (game.c s_barrier_key); sprites br_<key>_<class>_<dir>[_<frame>].
const BARRIER_LOOKS = [
  ['bar', 1, 0x24, 1.5],    // Barrier -> Tripolic Shield
  ['ig', 4, 0x24, 1.4],     // Kasami Bracer (was Invisible Guard -> Custom Barrier ver.OO; user 2026-12-11)
  ['flm', 5, 0x24, 1.5],    // Flame Barrier -> God's Shield Suzaku (the fire bird)
  ['rr', 0, 0x22, 3.0, [150, 40, 30]],   // Red Ring (its own model, drawn as red light like PSO's effect pass; dimmed from 255,70,50, user 2026-12-05: glow too intense)
  ['frz', 8, 0x24, 1.5],    // Freeze Barrier -> God's Shield Seiryu (blue)
  ['ss', 2, 0x24, 1.3],     // Standstill Shield (its own model)
  ['prg', 20, 0x24, 1.5],   // Regenerate Gear (was Proto Regene Gear) -> Black Gear
  ['rg', 3, 0x24, 1.5],     // Safety Heart (renamed from Regenerate Gear, 2026-12-11)
  ['rw', 25, 0x24, 1.5],    // Shield of Delsaber (renamed from Ranger Wall, 2026-12-11)
  ['ym', 40, 0x24, 1.5],    // Yata Mirror (PSSP's own BB model, shield type 40)
];
if (process.env.SHIELD_SCAN) {
  const [a, b] = process.env.SHIELD_SCAN.split('-').map(Number);
  for (let i = a; i <= b; i++) { try { const w = shieldModel(i); const t = xjTris(w.c).map(q => ({ ...q, tex: Math.min(q.tex, w.tex.length - 1) })); add('sscan_' + String(i).padStart(2, '0'), raster(t, w.tex, Math.PI / 4, +(process.env.WSCALE || 3))); } catch (e) { console.log('shield', i, e.message); } }
}
// mags: ItemModel.afs entry = 199 + mag type, ItemTexture.afs = 220 + skin (_modtools/assets.js). MAG_SCAN=a-b
const MAG_MODEL_BASE = 199, MAG_TEX_BASE = 220;
// the n-th chunk with this tag (a few mag entries hold two models: Angel's / Devil's Wing, Tellusis = left + right)
function chunkN(buf, tag, n) {
  let o = 0, k = 0;
  while (o + 8 <= buf.length) { const t = buf.toString('latin1', o, o + 4), s = buf.readUInt32LE(o + 4); if (t === tag && k++ === n) return buf.subarray(o + 8, o + 8 + s); o += 8 + s; }
  return null;
}
// Most mag models are XJ meshes; a few (Naga, Panzer's/Devil's Tail, Sato) are plain Ninja chunk models.
// The PMT type of the rare mags past Dreamcast is the mag id + 1 (Deva 0x39 = type 58 ... Sato 0x3F = 64).
// n = which model of the entry, base = matrix the model hangs on.
function magModel(type, skin = type, n = 0, base = null) {
  const e = afsEntry('ItemModel.afs', MAG_MODEL_BASE + type), c = chunkN(e, 'NJCM', n), tex = R.decodeXVM(afsEntry('ItemTexture.afs', MAG_TEX_BASE + skin));
  if (!c) throw new Error('no model ' + n);
  let tris; try { tris = xjTris(c, base, { env: true, envUnlit: process.env.ENV_LIT !== '1', vcol: process.env.MAG_VCOL !== '0' }); } catch (err) { if (process.env.MAG_XJERR) console.log("  xj fallback", type, n, err.message); tris = R.buildTriangles(c, 0, base ? { base } : undefined); }
  // additive strips (blend dst 1: Rati's wing tips, Elenor's ...) are light in PSO: drawn as glow in their own texture color
  // environment-mapped shells: light, unless they carry a vertex alpha (Tellusis 0xA5, user 2026-12-12: the additive shell
  // might wash its gold body out): MAG_ENV_FILM=1 = a see-through unlit film at that alpha like Excalibur's. Previewed 2026-12-12:
  // the film came out greyer (silver body under it), so the light stays the default
  return { tris: tris.map(q => ({ ...q, tex: Math.min(q.tex, tex.length - 1), ...(q.add || (q.env && (q.opac == null || process.env.MAG_ENV_FILM !== '1')) ? { glow: true } : {}) })), tex, models: [0, 1, 2, 3].filter(k => chunkN(e, 'NJCM', k)).length };
}
if (process.env.MAG_SCAN) {
  const [a, b] = process.env.MAG_SCAN.split('-').map(Number);
  for (let i = a; i <= b; i++) { try { const w = magModel(i); add('mscan_' + String(i).padStart(2, '0'), raster(w.tris, w.tex, +(process.env.MYAW || 0), +(process.env.WSCALE || 3))); } catch (e) { console.log('mag', i, e.message); } }
}
// the game's MAGs (data.c g_mag_forms / g_mag_looks). [key, PSO mag type (PMT; rare mags past Dreamcast = id + 1,
// the mod's BB mags = ItemModel slots 316-318 = types 117-119), evolution stage (sets the size)]. The plain Mag is "base".
// Sprites: mag_<key>_<dir> = the MAG in a run (its first piece), mag2_<key>_<dir> = the second piece of a pair,
// magbig_<key>_<dir> = both pieces together on the MAG screens, magc_<key>_0 = both together at run size (icons).
const MAG_FORMS = [
  ['base', 0, 0],
  ['varuna', 1, 1], ['kalki', 13, 1], ['vritra', 25, 1],
  ['ila', 23, 2], ['yaksa', 16, 2], ['rudra', 14, 2], ['marutah', 15, 2], ['apsaras', 8, 2], ['kama', 6, 2],
  ['sato', 64, 3], ['soniti', 33, 3], ['bhirava', 12, 3], ['pitri', 29, 3], ['savitri', 60, 3], ['rati', 59, 3],
  // cosmetic looks (data.c g_mag_looks), unlocked by MAG cells from grey crates: the retail cells + the PSSP mod's cells
  ['preta', 34, 3], ['churel', 39, 3], ['robochao', 40, 3], ['opaopa', 41, 3], ['pian', 42, 3], ['chao', 43, 3],
  ['chuchu', 44, 3], ['kapukapu', 45, 3], ['angel', 46, 3], ['devil', 47, 3], ['elenor', 48, 3], ['mark3', 49, 3],
  ['mastersys', 50, 3], ['genesis', 51, 3], ['saturn', 52, 3], ['dreamcast', 53, 3], ['hamburger', 54, 3],
  ['deva', 58, 3], ['rukmin', 61, 3], ['pushan', 62, 3], ['diwari', 63, 3], ['bhima', 65, 3], ['nidra', 66, 3],
  ['rappy', 117, 3], ['gaelgiel', 118, 3], ['tellusis', 119, 3],
  ['panzer', 55, 3], ['devtail', 56, 3],
];
const magId = type => type >= 117 ? 0x43 + type - 117 : type >= 58 ? type - 1 : type;
// PSO's mag colors: ItemMagEdit holds 18 NJS_ARGB colors and, per mag id, the node that takes the color
// (TItemMag::on_model_loaded -> set_constant_material on that node; 0xFF = the mag never changes color).
// A few mags color 2-3 nodes (set_node_id). Each color is a palette variant: mag_<key> variant c = PSO color c.
// motion(id, i) = the ItemMagMotion.dat entry child i (0 / 1) of mag id follows (-1 = no such child): the
// motion tables (MagEditData root[0], model variant 0, 12 per mag: 2 children x 6 states, state 0 = idle).
const MAGEDIT = (() => {
  const d = L.prsDecompress(fs.readFileSync(path.join(DVD, 'ItemMagEdit.prs')));
  const root = d.readUInt32LE(d.length - 0x10), Rr = i => d.readUInt32LE(root + i * 4);
  const rf = Rr(3), col = Rr(4), colors = [], mt = d.readUInt32LE(Rr(0));
  for (let i = 0; i < 18; i++) colors.push([1, 2, 3].map(k => d.readFloatLE(col + i * 16 + k * 4)));
  return { node: id => d[rf + id], colors, motion: (id, i) => d.readInt8(mt + id * 12 + i * 6) };
})();
const MAG_COLOR_NAMES = ['Red', 'Blue', 'Yellow', 'Green', 'Purple', 'Black', 'White', 'Cyan', 'Brown', 'Orange',
  'Slate blue', 'Olive', 'Turquoise', 'Fuchsia', 'Grey', 'Cream', 'Pink', 'Dark green'];
const MAG_EXTRA_NODES = { 0x0E: [2, 4], 0x13: [3], 0x15: [3], 0x1E: [3, 5], 0x25: [3], 0x40: [2, 5], 0x41: [3] };   // TItemMag set_node_id (Bhima, Nidra were missing)
const MAG_SIZE = [15, 18, 21, 26];          // longest side in px per stage (the player is 54 px tall)
const MAG_BIG = 3.4, MAG_FRONT = +(process.env.MAG_FRONT || 0);
// WHERE a MAG floats, from PSO itself (TItemMagSub::update_follow / apply_placement_matrix): each mag has one or
// two pieces (children); a piece follows a player joint - 61 = centre of the back, 62 = left shoulder (+x, the
// shield arm), 63 = right shoulder, 22 = the hips (the tails), -1 = body centre - offset by
// amplitude x sin(phase) per axis (ItemMagMotion.dat translation, phase speed 0 = a fixed offset) in the player's
// frame, then turned by the piece's base rotation. Pairs (Kalki, Rati, ...) put the same model over both
// shoulders, Angel's / Devil's Wing and Tellusis use the entry's second model for the second piece.
// Joint positions: HUmar's standing pose. The 2D MAGs are drawn bigger than PSO's (MAG_SIZE), so the pieces of a
// pair are pushed apart by part of that enlargement (MAG_SPREAD 0 = PSO spacing, 1 = spacing x enlargement).
const MAG_SPREAD = +(process.env.MAG_SPREAD || 0.5);
// MAG_PSO=1 (user 2026-12-10 preview): in-run MAGs at PSO's own size next to the player (MAG_BODY.px per model unit, PSO
// spacing, every stage the same size); the tails keep their readable size, the MAG menus / icons keep the MAG_SIZE look
// user 2026-12-10: keep the MAG_SIZE look, but a MAG that PSO draws bigger gets PSO's size (Apsaras, Gael Giel, Bhima,
// Pushan), and MAG_PSO_SMALLER looks take PSO's smaller size (Yaksa). MAG_PSO=0 = the old sizes everywhere.
const MAG_PSO = process.env.MAG_PSO === '1' ? 'all' : process.env.MAG_PSO === '0' ? '' : 'max';
const MAG_PSO_SMALLER = (process.env.MAG_PSO_SMALLER ?? 'yaksa').split(',');
// 0.9.7 (user: the console MAGs looked too big on the character): boxy looks fill their MAG_SIZE box, so in a run they
// are drawn at this share of the size (placement unchanged; menus / icons keep their size). CONSOLE_K overrides.
const CONSOLE_K = +(process.env.CONSOLE_K || 0.7);
const MAG_RUN_K = { mark3: CONSOLE_K, mastersys: CONSOLE_K, genesis: CONSOLE_K, saturn: CONSOLE_K, dreamcast: CONSOLE_K };
// px behind you at most: the 3/4 camera shows depth as height, so MAGs further back (Rati, the consoles) floated off
const MAG_BACK_MAX = +(process.env.MAG_BACK_MAX || 15);
// The tails swing in PSO (their own motion); a still 2D tail hangs straight down and is a 1-px line, so they
// are posed swung out behind you (radians about the hip's x axis; the models hang down from their root) and drawn
// bigger and 2x thicker (a thin tail was a 2-px line, unreadable over the legs), anchored at the root on the hip
// joint: [tilt, size px]
// User 2026-12-06: tails sat too high and swung over the body. The model hangs straight down from its root; tilted
// 0.8 rad back it pointed UP on screen (the 40 degree camera shows 'behind' as 'higher'), past the head. 0.35 = a
// droop down and back; root 10 px lower = just above the seat (TAIL_DROP).
const TAIL_DROP = +(process.env.TAIL_DROP ?? 10);
const MAG_TAIL = { panzer: [+(process.env.TAIL_TILT ?? 0.35), +(process.env.TAIL_SIZE || 28)], devtail: [+(process.env.TAIL_TILT ?? 0.35), +(process.env.TAIL_SIZE || 28)] };
// px lower than PSO's spot: the wings are drawn ~2.5x PSO's size around their middle, so they rose over the
// head (they should start between the shoulder blades)
// User 2026-12-06: the plain Mag sits behind the RIGHT shoulder and lower than PSO's data put it (it was too high and
// on the left). MAG_MIRROR 1 mirrors every look left <-> right (position and model, so pairs just swap pieces);
// MAG_DROP = px lower for the shoulder / back pieces (not the tails, not the wings: MAG_LOWER).
const MAG_MIRROR = +(process.env.MAG_MIRROR ?? 1), MAG_DROP = +(process.env.MAG_DROP ?? 10);
const MAG_LOWER = { angel: +(process.env.WING_LOWER || 12), devil: +(process.env.WING_LOWER || 12) };
const MAG_BODY = (() => {
  const body = chunk(fs.readFileSync(path.join(DVD, 'plAbdy00.nj')), 'NJCM');
  const m = nodeMatrices(posed(body, plyMotion(159), 0));   // 159 = HUmar's saber stand motion (STAND_MOTION[0][1])
  let lo = 1e9, hi = -1e9; for (const t of R.buildTriangles(body, 0)) for (const v of t.p) { lo = Math.min(lo, v[1]); hi = Math.max(hi, v[1]); }
  if (process.env.JOINT_DUMP) for (const j of [0x23, 0x24, 0x30, 22, 61, 62, 63]) console.log("joint", j, [3, 7, 11].map(k => m[j][k].toFixed(2)).join(" "));
  return { joint: j => { const q = m[j < 0 ? 1 : j]; return [q[3], q[7], q[11]]; }, px: 54 / (hi - lo) };   // px per unit (player 54 px tall)
})();
const MAG_MOT = fs.readFileSync(path.join(DVD, 'ItemMagMotion.dat'));
function magPieces(id, models) {
  const B = 2 * Math.PI / 65536, out = [];
  for (let i = 0; i < 2; i++) {
    const t = MAGEDIT.motion(id, i); if (t < 0) continue;
    const o = t * 0x64, joint = MAG_MOT.readInt32LE(o), rot = [0, 1, 2].map(k => MAG_MOT.readInt32LE(o + 0x1C + k * 4) * B);
    const tr = [0, 1, 2].map(k => MAG_MOT.readFloatLE(o + 0x34 + k * 16) * Math.sin(MAG_MOT.readInt32LE(o + 0x34 + k * 16 + 8) * B));
    const pos = MAG_BODY.joint(joint).map((v, k) => v + tr[k]);
    if (MAG_MIRROR) pos[0] = -pos[0];
    out.push({ joint, pos, base: R.mul(R.mul(Rz(rot[2]), R.Ry(rot[1])), Rx(rot[0])), model: i === 1 && models > 1 ? 1 : 0 });
  }
  return out;
}
const magPlace = [];   // -> src/mag_place.h
if (process.env.MAG_TEXDUMP) for (const [key, type] of MAG_FORMS.filter(f => process.env.MAG_TEXDUMP.split(',').includes(f[0]))) {   // research: the color node's texels
  const m = magModel(type), nd = MAGEDIT.node(magId(type));
  for (const t of m.tris.filter(t => t.node === nd)) { const tx = m.tex[t.tex]; let al = [], lum = []; if (tx && t.uv[0]) for (const uv of t.uv) { const k = ((Math.floor((((uv[1] % 1) + 1) % 1) * tx.h)) * tx.w + Math.floor((((uv[0] % 1) + 1) % 1) * tx.w)) * 4; al.push(tx.px[k + 3]); lum.push(tx.px[k] + tx.px[k + 1] + tx.px[k + 2]); } console.log(key, 'node', nd, 'tex', t.tex, t.alpha ? 'alpha' : '', t.add ? 'add' : '', 'alpha', al.join('/'), 'rgbsum', lum.join('/')); }
}
if (want('mag')) {
  const emit = (key, type, stage, id) => {
    const plain = magModel(type), tex = plain.tex;
    const mirror = tris => MAG_MIRROR ? tris.map(t => ({ ...t, p: t.p.map(([x, y, z]) => [-x, y, z]) })) : tris;
    const pieces = magPieces(id, plain.models).map(p => ({ ...p, tris: mirror(magModel(type, type, p.model, p.base).tris) }));
    if (!pieces.length) pieces.push({ joint: 63, pos: MAG_BODY.joint(63), tris: plain.tris, model: 0 });
    // Each piece is drawn ~2.5x PSO's size, so it is anchored at its own middle (put where PSO has that middle):
    // anchored at the model origin, models that start at one end (wings, tails) were pushed far off the body.
    const tail = MAG_TAIL[key];
    if (tail && process.env.TAIL_DUMP) for (const p of pieces) { const lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9], far = [0, 0, 0]; let fd = 0; for (const t of p.tris) for (const v of t.p) { for (let k = 0; k < 3; k++) { lo[k] = Math.min(lo[k], v[k]); hi[k] = Math.max(hi[k], v[k]); } const dd = Math.hypot(...v); if (dd > fd) { fd = dd; far.splice(0, 3, ...v); } } console.log("tail", key, "lo", lo.map(x => x.toFixed(2)).join(","), "hi", hi.map(x => x.toFixed(2)).join(","), "farthest", far.map(x => x.toFixed(2)).join(",")); }
    if (tail) { const c = Math.cos(tail[0]), sn = Math.sin(tail[0]);
      for (const p of pieces) p.tris = p.tris.map(t => ({ ...t, p: t.p.map(([x, y, z]) => [x * 2, y * c - z * 2 * sn, y * sn + z * 2 * c]) })); }
    for (const p of pieces) {
      if (tail) break;   // tails keep their root (the model origin) on the hips
      const lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
      for (const t of p.tris) for (const v of t.p) for (let k = 0; k < 3; k++) { lo[k] = Math.min(lo[k], v[k]); hi[k] = Math.max(hi[k], v[k]); }
      const mid = lo.map((v, k) => (v + hi[k]) / 2);
      p.tris = p.tris.map(t => ({ ...t, p: t.p.map(v => v.map((x, k) => x - mid[k])) }));
      p.pos = p.pos.map((v, k) => v + mid[k]);
    }
    const nd = MAGEDIT.node(id), nodes = nd === 0xFF ? null : new Set([nd, ...(MAG_EXTRA_NODES[id] || [])]);
    if (process.env.MAG_ENVLOG && plain.tris.some(t => t.env)) console.log("  env-mapped shell", key, plain.tris.filter(t => t.env).length, "of", plain.tris.length, "tris");
    if (process.env.MAG_NODES) { const c = {}; for (const t of plain.tris) { const k = t.node + (t.add ? "+" : t.alpha ? "~" : ""); c[k] = (c[k] || 0) + 1; } console.log("  nodes", key, "id 0x" + id.toString(16), "color node", nd, JSON.stringify(c)); }
    const tint = (tris, c) => tris.map(t => nodes.has(t.node) ? { ...t, dif: c.map(v => 255 * v) } : t);
    let colors = !!nodes;
    if (colors) {   // color node hidden or tiny (Deva, Rudra): treat as a mag that never changes color
      // every facing (Varuna's / Soniti's color parts are hidden from the front); scale 8 so small light parts (Rati's wing tips) count
      const CS = 8; let op = 0, df = 0;
      for (let d = 0; d < 8; d++) {
        const a = raster(tint(plain.tris, MAGEDIT.colors[0]), tex, yawFor(d, MAG_FRONT), CS, false, { trans: true }).px, b = raster(tint(plain.tris, MAGEDIT.colors[6]), tex, yawFor(d, MAG_FRONT), CS, false, { trans: true }).px;
        for (let i = 0; i < a.length; i += 4) if (a[i + 3]) { op++; if (Math.abs(a[i] - b[i]) + Math.abs(a[i + 1] - b[i + 1]) + Math.abs(a[i + 2] - b[i + 2]) > 60) df++; }
      }
      if (process.env.MAG_NODES) console.log('  mag', key, 'color node covers', df, 'of', op, 'px');
      if (df < op * 0.025) { console.log('  mag', key, 'color node covers', df, 'of', op, 'px: no color variants'); colors = false; }
    }
    const variants = tris => colors ? MAGEDIT.colors.map(c => tint(tris, c)) : [tris];
    // size: the first model as PSO shapes it, unturned (as before the placement data)
    const s = 4 * (tail ? tail[1] : MAG_SIZE[stage]) / (Math.max(...['w', 'h'].map(k => raster(plain.tris, tex, MAG_FRONT, 4)[k])) - 4);
    if (process.env.MAG_PSOLOG) console.log('  magsize', key, 'stage', stage, 'now', tail ? tail[1] : MAG_SIZE[stage], 'pso', ((Math.max(...['w', 'h'].map(k => raster(plain.tris, tex, MAG_FRONT, 4)[k])) - 4) / 4 * 3.05).toFixed(1));
    const TR = { trans: true };   // MAGs keep their see-through parts
    const one = (name, tris, yaw, sc) => {
      const v = variants(tris), r = raster(v[0], tex, yaw, sc, false, TR);
      if (v.length > 1) { r.vpx = v.slice(1).map(q => raster(q, tex, yaw, sc, false, TR).px); r.vlabels = MAG_COLOR_NAMES; }
      add(name, r);
      return r;
    };
    // facings 0-4, plus 5-7 when the look is asymmetric (own): the game flips 3/2/1 only for symmetric looks
    const dirs = (nameOf, tris, sc, own) => { for (let d = 0; d <= (own ? 7 : 4); d++) one(nameOf(d), tris, yawFor(d, MAG_FRONT), sc); };
    const rr = (tris, sc, d, o = {}) => raster(variants(tris)[0], tex, yawFor(d, MAG_FRONT), sc, false, { ...TR, ...o });
    // the largest box over all 8 facings at scale sc (menus turn the MAG all the way round)
    const maxBox = (tris, sc) => { let w = 0, h = 0; for (let d = 0; d < 8; d++) { const r = raster(tris, tex, yawFor(d, MAG_FRONT), sc); w = Math.max(w, r.w - 6); h = Math.max(h, r.h - 6); } return [w, h]; };
    // placement in sprite px: sideways / back (spread for pairs), height (PSO's)
    const P = MAG_BODY.px, sRun = !MAG_PSO || tail ? s : MAG_PSO === 'all' || MAG_PSO_SMALLER.includes(key) ? P : Math.max(s, P), spread = pieces.length > 1 ? 1 + (sRun / P - 1) * MAG_SPREAD : 1;   // singles: PSO spacing
    const place = pieces.map(p => ({ side: Math.round(-p.pos[0] * P * spread), back: Math.min(MAG_BACK_MAX, Math.round(-p.pos[2] * P)), height: Math.round(p.pos[1] * P) - (MAG_LOWER[key] ?? (tail ? TAIL_DROP : MAG_DROP)) }));
    magPlace.push({ key, pieces: place, joints: pieces.map(p => p.joint) });
    // both pieces in one model for the menus: each moved by its placement relative to the middle (in model units at scale s)
    const c = [0, 1, 2].map(k => pieces.reduce((a, p) => a + p.pos[k], 0) / pieces.length);
    const comp = [].concat(...pieces.map(p => {
      const off = [(p.pos[0] - c[0]) * P * (pieces.length > 1 ? 1 + (s / P - 1) * MAG_SPREAD : 1) / s, (p.pos[1] - c[1]) * P / s, (p.pos[2] - c[2]) * P / s];
      return p.tris.map(t => ({ ...t, p: t.p.map(v => v.map((x, k) => x + off[k])) }));
    }));
    { const lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
      for (const t of comp) for (const v of t.p) for (let k = 0; k < 3; k++) { lo[k] = Math.min(lo[k], v[k]); hi[k] = Math.max(hi[k], v[k]); }
      const mid = lo.map((v, k) => (v + hi[k]) / 2); for (const t of comp) t.p = t.p.map(v => v.map((x, k) => x - mid[k])); }
    // MENU SIZE (user 2026-12-09: pairs like Kalki were too big for the MAG windows): magbig fits MAGBIG_W x MAGBIG_H in
    // every facing (the MAG grid tile is 96 px wide, ~110 px between its level row and name block), magc fits the
    // results row (MAGC_W x MAGC_H). Most single MAGs keep their size; wide pairs shrink.
    const fit = (sc, W, H) => { const [w, h] = maxBox(comp, sc); return sc * Math.min(1, W / w, H / h); };
    const big = fit(s * MAG_BIG, +(process.env.MAGBIG_W || 86), +(process.env.MAGBIG_H || 96));
    // SYMMETRY: the worst facing 5-7 of each piece (vs the sprite the game would flip: a pair flips the other piece) and
    // of the menu composite decides for the whole look (it is one model; small run sprites hide what the big one shows)
    let worst = 0;
    pieces.forEach((p, i) => { for (let d = 5; d <= 7; d++) worst = Math.max(worst, mirrorDiff(rr(p.tris, s, d, { lightFlip: true }), rr(pieces[pieces.length === 2 ? 1 - i : i].tris, s, 8 - d))); });
    for (let d = 5; d <= 7; d++) worst = Math.max(worst, mirrorDiff(rr(comp, s * MAG_BIG, d, { lightFlip: true }), rr(comp, s * MAG_BIG, 8 - d)));
    const own = worst > SYM_MAX;
    symLog.push(`${key.padEnd(10)} ${(worst * 100).toFixed(1).padStart(5)}% of the mirrored sprite differs${own ? '  -> asymmetric: own sprites for facings 5-7' : ''}`);
    pieces.forEach((p, i) => dirs(d => `${i ? 'mag2' : 'mag'}_${key}_${d}`, p.tris, sRun * (MAG_RUN_K[key] || 1), own));
    dirs(d => `magbig_${key}_${d}`, comp, big, own);
    // the results-row icon is seen from facing 1 (3/4 view, like the MAG windows; user 2026-12-10), still named _0
    one(`magc_${key}_0`, comp, yawFor(1, MAG_FRONT), fit(s, +(process.env.MAGC_W || 40), +(process.env.MAGC_H || 28)));
  };
  for (const [key, type, stage] of MAG_FORMS) {
    if (process.env.MAG_ONLY && !process.env.MAG_ONLY.split(',').includes(key)) continue;
    try { emit(key, type, stage, magId(type)); } catch (e) { console.log('mag', key, e.message); }
  }
  for (const l of symLog) if (process.env.SYM_LOG || l.includes('->')) console.log('  symmetry', l);
  for (const m of magPlace) console.log('  place', m.key.padEnd(10), m.joints.join('/').padEnd(6), m.pieces.map(q => `side ${q.side} back ${q.back} h ${q.height}`).join(' | '));
  if (!process.env.MAG_ONLY) {
    const rows = magPlace.map(m => `    { "${m.key}", ${m.pieces.length}, { ${[0, 1].map(i => { const q = m.pieces[i] || { side: 0, back: 0, height: 0 }; return `{ ${q.side}, ${q.back}, ${q.height} }`; }).join(', ')} } },`);
    fs.writeFileSync(path.join(__dirname, '..', 'src', 'mag_place.h'),
      '// GENERATED by tools/sprites.js from PSO\'s ItemMagMotion.dat + ItemMagEdit (do not edit; rerun the tool).\n' +
      '// Per MAG look: pieces (1, or 2 for a pair), then per piece { px to the right, px behind, px above the ground }.\n' +
      'static const MagPlace g_mag_place[] = {\n' + rows.join('\n') + '\n};\n');
    console.log('wrote src/mag_place.h');
  }
}
// WEAPON_PICS="name=model:texture,..." [--out dir]: one weapon model (ItemModel / ItemTexture entries) as <name>.png and exit;
// tools/icons.js turns them into icons for items with no tekker picture (Orotiagito: PSO has none on the disc)
if (process.env.WEAPON_PICS) {
  for (const it of process.env.WEAPON_PICS.split(",")) {
    const [name, mt] = it.split("="), [m, t] = mt.split(":").map(Number);
    const w = { c: chunk(afsEntry("ItemModel.afs", m), "NJCM"), tex: R.decodeXVM(afsEntry("ItemTexture.afs", t)) };
    const r = raster(xjTris(w.c), w.tex, +(process.env.WYAW || Math.PI / 2), +(process.env.WSCALE || 6));
    const out = new Uint8Array(r.w * r.h * 4);
    for (let i = 0; i < r.w * r.h; i++) if (r.px[i * 4 + 3]) out.set([r.px[i * 4], r.px[i * 4 + 1], r.px[i * 4 + 2], 255], i * 4);
    fs.writeFileSync(path.join(OUT, name + ".png"), R.png(out, r.w, r.h));
    console.log(name, r.w, r.h);
  }
  process.exit(0);
}
if (process.env.WEAPON_SCAN) {
  const [a, b] = process.env.WEAPON_SCAN.split('-').map(Number);
  for (let i = a; i <= b; i++) { try { const w = weaponModel(i); const t = xjTris(w.c); add(`wscan_${String(i).padStart(3, '0')}`, raster(t, w.tex, Math.PI / 2, +(process.env.WSCALE || 3))); } catch (e) { console.log('weapon', i, e.message); } }
}

// color variants (cosmetics) --------------------------------------------
// A class's color options are extra palettes for the same sprites (the game swaps the palette; no extra
// pixels). Androids: PSO's 25 body colors a..y (pxt<L>?_01<v>_*). Humans / Newmans: PSO's costumes
// (pxt<L>b_NN* / pxt<L>t_NN*, NN = costume number, the skin letter kept). Hair (pxt<L>h_*) is not a
// variant: it goes to a 16-shade ramp the game tints with the chosen hair color.
// Returns { maps: [Map(default texture -> variant texture)], labels: [] }, entry 0 = PSO's default.
const VARIANT_MAX = +(process.env.VARIANT_MAX || 99);
// PSO's texture renaming (decomp CharacterTextureLoadSet::build_appearance_texture_names), name = pxt<L><k>_<NN><s>_...:
//  k b / t, NN != 00:          NN = the costume number (bodies, hands AND every hairstyle's hat: hats follow the outfit)
//  k b / f / t, letter s != z: s = the skin letter (humans: skin tone on face, ears, hands, bare skin; androids: body color,
//                              head textures included, whatever letter the list names)
//  k f, N[1] != 0:             N[1] = the face digit (the ears, 00, keep theirs)
function psoTexName(n, costume, skin, face) {
  if (!/^pxt[A-Z][a-z]_\d\d[a-z]_/.test(n)) return n;
  const c = n.split(''), k = c[4];
  if (costume && (k === 'b' || k === 't') && !(c[6] === '0' && c[7] === '0')) { c[6] = costume[0]; c[7] = costume[1]; }
  if (skin && c[8] !== 'z' && 'bft'.includes(k)) c[8] = skin;
  if (face && k === 'f' && c[7] !== '0') c[7] = face;
  return c.join('');
}
// Colour variants of a class, as texture swaps (archive texture -> archive texture):
//  maps[v]  over the body lists (body sprites): humans v = costume * 4 + skin (a-d), androids v = body color
//  full[v]  over every archive texture: humans by costume only (hair layers: hats), androids by body color (heads)
//  face(f, s) over every archive texture: face f (1-5) + skin letter s (face layer)
function classVariants(L1, archive) {
  const l = L1.toLowerCase(), names = decompList(`player_pl${l}_archive_texture_names`) || [];
  const idx = new Map(names.map((n, i) => [n, i]));
  const used = [];
  for (const part of ['body', 'head_00', 'hair_00']) for (const n of decompList(`player_pl${l}_${part}_textures_names`) || []) if (idx.has(n)) used.push(n);
  const over = (list, ren) => { const m = new Map(); for (const n of list) { const a = ren(n); if (a !== n && idx.has(a)) m.set(archive[idx.get(n)], archive[idx.get(a)]); } return m; };
  const out = { maps: [], labels: [], full: [], tones: 1 };
  out.face = (f, sk) => over(names, n => psoTexName(n, null, sk, String(f)));
  const andro = new RegExp(`^pxt${L1}[a-z]_01([a-z])_`);
  const letters = [...new Set(names.map(n => (n.match(andro) || [])[1]).filter(Boolean))].filter(v => v !== 'z').sort();
  if (letters.length > 4) {   // android body colors: the class's own first, the unlocks follow alphabetically
    const def = ((used.map(n => n.match(andro)).find(Boolean)) || [0, 'a'])[1];   // the list's own color first (HUcaseal: e)
    for (const v of [def, ...letters.filter(x => x !== def)]) { out.maps.push(over(used, n => psoTexName(n, null, v))); out.full.push(over(names, n => psoTexName(n, null, v))); out.labels.push('Body color ' + v.toUpperCase()); }
  } else {                    // costumes (the numbers whose main body texture exists; the list's own first) x 4 skin tones
    const body = used.find(n => new RegExp(`^pxt${L1}b_\\d\\d[a-z]_`).test(n) && !/cap/.test(n));
    const mm = body && body.match(new RegExp(`^pxt${L1}b_(\\d\\d)[a-z](_.*)$`));
    let nums = ['01'];
    if (mm) nums = [mm[1], ...[...new Set(names.map(n => { const q = n.match(new RegExp(`^pxt${L1}b_(\\d\\d)[a-z]` + mm[2].replace(/[.*+?^${}()|[\]\\]/g, '\\$&') + '$')); return q && q[1]; }).filter(Boolean))].sort().filter(x => x !== mm[1])];
    nums = nums.filter(x => x !== '00').slice(0, Math.min(18, VARIANT_MAX));   // PSO: 18 costumes, numbered 01..18 (00 = shared parts)
    out.tones = 4;
    nums.forEach((num, ci) => {
      for (const sk of 'abcd') { out.maps.push(over(used, n => psoTexName(n, num, sk))); out.labels.push(`Costume ${ci + 1}`); }
      out.full.push(over(names, n => psoTexName(n, num, null)));
    });
  }
  out.hair = new Set(used.filter(n => new RegExp(`^pxt${L1}h_`).test(n)).map(n => archive[idx.get(n)]));
  return out;
}

// players --------------------------------------------------------------
// Each class runs with its starting weapon in hand, like in PSO. The game picks a motion set by body
// type ("action provider", TObjPlayer::select_class_action_provider) and weapon variant (the ItemPMT
// motion type = weapon group: 1 Saber, 2 Sword, 3 Dagger, 6 Handgun, 7 Rifle, 8 Mechgun, 9 Shot,
// 10 Cane, 11 Rod, 12 Wand); player_motion_clip_roots_b[provider][variant] lists 16 PlyMotionData
// entries per action: slot 0 = walk, slot 15 = run (TUnk_804DDBF0::get_run_action). The weapon
// model (ItemModel.afs entry = PMT skin = group - 1) hangs on the right hand, joint 0x30
// (item_equip_attach_equip_flag_table pairs: 0x23/0x30 hands, 0x24/0x32 forearms). Using the male motions on every body squashed the
// female/Force skeletons, so each body type now gets its own.
const RUN_MOTION = [   // [provider][variant 0-18] (decomp TLobby_802A7290.cpp lbl_804DDA10.., all 19 PSO hold groups)
  [207, 111, 111, 207, 151, 111, 207, 22, 35, 48, 111, 111, 111, 207, 111, 188, 111, 61, 96],
  [416, 342, 342, 416, 367, 342, 416, 262, 272, 285, 342, 342, 342, 416, 342, 400, 342, 298, 326],
  [508, 493, 342, 342, 342, 493, 508, 262, 458, 285, 493, 493, 493, 508, 493, 400, 342, 298, 493],
  [207, 111, 111, 207, 151, 111, 207, 22, 35, 48, 111, 111, 111, 207, 111, 188, 111, 61, 96],
  [416, 342, 342, 416, 367, 342, 416, 262, 272, 285, 342, 342, 342, 416, 342, 400, 342, 298, 326],
  [416, 342, 342, 416, 367, 342, 416, 262, 272, 285, 342, 342, 342, 416, 342, 400, 342, 298, 326],
];
const WALK_MOTION = [
  [193, 97, 112, 125, 138, 152, 0, 10, 23, 36, 97, 62, 76, 170, 165, 175, 97, 49, 88],
  [405, 327, 343, 356, 364, 368, 239, 250, 263, 273, 327, 299, 309, 381, 376, 386, 327, 286, 318],
  [499, 480, 343, 356, 364, 494, 444, 250, 447, 273, 480, 459, 473, 381, 376, 386, 327, 286, 318],
  [540, 97, 112, 125, 138, 152, 0, 10, 23, 36, 97, 516, 524, 531, 165, 536, 97, 514, 529],
  [405, 327, 343, 356, 364, 368, 239, 250, 263, 273, 327, 299, 309, 381, 376, 386, 327, 286, 318],
  [405, 327, 343, 356, 364, 368, 239, 250, 263, 273, 327, 299, 309, 381, 376, 386, 327, 286, 318],
];
// slot 8 of the same tables = the weapon's standing pose (slot 0, used before, is the walk: its first frame
// looked like a frozen mid-stride). Slot 5 is the combat-ready stance.
const STAND_MOTION = [
  [201, 159, 159, 159, 159, 159, 16, 16, 29, 42, 201, 70, 159, 159, 159, 183, 159, 55, 159],
  [335, 335, 335, 335, 335, 335, 335, 253, 335, 279, 335, 307, 335, 335, 335, 394, 335, 292, 335],
  [487, 487, 335, 335, 335, 487, 487, 253, 487, 279, 487, 467, 487, 487, 487, 394, 335, 292, 335],
  [201, 159, 159, 159, 159, 159, 16, 16, 29, 42, 201, 523, 159, 159, 159, 183, 159, 55, 159],
  [335, 335, 335, 335, 335, 335, 335, 253, 335, 279, 335, 307, 335, 335, 335, 394, 335, 292, 335],
  [335, 335, 335, 335, 335, 335, 335, 253, 335, 279, 335, 307, 335, 335, 335, 394, 335, 292, 335],
];
// class letter -> [action provider, weapon group (motion set), ItemModel skin (default group - 1)].
// Every class holds a different model: the data.c start item, Forces a cane / rod / wand / Psycho Wand.
const CLASS_GEAR = {
  A: [0, 1], B: [1, 5], C: [0, 2], D: [0, 6], E: [0, 7], F: [1, 8],
  G: [2, 12], H: [0, 10], I: [1, 12], J: [4, 3], K: [3, 11], L: [5, 9],   // I FOnewearl: the basic Staff like FOmar (was skin 28 = Psycho Wand by accident; user 2026-12-11)
};
// small weapons drawn bigger so they read at sprite size (the handgun vanished inside RAmar's fist)
const WEAPON_SCALE = { 3: 1.3, 5: 1.35, 6: 1.8, 8: 1.05 };   // Mechgun 1.5 -> 1.05 (user 2026-12-05: 30% smaller)
const PHOTON = { 1: [120, 220, 255], 2: [255, 235, 150], 3: [170, 255, 170], 4: [170, 190, 255], 5: [140, 255, 220],
  10: [255, 170, 120], 11: [200, 160, 255], 12: [150, 230, 255] };
// PSO's own weapon photon colour (2026-12-10): ItemPMT weapon record (Xbox: 0x28 bytes; +0x17 photon colour index,
// +0x20 colour node) + the photon colour table (root[6], 36 bytes: mode, ARGB first, ARGB second; mode 1 pulses
// first <-> second). TItemWeapon draws the colour node in that colour (apply_weapon_node_material): the guns' untextured
// bar (Shot node 8, Handgun 3, Rifle / Mechgun 2) as an unlit effect part, the photon blades as light.
// Used for the gun bars by default; PHOTON_SRC=pmt for the blades too; PHOTON_RGB=r,g,b forces the colour (previews).
const PMT_PHOTON = (() => {
  const d = L.prsDecompress(fs.readFileSync(path.join(DVD, 'ItemPMT.prs'))), foot = d.length - 0x20, root = d.readUInt32LE(foot + 0x10);
  const wt = d.readUInt32LE(root), pc = d.readUInt32LE(root + 24);
  return (group, idx = 0) => { const r = d.readUInt32LE(wt + group * 8 + 4) + idx * 0x28, id = d.readInt8(r + 0x17), node = d[r + 0x20];
    if (id < 0) return null; const o = pc + id * 36;
    return { node, nodes: new Set([node, d[r + 0x21], d[r + 0x22], d[r + 0x23]].filter(n => n !== 255)), rgb: [1, 2, 3].map(k => Math.round(255 * d.readFloatLE(o + 4 + k * 4))), rgb2: [1, 2, 3].map(k => Math.round(255 * d.readFloatLE(o + 20 + k * 4))) }; };   // rgb2: the colour it pulses to
})();
// any PSO weapon (2026-12-10, equipable weapons): PMT class + index -> model skin, hold group (the PMT attack animation
// table, root + 0x14: one byte per weapon class = PSO's motion variant 0-18, the same index as RUN_MOTION / STAND_MOTION)
const PMT_WEAPON = (() => {
  const d = L.prsDecompress(fs.readFileSync(path.join(DVD, 'ItemPMT.prs'))), foot = d.length - 0x20, root = d.readUInt32LE(foot + 0x10);
  const wt = d.readUInt32LE(root), at = d.readUInt32LE(root + 0x14);
  return (cls, idx) => { const r = d.readUInt32LE(wt + cls * 8 + 4) + idx * 0x28; return { model: d.readUInt16LE(r + 4), skin: d.readUInt16LE(r + 6), anim: d[at + cls], cls, idx }; };
})();
// EQUIP LOOKS: [key, PMT class, index(, 'tech' | 'trap')]. Sprites wp_<key>_<class>_<dir>[_<frame>] (weapon overlay) on the pose
// set of its hold group. Only evolutions and combos: a class's own starting weapon is in its body sprites and no class
// starts with another (user 2026-12-10). dvd/ = the PSSP build, so the mod's BB weapons are there (Cannon Rouge 8D01,
// Ano Bazooka 8D02, Phonon Maser 8B03; names-v3.json does not list them).
const EQUIP_LOOKS = [
  // evolutions
  ['dbs', 0x01, 5], ['flo', 0x02, 5], ['rip', 0x03, 4], ['gae', 0x04, 7], ['soa', 0x05, 5], ['var', 0x06, 5], ['fsh', 0x45, 0],
  ['yas', 0x6C, 0], ['spn', 0x12, 0], ['agi', 0x10, 1], ['oro', 0x10, 0], ['asu', 0x89, 2], ['ano', 0x8D, 2], ['cro', 0x8D, 1],
  ['pho', 0x8B, 3], ['gli', 0x8B, 1],
  // combos (incl. the tech / trap combos that are PSO weapons)
  ['lav', 0x1F, 0], ['bld', 0x03, 5], ['vja', 0x04, 6], ['jus', 0x08, 6], ['brz', 0x67, 0], ['san', 0x89, 3], ['fim', 0x09, 7],
  ['agn', 0x0C, 4, 'tech'], ['dgn', 0x0C, 5, 'tech'], ['ind', 0x0C, 6, 'tech'], ['sob', 0x11, 1, 'tech'], ['psy', 0x1D, 0, 'tech'],
  ['snq', 0x45, 1, 'tech'], ['met', 0x09, 6, 'trap'],
  // user 2026-12-12: Excalibur (Saber second evolution, PSSP's BB port 0108), Magical Piece (Gifoie + Gizonde combo, 2400),
  // Fire Scepter: Agni moved to Gifoie's second evolution (key agn kept), Psycho Wand to Foie + Rafoie (key psy kept),
  // Mercurius Rod (Grants second evolution): not in PSSP, taken from Blue Burst (ItemModelEp4 / ItemTextureEp4 #250 =
  // unitxt weapon name 363 - 113, like Excalibur 314 -> 201), hold group of the Rod class 0B
  ['exc', 0x01, 8, undefined, process.env.EXC_BB ? { bb: +process.env.EXC_BB } : undefined], ['mgp', 0x24, 0, 'tech'], ['mer', 0x0B, 0, 'tech', { bb: 250 }],
];
// BB_DATA = a Blue Burst data folder (default: the mod's config.bbDataDir); BB-only looks read their model from it
const BB_DATA = process.env.BB_DATA || (() => { try { return require(path.join(ROOT, '_modtools', 'config.js')).bbDataDir; } catch (e) { return 'D:/Games/EphineaPSO/data'; } })();
function bbAfsEntry(file, i) {
  const a = fs.readFileSync(path.join(BB_DATA, file)), o = a.readUInt32LE(8 + i * 8), s = a.readUInt32LE(12 + i * 8);
  return L.prsDecompress(a.subarray(o, o + s));
}
// the PMT record of a look; BB-only looks (5th field { bb }) borrow their class's hold group and carry bb = the BB skin
const LOOK_PMT = lk => lk[4] && lk[4].bb != null ? { ...PMT_WEAPON(lk[1], lk[2]), bb: lk[4].bb } : PMT_WEAPON(lk[1], lk[2]);
const lookWeaponModel = w => w.bb != null ? { c: chunk(bbAfsEntry('ItemModelEp4.afs', w.bb), 'NJCM'), tex: R.decodeXVM(bbAfsEntry('ItemTextureEp4.afs', w.bb)) } : weaponModel(w.skin, w.model);
// per-look photon overrides (from the user's in-game photos, 2026-12-10): Flowen's Sword's blade (its PMT colour node) is a
// see-through pale blue with a bright rim, not solid light. blade.trans = opacity, blade.tint = colour of the see-through fill.
// Blade Dance (user's PSO screenshots 2026-12-11: solid pink spine, cyan-to-green photon blade along the edge): its PMT
// photon node (2) is an empty marker, so its photon strip (node 3) was drawn hidden behind the spine (node 4). The strip is
// light in its own texture colours, z-tested like the rest. BLD_GLOW=tex (default) / photon / tint (BLD_RGB) / off, BLD_OVER=1 = drawn over the spine
// Varista (user 2026-12-11: its bar should be faded blue like its picture, not green): PSO pulses it green <-> blue; the
// blue end (64,128,255) faded VAR_FADE toward white
// user 2026-12-12 (PSO screenshots): Excalibur's blade + guard are env-mapped (no UVs, material 7) and drew flat grey without
// detail -> env: sphere-mapped from the normals like the MAGs' shells, drawn as a normal solid. Fire Scepter: Agni drew white
// where PSO is red (Dagon / Indra the same): their additive photon strips were tinted the generic wand PHOTON pick ->
// glowTex: additive strips light in their own texture x vertex colour. Magical Piece: pink photon (MGP_RGB) on its light strips.
const GLOW_TEX = process.env.GLOW_TEX === '0' ? {} : Object.fromEntries((process.env.GLOW_TEX || 'agn,dgn,ind').split(',').map(k => [k, { glowTex: true }]));
// round 3 (user 2026-12-12): Psycho Wand's photon is blue in PSO (was the generic lavender wand pick -> white), Agni redder,
// Magical Piece pinker: <KEY>_RGB = the photon colour its light strips are tinted (texture brightness x colour). Agni's blade
// texture itself is pink: AGN_TINT=r,g,b multiplies its solid parts (node 1) toward red. User then preferred round 2's
// texture-colour Agni (GLOW_TEX), so AGN_RGB / AGN_TINT are opt-in only
// Excalibur + Tellusis are a PSO pair (user 2026-12-12): Excalibur's env shell is drawn as light like Tellusis's (envGlow);
// EXC_FILM=1 = the see-through film of round 2
const rgbEnv = (k, d) => (process.env[k] || d).split(',').map(Number);
const LOOK_FX = { ...GLOW_TEX, exc: { env: process.env.EXC_ENV !== '0', envGlow: process.env.EXC_FILM !== '1' }, mgp: { glowRgb: rgbEnv('MGP_RGB', '255,50,160') },
  psy: { glowRgb: rgbEnv('PSY_RGB', '70,190,255') }, ...(process.env.AGN_RGB || process.env.AGN_TINT ? { agn: { glowRgb: rgbEnv('AGN_RGB', '255,60,45'), ...(process.env.AGN_TINT ? { tint: { nodes: [1], rgb: rgbEnv('AGN_TINT', '255,110,100') } } : {}) } } : {}), var: { pulse2: { fade: +(process.env.VAR_FADE || 0.3) } }, ...(process.env.BLD_GLOW === 'off' ? {} : { bld: { glow: { nodes: (process.env.BLD_NODES || '3').split(',').map(Number), over: process.env.BLD_OVER === '1', mode: process.env.BLD_GLOW || 'tex', rgb: (process.env.BLD_RGB || '220,130,255').split(',').map(Number), gain: +(process.env.BLD_GAIN || 0.3) } } }), flo: { blade: { trans: +(process.env.FLO_TRANS || 0.55), tint: (process.env.FLO_TINT || '190,228,255').split(',').map(Number) } } };
// equip looks keep ONE on-screen size on every class (user 2026-12-10: RAcast's DB's Saber was tiny, RAmarl's weapons huge):
// each class's body is fitted to PLAYER_H, so the weapon is scaled by WEAPON_PS_REF / the class's sprite scale.
// PSO_PROPORTIONS (user 2026-12-10, default on): equip weapons and barriers keep PSO's own size next to the body (no
// min-length, no same-on-screen scale, no push); =0 = the earlier enlarged looks
const PSO_PROPORTIONS = process.env.PSO_PROPORTIONS !== '0';
const BARRIER_UNIFORM = !PSO_PROPORTIONS && process.env.BARRIER_UNIFORM !== '0';
const WEAPON_PS_REF = +(process.env.WEAPON_PS_REF || 3.05);
// WEAPON_PUSH: model units the weapon moves away from the body's centre line (horizontal), so big guns sit beside bulky bodies
const WEAPON_PUSH = +(process.env.WEAPON_PUSH ?? (PSO_PROPORTIONS ? 0 : 1));   // user 2026-12-10: 1 (2 and 4 moved weapons too far from the hands)
// tech combos only for classes that cast techniques, the trap combo only for androids (user 2026-12-10: androids can't use techs)
const ANDROID_LETTERS = 'CJEF';
// 0.7.92: Ripper (rip) removed - a claw on a fist needs no pull; at 30 the far claw drew over HUcaseal's hip/thigh. All eq_ packs rebaked 2026-12-13.
// held looks pulled toward the camera against the body (raster depth units; EQ_FRONT_<key>=n overrides): thin katanas
// vanished behind the body at the quarter facings (user 2026-12-11)
// user 2026-12-11 ("apply to more weapons"): every melee look and wand / cane; guns stay plain depth-tested (pulled forward
// they poke through the chest from behind, see WEAPON_ZBIAS / Baranz)
const EQ_FRONT = Object.fromEntries('dbs flo gae soa agi oro asu lav bld vja san agn dgn ind sob psy exc mgp mer'.split(' ').map(k => [k, +(process.env.EQ_FRONT ?? 30)]));
const EQ_OPTS = process.env.EQUIP_TRANS === '0' ? {} : { trans: 'wpn' };   // see-through weapon parts (EQUIP_TRANS=0 = solid, old)
const lookFor = (lk, L1) => lk[3] === 'tech' ? !ANDROID_LETTERS.includes(L1) : lk[3] === 'trap' ? ANDROID_LETTERS.includes(L1) : true;
const HAND_JOINT = +(process.env.HAND_JOINT || 0x30);
// twin weapons (Daggers, Mechguns) hang a second copy on the other hand
const OFF_HAND_JOINT = +(process.env.OFF_HAND_JOINT || 0x23), TWIN = Object.fromEntries((process.env.TWIN || '3,8,15').split(',').map(g => [+g, 1]));
// The off hand joint has the same axes as the right hand (not a mirrored frame), and the weapon runs along
// local -Y with its top / grip side along Z: mirroring Z flipped the off-hand gun front to back (upside down
// when aimed). Mirror X instead = left/right across the body. OFF_MIRROR: 0 none, 1 Z, 2 Y, 3 X, 4 YZ, 5 XZ.
const OFF_MIRROR = +(process.env.OFF_MIRROR ?? 3);
const CLASS_LETTERS = 'ABCDEFGHIJKL';
// Players are rendered in all 8 facings: drawing 5-7 as 3/2/1 mirrored moved the weapon (and the shield) to the
// other hand whenever you faced left (user 2026-12-06: weapons switched hands).
const PL_DIRS = 8;
const PLAYER_H = 54 * +(process.env.SCALE_MULT || 1);   // body height in px (the weapon may stick out)
for (const L1 of CLASS_LETTERS) {
  // job selection (tools/bake.js runs one job per process): pl_<L> = the class's sprites.dat sprites, ws_ = the equip spin
  // sprites (class A pass), eq_<L> with --packs = only the equip pack. PACKS_ONLY=1 skips the core sprites too.
  const PACK = EQUIP_PACKS && (want('pl_' + L1) || want('eq_' + L1)), CORE = want('pl_' + L1) && !process.env.PACKS_ONLY;
  // br_ = the barrier overlays of every class (their palettes are shared by all classes, so one job renders them all);
  // NO_CLASS_BARRIERS=1 leaves them out of a pl_<L> run (tools/bake.js does)
  const BARR = !process.env.NO_BARRIERS && ((CORE && !process.env.NO_CLASS_BARRIERS) || (!!ONLY && want('br_')));
  if (!CORE && !PACK && !BARR && !(L1 === 'A' && want('ws_'))) continue;
  const archive = afsTextures(`pl${L1}tex.afs`);
  const body = chunk(fs.readFileSync(path.join(DVD, `pl${L1}bdy00.nj`)), 'NJCM');
  const bodyTex = partTextures(L1, 'body', archive) || archive;
  const parts = [];
  // cap00 = the hat that goes with hair style 0 (Forces, RAmar, RAmarl): its textures sit in the
  // hair list (hair_00 = cap01a, cap01b, hair). Leaving it out made the Force heads look flat.
  for (const [file, part] of [['hed00', 'head_00'], ['hai00', 'hair_00'], ['cap00', 'hair_00']]) {
    const f = path.join(DVD, `pl${L1}${file}.nj`); if (!fs.existsSync(f)) continue;
    parts.push({ c: chunk(fs.readFileSync(f), 'NJCM'), tl: partTextures(L1, part, archive) || archive });
  }
  const [prov0, group, skin] = CLASS_GEAR[L1], prov = process.env["PROV_" + L1] != null ? +process.env["PROV_" + L1] : prov0;   // PROV_<L>=n: try another motion provider
  const weapon = process.env.NO_WEAPON ? null : weaponModel(skin ?? group - 1);
  const W0 = { weapon, group, pp: process.env.PHOTON_SRC === 'off' ? null : PMT_PHOTON(group) };
  const weaponSpec = look => { const w = LOOK_PMT(look); return { weapon: lookWeaponModel(w), group: w.anim, minLen: true, fx: LOOK_FX[look[0]] || {}, pp: process.env.PHOTON_SRC === 'off' || w.bb != null ? null : PMT_PHOTON(w.cls, w.idx) }; };
  const CV = classVariants(L1, archive);
  const anames = decompList(`player_pl${L1.toLowerCase()}_archive_texture_names`) || [], aix = new Map(anames.map((n, i) => [n, i]));
  const tname = new Map(anames.map((n, i) => [archive[i], n]));
  const isHairTex = tx => (tname.get(tx) || '').startsWith(`pxt${L1}h_`);
  console.log('player', L1, CV.maps.length, 'color variants', CV.hair.size ? '+ hair' : '');
  // body (posed or not) + head/hair hung on the posed head joint + weapon on the hand joint;
  // texture lists flattened into one
  const texAll = [], key = new Map();
  const playerTris = (b, withWeapon = true, P = parts, Wp = W0) => {
    const { weapon, group } = Wp;
    const mats = nodeMatrices(b);
    let tris = R.buildTriangles(b, 0).map(t => ({ ...t, texl: bodyTex }));
    for (const p of P) tris = tris.concat(R.buildTriangles(p.c, 0, { base: mats[+(process.env.HEAD_JOINT || 59)] }).map(t => ({ ...t, texl: p.tl, ...(p.ov ? { ov: 1 } : {}) })));
    let ws = +(process.env["WSCALE_" + group] || WEAPON_SCALE[group] || 1);
    // equip looks (2026-12-10): no blanket group scale (Varista came out huge); small models are scaled up until their
    // longest side reaches EQUIP_MIN_LEN units (the starting Handgun's size in hand), at most 2x
    if (Wp.minLen && weapon && PSO_PROPORTIONS) ws = 1;
    else if (Wp.minLen && weapon) { if (Wp.ext == null) { const lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9]; for (const q of xjTris(weapon.c)) for (const v of q.p) for (let k = 0; k < 3; k++) { lo[k] = Math.min(lo[k], v[k]); hi[k] = Math.max(hi[k], v[k]); } Wp.ext = Math.max(...hi.map((h, k) => h - lo[k])); }
      ws = Math.min(2, Math.max(1, +(process.env.EQUIP_MIN_LEN || 6.7) / Wp.ext)); }   // WSCALE_<group>=x: preview another size
    // photon light: its vertex colour when the model has one (PSO: FOmar's Wand glows green), else the PHOTON pick;
    // the vertex colour then only sets the glow color, it does not dim it. WEAPON_DEBUG=1 paints the weapon red (z checks)
    // PSO's photon parts (user 2026-12-10: use PSO's data): the weapon's colour / effect nodes (ItemPMT) are drawn as light
    // in its photon colour (TItemWeapon apply_weapon_node_material: constant colour + effect render), whatever their blend:
    // Saber / Sword / Dagger / Partisan / Rod additive blades, the Slicer's see-through blades, the Cane's and Wand's
    // solid parts. Untextured parts (the guns' bar) are an unlit solid in that colour. Other additive strips: their
    // vertex colour, else the PHOTON pick. PHOTON_SRC=table = the old PHOTON picks for the blades, PHOTON_SRC=off = none.
    const pp = Wp.pp ? { ...Wp.pp } : null, ppBlades = process.env.PHOTON_SRC !== 'table';
    if (pp && process.env.PHOTON_RGB) pp.rgb = process.env.PHOTON_RGB.split(',').map(Number);
    if (pp && Wp.fx && Wp.fx.pulse2) pp.rgb = pp.rgb2.map(v => Math.round(v + (255 - v) * Wp.fx.pulse2.fade));   // LOOK_FX: the pulse's other colour, faded toward white
    const wHide = process.env.WS_HIDE ? new Set(process.env.WS_HIDE.split(',').map(Number)) : null;   // experiments: leave these weapon nodes out
    const wTris = base => xjTris(weapon.c, base, { vcol: ITEM_VCOL, env: !!(Wp.fx && Wp.fx.env), envUnlit: process.env.ENV_LIT !== '1' }).filter(t => !wHide || !wHide.has(t.node)).map(t => { let vg = t.add && t.vc ? [0, 1, 2].map(k => (t.vc[0][k] + t.vc[1][k] + t.vc[2][k]) / 3) : null;
      const gl = Wp.fx && Wp.fx.glow && Wp.fx.glow.nodes.includes(t.node) ? Wp.fx.glow : null;
      if (gl) return { ...t, wpn: 1, add: true, alpha: true, vc: undefined, glow: gl.mode === 'tex' ? true : (gl.mode === 'photon' && pp ? pp.rgb : gl.rgb).map(v => v * gl.gain), ...(gl.over ? { over: 1 } : {}), tex: Math.min(t.tex, weapon.tex.length - 1), texl: weapon.tex };   // LOOK_FX glow
      const cn = pp && pp.nodes.has(t.node), bare = !t.uv[0];   // PSO's colour / effect node; bare = no texture coordinates
      if (t.env && Wp.fx && Wp.fx.envGlow) return { ...t, wpn: 1, add: true, alpha: true, vc: undefined, glow: true, tex: Math.min(t.tex, weapon.tex.length - 1), texl: weapon.tex };   // env shell as light, like the MAGs' (Tellusis)
      if (Wp.fx && Wp.fx.tint && !t.add && Wp.fx.tint.nodes.includes(t.node)) t = { ...t, vc: undefined, dif: Wp.fx.tint.rgb };   // LOOK_FX tint: solid parts multiplied (Agni's pink -> PSO red)
      if (cn && ppBlades && !bare && Wp.fx && Wp.fx.blade) return { ...t, wpn: 1, vc: undefined, alpha: true, add: false, unlit: 1, opac: Wp.fx.blade.trans, dif: Wp.fx.blade.tint, tex: Math.min(t.tex, weapon.tex.length - 1), texl: weapon.tex };   // see-through blade (LOOK_FX)
      if (cn && ppBlades && !bare) { vg = pp.rgb; t = { ...t, add: true, alpha: true }; }   // light in the photon colour
      return { ...t, wpn: 1, ...(vg && !(Wp.fx && Wp.fx.glowTex) ? { vc: undefined } : {}), ...(cn && bare ? { vc: undefined, dif: pp.rgb.map(v => Math.min(255, v * 255 / 200)), unlit: 1, tex: -1 } : {}), ...(process.env.WEAPON_DEBUG ? { dif: [255, 0, 0] } : {}), tex: Math.min(t.tex, weapon.tex.length - 1), texl: weapon.tex, ...(t.add ? { glow: Wp.fx && Wp.fx.glowTex ? true : Wp.fx && Wp.fx.glowRgb ? Wp.fx.glowRgb : vg || PHOTON[group] || [200, 220, 255] } : {}) }; });   // only additive strips (blend dst 1) are photon light; alpha-blended ones (Sword, Dagger bodies) stay solid
    if (Wp.psK) ws *= Wp.psK;
    // push a hand's weapon away from the body centre (root joint), horizontally
    const pushed = (j, m) => { if (!WEAPON_PUSH || !Wp.minLen) return m; const dx = mats[j][3] - mats[0][3], dz = mats[j][11] - mats[0][11], l = Math.hypot(dx, dz) || 1; return R.mul(T(dx / l * WEAPON_PUSH, 0, dz / l * WEAPON_PUSH), m); };
    if (Wp.solo) tris = wTris(Wp.solo);   // the weapon alone (equip window spin, ws_)
    else if (weapon && withWeapon) {
      tris = tris.concat(wTris(pushed(HAND_JOINT, R.mul(mats[HAND_JOINT], S(ws, ws, ws)))));
      if (TWIN[group]) { const m = OFF_MIRROR; tris = tris.concat(wTris(pushed(OFF_HAND_JOINT, R.mul(mats[OFF_HAND_JOINT], S(m === 3 || m === 5 ? -ws : ws, m === 2 || m === 4 ? -ws : ws, m === 1 || m === 4 || m === 5 ? -ws : ws))))); }
    }
    return tris.map(t => { const tx = t.texl[t.tex]; if (!tx) return { ...t, tex: -1 }; if (!key.has(tx)) { key.set(tx, texAll.length); texAll.push(tx); } return { ...t, tex: key.get(tx), hair: CV.hair.has(tx) || isHairTex(tx) }; });
  };
  // a body sprite in every color variant: vpx[v - 1] = the same pixels with variant v's textures
  const addPV = (name, tris, yaw, scale) => {
    const tm = m => texAll.map(tx => (m && m.get(tx)) || tx);
    const r = raster(tris, tm(CV.maps[0]), yaw, scale);   // variant 0 is a rename too (e.g. skin a; PSO's default skin b = variant 1)
    if (CV.maps.length > 1) { r.vpx = []; for (let v = 1; v < CV.maps.length; v++) r.vpx.push(raster(tris, texAll.map(tx => CV.maps[v].get(tx) || tx), yaw, scale).px); }
    r.vlabels = CV.labels;
    add(name, r);
  };
  const texIndexOf = tx => { if (!tx) return -1; if (!key.has(tx)) { key.set(tx, texAll.length); texAll.push(tx); } return key.get(tx); };
  // EQUIP_PREVIEW=1 (or =key,key): every equip look in this class's hands, full head, standing (dir 1) + two run frames
  // (dirs 2 and 6) as eqp_<L>_<nn>_<key>_<pose>; nothing else is rendered for the class
  if (process.env.ITEM_TAGS && L1 === 'A') { for (const lk of EQUIP_LOOKS) { const w = PMT_WEAPON(lk[1], lk[2]); const e = afsEntry('ItemModel.afs', w.model); const tags = []; for (let o = 0; o + 8 <= e.length;) { const t = e.toString('latin1', o, o + 4); const n = e.readUInt32LE(o + 4); if (!/^[A-Z0-9]{4}$/.test(t)) break; tags.push(t + ':' + n); o += 8 + n; } console.log('  tags', lk[0], 'model', w.model, 'skin', w.skin, 'len', e.length, tags.join(' ')); } process.exit(0); }
  if (process.env.SLOT_SWEEP) { const [lkKey, clips] = process.env.SLOT_SWEEP.split(':'); const lk = EQUIP_LOOKS.find(l => l[0] === lkKey), Wp = weaponSpec(lk); const out = [];
    for (const c of clips.split(',').map(Number)) { let m; try { m = plyMotion(c); } catch (e) { out.push(c + ':err'); continue; } const ds = []; for (const f of [0, 0.5]) { const pb = posed(body, m, f * m.frames); const all = playerTris(pb, true, parts, Wp), vs = all.filter(t => t.wpn).flatMap(t => t.p), hv = all.filter(t => !t.wpn && t.node === 0x22).flatMap(t => t.p); let d = 1e9; for (const p of hv) for (const q of vs) d = Math.min(d, Math.hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2])); ds.push(d.toFixed(2)); } out.push(c + '(' + m.frames + 'f):' + ds.join('/')); }
    console.log('  sweep', L1, lkKey, out.join('  ')); continue; }
  if (process.env.SKEL_ZERO) { const nl = nodeList(body); for (const j of process.env.SKEL_ZERO.split(',').map(x => parseInt(x, 16))) { const p = nl[j]; for (const o of [8, 12, 16]) body.writeFloatLE(0, p + o); } }   // research: drop a joint's offset
  if (process.env.SKEL_DUMP) { const nl = nodeList(body), mot = plyMotion(STAND_MOTION[prov][9]);
    const has = []; for (let i = 0; i < mot.count; i++) { const e = mot.md + i * mot.nel * 8; const ks = mot.kinds.filter((k, j) => mot.d.readUInt32LE(e + j * 4) && mot.d.readUInt32LE(e + mot.nel * 4 + j * 4)); if (ks.some(k => k !== 'ang')) has.push(i.toString(16) + ':' + ks.join('/')); }
    console.log('skel', L1, 'nodes', nl.length, 'motion nodes', mot.count, 'kinds', mot.kinds.join(','), 'non-ang keys', has.join(' '));
    const fmt = p => [8, 12, 16].map(o => body.readFloatLE(p + o).toFixed(2)).join(',') + ' s' + [32, 36, 40].map(o => body.readFloatLE(p + o).toFixed(2)).join(',') + ' f' + body.readUInt32LE(p).toString(16);
    for (const j of (process.env.SKEL_DUMP === '1' ? [0, 1, 2, 3, 0x1f, 0x20, 0x21, 0x22, 0x23, 0x2a, 0x2b, 0x2e, 0x2f, 0x30] : process.env.SKEL_DUMP.split(',').map(x => parseInt(x, 16)))) console.log('  node', j.toString(16), fmt(nl[j]));
    continue; }
  // ws_<key>_<f>: every equip look alone, turning (WS_FRAMES over a turn), for the equip window. Rendered with HUmar's
  // texture list (class independent), upright (PSO weapons hang along local -Y), the turn fitted into WS_PX.
  if (L1 === 'A' && want('ws_')) {
    const WS_FRAMES = 16, WS_PX = +(process.env.WS_PX || 88);
    // non-blade poses: lean off upright in degrees (blades = 60). Guns lie flat (90, barrel right), wands and canes stand
    // upright (0), the Slicer and the Ripper's claw blades show their flat side (handled by WS_FACE). WS_POSE_<key>=deg overrides.
    const WS_PROFILE = (process.env.WS_PROFILE ?? 'gae,vja,sob').split(',');
    const WS_POSE = Object.assign({ var: 90, fsh: 90, yas: 90, spn: 90, ano: 90, cro: 90, pho: 90, gli: 90, brz: 90, fim: 90, met: 0,
      rip: 0, agn: 0, dgn: 0, ind: 0, psy: 0, snq: 0, soa: 0, jus: 90, mgp: 0, mer: 0 },
      Object.fromEntries(Object.entries(process.env).filter(([k]) => k.startsWith('WS_POSE_')).map(([k, v]) => [k.slice(8), +v])));
    for (const lk of EQUIP_LOOKS) {
      // stand the weapon on its longest side (models lie along X, Y or Z), the bulk above the grip, then turn it on that axis
      const I4 = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1], raw = playerTris(body, true, [], { ...weaponSpec(lk), solo: I4 });
      const lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9], cen = [0, 0, 0]; let nv = 0;
      for (const t of raw) for (const v of t.p) { for (let k = 0; k < 3; k++) { lo[k] = Math.min(lo[k], v[k]); hi[k] = Math.max(hi[k], v[k]); cen[k] += v[k]; } nv++; }
      const ext = hi.map((h, k) => h - lo[k]), ax = ext.indexOf(Math.max(...ext)), sgn = cen[ax] / nv >= 0 ? 1 : -1;
      const M = ax === 1 ? [sgn, 0, 0, 0, 0, sgn, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]                 // along Y: keep (flip if hanging down)
        : ax === 2 ? [1, 0, 0, 0, 0, 0, sgn, 0, 0, -sgn, 0, 0, 0, 0, 0, 1]                        // along Z: Z -> Y
        : [0, -sgn, 0, 0, sgn, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];                                  // along X: X -> Y
      // polearms (user 2026-12-11: tilt the scythe and partisans to see their profile): turn on the long axis so the head's
      // broad side, not its edge, faces the camera when the lean points sideways (frame 0)
      let Mp = M;
      if (WS_PROFILE.includes(lk[0])) { let lx = 1e9, hx = -1e9, lz = 1e9, hz = -1e9;
        for (const t of raw) for (const v of t.p) { const x = M[0] * v[0] + M[1] * v[1] + M[2] * v[2], z = M[8] * v[0] + M[9] * v[1] + M[10] * v[2]; lx = Math.min(lx, x); hx = Math.max(hx, x); lz = Math.min(lz, z); hz = Math.max(hz, z); }
        if (hx - lx < hz - lz) Mp = R.mul([0, 0, 1, 0, 0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 0, 1], M); }
      // pose (user 2026-12-11): blades lean 60 deg off upright, tip up-right, and spin on a turntable (the lean turns with
      // them); everything else has its own pose in WS_POSE (deg, the same lean measure; 90 = lying flat)
      const lean = (WS_POSE[lk[0]] ?? 60) * Math.PI / 180, c = Math.cos(lean), sn = Math.sin(lean);
      const T = [c, sn, 0, 0, -sn, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];   // about the view axis: +Y up -> leaning toward +X (right)
      // lying items (guns) roll a quarter turn on their length so the side, not the top, faces the camera
      const roll = lean > 1.5 ? +(process.env.WS_ROLL ?? -90) * Math.PI / 180 : 0, rc = Math.cos(roll), rs = Math.sin(roll);
      const RL = [1, 0, 0, 0, 0, rc, -rs, 0, 0, rs, rc, 0, 0, 0, 0, 1];
      const Wp = { ...weaponSpec(lk), solo: R.mul(RL, R.mul(T, Mp)) }, tris0 = playerTris(body, true, [], Wp);
      // turn on the weapon's own middle, not its grip (user 2026-12-11: the leaning weapons swung ~30 px to each side of the
      // window's centre as they turned): the box centre in X and Z goes onto the turn axis. WS_PIVOT=grip = the old turn.
      let tris = tris0;
      if (process.env.WS_PIVOT !== 'grip') { let lx = 1e9, hx = -1e9, lz = 1e9, hz = -1e9;
        for (const t of tris0) for (const v of t.p) { lx = Math.min(lx, v[0]); hx = Math.max(hx, v[0]); lz = Math.min(lz, v[2]); hz = Math.max(hz, v[2]); }
        const ox = (lx + hx) / 2, oz = (lz + hz) / 2; tris = tris0.map(t => ({ ...t, p: t.p.map(v => [v[0] - ox, v[1], v[2] - oz]) })); }
      if (process.env.XJ_TREE && lk[0] === process.env.XJ_TREE) { console.log('TREE', lk[0]); xjTris(Wp.weapon.c); }
      if (process.env.WS_AUDIT && Wp.pp) { const pre = new Set(raw.map(t => t.node)), drw = new Map(raw.map(t => [t.dnode, t.node])); const ns = [...Wp.pp.nodes];
        console.log('AUDIT', lk[0], 'pmt', ns.join('/'), 'pre-order hits', ns.map(n => pre.has(n) ? n : '-' + n).join('/'), 'drawn-order -> pre', ns.map(n => drw.has(n) ? drw.get(n) : 'none').join('/')); }
      if (process.env.WS_NODES && process.env.WS_NODES.split(',').includes(lk[0])) { const by = new Map(); for (const t of raw) { const k = t.node; const e = by.get(k) || { n: 0, add: 0, alpha: 0, bare: 0, tex: new Set(), lo: [1e9,1e9,1e9], hi: [-1e9,-1e9,-1e9] }; e.n++; if (t.add) e.add++; if (t.alpha) e.alpha++; if (!t.uv[0]) e.bare++; e.tex.add(t.tex); for (const v of t.p) for (let q = 0; q < 3; q++) { e.lo[q] = Math.min(e.lo[q], v[q]); e.hi[q] = Math.max(e.hi[q], v[q]); } by.set(k, e); }
        console.log(lk[0], 'photon nodes', Wp.pp && [...Wp.pp.nodes], Wp.pp && Wp.pp.rgb); for (const [k, e] of by) console.log('  node', k, 'tris', e.n, 'add', e.add, 'alpha', e.alpha, 'bare', e.bare, 'tex', [...e.tex].join('/'), 'y', e.lo[1].toFixed(1), e.hi[1].toFixed(1), 'x', e.lo[0].toFixed(1), e.hi[0].toFixed(1), 'z', e.lo[2].toFixed(1), e.hi[2].toFixed(1)); }
      const WO = { ...EQ_OPTS, pitch: +(process.env.WS_PITCH ?? 10) * Math.PI / 180 };   // side-on camera: a blade leaning toward you is not seen end on
      let m = 1; for (let f = 0; f < WS_FRAMES; f++) { const r = raster(tris, texAll, f * 2 * Math.PI / WS_FRAMES, 4, false, WO); m = Math.max(m, r.w - 8, r.h - 8); }
      for (let f = 0; f < WS_FRAMES; f++) add(`ws_${lk[0]}_${f}`, raster(tris, texAll, f * 2 * Math.PI / WS_FRAMES, 4 * WS_PX / m, false, WO));
    }
    console.log('  equip spin sprites', EQUIP_LOOKS.length, 'looks');
  }
  if (process.env.EQUIP_PREVIEW) {
    const keys = process.env.EQUIP_PREVIEW === '1' ? null : process.env.EQUIP_PREVIEW.split(',');
    EQUIP_LOOKS.forEach((lk, n) => { if ((keys && !keys.includes(lk[0])) || !lookFor(lk, L1)) return;
      const Wp = weaponSpec(lk), rm = plyMotion(RUN_MOTION[prov][Wp.group]), sm = plyMotion(STAND_MOTION[prov][Wp.group]);
      const ps0 = 4 * PLAYER_H / (raster(playerTris(posed(body, sm, 0), false), texAll, 0, 4).h - 4), nm = `eqp_${L1}_${String(n).padStart(2, '0')}_${lk[0]}`;
      if (!PSO_PROPORTIONS) Wp.psK = Math.min(+(process.env.WEAPON_PSK_MAX || 9), WEAPON_PS_REF / ps0);
      if (process.env.EQUIP_PSLOG) console.log('  pscale', L1, lk[0], ps0.toFixed(3));
      if (process.env.EQUIP_GRIP) for (const [pn, pb] of [['stand', posed(body, sm, 0)], ...[0, 1, 2, 3, 4, 5, 6, 7].map(f => ['run' + f, posed(body, rm, f * rm.frames / PLY_FRAMES)])]) {
        const mt = nodeMatrices(pb), tr = playerTris(pb, true, parts, Wp).filter(t => t.wpn), vs = tr.flatMap(t => t.p);
        const at = j => [mt[j][3], mt[j][7], mt[j][11]], dmin = j => { const q = at(j); return Math.min(...vs.map(v => Math.hypot(v[0] - q[0], v[1] - q[1], v[2] - q[2]))); };
        const near = []; for (let j = 0; j < mt.length; j++) near.push([j, dmin(j)]); near.sort((x, y) => x[1] - y[1]);
        { const all = playerTris(pb, true, parts, Wp), body = all.filter(t => !t.wpn && t.node != null); const byN = {}; for (const t of body) (byN[t.node] = byN[t.node] || []).push(...t.p);
          const dd = n => { const v = byN[n] || []; let m = 1e9; for (const p of v) for (const q of vs) m = Math.min(m, Math.hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2])); return v.length ? m.toFixed(2) : '-'; };
          console.log('  meshgrip', L1, lk[0], pn, 'left-hand meshes', [0x22, 0x23, 0x24, 0x25, 0x26].map(n => n.toString(16) + ':' + dd(n)).join(' '), ' right', [0x2f, 0x30, 0x31, 0x32, 0x33].map(n => n.toString(16) + ':' + dd(n)).join(' '), ' nodes with mesh', Object.keys(byN).length); }
        console.log('  grip', L1, lk[0], pn, 'hand30', dmin(0x30).toFixed(2), 'off23', dmin(0x23).toFixed(2), 'nearest', near.slice(0, 4).map(([j, d]) => j.toString(16) + ':' + d.toFixed(2)).join(' '));
      }
      add(nm + '_a', raster(playerTris(posed(body, sm, 0), true, parts, Wp), texAll, yawFor(1, 0), ps0, false, EQ_OPTS));
      add(nm + '_b', raster(playerTris(posed(body, rm, 2 * rm.frames / PLY_FRAMES), true, parts, Wp), texAll, yawFor(2, 0), ps0, false, EQ_OPTS));
      add(nm + '_c', raster(playerTris(posed(body, rm, 6 * rm.frames / PLY_FRAMES), true, parts, Wp), texAll, yawFor(6, 0), ps0, false, EQ_OPTS));
      if (process.env.WEAPON_DUMP) { const g = {}; for (const q of xjTris(Wp.weapon.c, null, { vcol: ITEM_VCOL })) { const k = 'node ' + q.node + ' tex ' + q.tex + (q.alpha ? ' alpha' : '') + (q.add ? ' ADD' : '') + (q.uv[0] ? '' : ' bare') + (q.vc ? ' vc' : ''); g[k] = (g[k] || 0) + 1; } console.log('  dump', lk[0], JSON.stringify(Wp.pp), g); }
      if (process.env.WEAPON_PARTS) {   // research: the weapon alone, one sprite per node/texture part, side view x6
        const all = xjTris(Wp.weapon.c, null, { vcol: ITEM_VCOL }), keyOf = q => q.node + '_' + q.tex;
        for (const k of [...new Set(all.map(keyOf))]) { const tt = all.filter(q => keyOf(q) === k).map(q => ({ ...q, tex: Math.min(q.tex, Wp.weapon.tex.length - 1), ...(q.add ? { glow: true } : {}) }));
          add('wpp_' + lk[0] + '_' + k, raster(tt, Wp.weapon.tex, Math.PI / 2, 6, false, { trans: true })); }
        Wp.weapon.tex.forEach((t, i) => { let n = [0, 0, 0, 0]; for (let p = 3; p < t.px.length; p += 4) n[t.px[p] < 64 ? 0 : t.px[p] < 128 ? 1 : t.px[p] < 250 ? 2 : 3]++; const avg = [0, 1, 2].map(c => { let s = 0; for (let p = c; p < t.px.length; p += 4) s += t.px[p]; return Math.round(s / (t.px.length / 4)); }); console.log('  tex', i, t.w + 'x' + t.h, 'alpha <64/<128/<250/opaque', n.join('/'), 'avg rgb', avg.join(',')); });
      }
      if (process.env.EQUIP_MEASURE) { const t = xjTris(Wp.weapon.c), lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9]; for (const q of t) for (const v of q.p) for (let k = 0; k < 3; k++) { lo[k] = Math.min(lo[k], v[k]); hi[k] = Math.max(hi[k], v[k]); } console.log('  measure', lk[0], 'tris', t.length, 'ext', hi.map((h, k) => (h - lo[k]).toFixed(1)).join(' ')); }
      if (process.env.EQUIP_DIRS) for (let d = 0; d < 8; d++) { add(nm + '_s' + d, raster(playerTris(posed(body, sm, 0), true, parts, Wp), texAll, yawFor(d, 0), ps0, false, EQ_OPTS)); add(nm + '_r' + d, raster(playerTris(posed(body, rm, 2 * rm.frames / PLY_FRAMES), true, parts, Wp), texAll, yawFor(d, 0), ps0, false, EQ_OPTS)); }
      console.log('  equip', L1, lk[0], 'group', Wp.group, 'run', RUN_MOTION[prov][Wp.group], 'stand', STAND_MOTION[prov][Wp.group]); });
    continue;
  }
  const runMot = plyMotion(PLY_RUN >= 0 ? PLY_RUN : RUN_MOTION[prov][group]);
  // standing pose: the weapon's stand motion (action slot 8)
  const idle = posed(body, plyMotion(PLY_IDLE >= 0 ? PLY_IDLE : STAND_MOTION[prov][group]), 0);
  // bodies are HEADLESS (2026-12-10d): the head is drawn by the appearance layers below (FULL_HEADS=1: old bodies)
  const bodyTris = b => playerTris(b, true, process.env.FULL_HEADS ? parts : []);
  const tris0 = bodyTris(idle);
  const ps = 4 * PLAYER_H / (raster(playerTris(idle, false), texAll, 0, 4).h - 4);
  if (CORE) for (let d = 0; d < PL_DIRS; d++) addPV(`pl_${L1}_${d}`, tris0, yawFor(d, 0), ps);
  // research aid: PLY_SCAN=a-b renders one 3/4 frame of each motion as scan_<index>
  if (process.env.PLY_SCAN) {
    const [a, b] = process.env.PLY_SCAN.split('-').map(Number);
    const nf = +(process.env.PLY_SCAN_FRAMES || 1);
    for (let i = a; i <= b; i++) { try { const mot = plyMotion(i); for (let k = 0; k < nf; k++) add(`scan_${String(i).padStart(3, '0')}${nf > 1 ? 'f' + k : ''}`, raster(playerTris(posed(body, mot, nf > 1 ? mot.frames * k / nf : mot.frames * 0.3)), texAll, yawFor(+(process.env.PLY_SCAN_DIR || 2), 0), ps)); } catch (e) { } }
  }
  // run cycle: pl_<L>_<dir>_<frame>
  if (CORE) for (let fr = 0; fr < PLY_FRAMES; fr++) {
    const tris = bodyTris(posed(body, runMot, fr * runMot.frames / PLY_FRAMES));
    for (let d = 0; d < PL_DIRS; d++) addPV(`pl_${L1}_${d}_${fr}`, tris, yawFor(d, 0), ps);
  }
  // barrier overlays: only the shield's visible pixels, same anchor as the body frame
  if (BARR) {
    const runPoses = []; for (let fr = 0; fr < PLY_FRAMES; fr++) runPoses.push(posed(body, runMot, fr * runMot.frames / PLY_FRAMES));
    for (const [bk, type, joint, sc, glow] of BARRIER_LOOKS) {
      if (process.env.BARRIER_ONLY && bk !== process.env.BARRIER_ONLY) continue;
      const sh = shieldModel(type);
      const withBarrier = b => {
        const mats = nodeMatrices(b);
        const vglow = t => { if (!t.vc) return null; const c = [0, 1, 2].map(k => (t.vc[0][k] + t.vc[1][k] + t.vc[2][k]) / 3); return c; };
    const bsc = PSO_PROPORTIONS && !glow ? 1 : sc * (BARRIER_UNIFORM ? WEAPON_PS_REF / ps : 1);   // Red Ring (glow) keeps its effect size   // one on-screen size on every class (like equip weapons)
    const bt = xjTris(sh.c, R.mul(mats[joint], S(bsc, bsc, bsc)), { vcol: ITEM_VCOL }).map(t => { const tx = sh.tex[Math.min(t.tex, sh.tex.length - 1)]; return { ...t, ov: 1, tex: -1, txo: tx, ...(glow || t.add ? { glow: glow || vglow(t) || [255, 90, 70] } : {}) }; });
        return playerTris(b).concat(bt.map(t => ({ ...t, tex: texIndexOf(t.txo) })));
      };
      // all 8 facings, same poses as the body frames (the body is no longer mirrored for dirs 5-7)
      for (let d = 0; d <= 7; d++) add(`br_${bk}_${L1}_${d}`, raster(withBarrier(idle), texAll, yawFor(d, 0), ps, true));
      for (let fr = 0; fr < PLY_FRAMES; fr++) {
        const tris = withBarrier(runPoses[fr]);
        for (let d = 0; d <= 7; d++) add(`br_${bk}_${L1}_${d}_${fr}`, raster(tris, texAll, yawFor(d, 0), ps, true));
      }
    }
  }
  // class-select set, BIG x the size: plbig_<L>_<dir> (standing) and plbig_<L>_<dir>_<frame>
  const BIG = +(process.env.BIG || 1.45);
  if (CORE) for (let d = 0; d < PL_DIRS; d++) addPV(`plbig_${L1}_${d}`, tris0, yawFor(d, 0), ps * BIG);
  if (CORE) for (let fr = 0; fr < PLY_FRAMES; fr++) {
    const tris = bodyTris(posed(body, runMot, fr * runMot.frames / PLY_FRAMES));
    for (let d = 0; d < PL_DIRS; d++) addPV(`plbig_${L1}_${d}_${fr}`, tris, yawFor(d, 0), ps * BIG);
  }
  // APPEARANCE LAYERS (2026-12-10d, user: PSO heads / hairstyles / faces / skin tones). Overlays over the headless body,
  // depth-tested against body + weapon (raster ov mode, anchored like the body, box on the SS grid). The game draws
  // body -> face layer -> hair layer (-> barrier). Every pose / facing / size of the body gets one per layer:
  //   humans / newmans: hf_<L>_<d>[_<f>] = the head mesh (hed00): 20 variants = face 1-5 x skin a-d (v = face*4 + skin);
  //                     hh_<L>_<NN>_<d>[_<f>] = hairstyle NN (hai + cap NN), drawn against the head: costume variants
  //                     (hats follow the costume, like PSO) + the hair-color ramp
  //   androids:         hd_<L>_<NN>_<d>[_<f>] = head NN (hed NN): body-color variants (head textures follow it)
  // big (class select / previews): hfbig_ / hhbig_ / hdbig_ with the same suffixes.
  if (!process.env.FULL_HEADS && !process.env.NO_HEADS) {
    const nn = i => String(i).padStart(2, '0');
    const part = (file, list, ov) => { const f = path.join(DVD, `pl${L1}${file}.nj`); return fs.existsSync(f) ? { c: chunk(fs.readFileSync(f), 'NJCM'), tl: partTextures(L1, list, archive) || archive, ov } : null; };
    const human = fs.existsSync(path.join(DVD, `pl${L1}hai00.nj`));
    // crop a set of overlay renders (variants) to one shared box, keeping the anchor
    const cropAll = rs => {
      let x0 = 1e9, y0 = 1e9, x1 = -1, y1 = -1;
      for (const r of rs) for (let y = 0; y < r.h; y++) for (let x = 0; x < r.w; x++) if (r.px[(y * r.w + x) * 4 + 3]) { x0 = Math.min(x0, x); x1 = Math.max(x1, x); y0 = Math.min(y0, y); y1 = Math.max(y1, y); }
      const r0 = rs[0];
      if (x1 < 0) return { w: 1, h: 1, px: new Uint8Array(4), ax: 0, ay: 0 };
      const w = x1 - x0 + 1, h = y1 - y0 + 1;
      const cut = r => { const px = new Uint8Array(w * h * 4); for (let y = 0; y < h; y++) px.set(r.px.subarray(((y + y0) * r.w + x0) * 4, ((y + y0) * r.w + x0 + w) * 4), y * w * 4); return px; };
      const out = { w, h, px: cut(r0), ax: r0.ax - x0, ay: r0.ay - y0 };
      if (r0.hm) { out.hm = new Uint8Array(w * h); for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) out.hm[y * w + x] = r0.hm[(y + y0) * r0.w + x + x0]; }
      if (rs.length > 1) out.vpx = rs.slice(1).map(cut);
      return out;
    };
    const texFor = m => m && m.size ? texAll.map(tx => m.get(tx) || tx) : texAll;
    // one overlay sprite in every variant (maps[0] = the base render)
    const addOv = (name, tris, yaw, sc, maps, labels) => {
      const r = cropAll(maps.map(m => raster(tris, texFor(m), yaw, sc, true, { nocrop: true })));
      if (maps.length > 1) r.vlabels = labels;
      add(name, r);
    };
    const poses = [['', idle]]; for (let fr = 0; fr < PLY_FRAMES; fr++) poses.push(['_' + fr, posed(body, runMot, fr * runMot.frames / PLY_FRAMES)]);
    const sizes = [['', ps], ['big', ps * BIG]];
    const layer = (pre, P, maps, labels) => { if (!CORE) return; for (const [ps_, pose] of poses) { const tris = playerTris(pose, true, P); for (const [sz, sc] of sizes) for (let d = 0; d < PL_DIRS; d++) addOv(pre(sz) + '_' + d + ps_, tris, yawFor(d, 0), sc, maps, labels); } };
    if (human) {
      // face layer: head mesh in front of body / weapon; variant v = face f (0-4) * 4 + skin s (a-d)
      const fm = [], fl = [];   // PSO renaming: face digit + skin letter (ears keep 00, take the skin)
      for (let f = 1; f <= 5; f++) for (const sk of 'abcd') { fm.push(CV.face(f, sk)); fl.push(`Face ${f} skin ${'abcd'.indexOf(sk) + 1}`); }
      layer(sz => `hf${sz}_${L1}`, [part('hed00', 'head_00', 1)].filter(Boolean), fm, fl);
      // hair layers: hairstyle h in front of body, weapon AND head; costume variants only if a hat texture changes with it
      const styles = []; for (let h = 0; h < 10; h++) styles.push([part('hed00', 'head_00', 0), part('hai' + nn(h), 'hair_' + nn(h), 1), part('cap' + nn(h), 'hair_' + nn(h), 1)].filter(Boolean));
      const hairTex = new Set(); for (const P of styles) for (const p of P.slice(1)) for (const tx of p.tl) if (tx) hairTex.add(tx);
      const varies = CV.full.some(m => [...hairTex].some(tx => m.has(tx)));   // hats follow the outfit (PSO: costume number on every b texture)
      for (let h = 0; h < 10; h++) layer(sz => `hh${sz}_${L1}_${nn(h)}`, styles[h], varies ? CV.full : [null], CV.full.map((_, i) => `Costume ${i + 1}`));
      console.log('  heads', L1, 'faces x skins', fm.length, 'hairstyles 10', varies ? '(hats follow the costume)' : '');
    } else {
      for (let h = 0; h < 5; h++) layer(sz => `hd${sz}_${L1}_${nn(h)}`, [part('hed' + nn(h), 'head_' + nn(h), 1)].filter(Boolean), CV.full, CV.labels);
      console.log('  heads', L1, 'android heads 5 x', CV.full.length, 'body colors');
    }
    // EQUIP PACKS (--packs, 2026-12-10, equipable weapons): assets/eq_<L>.dat, same format as sprites.dat. The game opens
    // the class's pack at run start and reads blocks of it when a look is equipped (gfx_pack_*). Per POSE SET (the hold
    // groups of the class's looks; groups whose stand + run clips are the same share one, named by the first group):
    //   qp_<L>_<g>_<d>[_<f>]          headless body WITHOUT a weapon (body colour variants, like pl_)
    //   qf_<L>_<g>_<d>[_<f>]          face layer, qh_<L>_<g>_<NN>_<d>[_<f>] hairstyle NN; androids qd_<L>_<g>_<NN>_... heads
    //   qr_<bk>_<L>_<g>_<d>[_<f>]     barrier overlays (BARRIER_LOOKS)
    // and per look: qw_<key>_<L>_<d>[_<f>] = the weapon's visible pixels (against body + head 00), drawn after the layers.
    // The layers are depth-tested against the body only (no weapon). Small size only (no class-select set).
    if (PACK) {
      const pack = [], prevSink = sink; sink = pack;
      const looks = EQUIP_LOOKS.map((lk, i) => [lk, i]).filter(([lk]) => lookFor(lk, L1));
      const pkey = g => STAND_MOTION[prov][g] + '_' + RUN_MOTION[prov][g], poseOf = {}, sets = [];
      for (const [lk] of looks) { const g = LOOK_PMT(lk).anim; if (!(pkey(g) in poseOf)) { poseOf[pkey(g)] = g; sets.push(g); } }
      const posesFor = g => { const sm = plyMotion(STAND_MOTION[prov][g]), rm = plyMotion(RUN_MOTION[prov][g]); const o = [['', posed(body, sm, 0)]];
        for (let fr = 0; fr < PLY_FRAMES; fr++) o.push(['_' + fr, posed(body, rm, fr * rm.frames / PLY_FRAMES)]); return o; };
      for (const g of sets) {
        if (process.env.PACK_SETS && !process.env.PACK_SETS.split(',').includes(String(g))) continue;
        const gp = posesFor(g);
        for (const [sf, pose] of gp) { const tris = playerTris(pose, false, []); for (let d = 0; d < PL_DIRS; d++) addPV(`qp_${L1}_${g}_${d}${sf}`, tris, yawFor(d, 0), ps); }
        const ql = (pre, P, maps, labels) => { for (const [sf, pose] of gp) { const tris = playerTris(pose, false, P); for (let d = 0; d < PL_DIRS; d++) addOv(pre + '_' + d + sf, tris, yawFor(d, 0), ps, maps, labels); } };
        if (human) {
          const fm = [], fl = []; for (let f = 1; f <= 5; f++) for (const sk of 'abcd') { fm.push(CV.face(f, sk)); fl.push(`Face ${f} skin ${'abcd'.indexOf(sk) + 1}`); }
          ql(`qf_${L1}_${g}`, [part('hed00', 'head_00', 1)].filter(Boolean), fm, fl);
          const styles = []; for (let h = 0; h < 10; h++) styles.push([part('hed00', 'head_00', 0), part('hai' + nn(h), 'hair_' + nn(h), 1), part('cap' + nn(h), 'hair_' + nn(h), 1)].filter(Boolean));
          const hairTex = new Set(); for (const P of styles) for (const p of P.slice(1)) for (const tx of p.tl) if (tx) hairTex.add(tx);
          const varies = CV.full.some(m => [...hairTex].some(tx => m.has(tx)));
          for (let h = 0; h < 10; h++) ql(`qh_${L1}_${g}_${nn(h)}`, styles[h], varies ? CV.full : [null], CV.full.map((_, i) => `Costume ${i + 1}`));
        } else for (let h = 0; h < 5; h++) ql(`qd_${L1}_${g}_${nn(h)}`, [part('hed' + nn(h), 'head_' + nn(h), 1)].filter(Boolean), CV.full, CV.labels);
        if (!process.env.NO_BARRIERS) for (const [bk, type, joint, sc, glow] of BARRIER_LOOKS) {
          const sh = shieldModel(type);
          for (const [sf, pose] of gp) {
            const mats = nodeMatrices(pose), bsc = PSO_PROPORTIONS && !glow ? 1 : sc;
            const vglow = t => t.vc ? [0, 1, 2].map(k => (t.vc[0][k] + t.vc[1][k] + t.vc[2][k]) / 3) : null;
            const bt = xjTris(sh.c, R.mul(mats[joint], S(bsc, bsc, bsc)), { vcol: ITEM_VCOL }).map(t => { const tx = sh.tex[Math.min(t.tex, sh.tex.length - 1)]; return { ...t, ov: 1, tex: texIndexOf(tx), ...(glow || t.add ? { glow: glow || vglow(t) || [255, 90, 70] } : {}) }; });
            const tris = playerTris(pose, false).concat(bt);
            for (let d = 0; d < PL_DIRS; d++) add(`qr_${bk}_${L1}_${g}_${d}${sf}`, raster(tris, texAll, yawFor(d, 0), ps, true));
          }
        }
        console.log('  pack', L1, 'pose set', g, 'stand', STAND_MOTION[prov][g], 'run', RUN_MOTION[prov][g]);
      }
      for (const [lk] of looks) {
        const Wp = weaponSpec(lk);
        if (process.env.PACK_SETS && !process.env.PACK_SETS.split(',').includes(String(poseOf[pkey(Wp.group)]))) continue;
        for (const [sf, pose] of posesFor(Wp.group)) {
          const zb = +(process.env['EQ_FRONT_' + lk[0]] ?? EQ_FRONT[lk[0]] ?? 0);
          const tris = playerTris(pose, true, parts, Wp).map(t => t.wpn ? { ...t, ov: 1, ...(zb ? { zb } : {}) } : t);
          for (let d = 0; d < PL_DIRS; d++) add(`qw_${lk[0]}_${L1}_${d}${sf}`, raster(tris, texAll, yawFor(d, 0), ps, true, EQ_OPTS));
        }
      }
      packs.push({ L1, pack, poses: looks.map(([lk, i]) => [i, poseOf[pkey(LOOK_PMT(lk).anim)]]) });
      sink = prevSink;
      console.log('  pack', L1, pack.length, 'sprites,', sets.length, 'pose sets');
    }
  }
  // APPEAR_SCAN=1 (research, 2026-12-10): every PSO head option of the class, standing, class-select size x2:
  //   humans / newmans: app_<L>_hair<NN> (hai + cap NN, hair_NN textures), app_<L>_face<F><s> (face F 1-5, skin a-d)
  //   androids: app_<L>_head<NN> (hed NN, head_NN textures)
  if (process.env.APPEAR_SCAN) {
    const l = L1.toLowerCase(), names = decompList(`player_pl${l}_archive_texture_names`) || [], ix = new Map(names.map((n, i) => [n, i]));
    const part = (file, list) => { const f = path.join(DVD, `pl${L1}${file}.nj`); return fs.existsSync(f) ? { c: chunk(fs.readFileSync(f), 'NJCM'), tl: partTextures(L1, list, archive) || archive } : null; };
    const sc = ps * BIG * 2 * +(process.env.APPEAR_ZOOM || 1), yaw = yawFor(+(process.env.APPEAR_DIR || 1), 0);
    const nn = i => String(i).padStart(2, '0');
    if (fs.existsSync(path.join(DVD, `pl${L1}hai00.nj`))) {
      for (let h = 0; h < 10; h++) add(`app_${L1}_hair${nn(h)}`, raster(playerTris(idle, true, [part('hed00', 'head_00'), part('hai' + nn(h), 'hair_' + nn(h)), part('cap' + nn(h), 'hair_' + nn(h))].filter(Boolean)), texAll, yaw, sc));
      const tris = playerTris(idle);
      const fre = new RegExp(`^pxt${L1}f_(\\d\\d)([a-z])_`);
      for (let f = 1; f <= 5; f++) for (const sk of 'abcd') {
        const m = new Map();
        for (const n of names) { const q = n.match(fre); if (!q) continue; const alt = n.replace(fre, `pxt${L1}f_0${f}${sk}_`); if (ix.has(alt)) m.set(archive[ix.get(n)], archive[ix.get(alt)]); }
        add(`app_${L1}_face${f}${sk}`, raster(tris, texAll.map(tx => m.get(tx) || tx), yaw, sc));
      }
    } else for (let h = 0; h < 5; h++) add(`app_${L1}_head${nn(h)}`, raster(playerTris(idle, true, [part('hed' + nn(h), 'head_' + nn(h))].filter(Boolean)), texAll, yaw, sc));
  }
  console.log('player', L1, 'run motion', PLY_RUN >= 0 ? PLY_RUN : RUN_MOTION[prov][group], runMot.frames, 'frames,', tris0.length, 'tris');
}

// ground drop boxes, PSO's own (item.bml; TItemLoad::get_drop_model: model index + 2, texlist = the
// bml's first texture set, gun_bullet.xvm): ixm_box03 = tool (green), ixm_box05 = rare (red).
// PSO spins them around Y (rotation_y += 0x200 per frame): box_<kind>_<frame>, BOX_FRAMES over a turn.
const BOX_FRAMES = 16;
if (want('box')) {
  const files = bmlRead(fs.readFileSync(path.join(DVD, 'item.bml')));
  const tex = R.decodeXVM(files['gun_bullet.xvm']);
  for (const [kind, model, h] of (process.env.BOX_ALL ? [1, 2, 3, 4, 5, 6].map(i => ['b' + i, 'ixm_box0' + i + '.xj', 20]) : [['tool', 'ixm_box03.xj', 20], ['rare', 'ixm_box05.xj', 26], ['meseta', 'ixm_box04.xj', 14], ['cell', 'ixm_box06.xj', 22]])) {
    const tris = xjTris(chunk(files[model], 'NJCM')).map(t => ({ ...t, tex: Math.max(0, Math.min(t.tex, tex.length - 1)), alpha: false }));
    const scale = 4 * h / (raster(tris, tex, 0, 4).h - 4);
    for (let f = 0; f < BOX_FRAMES; f++) add(`box_${kind}_${f}`, raster(tris, tex, f * 2 * Math.PI / BOX_FRAMES, scale));
  }
  console.log('drop boxes', tex.length, 'tex');
}
// breakable field boxes: the Forest's own crate (gsl_forest01 fe_obj_hako01_hahen02.bml: fs_obj_hako01.xj,
// textures fs_obj_hako01_n.xvm). fbox_n_<angle> = 4 resting angles, so a field of them does not look stamped.
if (want('fbox')) {
  const files = bmlRead(gslFile('gsl_forest01.gsl', 'fe_obj_hako01_hahen02.bml'));
  const tex = R.decodeXVM(gslFile('gsl_forest01.gsl', 'fs_obj_hako01_n.xvm'));
  const tris = xjTris(chunk(files['fs_obj_hako01.xj'], 'NJCM')).filter(t => !t.alpha).map(   // alpha strips = its baked floor shadow
    t => ({ ...t, tex: Math.max(0, Math.min(t.tex, tex.length - 1)), alpha: false }));
  const scale = 4 * 45 / (raster(tris, tex, 0, 4).h - 4);   // 45 px tall (was 30; user: 50% larger 2026-12-05)
  for (let f = 0; f < 4; f++) add(`fbox_n_${f}`, raster(tris, tex, 0.35 + f * 0.4, scale));
  // fbox_a_<angle>: the same crate in PSO's other Forest texture set (fs_obj_hako01_a: olive panels, teal frame, cyan
  // edge lights), a cosmetic variant mixed into the field (user 2026-12-09)
  const ta = R.decodeXVM(gslFile('gsl_forest01.gsl', 'fs_obj_hako01_a.xvm'));
  for (let f = 0; f < 4; f++) add(`fbox_a_${f}`, raster(tris, ta, 0.35 + f * 0.4, scale));
  console.log('field box', tris.length, 'tris', tex.length, 'tex');
  // fbox_r_<angle> / fbox_s_<angle>: the Ruins' own crate (gsl_ancient01 bm_o_container_ancient.bml: fe_obj_o_container.xj,
  // glyph-panel cube), r = its bml texture set (cyan glyphs), s = fe_obj_o_container_r.xvm (user 2026-12-18)
  {
    const rf = bmlRead(gslFile('gsl_ancient01.gsl', 'bm_o_container_ancient.bml'));
    const sets = [['r', R.decodeXVM(rf['fe_obj_o_container.xvm'])], ['s', R.decodeXVM(gslFile('gsl_ancient01.gsl', 'fe_obj_o_container_r.xvm'))]];
    const rt0 = xjTris(chunk(rf['fe_obj_o_container.xj'], 'NJCM')), ry0 = Math.min(...rt0.flatMap(t => t.p.map(v => v[1])));
    // its glyph edge strips are alpha-flagged (keep them); only the flat alpha plane on the floor = baked shadow (dropped)
    const rt = rt0.filter(t => !(t.alpha && t.p.every(v => Math.abs(v[1] - ry0) < 0.5))).map(t => ({ ...t, tex: Math.max(0, Math.min(t.tex, sets[0][1].length - 1)), alpha: false, ...(t.alpha ? { glow: true } : {}) }));   // edge strips glow (additive in PSO)
    const rs = 4 * 45 / (raster(rt, sets[0][1], 0, 4).h - 4);   // same height as the Forest crate
    for (const [k, tx] of sets) for (let f = 0; f < 4; f++) add(`fbox_${k}_${f}`, raster(rt, tx, 0.35 + f * 0.4, rs));
    console.log('ruins box', rt.length, 'tris', sets.map(s => s[1].length).join('/'), 'tex');
  }
  if (process.env.FBOX_SCAN) {   // research: the rail container (fe_obj_hako_ido)
    const rf = bmlRead(gslFile('gsl_forest01.gsl', 'fe_obj_hako_i_rail.bml')), ti = R.decodeXVM(gslFile('gsl_forest01.gsl', 'obj_containerido.xvm'));
    for (const k of ['fe_obj_hako_ido.xj', 'fe_obj_hako_i_rail.xj']) { const t = xjTris(chunk(rf[k], 'NJCM')).map(q => ({ ...q, tex: Math.max(0, Math.min(q.tex, ti.length - 1)), alpha: false })); add('fscan_' + k.slice(11, 16), raster(t, ti, 0.6, 1.5)); }
  }
}

// Forest scenery obstacles (user 2026-12-09): PSO Forest objects (gsl archives) and props cut from the Forest map
// meshes (n.rel static entries, tools/mapobj.js; research sheets: tools/mapscan.js / mapone.js). Each comes out at a
// fixed width in px, origin = the centre of its footprint (the game's collision ellipse, src/props.h).
// prop_<key>_<v> = resting angle v. The baked list (props.json) feeds tools/ground.js (placement + ground shadows).
const PROP_DEFS = [
  // key        source                                                                 width px  angles  collide (0 = decoration)
  ['tank',      { gsl: 'gsl_forest01.gsl', bml: 'fs_obj_tank.bml', model: 'fs_obj_tank.xj', xvm: 'fs_obj_tank.xvm' },        96, [0.4, 1.3], 1],
  ['monument',  { gsl: 'gsl_forest02.gsl', bml: 'bm_fs_obj_o_monument01.bml', model: 'fs_obj_o_monument01.xj', cap: 1 },              84, [0.5], 1],
  ['container', { gsl: 'gsl_forest01.gsl', bml: 'fe_obj_hako_i_rail.bml', model: 'fe_obj_hako_ido.xj', xvm: 'obj_containerido.xvm' }, 92, [0.35, 1.1], 1],
  ['pillara',   { map: 'map_forest02', s: 4, k: 48, oct: 1, top: [4, 36], tops: [0, 2] },                                                                    88, [0, 1.6], 1],
  ['pillarb',   { map: 'map_forest02', s: 4, k: 49, oct: 1, top: [4, 36], tops: [1, 1], leafThin: 0.7 },                                                                   96, [0, 2.2], 1],
  ['pillarc',   { map: 'map_forest02', s: 4, k: 50, oct: 1, top: [4, 37], tops: [1], leafThin: 0.7 },                                                                   112, [0.8], 1],
  ['rocka',     { map: 'map_forest01', s: 2, k: 27 },                                                                     90, [0], 1],
  ['rockb',     { map: 'map_forest01', s: 11, k: 15 },                                                                   110, [0.6], 1],
  // 0.9.7: rockc was s12 k5 (a flat slab, looked awkward; user); ROCKC=s:k tries others
  ['rockc',     { map: 'map_forest01', s: +(process.env.ROCKC || '11:9').split(':')[0], k: +(process.env.ROCKC || '11:9').split(':')[1] }, 124, [+(process.env.ROCKC_YAW || 4.2)], 1],
];
// src.top = [section, entry]: the stump's cap (a separate map piece right over it, user 2026-12-10). src.tops[v] per
// variant: 0 = bare, 1 = that leafy cap, 2 = a cut top with tree rings (PSO has no such texture: a lid fanned over the
// trunk's open top edge, ringTexture() in the bark's colours; user 2026-12-10: tall trunks leafy, of the short stumps one bare + one ringed).
// Placed in world space (section offsets), centred and scaled on the stump alone. src.leafThin: the trunk under a leafy
// cap squeezed toward its axis (every side of the octagon that much narrower; user 2026-12-10: 30% thinner), the cap
// and the sprite's scale as before; the collision footprint follows the thin trunk.
function ringTexture(bark) {   // bark = the trunk's own PSO texture: its grain, dirt and moss are mixed in so the cut blends
  const N = 128, px = new Uint8Array(N * N * 4); let sd = 7;
  const rn = () => { sd = (sd * 1103515245 + 12345) & 0x7fffffff; return sd / 0x7fffffff; };
  const wob = [...Array(6)].map(() => [rn() * 6.28, 0.012 + rn() * 0.02, 2 + Math.floor(rn() * 4)]);
  for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {
    const dx = (x + 0.5) / N * 2 - 1, dy = (y + 0.5) / N * 2 - 1, a = Math.atan2(dy, dx);
    let r = Math.hypot(dx, dy); for (const [ph, am, f] of wob) r += Math.sin(a * f + ph) * am * r;
    const ring = Math.pow(0.5 + 0.5 * Math.cos(r * 2 * Math.PI * 8.5), 3), grain = 0.9 + 0.1 * Math.sin(a * 40 + r * 30);
    // the bark sampled in polar coordinates (radius -> u, angle -> v): its streaks run around the rings as grain and dirt
    const bv = Math.abs(a) / Math.PI * 0.999, bu = Math.min(0.99, r) * 0.6;   // bark streaks run vertically: u = radius makes them rings
    const bk = (((bv % 1) * bark.h | 0) * bark.w + (bu * bark.w | 0)) * 4, b = [bark.px[bk], bark.px[bk + 1], bark.px[bk + 2]];
    const bl = Math.min(1.5, (b[0] + b[1] + b[2]) / 3 / 100);
    let c = [118 - 22 * r, 92 - 20 * r, 62 - 14 * r].map(v => v * grain * (1 - 0.4 * ring) * (0.65 + 0.35 * bl));
    c = c.map((v, k) => v * 0.78 + b[k] * 0.22 * 0.8);                       // a little of the bark's colour (moss, dirt)
    if (r < 0.05) c = c.map(v => v * 0.75);                                  // pith
    if (Math.abs(a - 0.9) < 0.03 * (1.2 - r) && r > 0.15 && r < 0.8) c = c.map(v => v * 0.6);   // a drying crack
    if (r > 0.8) { const t = Math.min(1, (r - 0.8) / 0.08); c = c.map((v, k) => v + (b[k] * 0.85 - v) * t); }   // the bark itself at the rim
    const o = (y * N + x) * 4; px[o] = c[0]; px[o + 1] = c[1]; px[o + 2] = c[2]; px[o + 3] = 255;
  }
  return { w: N, h: N, px };
}
// 4-sided trunk -> 8-sided (user 2026-12-10: the square trees looked silly): every triangle split in 4 (edge midpoints,
// uv interpolated), then each new point pushed out to the trunk's corner radius at its height, so the face middles
// become the octagon's other 4 corners. Shared edges split the same way: no cracks.
function octTrunk(tris) {
  const ys = [...new Set(tris.flatMap(t => t.p.map(v => Math.round(v[1]))))].sort((a, b) => a - b);
  const rings = []; for (const y of ys) { const r = rings[rings.length - 1]; if (r && y - r.y1 < 6) r.y1 = y; else rings.push({ y0: y, y1: y }); }
  for (const r of rings) {   // centre + mean corner radius of each ring
    const vs = []; for (const t of tris) for (const v of t.p) if (v[1] >= r.y0 - 0.6 && v[1] <= r.y1 + 0.6) vs.push(v);
    r.cx = vs.reduce((a, v) => a + v[0], 0) / vs.length; r.cz = vs.reduce((a, v) => a + v[2], 0) / vs.length; r.y = vs.reduce((a, v) => a + v[1], 0) / vs.length;
    r.R = vs.reduce((a, v) => a + Math.hypot(v[0] - r.cx, v[2] - r.cz), 0) / vs.length;
  }
  const at = y => { let i = 0; while (i < rings.length - 2 && y > rings[i + 1].y) i++; const a = rings[i], b = rings[Math.min(i + 1, rings.length - 1)];
    const t = b === a ? 0 : Math.max(0, Math.min(1, (y - a.y) / (b.y - a.y))); return [a.cx + (b.cx - a.cx) * t, a.cz + (b.cz - a.cz) * t, a.R + (b.R - a.R) * t]; };
  const push = v => { const [cx, cz, R] = at(v[1]), dx = v[0] - cx, dz = v[2] - cz, d = Math.hypot(dx, dz) || 1, k = Math.max(d, R * 0.97) / d; return [cx + dx * k, v[1], cz + dz * k]; };
  const mid = (a, b) => a.map((x, i) => (x + b[i]) / 2), muv = (a, b) => a && b ? [(a[0] + b[0]) / 2, (a[1] + b[1]) / 2] : null;
  const out = [];
  for (const t of tris) {
    const [A, B, C] = t.p, [a, b, c] = t.uv, AB = push(mid(A, B)), BC = push(mid(B, C)), CA = push(mid(C, A)), ab = muv(a, b), bc = muv(b, c), ca = muv(c, a);
    for (const [p, uv] of [[[A, AB, CA], [a, ab, ca]], [[AB, B, BC], [ab, b, bc]], [[CA, BC, C], [ca, bc, c]], [[AB, BC, CA], [ab, bc, ca]]]) out.push({ ...t, p, uv });
  }
  return out;
}
// the Forest monument ends flat in PSO's data (no top piece in any archive). User 2026-12-10: its own base, shrunk to
// the pillar's width (no overhang), sits on top as the crown: the base = every solid triangle under BASE_TOP units,
// scaled uniformly so its widest ring matches the pillar's top ring, then lifted onto the pillar. (Tried and dropped
// the same day: a made-up slab + roof + red crystal; the crown turned 60 degrees with the orange glyph glow on it.)
function monumentCap(tris) {
  const BASE_TOP = 9.5, solid = tris.filter(t => !t.alpha);
  let top = -1e9; for (const t of solid) for (const v of t.p) top = Math.max(top, v[1]);
  const base = solid.filter(t => Math.max(...t.p.map(v => v[1])) <= BASE_TOP);
  const rimR = ts => Math.max(...ts.flatMap(t => t.p.map(v => Math.hypot(v[0], v[2]))));
  const pillarR = Math.max(...solid.flatMap(t => t.p.filter(v => v[1] > top - 1).map(v => Math.hypot(v[0], v[2])))), k = pillarR / rimR(base);
  let lo = 1e9; for (const t of base) for (const v of t.p) lo = Math.min(lo, v[1]);
  return base.map(t => ({ ...t, p: t.p.map(v => [v[0] * k, top - 0.3 + (v[1] - lo) * k, v[2] * k]) }));
}
function ringLid(main, texIndex) {
  let top = -1e9; for (const t of main) for (const v of t.p) top = Math.max(top, v[1]);
  const seen = new Map(); for (const t of main) for (const v of t.p) if (v[1] >= top - 3) seen.set(v.map(q => q.toFixed(2)).join(), v);
  const rim = [...seen.values()], c = [0, 1, 2].map(k => rim.reduce((a, v) => a + v[k], 0) / rim.length);
  rim.sort((a, b) => Math.atan2(a[2] - c[2], a[0] - c[0]) - Math.atan2(b[2] - c[2], b[0] - c[0]));
  const R = Math.max(...rim.map(v => Math.hypot(v[0] - c[0], v[2] - c[2]))), uv = v => [0.5 + (v[0] - c[0]) / (2 * R), 0.5 + (v[2] - c[2]) / (2 * R)];
  return rim.map((v, i) => { const w = rim[(i + 1) % rim.length]; return { p: [c, v, w], uv: [uv(c), uv(v), uv(w)], tex: texIndex, alpha: false, add: false, dif: null }; });
}
function propMesh(src, withTop) {
  const mapObj = require('./mapobj.js');
  let tris, tex, main, thin;
  if (src.map) {
    const b = fs.readFileSync(path.join(DVD, 'scene', src.map + 'n.rel')); tex = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', src.map + '.xvm')));
    const so = b.readUInt32LE(L.relRoot(b) + 16);
    const piece = (s, k) => { const o = so + s * 0x34, e = b.readUInt32LE(o + 32) + k * 16;
      return mapObj.tris(b, b.readUInt32LE(e), [1, 0, 0, b.readFloatLE(o + 4), 0, 1, 0, b.readFloatLE(o + 8), 0, 0, 1, b.readFloatLE(o + 12), 0, 0, 0, 1]); };
    tris = main = src.oct ? octTrunk(piece(src.s, src.k)) : piece(src.s, src.k);
    if (withTop === 2) { const cnt = {}; for (const t of main) cnt[t.tex] = (cnt[t.tex] || 0) + 1;
      const barkTex = tex[+Object.keys(cnt).sort((x, y) => cnt[y] - cnt[x])[0]] || tex[0];
      tex = tex.concat([ringTexture(barkTex)]); tris = tris.concat(ringLid(main, tex.length - 1)); }
    if (withTop === 1 && src.top) {   // the cap centred over the stump (in the map some sit off to one side, over two trunks)
      const cap = piece(src.top[0], src.top[1]), box = ts => { const a = [1e9, -1e9, 1e9, -1e9]; for (const t of ts) for (const v of t.p) { a[0] = Math.min(a[0], v[0]); a[1] = Math.max(a[1], v[0]); a[2] = Math.min(a[2], v[2]); a[3] = Math.max(a[3], v[2]); } return a; };
      const mb = box(main), cb = box(cap), dx = (mb[0] + mb[1] - cb[0] - cb[1]) / 2, dz = (mb[2] + mb[3] - cb[2] - cb[3]) / 2;
      if (src.leafThin) { const k = src.leafThin, ax = (mb[0] + mb[1]) / 2, az = (mb[2] + mb[3]) / 2;
        tris = thin = main.map(t => ({ ...t, p: t.p.map(v => [ax + (v[0] - ax) * k, v[1], az + (v[2] - az) * k]) })); }
      let mTop = -1e9, cLo = 1e9; for (const t of main) for (const v of t.p) mTop = Math.max(mTop, v[1]); for (const t of cap) for (const v of t.p) cLo = Math.min(cLo, v[1]);
      const dy = mTop - 12 - cLo;   // seated like the map: the cap starts ~12 units under the trunk top
      tris = tris.concat(cap.map(t => ({ ...t, p: t.p.map(v => [v[0] + dx, v[1] + dy, v[2] + dz]) })));
    }
  } else {
    const files = bmlRead(gslFile(src.gsl, src.bml));
    tex = R.decodeXVM(src.xvm ? gslFile(src.gsl, src.xvm) : files[Object.keys(files).find(k => k.endsWith('.xvm'))]);
    tris = mapObj.tris(chunk(files[src.model], 'NJCM'), 0);
    if (src.cap) tris = tris.concat(monumentCap(tris));
    // additive strips (blend dst 1) are LIGHT in PSO: the monument's glyph band (tex 3 is 78% black) and its orange
    // strips. Drawn as plain texture they painted a black band round the pillar (user 2026-12-11); as texture-colour
    // light (like the MAGs' light parts) the black adds nothing and the red glyph glows on the stone behind it.
    tris = tris.map(t => t.add ? { ...t, glow: true } : t);
  }
  tris = tris.filter(t => !(t.alpha && t.p.every(v => v[1] < 0.6)))   // baked floor shadows (the game draws its own)
    .map(t => ({ ...t, tex: Math.max(0, Math.min(t.tex, tex.length - 1)) }));
  const lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
  for (const t of (main || tris)) for (const v of t.p) for (let k = 0; k < 3; k++) { lo[k] = Math.min(lo[k], v[k]); hi[k] = Math.max(hi[k], v[k]); }
  const cx = (lo[0] + hi[0]) / 2, cz = (lo[2] + hi[2]) / 2;
  const shift = t => ({ ...t, p: t.p.map(v => [v[0] - cx, v[1] - lo[1], v[2] - cz]) });
  return { tris: tris.map(shift), main: (main || tris).map(shift), foot: (thin || main || tris).map(shift), tex, h: hi[1] - lo[1] };
}
// footprint after the yaw: the lowest 35% of the model, its x / z extent (model units)
function propFoot(tris, yaw, h) {
  const c = Math.cos(yaw), sn = Math.sin(yaw); let x0 = 1e9, x1 = -1e9, z0 = 1e9, z1 = -1e9;
  for (const t of tris) for (const v of t.p) if (v[1] <= h * 0.35) { const x = c * v[0] + sn * v[2], z = -sn * v[0] + c * v[2]; x0 = Math.min(x0, x); x1 = Math.max(x1, x); z0 = Math.min(z0, z); z1 = Math.max(z1, z); }
  return { x0, x1, z0, z1 };
}
if (want('prop')) {
  const out = [];
  for (const [key, src, wpx, yaws, col] of PROP_DEFS) {
    const meshes = [0, 1, 2].map(mode => propMesh(src, mode));
    yaws.forEach((yaw, v) => {
      const m = meshes[src.tops ? src.tops[v] : 0];
      const f = propFoot(m.foot, yaw, m.h), full = propFoot(m.main, yaw, 1e9);   // size from the stump alone, collision from the (thinned) trunk
      const scale = wpx / (full.x1 - full.x0);
      const r = raster(m.tris, m.tex, yaw, scale);
      add(`prop_${key}_${v}`, r);
      // collision ellipse in world px: depth projects by sin(PITCH) on screen; centre offset from the anchor
      const k = Math.sin(PITCH);
      out.push({ name: `prop_${key}_${v}`, rx: Math.round((f.x1 - f.x0) * scale / 2 * 0.9), ry: Math.round((f.z1 - f.z0) * scale * k / 2 * 0.9),
                 ox: Math.round((f.x0 + f.x1) / 2 * scale), oy: Math.round((f.z0 + f.z1) / 2 * scale * k), w: r.w, h: r.h, ax: r.ax, ay: r.ay, col });
    });
  }
  // Ruins scenery kinds (sprites from the rprop job, sizes as baked 2026-12-15): appended, so the Forest / Mine kind
  // numbers stay; collision = the footprint by eye (monument pedestal, pod base, wreck heap)
  for (const [name, rx, ry, w, h, ax, ay] of [['rprop_monument_0', 50, 22, 126, 155, 63, 113], ['rprop_pods_0', 30, 14, 82, 77, 41, 49], ['rprop_pods_1', 27, 13, 74, 69, 37, 44],
    ['rprop_wreck_0', 28, 13, 73, 66, 35, 42], ['rprop_wreck_1', 25, 12, 66, 60, 33, 40]]) out.push({ name, rx, ry, ox: 0, oy: 0, w, h, ax, ay, col: 1 });
  if (!ONLY || ONLY.split(',').includes('prop')) {
    fs.writeFileSync(path.join(__dirname, 'props.json'), JSON.stringify(out, null, 1));
    fs.writeFileSync(path.join(__dirname, '..', 'src', 'props.h'), '// generated by tools/sprites.js (PROP_DEFS + the Ruins kinds): scenery sprites + their ground collision ellipse (world px)\n' +
      '// { sprite, rx, ry, ox, oy (ellipse centre from the anchor), collide }\n' +
      `#define NUM_PROP_KINDS ${out.length}\nstatic const struct { const char *spr; short rx, ry, ox, oy; char collide; } g_prop_kinds[NUM_PROP_KINDS] = {\n` +
      out.map(p => `    { "${p.name}", ${p.rx}, ${p.ry}, ${p.ox}, ${p.oy}, ${p.col} },`).join('\n') + '\n};\n');
  }
  console.log('props', out.map(p => `${p.name} ${p.w}x${p.h} r${p.rx}x${p.ry}`).join(', '));
}
// PSO's Forest boss warp (TObjWarpBoss, gsl_forest02 bm_obj_warpboss.bml): fs_obj_warp_dai = the floor slab + the frame
// floating over it. warp_base = the slab (under sprites), warp_top = the frame (drawn over everything). The red laser
// rings (fs_obj_warp_dai_beam*, animated) are drawn by the game (draw_portal) in the same chamfered-square shape.
if (want('warp')) {
  const files = bmlRead(gslFile('gsl_forest02.gsl', 'bm_obj_warpboss.bml'));
  const tex = R.decodeXVM(files['fs_obj_warp_dai_beam02.xvm']);
  const tris = require('./mapobj.js').tris(chunk(files['fs_obj_warp_dai.xj'], 'NJCM'), 0).map(t => ({ ...t, tex: Math.max(0, Math.min(t.tex, tex.length - 1)) }));
  const top = t => Math.max(...t.p.map(v => v[1])) > 12;
  const SC = +(process.env.WARP_SCALE || 2.8);   // px per unit: the 54-unit slab ~150 px wide (keep in sync with PORTAL_SCALE)
  add('warp_base', raster(tris.filter(t => !top(t)), tex, 0, SC));
  // warp_top = the frame's rim (machines + red edge), warp_roof = its solid centre plate (the roof), which the game
  // fades see-through while the player stands under it (user 2026-12-10: PSO's warp has its roof)
  const rim = t => { const c = [0, 2].map(k => t.p.reduce((a, v) => a + v[k], 0) / 3); return Math.max(Math.abs(c[0]), Math.abs(c[1])) > +(process.env.WARP_RIM || 17); };
  add('warp_top', raster(tris.filter(t => top(t) && rim(t)), tex, 0, SC));
  add('warp_roof', raster(tris.filter(t => top(t) && !rim(t)), tex, 0, SC));
  console.log('warp', tris.length, 'tris');
}

// PSO's player trap (TOMine.cpp TOMineTrap) uses bm_o_mine.bml fe_obj_o_zirai01 + de_obj_o_zirai01_light; rendered
// it is a flat four-spiked plate (a sliver edge-on, lava texture hides the core tint), so the game draws its
// traps in code instead (draw_trap: a spinning diamond with a colored core).
// research aid: TRAP_SCAN=1 renders every model in PSO's trap archive (bm_o_mine.bml) as tscan_<i>
if (process.env.TRAP_SCAN) {
  const files = bmlRead(gslFile('gsl_aforest01.gsl', 'bm_o_mine.bml'));
  Object.keys(files).filter(k => k.endsWith('.xj')).forEach((k, i) => {
    const tex = files[k.replace(/\.xj$/, '.xvm')] ? R.decodeXVM(files[k.replace(/\.xj$/, '.xvm')]) : [];
    const tris = xjTris(chunk(files[k], 'NJCM')).map(t => ({ ...t, tex: tex.length ? Math.max(0, Math.min(t.tex, tex.length - 1)) : -1, alpha: false, add: false }));
    console.log('trap model', i, k, tris.length, 'tris', tex.length, 'tex', tex.map(t => t.w + 'x' + t.h).join(' '));
    for (const yaw of [0, 0.6]) add(`tscan_${i}_${yaw ? 1 : 0}`, raster(tris, tex, yaw, +(process.env.TRAP_SCALE || 6)));
  });
}

// PC exe icon sources (0.9.7): node tools/sprites.js --only exeicon <out dir> -> raw RGBA (w, h, px) JSON files for
// tools/exeicon.js: PSO's red drop box rendered big (crisp at 256 px) and the 10 Section ID emblem textures
if (ONLY === 'exeicon') {
  const out = args[args.length - 1]; fs.mkdirSync(out, { recursive: true });
  const dump = (name, r) => fs.writeFileSync(path.join(out, name + '.json'), JSON.stringify({ w: r.w, h: r.h, px: Array.from(r.px) }));
  const files = bmlRead(fs.readFileSync(path.join(DVD, 'item.bml'))), tex = R.decodeXVM(files['gun_bullet.xvm']);
  const tris = xjTris(chunk(files['ixm_box05.xj'], 'NJCM')).map(t => ({ ...t, tex: Math.max(0, Math.min(t.tex, tex.length - 1)), alpha: false }));
  const H = +(process.env.ICON_BOX_H || 200), scale = 4 * H / (raster(tris, tex, 0, 4).h - 4);
  for (const [k, yaw] of [['a', 0.5], ['b', 0.9], ['c', Math.PI / 4]]) dump('box_' + k, raster(tris, tex, yaw, scale));
  const st = afsTextures('plAtex.afs'); for (let i = 0; i < 10; i++) dump('secid_' + i, st[st.length - 11 + i]);
  console.log('exeicon sources ->', out); process.exit(0);
}
// section ID emblems (player texture bank, last 11 entries = 10 IDs + blank)
if (want('secid')) {
  const tex = afsTextures('plAtex.afs');
  const first = tex.length - 11;
  for (let i = 0; i < 10; i++) {
    const t = tex[first + i];
    // secidbig = exactly 2x the 32 px texture (crisp; 72 = 2.25x gave uneven pixels), drawn at even frame x
    for (const [name, size] of [[`secid_${i}`, 26], [`secidbig_${i}`, 64]]) {
      const px = new Uint8Array(size * size * 4);
      for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
        const sx = Math.floor(x * t.w / size), sy = Math.floor(y * t.h / size), k = (sy * t.w + sx) * 4, o = (y * size + x) * 4;
        const lum = t.px[k] + t.px[k + 1] + t.px[k + 2];
        const dx = x - size / 2 + 0.5, dy = y - size / 2 + 0.5;
        if (t.px[k + 3] > 100 && lum > 60 && dx * dx + dy * dy < size * size / 4) { px[o] = t.px[k]; px[o + 1] = t.px[k + 1]; px[o + 2] = t.px[k + 2]; px[o + 3] = 255; }
      }
      add(name, { w: size, h: size, px, ax: size / 2, ay: size - 10 });
    }
  }
  console.log('section ids');
}

// enemies --------------------------------------------------------------
// name, gsl, bml, model, texture xvm (null = the model's own), walk motion, target height px, recolor
const ENEMIES = [
  ['booma', 'gsl_forest01.gsl', 'bm_ene_re8_b_beast.bml', 're8_b_beast_wola_body.nj', null, 'walk_bm1_s_wala_body.njm', 58],
  ['gobooma', 'gsl_forest01.gsl', 'bm_ene_re8_b_beast.bml', 're8_b_rdbeast_wola_body.nj', null, 'walk_bm1_s_wala_body.njm', 62],
  ['gigobooma', 'gsl_forest01.gsl', 'bm_ene_re8_b_beast.bml', 're8_b_srdbeast_wola_body.nj', null, 'walk_bm1_s_wala_body.njm', 66],
  ['rappy', 'gsl_forest01.gsl', 'bm_ene_lappy.bml', 're3_b_lappy_base.nj', null, 'walk_re3_b_base.njm', 44],
  ['alrappy', 'gsl_forest01.gsl', 'bm_ene_lappy.bml', 're3_b_lappy_base.nj', 're3_b_lappy_base.xvm', 'walk_re3_b_base.njm', 46, 'blue'],
  ['mothmant', 'gsl_forest01.gsl', 'bm_ene_bm3_fly.bml', 'bm3_fly_body.nj', null, 'fly_bm3_fly_body.njm', 34],
  ['monest', 'gsl_forest01.gsl', 'bm_ene_bm3_fly.bml', 'bm3_s_nest.nj', 'bm3_fly_body.xvm', 'wait_bm3_s_nest.njm', 92],
  ['wolf', 'gsl_forest01.gsl', 'bm_ene_bm5_wolf.bml', 'bm5_s_kem_body.nj', null, 'run_bm5_s_kem_body.njm', 46],
  ['barbwolf', 'gsl_forest01.gsl', 'bm_ene_bm5_wolf.bml', 'bm5_s_keml_body.nj', 'bm5_s_kem_body.xvm', 'run_bm5_s_kem_body.njm', 52],
  ['hildebear', 'gsl_forest02.gsl', 'bm_ene_bm2_moja.bml', 'bm2f_s_moj_body.nj', null, 'walk_bm2f_s_moj_body.njm', 100],
  ['hildeblue', 'gsl_forest02.gsl', 'bm_ene_bm2_moja.bml', 'bm2w_s_moj_body.nj', null, 'walk_bm2f_s_moj_body.njm', 104],
  ['dragon', 'gsl_boss01.gsl', 'bm_boss1_dragon.bml', 'boss1_s_nb_dragon.nj', null, 'walk_boss1_s_nb_dragon.njm', 330],   // 1.5x (user: 220 too small)
  // Cave (2026-12-11): sharks (bm1 Evil, bm1f Pal, bm1tl Guil), lily, Grass Assassin, Nano Dragon, slimes, Pan Arms + halves
  ['evilshark', 'gsl_cave01.gsl', 'bm_ene_bm1_shark.bml', 'bm1_s_wala_body.nj', null, 'walk_bm1_s_wala_body.njm', 60],
  ['palshark', 'gsl_cave01.gsl', 'bm_ene_bm1_shark.bml', 'bm1f_s_wala_body.nj', null, 'walk_bm1_s_wala_body.njm', 64],
  ['guilshark', 'gsl_cave01.gsl', 'bm_ene_bm1_shark.bml', 'bm1tl_s_wala_body.nj', null, 'walk_bm1_s_wala_body.njm', 70],
  ['poisonlily', 'gsl_cave01.gsl', 'bm_ene_re2_flower.bml', 're2_b_flower_root.nj', null, 'waito_re2_b_root.njm', 64],
  ['narlily', 'gsl_cave01.gsl', 'bm_ene_re2_flower.bml', 're2_b_flower_root.nj', null, 'waito_re2_b_root.njm', 66, 'nar'],   // PSO's rare lily: same model, pale gold
  ['grassassassin', 'gsl_cave01.gsl', 'bm_ene_grass.bml', 're1_b_grass_base.nj', null, 'walk_re1_b_base.njm', 112],
  ['nanodragon', 'gsl_cave01.gsl', 'bm_ene_nanodrago.bml', 'bm6_s_drc_body.nj', null, 'fly_bm6_s_drc_body.njm', 58],
  ['pofuilly', 'gsl_cave02.gsl', 'bm4_ps_ma_body.bml', 'bm4_ps_ma_body.nj', null, 'wait_bm4_ps_ma_body.njm', 46],
  ['pouilly', 'gsl_cave02.gsl', 'bm4_ps_ma_body.bml', 'bm4_ps_mar_body.nj', null, 'wait_bm4_ps_ma_body.njm', 48],
  ['panarms', 'gsl_cave01.gsl', 'bm7_s_paa_body.bml', 'bm7_s_paa_body.nj', null, 'wait_bm7_s_paa_body.njm', 100],
  ['migium', 'gsl_cave01.gsl', 'bm7_s_paa_body.bml', 'bm7_s_pal_body.nj', null, 'run_bm7_s_pal_body.njm', 72],
  ['derolle', 'gsl_boss02.gsl', 'bm_boss2_de_rol_le.bml', 'boss2_b_derorure_body.nj', null, 'forward_boss2_b_body.njm', 300],
  ['hidoom', 'gsl_cave01.gsl', 'bm7_s_paa_body.bml', 'bm7_s_par_body.nj', null, 'run_bm7_s_par_body.njm', 72],
  // Mine (0.8.0, 2026-12-14): Dubchic / Gillchic (same robot, Gillchic = PSO's grey bank me2_y_me2_z.xvm, a loose GSL file),
  // Sinow Beat (+ gold recolor = Sinow Gold), Garanz, Canadine / Canane (Canane = texture 1 of Canadine's bank),
  // Dubswitch = the zombie console object (XJ, static). 'gsl:<name>' = a texture bank stored loose in the GSL
  ['dubchic', 'gsl_machine01.gsl', 'bm_ene_dubchik.bml', 'me2_y_me2.nj', null, 'walk01_me2_me2.njm', 64],
  ['gillchic', 'gsl_machine01.gsl', 'bm_ene_dubchik.bml', 'me2_y_me2.nj', 'gsl:me2_y_me2_z.xvm', 'walk01_me2_me2.njm', 66],
  // Canane 56 -> 36 px (user 2026-12-18: about the Canadine's size). x<name> = the chase pose: the CLOSED upright shell
  // (wait01) laid horizontal, claws toward the way it flies ('pitch'); PSO's wait02 is the OPEN attack stance (user)
  ['canane', 'gsl_machine01.gsl', 'bm_ene_me1_mb.bml', 'me1n_y_mb.nj', 'me1_y_mb.xvm', 'wait01_me1_y_mb.njm', 36],
  ['canadine', 'gsl_machine01.gsl', 'bm_ene_me1_mb.bml', 'me1_y_mb.nj', null, 'wait01_me1_y_mb.njm', 40],
  ['xcanane', 'gsl_machine01.gsl', 'bm_ene_me1_mb.bml', 'me1n_y_mb.nj', 'me1_y_mb.xvm', 'wait01_me1_y_mb.njm', 36, 'pitch'],
  ['xcanadine', 'gsl_machine01.gsl', 'bm_ene_me1_mb.bml', 'me1_y_mb.nj', null, 'wait01_me1_y_mb.njm', 40, 'pitch'],
  ['sinowbeat', 'gsl_machine01.gsl', 'bm_ene_me3_shinowa.bml', 'me3_y_me3.nj', null, 'walk_me3_y_me3.njm', 62],
  ['sinowgold', 'gsl_machine01.gsl', 'bm_ene_me3_shinowa.bml', 'me3_y_me3.nj', null, 'walk_me3_y_me3.njm', 64, 'gold'],
  ['garanz', 'gsl_machine01.gsl', 'bm_ene_gyaranzo.bml', 'me4_y_me4.nj', null, 'walk01_me4_y_me4.njm', 100, 'glowred'],
  ['dubswitch', 'gsl_machine01.gsl', 'bm_fs_obj_zombie_con.bml', 'fs_obj_zombie_con.xj', null, null, 35, 'dsw'],   // user 2026-12-14: half the first size
  // Ruins (0.9.0, 2026-12-15): Dimenian / La Dimenian (rare red-box carrier, user) / So Dimenian, Claw + Bulclaw, Delsaber,
  // Chaos Sorcerer (its cloak is untextured in the model: PSO maps its texture 7, a purple caustic, over it at run time),
  // Dark Belra, Chaos Bringer, Dark Gunner; Darvant = Dark Falz's minion (gsl_boss04, no motion: one frame)
  ['dimenian', 'gsl_ancient01.gsl', 'bm_ene_df3_dimedian.bml', 'df3_s_wala_body.nj', null, 'walk_bm1_s_wala_body.njm', 62],
  ['ladimenian', 'gsl_ancient01.gsl', 'bm_ene_df3_dimedian.bml', 'df3_sl_wala_body.nj', null, 'walk_bm1_s_wala_body.njm', 66],
  ['sodimenian', 'gsl_ancient01.gsl', 'bm_ene_df3_dimedian.bml', 'df3_ssl_wala_body.nj', null, 'walk_bm1_s_wala_body.njm', 70],
  ['claw', 'gsl_ancient01.gsl', 'bm_ene_balclaw.bml', 're6_b_claw_body.nj', null, 'clwait_re6_b_claw_body.njm', 40],
  // Bulclaw (user 2026-12-15): the closed, upright re6_b_bcbody is how it walks about; re6_b_bal_body is its aggressive (opened) form
  ['bulclaw', 'gsl_ancient01.gsl', 'bm_ene_balclaw.bml', 're6_b_bcbody.nj', null, 'bcwait_re6_b_bcbody.njm', 92],
  ['balclaw', 'gsl_ancient01.gsl', 'bm_ene_balclaw.bml', 're6_b_bal_body.nj', null, 'balwait_re6_b_bal_body.njm', 92],
  ['delsaber', 'gsl_ancient01.gsl', 'bm_ene_df1_saver.bml', 'df1_s_kil_body.nj', null, 'walk_df1_s_kil_body.njm', 74],
  ['chaossorcerer', 'gsl_ancient01.gsl', 'bm_ene_re4_sorcerer.bml', 're4_b_sorcer_body.nj', null, 'wait_re4_b_body.njm', 92, 'sorc'],
  ['darkbelra', 'gsl_ancient01.gsl', 'bm_ene_re7_berura.bml', 're7_b_bell_body.nj', null, 'walk_re7_b_body.njm', 112],
  ['chaosbringer', 'gsl_ancient02.gsl', 'bm_ene_df2_bringer.bml', 'bm8_s_kb_body.nj', null, 'walk_bm8_s_kb_body.njm', 124],
  ['darkgunner', 'gsl_ancient02.gsl', 'bm_ene_darkgunner.bml', 're5_b_gunner_body.nj', null, 'move_re5_b_body.njm', +(process.env.GUNNER_H || 44)],   // small (user 2026-12-15; was 70)
  // 0.9.7 'spin': PSO's Darvants spin like blades: no motion, so FRAMES frames of the model turned about its vertical
  // axis over a quarter turn (the star is 4-fold symmetric), one facing (the game keeps it at 0 and plays the frames fast)
  ['darvant', 'gsl_boss04.gsl', 'darkfalz_dat.bml', 'df1_s_simobe.nj', null, null, 40, 'spin'],
];
// Ultimate (ULTIMATE_DRAFT.md, 2026-12-20): PSO's Ultimate model packs (gsl_a<stage>, <bml>_a / _ap) baked as en_u_<name>,
// same size / frames / facings as the normal sprite; the game uses them on Ultimate (en_u_ first, else en_). Enemies whose
// pack PSO does not ship (Nano Dragon, Pan Arms, Claws, Delsaber, Dark Gunner, Darvant ...) keep the normal sprite.
// [name, ultimate gsl, ultimate bml, model renames (normal -> ultimate file names inside the _a pack)]
const ULT_PACKS = {
  forest: ['gsl_aforest01.gsl', { 'bm_ene_re8_b_beast.bml': 'bm_ene_re8_b_beast_a.bml', 'bm_ene_lappy.bml': 'bm_ene_lappy_ap.bml', 'bm_ene_bm3_fly.bml': 'bm_ene_bm3_fly_a.bml', 'bm_ene_bm5_wolf.bml': 'bm_ene_bm5_wolf_a.bml' }],
  forest02: ['gsl_aforest02.gsl', { 'bm_ene_bm2_moja.bml': 'bm_ene_bm2_moja_a.bml' }],
  boss01: ['gsl_aboss01.gsl', { 'bm_boss1_dragon.bml': 'bm_boss1_dragon_a.bml' }],
  boss02: ['gsl_aboss02.gsl', { 'bm_boss2_de_rol_le.bml': 'bm_boss2_de_rol_le_a.bml' }],
  cave: ['gsl_acave01.gsl', { 'bm_ene_bm1_shark.bml': 'bm_ene_bm1_shark_a.bml', 'bm_ene_re2_flower.bml': 'bm_ene_re2_flower_a.bml', 'bm_ene_grass.bml': 'bm_ene_grass_a.bml' }],
  machine: ['gsl_amachine01.gsl', { 'bm_ene_dubchik.bml': 'bm_ene_dubchik_a.bml', 'bm_ene_me1_mb.bml': 'bm_ene_me1_mb_a.bml', 'bm_ene_me3_shinowa.bml': 'bm_ene_me3_shinowa_a.bml', 'bm_ene_gyaranzo.bml': 'bm_ene_gyaranzo_a.bml' }],
  ancient: ['gsl_aancient01.gsl', { 'bm_ene_df3_dimedian.bml': 'bm_ene_df3_dimedian_a.bml', 'bm_ene_re4_sorcerer.bml': 'bm_ene_re4_sorcerer_a.bml', 'bm_ene_re7_berura.bml': 'bm_ene_re7_berura_a.bml' }],
  ancient02: ['gsl_aancient02.gsl', { 'bm_ene_df2_bringer.bml': 'bm_ene_df2_bringer_a.bml' }],
};
const ULT_MODEL = { 're8_b_beast_wola_body.nj': 're8_b_beast_wala_body.nj', 're8_b_rdbeast_wola_body.nj': 're8_rdbeast_wala_body.nj', 're8_b_srdbeast_wola_body.nj': 're8_b_srdbeast_wala_body.nj',
  'bm1f_s_wala_body.nj': 'bm1_s1_wala_body.nj', 're2_b_flower_root.nj': 'flower_root.nj', 're1_b_grass_base.nj': 'grass_base.nj' };
const ULT_ROWS = [], ULT_SKIP = new Set(['gobooma']);   // user-approved previews 2026-12-20: PSO's Ultimate Gobooma file is another creature
for (const r of ENEMIES) if (!ULT_SKIP.has(r[0])) for (const [ug, map] of Object.values(ULT_PACKS)) if (map[r[2]]) {
  const files = (() => { try { return bmlRead(gslFile(ug, map[r[2]])); } catch (e) { return null; } })();
  if (!files) continue;
  const model = files[r[3]] ? r[3] : ULT_MODEL[r[3]];
  if (!model || !files[model]) { console.log('ULT skip', r[0], 'no model', r[3]); break; }
  // motion: same name if the pack has it, else the pack's motion whose name ends like the normal one, else none (static)
  const njm = r[5] && (files[r[5]] ? r[5] : Object.keys(files).find(k => k.endsWith('.njm') && k.split('_')[0] === r[5].split('_')[0])) || null;
  const xvm = r[4] && !r[4].startsWith('gsl:') && files[r[4]] ? r[4] : r[4] && r[4].startsWith('gsl:') ? r[4].replace(/\.xvm$/, '_a.xvm') : null;   // (Gillchic's loose grey bank: me2_y_me2_z_a.xvm)
  ULT_ROWS.push(['u_' + r[0], ug, map[r[2]], model, xvm, njm, r[6], r[7]]);
  break;
}
const FRAMES = +(process.env.FRAMES || 8);
const bmlCache = {};
for (const [name, gsl, bml, model, xvmName, njm, targetH, recolor] of ENEMIES.concat(ULT_ROWS)) {
  if (!want('en_' + name)) continue;
  try {
    const key = gsl + bml;
    const files = bmlCache[key] || (bmlCache[key] = bmlRead(gslFile(gsl, bml)));
    const c = chunk(files[model], 'NJCM');
    const xvm = xvmName && xvmName.startsWith('gsl:') ? gslFile(gsl, xvmName.slice(4)) : files[xvmName || model.replace(/\.(nj|xj)$/, '.xvm')];
    let tex = xvm ? R.decodeXVM(xvm) : [];
    if (recolor === 'nar') tex = tex.map(t => { const px = new Uint8Array(t.px); for (let i = 0; i < px.length; i += 4) { const r = px[i], g = px[i + 1], b = px[i + 2]; px[i] = Math.min(255, r * 1.05 + 10); px[i + 1] = Math.max(g, Math.min(255, r * 0.9)); px[i + 2] = b * 0.45; } return { ...t, px }; });
    // Sinow Gold: Sinow Beat's blue / purple plates turned gold (blue-dominant texels only; greys and the red eye stay)
    if (recolor === 'gold') tex = tex.map(t => { const px = new Uint8Array(t.px); for (let i = 0; i < px.length; i += 4) { const r = px[i], g = px[i + 1], b = px[i + 2], m = Math.max(r, g, b), n = Math.min(r, g, b);
      if (b === m && m - n > 24) { const v = b * 1.1 + 20; px[i] = Math.min(255, v); px[i + 1] = Math.min(255, v * 0.78); px[i + 2] = Math.min(255, v * 0.25 + r * 0.2); } } return { ...t, px }; });
    if (recolor === 'blue') tex = tex.map(t => { const px = new Uint8Array(t.px); for (let i = 0; i < px.length; i += 4) { const r = px[i], b = px[i + 2]; px[i] = b; px[i + 2] = r; } return { ...t, px }; });
    const mot = njm && files[njm] ? readMotion(files[njm]) : null;
    const nf = recolor === 'spin' ? FRAMES : model.endsWith('.xj') || !mot ? 1 : FRAMES;
    // the Dubswitch console is an XJ object. Its node 4 = 6 copper rods (radius 2-7) + 6 photon bars (7-12, untextured: PSO
    // colours them at run time) stored at scale 0: drawn full size, the bars as unlit yellow photon (user 2026-12-14)
    const DSW_BAR = (process.env.DSW_BAR || '255,226,70').split(',').map(Number);
    const photonBar = q => q.dnode === 4 && Math.min(...q.p.map(v => Math.hypot(v[0], v[2]))) >= 6.9;
    const triOf = model.endsWith('.xj') ? m => xjTris(m, null, recolor === 'dsw' ? { fullScale: [4] } : {}).map(q => recolor === 'dsw' && photonBar(q)
      ? { ...q, tex: -1, uv: [null, null, null], dif: DSW_BAR, unlit: 1, ...(process.env.DSW_GLOW !== '0' ? { glow: true } : {}) } : { ...q, tex: Math.min(q.tex, tex.length - 1) }) : trianglesOf;
    // Garanz (user 2026-12-14: green face plate, holes showing a red glow): the red-material, unlit polygons over the black
    // panels with white dots / streaks are PSO's additive light texture (black = nothing, white = red light), not paint
    const triOf2 = recolor === 'glowred' ? m => triOf(m).map(q => q.unlit && q.dif && q.dif[0] > 200 && q.dif[1] < 80 ? { ...q, glow: true } : q)
      // Chaos Sorcerer: cloak (untextured) = planar caustic; staff (nodes 53/54) + cloak hem (node 25, texture 1) = cyan photon
      // strips on black, additive light in PSO (drawn solid they had black edges, user 2026-12-15). SORC_HEM=0: hem stays solid
      : recolor === 'sorc' ? m => triOf(m).map(q => q.tex < 0 ? { ...q, tex: 7, uv: q.p.map(v => [v[0] / 14, v[1] / 14]) }
          : q.tex === 1 && (q.node >= 53 || (q.node === 25 && process.env.SORC_HEM !== '0')) ? { ...q, glow: true } : q)
      : triOf;
    // sized by the body alone (the Dubswitch's photon bars would shrink its hub)
    const scale = 4 * targetH / (raster(recolor === 'dsw' ? triOf2(c).filter(q => !photonBar(q) && q.dnode !== 4) : triOf2(c), tex, yawFor(0, 0), 4).h - 4);
    // SYMMETRY CHECK on the model's rest pose (a mirrored walk cycle is just the other step, so frames are not compared):
    // an asymmetric enemy gets its own sprites for facings 5-7, the game flips 3/2/1 otherwise
    // 'pitch': the model turned 90 deg about X round its bind-pose centre: down (claws) -> forward, front (eye) -> up
    let pitchT = t => t;
    if (recolor === 'pitch') { const b = triOf2(c).flatMap(q => q.p); const cy = (Math.min(...b.map(v => v[1])) + Math.max(...b.map(v => v[1]))) / 2, cz = (Math.min(...b.map(v => v[2])) + Math.max(...b.map(v => v[2]))) / 2;
      const PS = +(process.env.PITCH_SIGN || 1);
      pitchT = ts => ts.map(q => ({ ...q, p: q.p.map(([x, y, z]) => [x, cy + PS * (z - cz), cz - PS * (y - cy)]) })); }
    const rest = pitchT(triOf2(c)); let worst = 0;
    for (let d = 5; d <= 7; d++) worst = Math.max(worst, mirrorDiff(raster(rest, tex, yawFor(d, 0), scale, false, { lightFlip: true }), raster(rest, tex, yawFor(8 - d, 0), scale)));
    const own = worst > SYM_MAX;
    console.log(`  symmetry en_${name}: ${(worst * 100).toFixed(1)}% of the mirrored sprite differs${own ? ' -> asymmetric: own sprites for facings 5-7' : ''}`);
    for (let fr = 0; fr < nf; fr++) {
      const pose = mot && !process.env.NOPOSE ? posed(c, mot, Math.floor(fr * mot.frames / nf)) : c;
      const tris = pitchT(triOf2(pose));
      if (recolor === 'spin') { add(`en_${name}_0_${fr}`, raster(tris, tex, yawFor(0, 0) + fr * (Math.PI / 2) / nf, scale)); continue; }
      for (let d = 0; d <= (own ? 7 : 4); d++) add(`en_${name}_${d}_${fr}`, raster(tris, tex, yawFor(d, 0), scale));
    }
    console.log('enemy', name, mot ? `${mot.frames} motion frames` : 'static', tex.length, 'tex');
  } catch (e) { console.log('FAIL', name, e.stack.split('\n').slice(0, 8).join(' | ')); }
}

// Dark Falz (0.9.0, 2026-12-15, previews approved by the user): gsl_boss04 darkfalz_dat.bml. A form is several models
// drawn at ONE origin, each with its own motion (TBoss4Type1::draw_parts), so their triangles are merged into one render.
// Form 1 = body + waist + base + 3 heads (the heads share the da motion), form 2 = body + base. Form 2's textures
// 4/5/9/11 (body) and 2 (base) are alpha vein overlays laid over a copy of the surface below: left out (drawn solid
// they turned it all dark red, user 2026-12-15). Form 2's wing membranes are untextured env shimmer in PSO: they get a
// smooth aurora made from map_darkfalz00 texture 51. One facing (the front), FALZ_FRAMES frames of the wait motion.
const FALZ_FORMS = [
  ['falz1', 1.1, [['df1_s_body.nj', 'wait_df1_s_body.njm'], ['df1_s_waist.nj', 'wait_df1_s_waist.njm'], ['df1_s_dodai.nj', 'wait_df1_s_dodai.njm'],
    ['df1_s_da_heada.nj', 'wait_df1_s_da_heada.njm'], ['df1_s_db_heada.nj', 'wait_df1_s_da_heada.njm'], ['df1_s_dc_heada.nj', 'wait_df1_s_da_heada.njm']]],
  ['falz2', 1.0, [['df2_s_body.nj', 'wait_df2_s_body.njm', [4, 5, 9, 11]], ['df2_s_dodai1.nj', 'wait_df2_s_dodai1.njm', [2]]]],
];
const FALZ_FRAMES = +(process.env.FALZ_FRAMES || 6);
function auroraTexture() {
  const t = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_darkfalz00.xvm')))[51], N = 256, px = new Uint8Array(N * N * 4);
  const sm = (x, y) => { x -= 0.5; y -= 0.5; const x0 = Math.floor(x), y0 = Math.floor(y), fx = x - x0, fy = y - y0, at = (u, v) => ((((v % t.h) + t.h) % t.h) * t.w + (((u % t.w) + t.w) % t.w)) * 4;
    return [0, 1, 2].map(c => (t.px[at(x0, y0) + c] * (1 - fx) + t.px[at(x0 + 1, y0) + c] * fx) * (1 - fy) + (t.px[at(x0, y0 + 1) + c] * (1 - fx) + t.px[at(x0 + 1, y0 + 1) + c] * fx) * fy); };
  const mix = (a, b, w) => a.map((v, k) => v + (b[k] - v) * w);
  for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {
    const b = 0.5 + 0.5 * Math.sin(x / 26 + y / 40 + 2 * Math.sin(y / 33));
    const band = b > 0.5 ? mix([60, 230, 190], [190, 240, 230], (b - 0.5) * 2) : mix([120, 90, 220], [60, 230, 190], b * 2);
    const c = mix(sm(x / 4, y / 4), band, 0.72).map(v => Math.min(255, v * 1.15));
    px.set([c[0], c[1], c[2], 255], (y * N + x) * 4);
  }
  return { w: N, h: N, px };
}
const falzFiles = () => falzFiles.f || (falzFiles.f = bmlRead(gslFile('gsl_boss04.gsl', 'darkfalz_dat.bml')));
for (const [name, scale, parts] of FALZ_FORMS) {
  if (!want('en_' + name)) continue;
  const F = falzFiles();
  let tex = []; const P = [];
  for (const [m, njm, skip = []] of parts) {
    const t = R.decodeXVM(F[m.replace(/\.nj$/, '.xvm')]), off = tex.length; tex = tex.concat(t);
    P.push({ c: chunk(F[m], 'NJCM'), mot: readMotion(F[njm]), off, n: t.length, skip });
  }
  const wing = name === 'falz2' ? (tex.push(auroraTexture()), tex.length - 1) : -1;
  for (let fr = 0; fr < FALZ_FRAMES; fr++) {
    const tris = [];
    for (const p of P) for (const q of trianglesOf(posed(p.c, p.mot, Math.floor(fr * p.mot.frames / FALZ_FRAMES)))) {
      if (q.tex >= 0 && p.skip.includes(q.tex)) continue;
      if (q.tex < 0 && wing >= 0) tris.push({ ...q, tex: wing, unlit: 1, uv: q.p.map(v => [v[0] / 260 + 0.5, v[1] / 220]) });
      else tris.push({ ...q, tex: q.tex < 0 ? q.tex : Math.min(q.tex, p.n - 1) + p.off });
    }
    add(`en_${name}_0_${fr}`, raster(tris, tex, yawFor(0, 0), scale));
  }
  console.log('falz form', name, tex.length, 'tex', FALZ_FRAMES, 'frames');
}
// Dark Falz form 3 (Ultimate phase 5, ULTIMATE_DRAFT.md 2026-12-20): df3_s_body + df3_s_wing at one origin, each with its own
// motion (body motions: wait / yubi point / uptec + dwntec cast / lkiri + rkiri slash / jyousyou rise / kakou sink / laser;
// the wing has wait / jyousyou / kakou / laser / lkiri / rkiri, else its wait). He faces the player: facings 0-4 (5-7 mirrored).
// en_falz3_<motion>_<facing>_<frame>, F3_FRAMES frames each. Untextured wing membranes get the aurora (as form 2).
const F3_MOTIONS = (process.env.F3_MOTIONS || 'wait,yubi,uptec,lkiri,rkiri').split(',');   // phase 5's poses only: its pack replaces the Ruins pack on the Xbox (~2.3 MB)
const F3_FRAMES = +(process.env.F3_FRAMES || 4), F3_FACINGS = +(process.env.F3_FACINGS || 5), F3_SCALE = +(process.env.F3_SCALE || 1.0);
if (want('en_falz3')) {
  const F = falzFiles();
  // the wing model is drawn twice: motions <m>_df3_s_wing (one side) and <m>_df3_s1_wing (the other)
  const parts = [['df3_s_body.nj', 'df3_s_body'], ['df3_s_wing.nj', 'df3_s_wing'], ['df3_s_wing.nj', 'df3_s1_wing']].map(([m, k]) => { const t = R.decodeXVM(F[m.replace(/\.nj$/, '.xvm')] || Buffer.alloc(0)); return { m, k, c: chunk(F[m], 'NJCM'), t }; });
  let tex = []; for (const p of parts) { p.off = tex.length; p.n = p.t.length; tex = tex.concat(p.t); }
  tex.push(auroraTexture()); const wing = tex.length - 1;
  for (const mo of F3_MOTIONS) {
    const mots = parts.map(p => { const k = p.k; const nm = F[mo + '_' + k + '.njm'] ? mo + '_' + k + '.njm' : 'wait_' + k + '.njm'; return F[nm] ? readMotion(F[nm]) : null; });
    for (let fr = 0; fr < F3_FRAMES; fr++) {
      const tris = [];
      parts.forEach((p, i) => { const mot = mots[i]; const pose = mot ? posed(p.c, mot, Math.floor(fr * mot.frames / F3_FRAMES)) : p.c;
        for (const q of trianglesOf(pose)) {
          if (q.tex < 0) tris.push({ ...q, tex: wing, unlit: 1, uv: q.p.map(v => [v[0] / 260 + 0.5, v[1] / 220]) });
          else tris.push({ ...q, tex: Math.min(q.tex, Math.max(0, p.n - 1)) + p.off });
        } });
      for (let d = 0; d < F3_FACINGS; d++) add(`en_falz3_${mo}_${d}_${fr}`, raster(tris, tex, yawFor(d, 0), F3_SCALE));
    }
  }
  console.log('falz form 3:', F3_MOTIONS.length, 'motions x', F3_FACINGS, 'facings x', F3_FRAMES, 'frames,', tex.length, 'tex');
}
// Ruins scenery + the Falz arena's set pieces (rprop_<key>): crystal monument (pedestal + glowing text + see-through
// crystal: TRANS pixels, the game blends them), flesh egg pods (konte), wreck chunks (zangai), the Falz field's obelisk
// (map_darkfalz00n.rel section 0, objects 9 6 19 21) and the white bird. Baked ground-shadow planes are dropped.
if (want('rprop')) {
  const xjOf = (files, m, tex) => xjTris(chunk(files[m], 'NJCM')).filter(t => Math.max(...t.p.map(v => v[1])) > 0.1).map(t => ({ ...t, tex: Math.max(0, Math.min(t.tex, tex.length - 1)), alpha: false }));
  const fit = (tris, tex, h, yaw = 0, o = {}) => 4 * h / (raster(tris, tex, yaw, 4, false, o).h - 4);   // scale for a sprite h px tall, as the enemies
  { // monument: three renders with one scale + yaw, composed on their shared origin
    const f = bmlRead(gslFile('gsl_ancient01.gsl', 'bm_fs_obj_o_sekihi01.bml')), tex = R.decodeXVM(f['fe_obj_o_sekihi01.xvm']);
    const T = m => xjTris(chunk(f[m], 'NJCM')).map(t => ({ ...t, tex: Math.max(0, Math.min(t.tex, tex.length - 1)), alpha: false }));
    const ped = T('fe_obj_o_sekihi01.xj'), cry = T('ds_obj_o_sekihi01_crystal.xj'), txt = T('de_obj_o_sekihi01_moji.xj');
    const sc = fit([...ped, ...cry, ...txt], tex, 150), all = raster([...ped, ...cry, ...txt], tex, 0, sc), lay = [ped, cry, txt].map(t => raster(t, tex, 0, sc));
    const { w, h, ax, ay } = all, px = new Uint8Array(w * h * 4);
    const at = (r, x, y) => { const X = x - ax + r.ax, Y = y - ay + r.ay; if (X < 0 || Y < 0 || X >= r.w || Y >= r.h) return null; const k = (Y * r.w + X) * 4; return r.px[k + 3] ? [r.px[k], r.px[k + 1], r.px[k + 2]] : null; };
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
      const P0 = at(lay[0], x, y), C = at(lay[1], x, y), X = at(lay[2], x, y), k = (y * w + x) * 4; let c = null, a = 0;
      if (P0) { c = P0; a = 255; }
      if (X) { c = [255, 170 + X[1] * 0.2, 60]; a = 255; }
      if (C) { const l = (C[0] + C[1] + C[2]) / 3, al = 0.38 + 0.25 * l / 255, tint = [150 + l * 0.4, 200 + l * 0.2, 255];
        if (a) c = c.map((v, q) => v * (1 - al) + tint[q] * al); else { c = tint; a = TRANS; }
        const edge = !at(lay[1], x - 1, y) || !at(lay[1], x + 1, y) || !at(lay[1], x, y - 1); if (edge) { c = [230, 245, 255]; a = 255; } }
      if (c) { px[k] = Math.min(255, c[0]); px[k + 1] = Math.min(255, c[1]); px[k + 2] = Math.min(255, c[2]); px[k + 3] = a; }
    }
    add('rprop_monument_0', { w, h, ax, ay, px });
  }
  { const f = bmlRead(gslFile('gsl_ancient01.gsl', 'fe_obj_h_s_konte.bml')), tex = R.decodeXVM(f['fe_obj_h_s_konte.xvm']);
    const a = xjOf(f, 'fe_obj_h_s_konte.xj', tex), b = xjOf(f, 'fe_obj_h_s_konte2.xj', tex);
    add('rprop_pods_0', raster(a, tex, 0, fit(a, tex, 72))); add('rprop_pods_1', raster(b, tex, 60 * Math.PI / 180, fit(b, tex, 64, 60 * Math.PI / 180))); }
  { const f = bmlRead(gslFile('gsl_ancient01.gsl', 'bm_o_wreck_ancient.bml'));
    const t2 = R.decodeXVM(f['fe_obj_o_zangai02.xvm']), t1 = R.decodeXVM(f['fe_obj_o_zangai01.xvm']), a = xjOf(f, 'fe_obj_o_zangai02.xj', t2), b = xjOf(f, 'fe_obj_o_zangai01.xj', t1);
    add('rprop_wreck_0', raster(a, t2, 0, fit(a, t2, 60))); add('rprop_wreck_1', raster(b, t1, 40 * Math.PI / 180, fit(b, t1, 54, 40 * Math.PI / 180))); }
  { const relB = fs.readFileSync(path.join(DVD, 'scene', 'map_darkfalz00n.rel')), TX = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_darkfalz00.xvm')));
    const root = L.relRoot(relB), so = relB.readUInt32LE(root + 16), st = relB.readUInt32LE(so + 32), mo = require('./mapobj.js'); let tris = [];
    for (const k of [9, 6, 19, 21]) tris = tris.concat(mo.tris(relB, relB.readUInt32LE(st + k * 16)));
    let lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9]; for (const t of tris) for (const v of t.p) for (let q = 0; q < 3; q++) { lo[q] = Math.min(lo[q], v[q]); hi[q] = Math.max(hi[q], v[q]); }
    const cx = (lo[0] + hi[0]) / 2, cz = (lo[2] + hi[2]) / 2;
    tris = tris.map(t => ({ ...t, tex: Math.max(0, Math.min(t.tex, TX.length - 1)), p: t.p.map(v => [v[0] - cx, v[1] - lo[1], v[2] - cz]) }));
    add('rprop_obelisk_0', raster(tris, TX, 0, 1.4)); }
  { const f = bmlRead(gslFile('gsl_boss04.gsl', 'bm_o_boss4.bml')), tex = R.decodeXVM(f['df_obj_bird.xvm']), t = xjOf(f, 'df_obj_bird.xj', tex);
    const bo = { pitch: 60 * Math.PI / 180 }; add('rprop_bird_0', raster(t, tex, 0, fit(t, tex, 22, 0, bo), false, bo)); }
  console.log('ruins props');
}

// ------------------------------------------------------------------ quantize + write
// assets/sprites.dat: sprites as 8-bit paletted RLE, one 255-color palette per group
// (group = name up to its second "_": pl_A, en_booma, secid...). Index 0 = transparent.
//   header: "RSP2", u32 ngroups, u32 nsprites, u32 dataSize
//   groups: 256 x RGB (768 bytes) each
//   sprites (48 bytes): name[32], u16 w, u16 h, i16 ax, i16 ay, u16 group, u16 pad, u32 dataOffset
//   data per sprite: u32 rowOffset[h] (from the sprite's data start), then per row:
//     u16 nspans, then per span u16 x, u16 len, len index bytes (sprite padded to 4 bytes)
// The game builds normal / flash / frozen versions of each palette, so tints cost no memory.
const groupOf = n => n.split('_').slice(0, n.startsWith('en_u_') ? 3 : 2).join('_');   // en_u_<name>: one palette per Ultimate enemy (as en_<name>)
// src/equip_looks.h: the look keys (EQUIP_LOOKS order) and, per class, the pose set each look uses (-1 = not for the class)
function writeEquipHeader() {
  const rows = [...CLASS_LETTERS].map(L1 => { const prov = CLASS_GEAR[L1][0], pk = g => STAND_MOTION[prov][g] + '_' + RUN_MOTION[prov][g], first = {};
    return EQUIP_LOOKS.map(lk => { if (!lookFor(lk, L1)) return -1; const g = LOOK_PMT(lk).anim; return first[pk(g)] ??= g; }); });
  const h = ['// generated by tools/sprites.js --packs (equip looks): do not edit', `#define NUM_LOOKS ${EQUIP_LOOKS.length}`,
    `static const char *const k_look_key[NUM_LOOKS] = { ${EQUIP_LOOKS.map(l => '"' + l[0] + '"').join(', ')} };`,
    '// [class model letter A..L][look] = pose set (qp_<L>_<set>_...), -1 = the class never shows it',
    'static const signed char k_look_pose[12][NUM_LOOKS] = {', ...rows.map((r, i) => `    { ${r.join(', ')} },   // ${CLASS_LETTERS[i]}`), '};', ''];
  fs.writeFileSync(path.join(__dirname, '..', 'src', 'equip_looks.h'), h.join('\n'));
  console.log('src/equip_looks.h written');
}
// one atlas file: the game's sprites.dat, or an equip pack eq_<L>.dat (same format)
function writeAtlas(list, file) {
const groups = [...new Set(list.map(s => groupOf(s.name)))];
function medianCut(px, k) {
  const boxes = [px];
  const range = (b, c) => { let lo = 255, hi = 0; for (const p of b) { if (p[c] < lo) lo = p[c]; if (p[c] > hi) hi = p[c]; } return hi - lo; };
  while (boxes.length < k) {
    let bi = -1, bc = 0, br = -1;
    boxes.forEach((b, i) => { if (b.length < 2) return; for (let c = 0; c < 3; c++) { const r = range(b, c) * Math.sqrt(b.length); if (r > br) { br = r; bi = i; bc = c; } } });
    if (bi < 0 || br <= 0) break;
    const b = boxes[bi].sort((p, q) => p[bc] - q[bc]), m = b.length >> 1;
    boxes.splice(bi, 1, b.slice(0, m), b.slice(m));
  }
  return boxes.map(b => { const a = [0, 0, 0]; for (const p of b) for (let c = 0; c < 3; c++) a[c] += p[c]; return a.map(v => Math.round(v / b.length)); });
}
// Groups with photon light get their last 32 entries for the additive pixels; the index where they
// start is stored in the (otherwise unused) red byte of palette entry 0, 0 = none.
const pal = {}, lut = {}, addStart = {}, transStart = {}, hairStart = {}, vpal = {}, hairDef = {}, vlabels = {};
const HAIR_N = 16;
// Color variants (cosmetics): every opaque pixel is the vector of its color in all nv variants; a median cut
// over those vectors gives indices shared by every variant and one palette per variant (box averages).
// Hair pixels get HAIR_N shades of their brightness (index hairStart..), tinted by the game.
// Pixel classes: opaque body pixels, TRANS (see-through, the game blends them 50%) and ADD (photon light, added).
// Each class gets its own index range; the start of the TRANS range is stored in the blue byte of palette entry 0.
const vqBoxes = (data, N, D, k) => {   // median cut over N vectors of D values, every vector kept; returns boxes of indices
  const W3 = [1.1, 1.25, 0.85];
  const stat = ix => { let best = 0, bs = -1; for (let d = 0; d < D; d++) { let lo = 1e9, hi = -1e9; for (let j = 0; j < ix.length; j++) { const x = data[ix[j] * D + d]; if (x < lo) lo = x; if (x > hi) hi = x; } const s = (hi - lo) * W3[d % 3]; if (s > bs) { bs = s; best = d; } } return { ix, dim: best, score: bs * Math.sqrt(ix.length) }; };
  const all = new Int32Array(N); for (let i = 0; i < N; i++) all[i] = i;
  const boxes = [stat(all)];
  while (boxes.length < k) {
    let bi = -1, bsc = 0; boxes.forEach((b, i) => { if (b.ix.length >= 2 && b.score > bsc) { bsc = b.score; bi = i; } });
    if (bi < 0) break;
    const b = boxes[bi], dm = b.dim, sorted = Int32Array.from(b.ix).sort((p, q) => data[p * D + dm] - data[q * D + dm]), m = sorted.length >> 1;
    boxes.splice(bi, 1, stat(sorted.subarray(0, m)), stat(sorted.subarray(m)));
  }
  return boxes;
};
// Color variants (cosmetics): every pixel of a class is the vector of its color in all nv variants; a median cut over
// those vectors gives indices shared by every variant and one palette per variant (box averages).
// Hair pixels get HAIR_N shades of their brightness (index hairStart..), tinted by the game.
function variantQuantize(g, gs, nv, hasHair) {
  const D = 3 * nv;
  const isHair = (sp, i) => sp.hm && sp.hm[i];
  const classOf = (sp, i) => { const a = sp.px[i * 4 + 3]; return !a ? -1 : a === ADD ? 2 : a === TRANS ? 1 : isHair(sp, i) ? 3 : 0; };
  vpal[g] = []; for (let v = 0; v < nv; v++) vpal[g].push([]);
  for (const sp of gs) sp.qi = new Uint8Array(sp.w * sp.h);
  // one class: vectors, cut into k boxes, palette entries appended (per variant), sprite indices set; returns its start
  const quant = (cls, k) => {
    let N = 0; for (const sp of gs) for (let i = 0; i < sp.w * sp.h; i++) if (classOf(sp, i) === cls) N++;
    if (!N) return 0;
    const data = new Float32Array(N * D); let n = 0;
    for (const sp of gs) for (let i = 0; i < sp.w * sp.h; i++) if (classOf(sp, i) === cls) {
      for (let v = 0; v < nv; v++) { const p = v ? sp.vpx[v - 1] : sp.px, o = i * 4, same = p[o + 3] === sp.px[o + 3];
        // variant has another class here: light that is not there adds nothing, other pixels keep the default color
        const q = same ? p : cls === 2 ? null : sp.px;
        for (let c = 0; c < 3; c++) data[n * D + v * 3 + c] = q ? q[o + c] : 0; }
      n++;
    }
    const boxes = vqBoxes(data, N, D, k), start = vpal[g][0].length + 1, member = new Uint8Array(N);
    boxes.forEach((b, bi) => {
      for (let j = 0; j < b.ix.length; j++) member[b.ix[j]] = start + bi;
      for (let v = 0; v < nv; v++) { const a = [0, 0, 0]; for (let j = 0; j < b.ix.length; j++) for (let c = 0; c < 3; c++) a[c] += data[b.ix[j] * D + v * 3 + c]; vpal[g][v].push(a.map(x => Math.round(x / b.ix.length))); }
    });
    n = 0; for (const sp of gs) for (let i = 0; i < sp.w * sp.h; i++) if (classOf(sp, i) === cls) sp.qi[i] = member[n++];
    return start;
  };
  const has = cls => gs.some(sp => { for (let i = 0; i < sp.w * sp.h; i++) if (classOf(sp, i) === cls) return true; return false; });
  const kAdd = has(2) ? 32 : 0, kTrans = has(1) ? 32 : 0, kHair = hasHair ? HAIR_N : 0;
  quant(0, 255 - kAdd - kTrans - kHair);
  const nb = vpal[g][0].length;
  // hair ramp: brightness normalised to the brightest hair (98th percentile); the default color reproduces the render
  if (hasHair) {
    const lum = []; let sr = 0, sg = 0, sb = 0;
    // hair layers (hh_<L>_<NN>_...): the default color comes from hairstyle 00 only (the other styles' raw textures differ;
    // in game every style takes the chosen hair color, like PSO)
    const h00 = /^(hh(big)?_.|qh_._\d+)_00_/, defOf = gs.some(sp => h00.test(sp.name)) ? gs.filter(sp => h00.test(sp.name)) : gs;
    for (const sp of defOf) for (let i = 0; i < sp.w * sp.h; i++) if (classOf(sp, i) === 3) { const o = i * 4; lum.push(0.3 * sp.px[o] + 0.59 * sp.px[o + 1] + 0.11 * sp.px[o + 2]); sr += sp.px[o]; sg += sp.px[o + 1]; sb += sp.px[o + 2]; }
    const L98 = Math.max(1, [...lum].sort((a, b) => a - b)[Math.floor(lum.length * 0.98)] || 1), ml = lum.reduce((a, b) => a + b, 0) / Math.max(1, lum.length) / L98;
    const def = [sr, sg, sb].map(x => Math.min(255, Math.round(x / Math.max(1, lum.length) / Math.max(0.05, ml))));
    hairDef[g] = def; hairStart[g] = nb + 1;
    for (let v = 0; v < nv; v++) for (let s = 0; s < HAIR_N; s++) vpal[g][v].push(def.map(c => Math.min(255, Math.round(c * s / (HAIR_N - 1)))));
    for (const sp of gs) for (let i = 0; i < sp.w * sp.h; i++) if (classOf(sp, i) === 3) {
      const o = i * 4, l = Math.min(1, (0.3 * sp.px[o] + 0.59 * sp.px[o + 1] + 0.11 * sp.px[o + 2]) / L98);
      sp.qi[i] = hairStart[g] + Math.round(l * (HAIR_N - 1));
    }
  }
  transStart[g] = kTrans ? quant(1, kTrans) : 0;
  addStart[g] = kAdd ? quant(2, kAdd) : 0;
  pal[g] = vpal[g][0];
  vlabels[g] = gs[0].vlabels || [];
  if (nv === 1 && !hasHair) delete vpal[g];   // only here for the see-through pixels: no variant block (hair groups keep theirs: the ramp)
  console.log(`  ${g}: ${nv} variant palettes, ${nb} colors${hasHair ? ' + hair ramp' : ''}${kTrans ? ' + see-through' : ''}${kAdd ? ' + light' : ''}`);
}
const sample = px => { const step = Math.ceil(px.length / 120000); return step > 1 ? px.filter((_, i) => i % step === 0) : px; };
for (const g of groups) {
  const px = [], ap = [];
  for (const sp of list) if (groupOf(sp.name) === g) for (let i = 0; i < sp.w * sp.h; i++) {
    const a = sp.px[i * 4 + 3]; if (!a) continue;
    (a === ADD ? ap : px).push([sp.px[i * 4], sp.px[i * 4 + 1], sp.px[i * 4 + 2]]);
  }
  lut[g] = new Map(); hairStart[g] = 0;
  const gs = list.filter(sp => groupOf(sp.name) === g);
  const nv = gs[0].vpx ? gs[0].vpx.length + 1 : 1, hasHair = gs.some(sp => sp.hm && sp.hm.some(x => x));
  if (nv > 1 || hasHair || gs.some(sp => sp.px.some((x, i) => (i & 3) === 3 && x === TRANS))) { variantQuantize(g, gs, nv, hasHair); continue; }
  transStart[g] = 0;
  if (ap.length) { const po = medianCut(sample(px), 223); addStart[g] = po.length + 1; pal[g] = po.concat(medianCut(sample(ap), 32)); }
  else { addStart[g] = 0; pal[g] = medianCut(sample(px), 255); }
}
const nearest = (g, r, gg, b, add) => {
  const key = ((r << 16) | (gg << 8) | b) + (add ? 0x1000000 : 0), m = lut[g]; const v = m.get(key);
  if (v !== undefined) return v;
  const lo = add ? addStart[g] - 1 : 0, hi = add || !addStart[g] ? pal[g].length : addStart[g] - 1;
  let best = lo, bd = 1e9; for (let i = lo; i < hi; i++) { const p = pal[g][i]; const d = (p[0] - r) ** 2 * 3 + (p[1] - gg) ** 2 * 4 + (p[2] - b) ** 2 * 2; if (d < bd) { bd = d; best = i; } }
  m.set(key, best + 1); return best + 1;
};
const chunks = []; let dataSize = 0;
const table = Buffer.alloc(list.length * 48);
list.forEach((sp, si) => {
  const g = groupOf(sp.name), rows = [];
  for (let y = 0; y < sp.h; y++) {
    const parts = []; let x = 0, ns = 0;
    while (x < sp.w) {
      while (x < sp.w && !sp.px[(y * sp.w + x) * 4 + 3]) x++;
      if (x >= sp.w) break;
      const x0 = x, idx = [];
      while (x < sp.w && sp.px[(y * sp.w + x) * 4 + 3]) { const o = (y * sp.w + x) * 4; idx.push(sp.qi && sp.qi[y * sp.w + x] ? sp.qi[y * sp.w + x] : nearest(g, sp.px[o], sp.px[o + 1], sp.px[o + 2], sp.px[o + 3] === ADD)); x++; }
      const h = Buffer.alloc(4); h.writeUInt16LE(x0, 0); h.writeUInt16LE(idx.length, 2); parts.push(h, Buffer.from(idx)); ns++;
    }
    rows.push(Buffer.concat([Buffer.from([ns & 255, ns >> 8]), ...parts]));
  }
  const offs = Buffer.alloc(sp.h * 4); let o = sp.h * 4;
  rows.forEach((r, y) => { offs.writeUInt32LE(o, y * 4); o += r.length; });
  let blob = Buffer.concat([offs, ...rows]); if (blob.length & 3) blob = Buffer.concat([blob, Buffer.alloc(4 - (blob.length & 3))]);
  const t = si * 48; table.write(sp.name.slice(0, 31), t, 'latin1');
  table.writeUInt16LE(sp.w, t + 32); table.writeUInt16LE(sp.h, t + 34); table.writeInt16LE(sp.ax, t + 36); table.writeInt16LE(sp.ay, t + 38);
  table.writeUInt16LE(groups.indexOf(g), t + 40); table.writeUInt32LE(dataSize, t + 44);
  chunks.push(blob); dataSize += blob.length;
});
const hdr = Buffer.alloc(16); hdr.write('RSP2'); hdr.writeUInt32LE(groups.length, 4); hdr.writeUInt32LE(list.length, 8); hdr.writeUInt32LE(dataSize, 12);
const palBuf = Buffer.alloc(groups.length * 768);
groups.forEach((g, gi) => { pal[g].forEach((p, i) => palBuf.set(p, gi * 768 + (i + 1) * 3)); palBuf[gi * 768] = addStart[g]; palBuf[gi * 768 + 1] = hairStart[g] || 0; palBuf[gi * 768 + 2] = transStart[g] || 0; });
fs.mkdirSync(OUT, { recursive: true });
// Variant block (cosmetics), after the sprite data: "VAR1", u32 count, then per group with variants:
//   u16 group, u8 nvar, u8 hairStart (0 = no hair), u8 hairN, u8 default hair r, g, b,
//   nvar x 768-byte palettes (same layout as the main ones; variant 0 = the main palette), nvar x 24-byte labels
const vg = groups.filter(g => vpal[g]);
const vparts = [Buffer.from('VAR1'), Buffer.alloc(4)]; vparts[1].writeUInt32LE(vg.length);
for (const g of vg) {
  const h = Buffer.alloc(8), nv = vpal[g].length; h.writeUInt16LE(groups.indexOf(g), 0); h[2] = nv; h[3] = hairStart[g] || 0; h[4] = HAIR_N; (hairDef[g] || [0, 0, 0]).forEach((c, i) => h[5 + i] = c);
  const pb = Buffer.alloc(nv * 768); vpal[g].forEach((pl, v) => { pl.forEach((p, i) => pb.set(p, v * 768 + (i + 1) * 3)); pb[v * 768] = addStart[g]; pb[v * 768 + 1] = hairStart[g] || 0; pb[v * 768 + 2] = transStart[g] || 0; });
  const lb = Buffer.alloc(nv * 24); for (let v = 0; v < nv; v++) lb.write(String(vlabels[g][v] || 'Color ' + (v + 1)).slice(0, 23), v * 24, 23, 'latin1');
  vparts.push(h, pb, lb);
}
const dat = Buffer.concat([hdr, palBuf, table, ...chunks, ...(vg.length ? vparts : [])]);
if (vg.length) console.log(`variant palettes: ${vg.length} groups, ${vg.reduce((a, g) => a + vpal[g].length, 0)} palettes`);
fs.writeFileSync(path.join(OUT, file), dat);
for (const f of ['list.bmp', 'list.txt']) if (fs.existsSync(path.join(OUT, f))) fs.unlinkSync(path.join(OUT, f));
console.log(`${file}: ${list.length} sprites, ${groups.length} palettes, ${(dat.length / 1048576).toFixed(2)} MB`);

// --preview: contact atlas (sprites_preview.png + .txt with positions) for tools/sheet.js
if (PREVIEW && file === 'sprites.dat') {
  const order = [...list].sort((a, b) => b.h - a.h || b.w - a.w);
  const AW = 1024; let x = 0, y = 0, rowH = 0;
  for (const s of order) { if (x + s.w > AW) { x = 0; y += rowH + 1; rowH = 0; } s.x = x; s.y = y; x += s.w + 1; rowH = Math.max(rowH, s.h); }
  const AH = y + rowH, rgba = new Uint8Array(AW * AH * 4);
  for (let i = 0; i < AW * AH; i++) rgba.set([255, 0, 255, 255], i * 4);
  for (const s of order) {
    const g = groupOf(s.name);
    for (let yy = 0; yy < s.h; yy++) for (let xx = 0; xx < s.w; xx++) {
      const o = (yy * s.w + xx) * 4; if (!s.px[o + 3]) continue;
      const c = pal[g][(s.qi && s.qi[yy * s.w + xx] ? s.qi[yy * s.w + xx] : nearest(g, s.px[o], s.px[o + 1], s.px[o + 2], s.px[o + 3] === ADD)) - 1];
      rgba.set([c[0], c[1], c[2], 255], ((s.y + yy) * AW + s.x + xx) * 4);
    }
  }
  fs.writeFileSync(path.join(OUT, 'sprites_preview.png'), R.png(rgba, AW, AH));
  fs.writeFileSync(path.join(OUT, 'sprites_preview.txt'), order.map(s => `${s.name} ${s.x} ${s.y} ${s.w} ${s.h} ${s.ax} ${s.ay}`).join('\n') + '\n');
}
}
// --list-jobs: the bake jobs in atlas order, for tools/bake.js (run with --only - so nothing is rendered)
if (args.includes('--list-jobs')) { console.log('JOBS ' + JSON.stringify(['mag', 'ws_', ...[...CLASS_LETTERS].map(l => 'pl_' + l), 'br_', 'box', 'fbox', 'prop', 'warp', 'secid', ...ENEMIES.map(e => 'en_' + e[0]), ...FALZ_FORMS.map(f => 'en_' + f[0]), 'rprop', ...ULT_ROWS.map(r => 'en_' + r[0]), 'en_falz3'])); process.exit(0); }
if (!process.env.PACKS_ONLY) writeAtlas(sprites, 'sprites.dat');
for (const p of packs) writeAtlas(p.pack, `eq_${p.L1}.dat`);
if (packs.length && !process.env.NO_EQUIP_HEADER) writeEquipHeader();
if (process.env.MEASURE) {
  const bb = tris => { const lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9]; for (const t of tris) for (const v of t.p) for (let k = 0; k < 3; k++) { lo[k] = Math.min(lo[k], v[k]); hi[k] = Math.max(hi[k], v[k]); } return hi.map((h, k) => +(h - lo[k]).toFixed(2)); };
  const body = chunk(fs.readFileSync(path.join(DVD, 'plAbdy00.nj')), 'NJCM');
  console.log('body A', bb(R.buildTriangles(body, 0)));
  const m = nodeMatrices(posed(body, plyMotion(111), 0)); m.forEach((j, i) => console.log('joint', i, [3, 7, 11].map(k => j[k].toFixed(1)).join(' ')));
  for (let i = 0; i < 12; i++) console.log('weapon', i, bb(xjTris(weaponModel(i).c)));
}
