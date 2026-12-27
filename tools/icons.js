// node tools/icons.js [--preview]  ->  assets/icons.dat (+ assets/icons_preview.png)
// Action-palette icons for every weapon, technique, trap, rare and unit, cut from the PSO Xbox disc:
//  - Photon Blasts: PSO's blast hexes (texture 4, the cells TWindowSubMagPhoton draws), p_<farlla..mylla>
//  - techniques: PSO's own palette hexes (f256_hyouji.prs texture 4, palette f256_actionpallet_a.pvp)
//  - traps: PSO's trap hexes (texture 5, column 5), recolored to the trap's core color
//  - weapons + their rares: the tekker's identify picture (ItemKT.afs), cropped and set into a PSO-style hex
//  - units: PSO's item-type / symbol-chat pictograms (textures 8 and 9, palette f256_hyouji_b.pvp), tinted gold
// Each icon is stored twice: small (HUD palette) and large (level-up / red box / results).
// File: "RSI1", u32 count, then count x { char name[16]; u16 w, h; u32 off } and ARGB8888 pixels (off from file start).
// Personal use only, like sprites.dat: the art comes from your own disc.
const fs = require('fs'), path = require('path');
const ROOT = path.resolve(__dirname, '..', '..', '..');
const DVD = path.join(ROOT, 'dvd');
const OUT = (i => i >= 0 ? process.argv[i + 1] : path.join(__dirname, '..', 'assets'))(process.argv.indexOf('--out'));   // --out <dir>: previews without touching assets
const R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js'));
const L = require(path.join(ROOT, '_modtools', 'lib.js'));
const PREVIEW = process.argv.includes('--preview');

// ------------------------------------------------------------------ sources
function morton(x, y, w, h) { let r = 0, b = 0, mx = 1, my = 1; while (mx < w || my < h) { if (mx < w) { if (x & mx) r |= 1 << b; b++; mx <<= 1; } if (my < h) { if (y & my) r |= 1 << b; b++; my <<= 1; } } return r; }
const hyouji = (() => {
  const b = Buffer.from(L.prsDecompress(fs.readFileSync(path.join(DVD, 'f256_hyouji.prs')))), list = [];
  let o = 8 + b.readUInt32LE(4);
  while (o + 8 <= b.length && b.toString('latin1', o, o + 4) === 'XVRT') { list.push({ w: b.readUInt16LE(o + 0x14), h: b.readUInt16LE(o + 0x16), d: b.subarray(o + 0x40) }); o += 8 + b.readUInt32LE(o + 4); }
  return list;
})();
function palette(file) {
  const p = fs.readFileSync(path.join(DVD, file)), out = [];
  for (let i = 0; i < 256; i++) { const v = p.readUInt16LE(16 + i * 2); out.push([((v >> 8) & 15) * 17, ((v >> 4) & 15) * 17, (v & 15) * 17, (v >> 12) * 17]); }
  return out;
}
// a cut from a paletted hyouji texture -> image {w, h, px: Float32 RGBA 0..1, premultiplied}
function cutHyouji(tex, pal, x0, y0, w, h) {
  const t = hyouji[tex], P = palette(pal), img = blank(w, h);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const c = P[t.d[morton(x0 + x, y0 + y, t.w, t.h)]], a = c[3] / 255, q = (y * w + x) * 4;
    img.px[q] = c[0] / 255 * a; img.px[q + 1] = c[1] / 255 * a; img.px[q + 2] = c[2] / 255 * a; img.px[q + 3] = a;
  }
  return img;
}
const ktArchive = fs.readFileSync(path.join(DVD, 'ItemKT.afs'));
// Blue Burst's tekker pictures (ItemKTep4.afs in the mod's config.bbDataDir; BB_DATA overrides): weapons PSSP does not have
const BB_DATA = process.env.BB_DATA || (() => { try { return require(path.join(ROOT, '_modtools', 'config.js')).bbDataDir; } catch (e) { return 'D:/Games/EphineaPSO/data'; } })();
let bbKt = null;
function tekker(entry, bb) {   // the identify picture, black keyed out, cropped to the weapon (bb: from ItemKTep4.afs)
  const arc = bb ? (bbKt ??= fs.readFileSync(path.join(BB_DATA, 'ItemKTep4.afs'))) : ktArchive;
  const o = arc.readUInt32LE(8 + entry * 8), s = arc.readUInt32LE(12 + entry * 8);
  const t = R.decodeXVM(Buffer.from(L.prsDecompress(arc.subarray(o, o + s))))[0];
  let x0 = t.w, y0 = t.h, x1 = -1, y1 = -1;
  const m = i => Math.max(t.px[i * 4], t.px[i * 4 + 1], t.px[i * 4 + 2]);
  for (let y = 0; y < t.h; y++) for (let x = 0; x < t.w; x++) if (m(y * t.w + x) > 20) { x0 = Math.min(x0, x); y0 = Math.min(y0, y); x1 = Math.max(x1, x); y1 = Math.max(y1, y); }
  const w = x1 - x0 + 1, h = y1 - y0 + 1, img = blank(w, h);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const i = (y0 + y) * t.w + x0 + x, a = Math.min(1, m(i) / 26), q = (y * w + x) * 4;
    // the picture is lit on black: keep its color as it looks there (premultiplied = color itself)
    img.px[q] = t.px[i * 4] / 255; img.px[q + 1] = t.px[i * 4 + 1] / 255; img.px[q + 2] = t.px[i * 4 + 2] / 255; img.px[q + 3] = a;
    // brightened 1.35x: the pictures are lit for a big window, at icon size the dark metal sinks into the slot
    for (let c = 0; c < 3; c++) img.px[q + c] = Math.min(img.px[q + c] * 1.35, a);
  }
  return img;
}

