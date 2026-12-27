// node tools/pbglyph.js [--out <dir>] [--preview]  ->  assets/pbglyph.dat
// PSO's Photon Blast magic circle (dvd/pm_mdl.bml: mahoujin_base.nj + .xvm + its motion .njm, TPhotonMagicSquare),
// rendered top-down per motion frame as an additive intensity mask; the game colours it as a rainbow (gfx_pbglyph).
// File: "RSPG", u16 size, u16 frames, then frames x size x size u8 (0 = nothing). Personal use only (your disc's art).
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.resolve(__dirname, '..', '..', '..');
const args = process.argv.slice(2), opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const OUT = opt('--out', path.join(__dirname, '..', 'assets'));
const R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js'));
const L = require(path.join(ROOT, '_modtools', 'lib.js'));
// the motion helpers of tools/sprites.js (nodeList / readMotion / posed), shared rather than copied
const src = fs.readFileSync(path.join(__dirname, 'sprites.js'), 'utf8');
function chunk(buf, tag) { let o = 0; while (o + 8 <= buf.length) { const t = buf.toString('latin1', o, o + 4), s = buf.readUInt32LE(o + 4); if (t === tag) return buf.subarray(o + 8, o + 8 + s); o += 8 + s; } throw new Error('no ' + tag); }
const { readMotion, posed } = new Function('chunk', src.slice(src.indexOf('function nodeList'), src.indexOf('function nodeMatrices')) + '; return { readMotion, posed };')(chunk);

function bmlRead(buf) {
  const n = buf.readUInt32LE(4), files = {}; let o = 0x800;
  for (let i = 0; i < n; i++) {
    const h = 0x40 + i * 0x40, name = buf.toString('latin1', h, h + 0x20).replace(/\0.*$/s, '');
    const cs = buf.readUInt32LE(h + 0x20), ts = buf.readUInt32LE(h + 0x2C);
    files[name] = L.prsDecompress(buf.subarray(o, o + cs)); o = (o + cs + 0x1F) & ~0x1F;
    if (ts) { files[name.replace(/\.\w+$/, '') + '.xvm'] = L.prsDecompress(buf.subarray(o, o + ts)); o = (o + ts + 0x1F) & ~0x1F; }
  }
  return files;
}
const files = bmlRead(fs.readFileSync(path.join(ROOT, 'dvd', 'pm_mdl.bml')));
const model = chunk(files['mahoujin_base.nj'], 'NJCM'), tex = R.decodeXVM(files['mahoujin_base.xvm']), mot = readMotion(files['mahoujin_base.njm']);
const SIZE = 128, SS = 2, EXT = 21.5;   // mask px, supersampling, model half-extent (the circle is ~19.5 units)

function frameMask(f) {
  const M = SIZE * SS, acc = new Float32Array(M * M), sc = M / (2 * EXT);
  for (const t of R.buildTriangles(posed(model, mot, f), 0)) {
    const P = t.p.map(v => [M / 2 + v[0] * sc, M / 2 + v[2] * sc]), tx = tex[t.tex];
    const ar = (P[1][0] - P[0][0]) * (P[2][1] - P[0][1]) - (P[2][0] - P[0][0]) * (P[1][1] - P[0][1]); if (!ar) continue;
    const x0 = Math.max(0, Math.floor(Math.min(P[0][0], P[1][0], P[2][0]))), x1 = Math.min(M - 1, Math.ceil(Math.max(P[0][0], P[1][0], P[2][0])));
    const y0 = Math.max(0, Math.floor(Math.min(P[0][1], P[1][1], P[2][1]))), y1 = Math.min(M - 1, Math.ceil(Math.max(P[0][1], P[1][1], P[2][1])));
    for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) {
      const px = x + .5, py = y + .5;
      const w0 = ((P[1][0] - px) * (P[2][1] - py) - (P[2][0] - px) * (P[1][1] - py)) / ar, w1 = ((P[2][0] - px) * (P[0][1] - py) - (P[0][0] - px) * (P[2][1] - py)) / ar, w2 = 1 - w0 - w1;
      if (w0 < 0 || w1 < 0 || w2 < 0) continue;
      const u = w0 * t.uv[0][0] + w1 * t.uv[1][0] + w2 * t.uv[2][0], v = w0 * t.uv[0][1] + w1 * t.uv[1][1] + w2 * t.uv[2][1];
      if (u < 0 || u > 1 || v < 0 || v > 1) continue;   // clamp addressing: outside the quad's texture = nothing
      const k = (Math.floor(Math.min(v, .999) * tx.h) * tx.w + Math.floor(Math.min(u, .999) * tx.w)) * 4;
      acc[y * M + x] += Math.max(tx.px[k], tx.px[k + 1], tx.px[k + 2]) / 255;   // additive, as PSO draws it
    }
  }
  const out = Buffer.alloc(SIZE * SIZE);
  for (let y = 0; y < SIZE; y++) for (let x = 0; x < SIZE; x++) {
    let s = 0; for (let j = 0; j < SS; j++) for (let i = 0; i < SS; i++) s += Math.min(1.2, acc[(y * SS + j) * M + x * SS + i]);
    out[y * SIZE + x] = Math.min(255, Math.round(s / (SS * SS) * 230));
  }
  return out;
}
const frames = []; for (let f = 0; f < mot.frames; f++) frames.push(frameMask(f));
{ // does the loop close? (frame N = frame 0 means the motion repeats seamlessly)
  const end = frameMask(mot.frames); let d = 0; for (let i = 0; i < end.length; i++) d += Math.abs(end[i] - frames[0][i]);
  console.log('loop seam: mean diff', (d / end.length).toFixed(2), '(0 = seamless)');
}
const head = Buffer.alloc(8); head.write('RSPG'); head.writeUInt16LE(SIZE, 4); head.writeUInt16LE(frames.length, 6);
fs.writeFileSync(path.join(OUT, 'pbglyph.dat'), Buffer.concat([head, ...frames]));
console.log('pbglyph.dat:', frames.length, 'frames of', SIZE + 'x' + SIZE);
if (args.includes('--preview')) {   // the frames in a strip
  const W = SIZE * 10, H = SIZE * Math.ceil(frames.length / 10), img = new Uint8Array(W * H * 4);
  frames.forEach((m, k) => { const ox = (k % 10) * SIZE, oy = Math.floor(k / 10) * SIZE;
    for (let i = 0; i < SIZE * SIZE; i++) { const p = ((oy + Math.floor(i / SIZE)) * W + ox + i % SIZE) * 4; img[p] = img[p + 1] = img[p + 2] = m[i]; img[p + 3] = 255; } });
  fs.writeFileSync(path.join(OUT, 'pbglyph_preview.png'), R.png(img, W, H));
}
