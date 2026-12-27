// node tools/eqsheet.js <dir> <out.png> <pose a|b|c> <firstLook> <lastLook> [scale] [classes]
// Labelled grid of the EQUIP_PREVIEW renders (sprites.js EQUIP_PREVIEW=1 --preview --out <dir>):
// rows = classes, columns = equip looks n..m, one pose, drawn from sprites.dat like the game (see-through + light pixels). Column headers = look keys, row headers = class letters.
const fs = require('fs'), path = require('path'), zlib = require('zlib');
const R = require(path.resolve(__dirname, '../../../_npc_previews/tools/render.js'));
const [dir, out, pose, a0, a1, sc, clsArg] = process.argv.slice(2); const S = +(sc || 2);
// 3x5 font
const F = { a: '010101111101101', b: '110101110101110', c: '011100100100011', d: '110101101101110', e: '111100110100111', f: '111100110100100', g: '011100101101011', h: '101101111101101', i: '111010010010111', j: '001001001101010', k: '101101110101101', l: '100100100100111', m: '101111111101101', n: '110101101101101', o: '010101101101010', p: '110101110100100', q: '010101101110011', r: '110101110101101', s: '011100010001110', t: '111010010010010', u: '101101101101111', v: '101101101101010', w: '101101111111101', x: '101101010101101', y: '101101010010010', z: '111001010100111' };
// sprites.dat decoded like the game draws it: index >= addStart = added (photon light), >= transStart = 50% blend
const D = fs.readFileSync(path.join(dir, 'sprites.dat')), ng = D.readUInt32LE(4), ns = D.readUInt32LE(8);
const PAL = 16, TAB = PAL + ng * 768, DAT = TAB + ns * 48, by = new Map();
for (let i = 0; i < ns; i++) { const t = TAB + i * 48, name = D.toString('latin1', t, t + 32).replace(/\0.*$/s, '');
  by.set(name, { w: D.readUInt16LE(t + 32), h: D.readUInt16LE(t + 34), ax: D.readInt16LE(t + 36), ay: D.readInt16LE(t + 38), g: D.readUInt16LE(t + 40), off: DAT + D.readUInt32LE(t + 44) }); }
const pix = (sp, cb) => { const p = PAL + sp.g * 768, as = D[p], ts = D[p + 2];
  for (let y = 0; y < sp.h; y++) { let o = sp.off + D.readUInt32LE(sp.off + y * 4); const n = D.readUInt16LE(o); o += 2;
    for (let k = 0; k < n; k++) { const x0 = D.readUInt16LE(o), len = D.readUInt16LE(o + 2); o += 4;
      for (let q = 0; q < len; q++) { const i = D[o + q], c = [D[p + i * 3], D[p + i * 3 + 1], D[p + i * 3 + 2]]; cb(x0 + q, y, c, as && i >= as ? 2 : ts && i >= ts ? 1 : 0); }
      o += len; } } };
const list = [...by.keys()].map(n => [n]);
const classes = (clsArg || 'ABCDEFGHIJKL').split('');
// EQ_STACK='pl_{c}_1,br_frz_{c}_1;...' : columns = ';' groups of sprites drawn on top of each other (any sprite names, {c} = class)
const STACK = process.env.EQ_STACK ? process.env.EQ_STACK.split(';').map(g => g.split(',')) : null;
const looks = STACK ? STACK.map((g, i) => String(i).padStart(2, '0') + '_' + g[g.length - 1].split('_')[1]) : [...new Set(list.map(a => a[0].match(/^eqp_._(\d\d)_(\w+)_.$/)).filter(Boolean).map(m => m[1] + '_' + m[2]))].sort().filter(k => +k.slice(0, 2) >= +a0 && +k.slice(0, 2) <= +a1);
const getS = (c, k) => STACK ? STACK[+k.slice(0, 2)].map(n => by.get(n.replace('{c}', c))).filter(Boolean) : [get(c, k)].filter(Boolean);
const get = (c, k) => STACK ? getS(c, k)[0] : by.get(`eqp_${c}_${k}_${pose}`) || by.get(`eqp_${c}_${k}`);
let L = 0, Rr = 0, U = 0, Dn = 0; for (const c of classes) for (const k of looks) for (const a of getS(c, k)) { { L = Math.max(L, a.ax); Rr = Math.max(Rr, a.w - a.ax); U = Math.max(U, a.ay); Dn = Math.max(Dn, a.h - a.ay); } }
let cw = (L + Rr) * S + 6, ch = (U + Dn) * S + 6;
const HX = 14, HY = 14;
const OW = HX + looks.length * cw, OH = HY + classes.length * ch, img = new Uint8Array(OW * OH * 4);
for (let i = 0; i < OW * OH; i++) img.set([64, 100, 52, 255], i * 4);
const text = (s, x, y) => { for (const ch_ of s) { const g = F[ch_]; if (g) for (let i = 0; i < 15; i++) if (g[i] === '1') for (let q = 0; q < 4; q++) { const X = x + (i % 3) * 2 + (q & 1), Y = y + Math.floor(i / 3) * 2 + (q >> 1); if (X < OW && Y < OH) img.set([255, 255, 255, 255], (Y * OW + X) * 4); } x += 8; } };
looks.forEach((k, i) => { text(k.slice(3), HX + i * cw + 4, 2); for (let y = HY; y < OH; y++) img.set([40, 70, 34, 255], (y * OW + HX + i * cw) * 4); });
classes.forEach((c, j) => { text(c.toLowerCase(), 3, HY + j * ch + ch / 2); for (let x = 0; x < OW; x++) img.set([40, 70, 34, 255], ((HY + j * ch) * OW + x) * 4); });
classes.forEach((c, j) => looks.forEach((k, i) => getS(c, k).forEach(a => {
  const ox = HX + i * cw + 3 + (L - a.ax) * S, oy = HY + j * ch + 3 + (U - a.ay) * S;
  pix(a, (x, y, col, mode) => { for (let yy = 0; yy < S; yy++) for (let xx = 0; xx < S; xx++) { const X = ox + x * S + xx, Y = oy + y * S + yy; if (X < 0 || Y < 0 || X >= OW || Y >= OH) continue;
    const o = (Y * OW + X) * 4; for (let q = 0; q < 3; q++) img[o + q] = mode === 2 ? Math.min(255, img[o + q] + col[q]) : mode === 1 ? (img[o + q] + col[q]) >> 1 : col[q]; } }); })));
fs.writeFileSync(out, R.png(img, OW, OH)); console.log(looks.length, 'looks x', classes.length, 'classes', OW, 'x', OH);