// ------------------------------------------------------------------ image helpers (premultiplied float RGBA)
function readPng(f) {   // 8-bit RGBA PNG (what render.js writes) -> image
  const b = fs.readFileSync(f); let o = 8, w, h; const idat = [];
  while (o < b.length) { const l = b.readUInt32BE(o), t = b.toString('latin1', o + 4, o + 8); if (t === 'IHDR') { w = b.readUInt32BE(o + 8); h = b.readUInt32BE(o + 12); } if (t === 'IDAT') idat.push(b.subarray(o + 8, o + 8 + l)); o += 12 + l; }
  const raw = require('zlib').inflateSync(Buffer.concat(idat)), st = w * 4, img = blank(w, h); let prev = new Uint8Array(st);
  for (let y = 0; y < h; y++) {
    const ft = raw[y * (st + 1)], line = raw.subarray(y * (st + 1) + 1, (y + 1) * (st + 1)), cur = new Uint8Array(st);
    for (let x = 0; x < st; x++) { const a = x >= 4 ? cur[x - 4] : 0, bb = prev[x], c = x >= 4 ? prev[x - 4] : 0; let v = line[x];
      if (ft === 1) v += a; else if (ft === 2) v += bb; else if (ft === 3) v += (a + bb) >> 1; else if (ft === 4) { const pp = a + bb - c, pa = Math.abs(pp - a), pb = Math.abs(pp - bb), pc = Math.abs(pp - c); v += pa <= pb && pa <= pc ? a : pb <= pc ? bb : c; }
      cur[x] = v & 255; }
    for (let x = 0; x < w; x++) { const al = cur[x * 4 + 3] / 255, q = (y * w + x) * 4; for (let c = 0; c < 3; c++) img.px[q + c] = cur[x * 4 + c] / 255 * al; img.px[q + 3] = al; }
    prev = cur;
  }
  return img;
}
function rotate(img, ang, bright) {   // turned by ang (radians), colors x bright (kept under alpha)
  const co = Math.cos(ang), si = Math.sin(ang), W = Math.ceil(Math.abs(img.w * co) + Math.abs(img.h * si)) + 2, H = Math.ceil(Math.abs(img.w * si) + Math.abs(img.h * co)) + 2, out = blank(W, H);
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    const dx = x + 0.5 - W / 2, dy = y + 0.5 - H / 2, u = dx * co + dy * si + img.w / 2, v = -dx * si + dy * co + img.h / 2;
    if (u < 0 || v < 0 || u >= img.w || v >= img.h) continue;
    const p = sample(img, u - 0.5, v - 0.5), q = (y * W + x) * 4;
    for (let c = 0; c < 3; c++) out.px[q + c] = Math.min(p[c] * bright, p[3]); out.px[q + 3] = p[3];
  }
  return out;
}
function blank(w, h) { return { w, h, px: new Float32Array(w * h * 4) }; }
function sample(img, x, y) {   // bilinear, outside = transparent
  const x0 = Math.floor(x), y0 = Math.floor(y), fx = x - x0, fy = y - y0, out = [0, 0, 0, 0];
  for (const [dx, dy, wt] of [[0, 0, (1 - fx) * (1 - fy)], [1, 0, fx * (1 - fy)], [0, 1, (1 - fx) * fy], [1, 1, fx * fy]]) {
    const xx = x0 + dx, yy = y0 + dy; if (xx < 0 || yy < 0 || xx >= img.w || yy >= img.h || !wt) continue;
    const q = (yy * img.w + xx) * 4; for (let c = 0; c < 4; c++) out[c] += img.px[q + c] * wt;
  }
  return out;
}
// draw src over dst, scaled to fit (bw x bh) centred at (cx, cy); supersampled 4x4 per destination pixel
function drawFit(dst, src, cx, cy, bw, bh, nearest) {
  const s = Math.min(bw / src.w, bh / src.h), w = src.w * s, h = src.h * s, ox = cx - w / 2, oy = cy - h / 2;
  for (let y = Math.floor(oy); y < Math.ceil(oy + h); y++) for (let x = Math.floor(ox); x < Math.ceil(ox + w); x++) {
    if (x < 0 || y < 0 || x >= dst.w || y >= dst.h) continue;
    const acc = [0, 0, 0, 0];
    for (let sy = 0; sy < 4; sy++) for (let sx = 0; sx < 4; sx++) {
      const u = (x + (sx + 0.5) / 4 - ox) / s, v = (y + (sy + 0.5) / 4 - oy) / s;
      if (u < 0 || v < 0 || u >= src.w || v >= src.h) continue;
      const p = nearest ? (() => { const q = (Math.floor(v) * src.w + Math.floor(u)) * 4; return [src.px[q], src.px[q + 1], src.px[q + 2], src.px[q + 3]]; })() : sample(src, u - 0.5, v - 0.5);
      for (let c = 0; c < 4; c++) acc[c] += p[c] / 16;
    }
    const q = (y * dst.w + x) * 4, k = 1 - acc[3];
    for (let c = 0; c < 4; c++) dst.px[q + c] = acc[c] + dst.px[q + c] * k;
  }
}
function downsample(img, w, h) {   // area average
  const out = blank(w, h), sx = img.w / w, sy = img.h / h;
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const acc = [0, 0, 0, 0]; let n = 0;
    for (let yy = Math.floor(y * sy); yy < Math.ceil((y + 1) * sy); yy++) for (let xx = Math.floor(x * sx); xx < Math.ceil((x + 1) * sx); xx++) {
      const q = (yy * img.w + xx) * 4; for (let c = 0; c < 4; c++) acc[c] += img.px[q + c]; n++;
    }
    const q = (y * w + x) * 4; for (let c = 0; c < 4; c++) out.px[q + c] = acc[c] / n;
  }
  return out;
}
const rgb = c => [((c >> 16) & 255) / 255, ((c >> 8) & 255) / 255, (c & 255) / 255];

