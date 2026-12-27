// node tools/ultpairs.js <normalDir> <ultDir> <out.png> <name,...> [scale]  (ULTIMATE_PLAN.md previews)
// pairs: normal en_<name> | Ultimate en_u_<name> (facing 1, frame 0; else facing 0), 3 pairs a row, grey cards
const fs = require('fs'), path = require('path'), zlib = require('zlib');
const R = require(path.resolve(__dirname, '../../../_npc_previews/tools/render.js'));
const [nd, ud, out, names, sc] = process.argv.slice(2); const S = +(sc || 2);
function readPng(f) {
  const b = fs.readFileSync(f); let o = 8, w, h; const idat = [];
  while (o < b.length) { const l = b.readUInt32BE(o), t = b.toString('latin1', o + 4, o + 8); if (t === 'IHDR') { w = b.readUInt32BE(o + 8); h = b.readUInt32BE(o + 12); } if (t === 'IDAT') idat.push(b.subarray(o + 8, o + 8 + l)); o += 12 + l; }
  const raw = zlib.inflateSync(Buffer.concat(idat)), st = w * 4, px = new Uint8Array(w * h * 4); let prev = new Uint8Array(st);
  for (let y = 0; y < h; y++) { const ft = raw[y * (st + 1)], line = raw.subarray(y * (st + 1) + 1, (y + 1) * (st + 1)), cur = new Uint8Array(st);
    for (let x = 0; x < st; x++) { const a = x >= 4 ? cur[x - 4] : 0, bb = prev[x], c = x >= 4 ? prev[x - 4] : 0; let v = line[x];
      if (ft === 1) v += a; else if (ft === 2) v += bb; else if (ft === 3) v += (a + bb) >> 1; else if (ft === 4) { const p = a + bb - c, pa = Math.abs(p - a), pb = Math.abs(p - bb), pc = Math.abs(p - c); v += pa <= pb && pa <= pc ? a : pb <= pc ? bb : c; }
      cur[x] = v & 255; } px.set(cur, y * st); prev = cur; }
  return { w, h, px };
}
const load = d => ({ img: readPng(path.join(d, 'sprites_preview.png')), at: Object.fromEntries(fs.readFileSync(path.join(d, 'sprites_preview.txt'), 'utf8').trim().split('\n').map(l => { const a = l.split(' '); return [a[0], a.slice(1).map(Number)]; })) });
const N = load(nd), U = load(ud);
const pick = (src, base) => src.at[base + '_1_0'] ? [src, src.at[base + '_1_0']] : src.at[base + '_0_0'] ? [src, src.at[base + '_0_0']] : null;
const pairs = names.split(',').map(n => [pick(N, 'en_' + n), pick(U, 'en_u_' + n)]).filter(p => p[0] || p[1]);
const cw = Math.max(...pairs.flat().filter(Boolean).map(p => p[1][2])) * S + 8, ch = Math.max(...pairs.flat().filter(Boolean).map(p => p[1][3])) * S + 8;
const cols = 3, rows = Math.ceil(pairs.length / cols), OW = cols * (cw * 2 + 16), OH = rows * ch, img = new Uint8Array(OW * OH * 4);
for (let y = 0; y < OH; y++) for (let x = 0; x < OW; x++) { const c = x % (cw * 2 + 16); img.set(c >= cw * 2 + 8 ? [20, 20, 24, 255] : c < cw ? [58, 64, 72, 255] : [44, 48, 70, 255], (y * OW + x) * 4); }
pairs.forEach((pr, i) => pr.forEach((p, j) => { if (!p) return; const [src, [x, y, w, h]] = p, ox = (i % cols) * (cw * 2 + 16) + j * cw + 4, oy = Math.floor(i / cols) * ch + ch - 4 - h * S;
  for (let yy = 0; yy < h * S; yy++) for (let xx = 0; xx < w * S; xx++) { const o = ((y + Math.floor(yy / S)) * src.img.w + x + Math.floor(xx / S)) * 4, r = src.img.px[o], g = src.img.px[o + 1], b = src.img.px[o + 2]; if (r === 255 && g === 0 && b === 255) continue; img.set([r, g, b, 255], ((oy + yy) * OW + ox + xx) * 4); } }));
fs.writeFileSync(out, R.png(img, OW, OH)); console.log(pairs.length, 'pairs ->', out, OW + 'x' + OH);
