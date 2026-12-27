// node tools/varsheet.js <sprites.dat> <out.png> <sprite,...> [scale] [hair r,g,b;r,g,b...]
// Contact sheet of color variants (cosmetics), read back from sprites.dat exactly as the game decodes it:
// one row per sprite, one column per variant palette (VAR1 block). With hair colors: one extra row per
// hair color (variant 0 body). Checks that the shared indices look right in every palette.
'use strict';
const fs = require('fs'), path = require('path');
const R = require(path.resolve(__dirname, '../../../_npc_previews/tools/render.js'));
const [datF, out, names, sc, hairArg] = process.argv.slice(2);
const S = +(sc || 2);
const b = fs.readFileSync(datF);
const ng = b.readUInt32LE(4), ns = b.readUInt32LE(8), ds = b.readUInt32LE(12);
const palAt = 16, tabAt = palAt + ng * 768, dataAt = tabAt + ns * 48, varAt = dataAt + ds;
const spr = {};
for (let i = 0; i < ns; i++) { const t = tabAt + i * 48; spr[b.toString('latin1', t, t + 32).replace(/\0.*$/s, '')] = { w: b.readUInt16LE(t + 32), h: b.readUInt16LE(t + 34), g: b.readUInt16LE(t + 40), off: b.readUInt32LE(t + 44) }; }
const vars = {};
if (varAt + 8 <= b.length && b.toString('latin1', varAt, varAt + 4) === 'VAR1') {
  let o = varAt + 8;
  for (let k = 0, n = b.readUInt32LE(varAt + 4); k < n; k++) {
    const g = b.readUInt16LE(o), nv = b[o + 2], hs = b[o + 3], hn = b[o + 4], at = o;
    vars[g] = { nv, hs, hn, pal: v => b.subarray(at + 8 + v * 768, at + 8 + (v + 1) * 768), label: v => b.toString("latin1", at + 8 + nv * 768 + v * 24, at + 8 + nv * 768 + v * 24 + 24).replace(/\0.*$/s, '') };
    o += 8 + nv * 768 + nv * 24;
  }
}
function decode(s, pal, hair) {
  const px = new Uint8Array(s.w * s.h * 4), base = dataAt + s.off;
  const hs = pal[1], as = pal[0], ts = pal[2];   // hair ramp, light (added), see-through (50% blend) starts
  for (let y = 0; y < s.h; y++) {
    let o = base + b.readUInt32LE(base + y * 4); const nsp = b.readUInt16LE(o); o += 2;
    for (let k = 0; k < nsp; k++) {
      const x0 = b.readUInt16LE(o), len = b.readUInt16LE(o + 2); o += 4;
      for (let j = 0; j < len; j++) {
        const ix = b[o + j], q = ((y * s.w) + x0 + j) * 4;
        let c = [pal[ix * 3], pal[ix * 3 + 1], pal[ix * 3 + 2]];
        if (hair && hs && ix >= hs && ix < hs + 16) { const f = (ix - hs) / 15; c = hair.map(v => Math.min(255, Math.round(v * f))); }
        px.set([...c, as && ix >= as ? 100 : ts && ix >= ts ? 150 : 255], q);   // alpha = pixel class, drawn like the game
      }
      o += len;
    }
  }
  return px;
}
const list = names.split(',').filter(n => spr[n]);
const hairs = hairArg ? hairArg.split(';').map(s => s.split(',').map(Number)) : [];
const rows = [];
for (const n of list) {
  const s = spr[n], v = vars[s.g], nv = v ? v.nv : 1;
  const row = []; for (let i = 0; i < (process.env.VS_MAX ? Math.min(nv, +process.env.VS_MAX) : nv); i++) row.push(decode(s, v ? v.pal(i) : b.subarray(palAt + s.g * 768, palAt + (s.g + 1) * 768)));
  rows.push({ s, row });
  if (v) console.log(n, nv, 'variants:', [...Array(nv).keys()].map(i => v.label(i)).join(' | '));
  if (hairs.length && v && v.hs) rows.push({ s, row: hairs.map(h => decode(s, v.pal(0), h)) });
}
const cw = Math.max(...rows.map(r => r.s.w)) + 2, ch = Math.max(...rows.map(r => r.s.h)) + 2;
const cols = Math.max(...rows.map(r => r.row.length)), W = cols * cw * S, H = rows.length * ch * S;
const img = new Uint8Array(W * H * 4);
for (let i = 0; i < W * H; i++) img.set([62, 92, 52, 255], i * 4);
rows.forEach((r, ri) => r.row.forEach((px, ci) => {
  for (let y = 0; y < r.s.h; y++) for (let x = 0; x < r.s.w; x++) {
    const o = (y * r.s.w + x) * 4; if (!px[o + 3]) continue;
    for (let dy = 0; dy < S; dy++) for (let dx = 0; dx < S; dx++) { const q = (((ri * ch + 1 + y) * S + dy) * W + (ci * cw + 1 + x) * S + dx) * 4;
      for (let c = 0; c < 3; c++) img[q + c] = px[o + 3] === 100 ? Math.min(255, img[q + c] + px[o + c]) : px[o + 3] === 150 ? (img[q + c] + px[o + c]) >> 1 : px[o + c]; }
  }
}));
fs.writeFileSync(out, R.png(img, W, H));
console.log(out, W + 'x' + H);