// PSO-style hex backdrop (flat top, like the action palette): dark navy, scanlines, rim in the item color
const HW = 100, HH = 86;   // working size (2x the disc's 50x43 cells)
function hexInside(x, y, inset) {
  const cx = HW / 2, cy = HH / 2, dx = Math.abs(x - cx), dy = Math.abs(y - cy), hw = HW / 2 - inset, hh = HH / 2 - inset;
  return dy <= hh && dx <= hw - dy * (hw / 2) / hh;
}
function hexBack(rim) {
  const img = blank(HW, HH), rc = rgb(rim);
  for (let y = 0; y < HH; y++) for (let x = 0; x < HW; x++) {
    const px = x + 0.5, py = y + 0.5, q = (y * HW + x) * 4;
    let c = null;
    if (hexInside(px, py, 7)) { const t = y / HH, line = (y >> 1) & 1 ? 0.75 : 1; c = [(0.08 - 0.05 * t) * line, (0.16 - 0.10 * t) * line, (0.32 - 0.18 * t) * line]; }
    else if (hexInside(px, py, 3)) c = rc.map(v => v * 0.85);
    else if (hexInside(px, py, 0)) c = [0.02, 0.03, 0.06];
    if (c) { img.px[q] = c[0]; img.px[q + 1] = c[1]; img.px[q + 2] = c[2]; img.px[q + 3] = 1; }
  }
  return img;
}
function recolor(img, col, dark) {   // luminance -> dark..col, alpha kept
  const c = rgb(col), d = rgb(dark), out = blank(img.w, img.h);
  for (let i = 0; i < img.w * img.h; i++) {
    const a = img.px[i * 4 + 3]; if (!a) continue;
    const l = Math.max(img.px[i * 4], img.px[i * 4 + 1], img.px[i * 4 + 2]) / a;
    for (let k = 0; k < 3; k++) out.px[i * 4 + k] = (d[k] + (c[k] - d[k]) * Math.min(1, l * 1.15)) * a;
    out.px[i * 4 + 3] = a;
  }
  return out;
}

