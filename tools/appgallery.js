// node tools/appgallery.js <dir with sprites_preview.png/.txt from APPEAR_SCAN=1> <out.html>
// labelled gallery of PSO head options: full body + head close-up per option (research / approval aid)
const fs = require('fs'), path = require('path'), zlib = require('zlib');
const R = require(path.resolve(__dirname, '../../../_npc_previews/tools/render.js'));
const [dir, out] = process.argv.slice(2);
function readPng(f) {
  const b = fs.readFileSync(f); let o = 8, w, h; const idat = [];
  while (o < b.length) { const l = b.readUInt32BE(o), t = b.toString('latin1', o + 4, o + 8); if (t === 'IHDR') { w = b.readUInt32BE(o + 8); h = b.readUInt32BE(o + 12); } if (t === 'IDAT') idat.push(b.subarray(o + 8, o + 8 + l)); o += 12 + l; }
  const raw = zlib.inflateSync(Buffer.concat(idat)), st = w * 4, px = new Uint8Array(w * h * 4); let prev = new Uint8Array(st);
  for (let y = 0; y < h; y++) {
    const ft = raw[y * (st + 1)], line = raw.subarray(y * (st + 1) + 1, (y + 1) * (st + 1)), cur = new Uint8Array(st);
    for (let x = 0; x < st; x++) { const a = x >= 4 ? cur[x - 4] : 0, bb = prev[x], c = x >= 4 ? prev[x - 4] : 0; let v = line[x];
      if (ft === 1) v += a; else if (ft === 2) v += bb; else if (ft === 3) v += (a + bb) >> 1; else if (ft === 4) { const p = a + bb - c, pa = Math.abs(p - a), pb = Math.abs(p - bb), pc = Math.abs(p - c); v += pa <= pb && pa <= pc ? a : pb <= pc ? bb : c; }
      cur[x] = v & 255; }
    px.set(cur, y * st); prev = cur;
  }
  return { w, h, px };
}
const A = readPng(path.join(dir, 'sprites_preview.png'));
const T = fs.readFileSync(path.join(dir, 'sprites_preview.txt'), 'utf8').trim().split('\n').map(l => l.split(' ')).filter(a => a[0].startsWith('app_'));
const cut = (x0, y0, w, h, k) => { const o = new Uint8Array(w * k * h * k * 4);
  for (let y = 0; y < h * k; y++) for (let x = 0; x < w * k; x++) { const i = ((y0 + (y / k | 0)) * A.w + x0 + (x / k | 0)) * 4, j = (y * w * k + x) * 4;
    if (A.px[i] === 255 && A.px[i + 1] === 0 && A.px[i + 2] === 255) { o.set([0, 0, 0, 0], j); } else o.set([A.px[i], A.px[i + 1], A.px[i + 2], 255], j); }
  return 'data:image/png;base64,' + Buffer.from(R.png(o, w * k, h * k)).toString('base64'); };
const NAMES = { A: 'HUmar', B: 'HUnewearl', C: 'HUcast', D: 'RAmar', E: 'RAcast', F: 'RAcaseal', G: 'FOmarl', H: 'FOnewm', I: 'FOnewearl', J: 'HUcaseal', K: 'FOmar', L: 'RAmarl' };
const SKIN = { a: 'Skin 1', b: 'Skin 2', c: 'Skin 3', d: 'Skin 4' };
const groups = new Map();
for (const [n, x, y, w, h] of T.map(a => [a[0], ...a.slice(1).map(Number)])) {
  const [, L, k] = n.split('_'); const kind = k.startsWith('hair') ? 'Hairstyles' : k.startsWith('face') ? 'Faces x skin tones' : 'Heads';
  const label = k.startsWith('hair') ? 'Hairstyle ' + (+k.slice(4) + 1) : k.startsWith('face') ? `Face ${k[4]} / ${SKIN[k[5]]}` : 'Head ' + (+k.slice(4) + 1);
  const key = `${NAMES[L]} (${L}) - ${kind}`; if (!groups.has(key)) groups.set(key, []);
  const hh = Math.min(h, Math.round(h * 0.3));   // head = top ~30% of the standing render
  groups.get(key).push({ label, body: cut(x, y, w, h, 1), head: cut(x, y, w, hh, 3) });
}
let html = `<!doctype html><meta charset="utf-8"><title>PSO head options</title><style>
:root{--bg:#0b1424;--panel:#12223a;--fg:#e6edf7;--dim:#8fa3c0;--acc:#7cc4ff}
body{margin:0;padding:16px;background:var(--bg);color:var(--fg);font:14px system-ui,sans-serif}
h1{font-size:20px;margin:0 0 4px} p{color:var(--dim);margin:0 0 16px;max-width:900px}
h2{font-size:16px;color:var(--acc);margin:22px 0 8px}
.g{display:flex;flex-wrap:wrap;gap:10px}
.c{background:var(--panel);border-radius:8px;padding:8px;text-align:center;min-width:110px}
.c img{image-rendering:pixelated;display:block;margin:0 auto}
.c .h{background:#1d3352;border-radius:4px;margin-top:6px}
.c span{display:block;margin-top:6px;color:var(--dim);font-size:12px}
</style><h1>PSO head options, rendered from the game data</h1>
<p>Each card: full body at the class-select preview size (2x in-game), then the head at 3x. Raw PSO textures, before palette quantising and before the hair colour tint the game applies.</p>`;
for (const [k, cards] of groups) {
  html += `<h2>${k}</h2><div class="g">` + cards.map(c => `<div class="c"><img src="${c.body}"><img class="h" src="${c.head}"><span>${c.label}</span></div>`).join('') + '</div>';
}
fs.writeFileSync(out, html);
console.log('wrote', out, [...groups.keys()].length, 'groups');