// keep only the bright glyph of a palette hex (drops PSO's own dark hex behind it), painted in col
function glyphOnly(img, col) {
  const c = rgb(col), out = blank(img.w, img.h);
  for (let i = 0; i < img.w * img.h; i++) {
    const a = img.px[i * 4 + 3]; if (!a) continue;
    const l = Math.max(img.px[i * 4], img.px[i * 4 + 1], img.px[i * 4 + 2]) / a, g = Math.max(0, Math.min(1, (l - 0.32) * 2.4)) * a;
    const hi = Math.max(0, (l - 0.8) * 2.5);   // the brightest parts go toward white (glowing core)
    for (let k = 0; k < 3; k++) out.px[i * 4 + k] = (c[k] + (1 - c[k]) * hi) * g;
    out.px[i * 4 + 3] = g;
  }
  return out;
}

// ------------------------------------------------------------------ the set (order = enum in src/common.h)
// tekker picture entries: ItemKT.afs index = item ID - 0x94 (IDs from TextEnglish collection 0)
const WEAPONS = [
  ['saber', 0, 5, 0x78DCFF], ['sword', 8, 13, 0xFFF0A0], ['dagger', 16, 20, 0xC8FFC8], ['partisan', 24, 31, 0xB4C8FF],
  ['slicer', 32, 37, 0x8CFFDC], ['handgun', 40, 45, 0xFFFF8C], ['rifle', 64, 166, 0xFFC878], ['mechgun', 48, 205, 0xFFE664],
  ['shot', 56, 115, 0xFFB450],
  // item overhaul (ItemKT entry = the PMT item ID - 0x94): Twin Swords = Musashi 235 / Asuka 237 (user 2026-12-11: was Double Saber 96, the wrong weapon), Bazooka = NUG2000-Bazooka 246
  // / Ano Bazooka 400 (the mod's BB picture). Katana: below, from the 3D model.
  // 2026-12-10b: Launcher (wide beam) = Photon Launcher's picture 240 (user) / Phonon Maser 385 (the mod's BB picture)
  ['dsaber', 235, 237, 0xFFC8E6], ['bazooka', 246, 400, 0xFF965A], ['launcher', 240, 385, 0x96E6FF],
];
// technique hexes in texture 4 (5 x 5 cells of 50 x 43): [row, col]
// Rabarta = the snowflake hex [2, 2] (was named Gibarta with the Gibarta hex [1, 2]; its nova is Rabarta-like)
const TECHS = [
  ['foie', 0, 1], ['gifoie', 1, 1], ['rafoie', 2, 1], ['barta', 0, 2], ['rabarta', 2, 2], ['zonde', 0, 0], ['gizonde', 1, 0],
  ['grants', 0, 4], ['megid', 1, 4], ['resta', 1, 3],
  ['gibarta', 1, 2],   // PSO's own Gibarta hex
];
// Photon Blast hexes, texture 4 (PSO TWindowActionPalette group 5 = lbl_804CDDC8 cells, PB order Farlla..Mylla): [row, col]
const PBS = [['farlla', 4, 4], ['estlla', 3, 3], ['golla', 4, 3], ['pilla', 3, 4], ['leilla', 4, 2], ['mylla', 3, 2]];
const TRAPS = [['dtrap', 0, 0xFF4632], ['ftrap', 1, 0x5AAAFF], ['ctrap', 2, 0xFFDC3C]];
// units: [texture, row, col] in the 32 x 32 pictogram grids
const UNITS = [['power', 8, 6, 0], ['mind', 8, 6, 1], ['arms', 8, 6, 2], ['legs', 9, 4, 1], ['hp', 8, 7, 0], ['ability', 9, 0, 5], ['luck', 9, 2, 7], ['mag', 8, 6, 7],
  ['battle', 9, 4, 4], ['technique', 8, 5, 7], ['tp', 8, 7, 1]];
// fused units: the lead unit's pictogram with the other's small in the corner, red frame (src/data.c g_units order)
const FUSED = [['v101', 'battle', 'power'], ['ssaint', 'luck', 'battle'], ['gunner', 'arms', 'power'], ['smartlink', 'luck', 'arms'],
  ['v502', 'technique', 'mind'], ['adept', 'mind', 'tp'], ['divine', 'hp', 'legs'], ['magres', 'mag', 'ability']];

// level tiers (src/common.h COL_TIER_*: rarity_color): rims of every item icon follow the item's level.
// suffix '' = Lv1-4 white, '_1' = past half green, '_2' = max yellow, '_r' = evolved / rare red
const TIERS = [['', 0xEBEBF0], ['_1', 0x6EEB78], ['_2', 0xFFE150], ['_r', 0xFF5A50]];
// a tier rim laid over an icon that has none of its own (technique hexes, unit tiles)
function hexRim(img, col) {
  const out = blank(img.w, img.h); out.px.set(img.px); const rc = rgb(col);
  for (let y = 0; y < HH; y++) for (let x = 0; x < HW; x++) {
    const px = x + 0.5, py = y + 0.5, q = (y * HW + x) * 4;
    if (!hexInside(px, py, 0) || hexInside(px, py, 4)) continue;
    const c = hexInside(px, py, 1) ? rc.map(v => v * 0.85) : [0.02, 0.03, 0.06];
    out.px[q] = c[0]; out.px[q + 1] = c[1]; out.px[q + 2] = c[2]; out.px[q + 3] = 1;
  }
  return out;
}
const SMALL = [26, 22], LARGE = [42, 36], USMALL = 18, ULARGE = 28;
const icons = [];   // {name, img}
function addHex(name, big) { icons.push({ name: name + '_s', img: downsample(big, SMALL[0] * 4, SMALL[1] * 4) }); icons.push({ name: name + '_l', img: downsample(big, LARGE[0] * 4, LARGE[1] * 4) }); }
function finish(i) { return downsample(i.img, i.img.w / 4, i.img.h / 4); }

// weapons: base and rare (the rare gets a red rim, PSO's rare name color)
function tekkerIcon(name, entry, rim) { modelIcon(name, tekker(entry), rim, null); }
function modelIcon(name, pic, rim, glow) {
  if (glow) {   // a soft halo of this color round the weapon
    const g = blank(pic.w + 16, pic.h + 16), gc = rgb(glow);
    for (let y = 0; y < g.h; y++) for (let x = 0; x < g.w; x++) {
      let a = 0;
      for (let dy = -6; dy <= 6; dy += 2) for (let dx = -6; dx <= 6; dx += 2) { const sx = x - 8 + dx, sy = y - 8 + dy; if (sx >= 0 && sy >= 0 && sx < pic.w && sy < pic.h) a = Math.max(a, pic.px[(sy * pic.w + sx) * 4 + 3] * (1 - Math.hypot(dx, dy) / 9)); }
      const q = (y * g.w + x) * 4; a *= 0.85; for (let c = 0; c < 3; c++) g.px[q + c] = gc[c] * a; g.px[q + 3] = a;
    }
    drawFit(g, pic, g.w / 2, g.h / 2, pic.w, pic.h); pic = g;
  }
  for (const small of [1, 0]) {   // the HUD size gets a fattened weapon (thin blades vanish at 26 px otherwise)
    const big = hexBack(rim);
    if (small) for (const [dx, dy] of [[-1.5, 0], [1.5, 0], [0, -1.5], [0, 1.5], [-1, -1], [1, 1], [-1, 1], [1, -1]]) drawFit(big, pic, HW / 2 + dx, HH / 2 + dy, 86, 72);
    drawFit(big, pic, HW / 2, HH / 2, 86, 72);
    const up = upscale(big);
    if (small) icons.push({ name: name + '_s', img: downsample(up, SMALL[0] * 4, SMALL[1] * 4) });
    else icons.push({ name: name + '_l', img: downsample(up, LARGE[0] * 4, LARGE[1] * 4) });
  }
}
for (const [n, kt, rare] of WEAPONS) for (const [suffix, rim] of TIERS) tekkerIcon('w_' + n + suffix, suffix === '_r' ? rare : kt, rim);
// second evolves (_r2): Cannon Rouge 399 (Bazooka, the mod's BB picture), Guilty Light 241 (Launcher)
tekkerIcon('w_bazooka_r2', 399, 0xFF5A50);
tekkerIcon('w_launcher_r2', 241, 0xFF5A50);
// user 2026-12-12: Excalibur (Saber) = BB ItemKTep4 396; Fire Scepter: Agni (Gifoie) = Agni 90; Mercurius Rod (Grants) = BB 445
modelIcon('w_saber_r2', tekker(396, true), 0xFF5A50, null);
tekkerIcon('t_gifoie_r2', 90, 0xFF5A50);
modelIcon('t_grants_r2', tekker(445, true), 0xFF5A50, null);
// Katana: PSO's KATANA and OROTIAGITO are the same model (ItemModel 15, texture 15) and neither has a tekker picture
// (both entries are the placeholder), so they are rendered from the model by tools/sprites.js; Agito = Agito (1975) 104.
// Orotiagito gets a red-violet glow so it does not look like the plain Katana.
const katanaPic = (() => {
  const tmp = fs.mkdtempSync(path.join(require('os').tmpdir(), 'rsicon'));
  require('child_process').execFileSync(process.execPath, [path.join(__dirname, 'sprites.js'), '--out', tmp], { env: { ...process.env, WEAPON_PICS: 'katana=15:15', WSCALE: '16' }, stdio: 'ignore' });
  const t = readPng(path.join(tmp, 'katana.png')); fs.rmSync(tmp, { recursive: true, force: true });
  return rotate(t, -0.62, 3.4);   // lie it on the diagonal like the tekker pictures, brightened (the blade is near-black)
})();
for (const [suffix, rim] of TIERS) modelIcon('w_katana' + suffix, suffix === '_r' ? tekker(104) : katanaPic, rim, null);
modelIcon('w_katana_r2', katanaPic, 0xFF5A50, 0xC850FF);
// combo rares (two Lv8 items fused): the PSO rare's tekker picture, red rim. ItemKT entries checked on a contact sheet
// (Lavis Cannon 125, Blade Dance 21, Vjaya 30, H&S25 Justice 54, Agni 90, Dagon 91, Indra 92, Soul Banish 114;
// c_crush = the Shot + Bazooka combo, now named Baranz Launcher: Baranz Launcher 200 (was Crush Bullet 61))
for (const [n, e] of [['lavis', 134], ['bdance', 21], ['vjaya', 30], ['justice', 54], ['crush', 200], ['agni', 132], ['dagon', 91], ['indra', 92], ['sbanish', 114]])
  tekkerIcon('c_' + n, e, 0xFF5A50);
// armors / barriers: a PSO pictogram (hyouji textures 8 / 9, dark glyph on a white tile) inverted into a glowing
// glyph on the hex, in the item's color; the rare (_r) gets the red rim
function pictoGlyph(tex, r, c, col) {
  const t = cutHyouji(tex, 'f256_hyouji_b.pvp', c * 32 + 3, r * 32 + 3, 26, 26), cc = rgb(col), out = blank(t.w, t.h);
  for (let i = 0; i < t.w * t.h; i++) {
    const a = t.px[i * 4 + 3]; if (!a) continue;
    const l = Math.max(t.px[i * 4], t.px[i * 4 + 1], t.px[i * 4 + 2]) / a, g = Math.max(0, Math.min(1, (0.6 - l) * 3)) * a;
    for (let k = 0; k < 3; k++) out.px[i * 4 + k] = (cc[k] * 0.8 + 0.2) * g;
    out.px[i * 4 + 3] = g;
  }
  // drop isolated pixels (the cell's corner dots), so they don't skew the centring
  const A = (x, y) => x >= 0 && y >= 0 && x < t.w && y < t.h ? out.px[(y * t.w + x) * 4 + 3] > 0.15 : false;
  const lone = [];
  for (let y = 0; y < t.h; y++) for (let x = 0; x < t.w; x++) if (A(x, y)) {
    let nb = 0; for (let dy = -2; dy <= 2; dy++) for (let dx = -2; dx <= 2; dx++) if ((dx || dy) && A(x + dx, y + dy)) nb++;
    if (nb < 4) lone.push((y * t.w + x) * 4);
  }
  for (const q of lone) for (let k = 0; k < 4; k++) out.px[q + k] = 0;
  // centre the glyph itself (the pictograms sit off-centre in their 32 px cells: snowflake, heart, shield)
  let x0 = t.w, y0 = t.h, x1 = -1, y1 = -1;
  for (let y = 0; y < t.h; y++) for (let x = 0; x < t.w; x++) if (out.px[(y * t.w + x) * 4 + 3] > 0.15) { x0 = Math.min(x0, x); y0 = Math.min(y0, y); x1 = Math.max(x1, x); y1 = Math.max(y1, y); }
  const S = Math.max(x1 - x0 + 1, y1 - y0 + 1) + 2, c2 = blank(S, S), ox = Math.floor((S - (x1 - x0 + 1)) / 2) - x0, oy = Math.floor((S - (y1 - y0 + 1)) / 2) - y0;
  for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) for (let k = 0; k < 4; k++) c2.px[((y + oy) * S + x + ox) * 4 + k] = out.px[(y * t.w + x) * 4 + k];
  return c2;
}
const GEAR = [['shock', 8, 5, 5, 0xFFF06E], ['psy', 8, 7, 2, 0xC896FF], ['cross', 9, 4, 1, 0x96E6FF], ['brave', 9, 4, 4, 0xFFAA5A],
              ['barrier', 8, 6, 3, 0x8CC8FF], ['flame', 8, 5, 3, 0xFF6E32], ['freeze', 8, 5, 4, 0x78D2FF], ['regene', 9, 1, 6, 0x78FFAA],
              // item overhaul: Giga Frame (arrow), Grand Armor (spread arrows), Sacred Cloth (watch), Dragon Frame (burst),
              // Plasma Barrier (cross: deletes a shot), Hard Shield (spiral: slows)
              ['giga', 9, 5, 0, 0xAAC88C], ['grand', 9, 5, 3, 0xE67878], ['sacred', 9, 3, 0, 0xF0F0FF], ['dragon', 8, 5, 6, 0xDC323C],
              ['plasma', 8, 2, 6, 0x9678FF], ['hard', 9, 7, 3, 0xAABED2]];
// gear sets (armor + barrier): both glyphs on one hex, red rim
const SETS = [['guardwave', 'psy', 'barrier'], ['dffield', 'cross', 'plasma'], ['luminous', 'brave', 'flame'], ['aura', 'shock', 'freeze'],
  ['revival', 'giga', 'regene'], ['guardian', 'grand', 'hard'], ['holiness', 'sacred', 'regene'], ['ignition', 'dragon', 'barrier']];
for (const [n, tex, r, c, col] of GEAR) for (const [suffix, rim] of TIERS) {
  const big = hexBack(rim);
  drawFit(big, pictoGlyph(tex, r, c, col), HW / 2, HH / 2, 54, 54, true);
  addHex('g_' + n + suffix, upscale(big));
}
for (const [n, a, b] of SETS) {
  const G = Object.fromEntries(GEAR.map(g => [g[0], g])), big = hexBack(0xFF5A50), ga = G[a], gb = G[b];
  drawFit(big, pictoGlyph(ga[1], ga[2], ga[3], ga[4]), HW / 2 - 13, HH / 2 - 4, 34, 34, true);
  drawFit(big, pictoGlyph(gb[1], gb[2], gb[3], gb[4]), HW / 2 + 13, HH / 2 + 5, 34, 34, true);
  addHex('s_' + n, upscale(big));
}
// new combo rares, PSO's own pictures: Final Impact 63 (Rifle + Launcher), Psycho Wand 132 (was Prophets of Motav 187, a book; user 2026-12-11), Meteor Smash 62.
{ // Frost Chaos Mine (Freeze + Confuse Trap combo): the trap hex in violet, red rim
  const big = hexBack(0xFF5A50);
  drawFit(big, glyphOnly(cutHyouji(5, 'f256_actionpallet_b.pvp', 4 * 50, 1 * 43, 50, 43), 0xAA8CFF), HW / 2, HH / 2, HW, HH, true);
  addHex('c_fchaos', upscale(big));
}
// Sange & Yasha has only the placeholder: Sange 238 and Yasha 239 side by side. Snow Queen's entry is a mag picture:
// Frozen Shooter 166 (its other half in PSO) in icy white-blue.
// user 2026-12-12: c_agni (Foie + Rafoie, now Psycho Wand) = 132, c_motav (Gifoie + Gizonde, now Magical Piece) = 130
for (const [n, e] of [['fimpact', 63], ['motav', 130], ['msmash', 62]]) tekkerIcon('c_' + n, e, 0xFF5A50);
{ const a = tekker(238), b = tekker(239), p = blank(Math.max(a.w, b.w) + 30, Math.max(a.h, b.h) + 30);
  drawFit(p, a, p.w / 2 - 12, p.h / 2 - 8, a.w, a.h); drawFit(p, b, p.w / 2 + 12, p.h / 2 + 8, b.w, b.h); modelIcon('c_sange', p, 0xFF5A50, null); }
{ const t = tekker(166), ice = blank(t.w, t.h);
  for (let i = 0; i < t.w * t.h; i++) { const a = t.px[i * 4 + 3], l = (t.px[i * 4] + t.px[i * 4 + 1] + t.px[i * 4 + 2]) / 3; ice.px[i * 4] = Math.min(a, l * 0.85); ice.px[i * 4 + 1] = Math.min(a, l * 1.05); ice.px[i * 4 + 2] = Math.min(a, l * 1.3 + 0.1 * a); ice.px[i * 4 + 3] = a; }
  modelIcon('c_snowq', ice, 0xFF5A50, null); }
for (const [n, r, c] of TECHS) {
  const big = blank(HW, HH);
  drawFit(big, cutHyouji(4, 'f256_actionpallet_a.pvp', c * 50, r * 43, 50, 43), HW / 2, HH / 2, HW, HH, true);
  for (const [suffix, rim] of TIERS) addHex('t_' + n + suffix, upscale(hexRim(big, rim)));
}
for (const [n, r, c] of PBS) {   // p_<pb>: PSO's own blast hex, no tier rim
  const big = blank(HW, HH);
  drawFit(big, cutHyouji(4, 'f256_actionpallet_a.pvp', c * 50, r * 43, 50, 43), HW / 2, HH / 2, HW, HH, true);
  addHex('p_' + n, upscale(big));
}
for (const [n, r, col] of TRAPS) for (const [suffix, rim] of TIERS) {
  const big = hexBack(rim);
  const glyph = glyphOnly(cutHyouji(5, 'f256_actionpallet_b.pvp', 4 * 50, r * 43, 50, 43), col);
  drawFit(big, glyph, HW / 2, HH / 2, HW, HH, true);
  addHex('t_' + n + suffix, upscale(big));
}


const UG = {};
function unitTile(n, g, small, suffix, rim) {
    const big = blank(64, 64); drawFit(big, g, 32, 32, 64, 64, true);
    if (small) drawFit(big, small, 47, 47, 26, 26, true);
    const rc = rgb(rim);
    for (let y = 0; y < 64; y++) for (let x = 0; x < 64; x++) {
      const d = Math.min(x, y, 63 - x, 63 - y); if (d >= 5) continue;
      const c = d === 0 ? [0.02, 0.03, 0.06] : rc.map(v => v * 0.9), q = (y * 64 + x) * 4;
      big.px[q] = c[0]; big.px[q + 1] = c[1]; big.px[q + 2] = c[2]; big.px[q + 3] = 1;
    }
    const up = blank(256, 256); drawFit(up, big, 128, 128, 256, 256);
    icons.push({ name: 'u_' + n + suffix + '_s', img: downsample(up, USMALL * 4, USMALL * 4) });
    icons.push({ name: 'u_' + n + suffix + '_l', img: downsample(up, ULARGE * 4, ULARGE * 4) });
}
for (const [n, tex, r, c] of UNITS) {   // white / green / yellow by level, red = Heavenly
  const g = UG[n] = recolor(cutHyouji(tex, 'f256_hyouji_b.pvp', c * 32, r * 32, 32, 32), 0xFFD88C, 0x1A1208);
  for (const [suffix, rim] of TIERS) unitTile(n, g, null, suffix, rim);
}
for (const [n, a, b] of FUSED) for (const [suffix, rim] of TIERS.slice(3)) unitTile(n, UG[a], UG[b], suffix, rim);
function upscale(img) { const out = blank(img.w * 4, img.h * 4); drawFit(out, img, out.w / 2, out.h / 2, out.w, out.h); return out; }

// ------------------------------------------------------------------ write
const done = icons.map(i => ({ name: i.name, img: finish(i) }));
const head = Buffer.alloc(8 + done.length * 24); head.write('RSI1'); head.writeUInt32LE(done.length, 4);
let off = head.length; const bodies = [];
done.forEach((d, k) => {
  const { w, h, px } = d.img, b = Buffer.alloc(w * h * 4);
  for (let i = 0; i < w * h; i++) {
    const a = px[i * 4 + 3], un = c => a > 0 ? Math.round(Math.min(1, px[i * 4 + c] / a) * 255) : 0;
    b.writeUInt32LE(((Math.round(a * 255) << 24) | (un(0) << 16) | (un(1) << 8) | un(2)) >>> 0, i * 4);
  }
  head.write(d.name.slice(0, 15), 8 + k * 24, 'latin1'); head.writeUInt16LE(w, 8 + k * 24 + 16); head.writeUInt16LE(h, 8 + k * 24 + 18); head.writeUInt32LE(off, 8 + k * 24 + 20);
  bodies.push(b); off += b.length;
});
fs.writeFileSync(path.join(OUT, 'icons.dat'), Buffer.concat([head, ...bodies]));
console.log('icons.dat:', done.length, 'icons,', off, 'bytes');

if (PREVIEW) {   // large icons on a PSO-blue background, 8 per row, 3x
  const big = done.filter(d => d.name.endsWith('_l')).concat(done.filter(d => d.name.endsWith('_s')));
  const S = 3, cw = 46 * S, ch = 40 * S, cols = 10, rows = Math.ceil(big.length / cols), W = cols * cw, H = rows * ch, img = new Uint8Array(W * H * 4);
  for (let i = 0; i < W * H; i++) img.set([24, 40, 70, 255], i * 4);
  big.forEach((d, k) => {
    const ox = (k % cols) * cw + 4, oy = Math.floor(k / cols) * ch + 4;
    for (let y = 0; y < d.img.h * S; y++) for (let x = 0; x < d.img.w * S; x++) {
      const q = (Math.floor(y / S) * d.img.w + Math.floor(x / S)) * 4, p = ((oy + y) * W + ox + x) * 4, a = d.img.px[q + 3];
      for (let c = 0; c < 3; c++) img[p + c] = Math.min(255, d.img.px[q + c] * 255 + img[p + c] * (1 - a));
    }
  });
  fs.writeFileSync(path.join(OUT, 'icons_preview.png'), R.png(img, W, H));
}
