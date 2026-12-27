// PC exe icon (0.9.7). Sources: node tools/sprites.js --only exeicon <src dir> (raw RGBA JSON: box_a/b/c, secid_0..9).
//   node tools/exeicon.js <src dir> --sheet out.png            candidates side by side (256 px + 48 / 32 / 16 px each)
//   node tools/exeicon.js <src dir> --ico src/ragol.ico <name>  writes the icon (16, 24, 32, 48, 64, 128, 256 px)
// Candidates: box = PSO's red drop box; socket = the HUD's Section ID socket (dark disc, cyan rim) with Viridia's
// emblem; socketbox = the red box on that socket.
'use strict';
const fs = require('fs'), path = require('path'), zlib = require('zlib');
const [src, mode, out, pick] = process.argv.slice(2);
const load = n => JSON.parse(fs.readFileSync(path.join(src, n + '.json')));
const N = 256;
const canvas = () => new Float32Array(N * N * 4);   // premultiplied RGBA 0..1
function over(c, x, y, r, g, b, a) { const o = (y * N + x) * 4, k = 1 - a; c[o] = r * a + c[o] * k; c[o + 1] = g * a + c[o + 1] * k; c[o + 2] = b * a + c[o + 2] * k; c[o + 3] = a + c[o + 3] * k; }
// a 4x4 supersampled disc ring: fill inside r0, colour col
function disc(c, cx, cy, r, col, alpha) {
  for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {
    let cov = 0; for (let j = 0; j < 4; j++) for (let i = 0; i < 4; i++) { const dx = x + (i + 0.5) / 4 - cx, dy = y + (j + 0.5) / 4 - cy; if (dx * dx + dy * dy < r * r) cov++; }
    if (cov) over(c, x, y, col[0] / 255, col[1] / 255, col[2] / 255, alpha * cov / 16);
  }
}
// an image (straight RGBA 0..255, alpha 255 solid / 0 none) drawn scaled into box (x, y, w, h) with area sampling
function blit(c, im, bx, by, bw, bh, opts = {}) {
  const sx = im.w / bw, sy = im.h / bh;
  for (let y = 0; y < bh; y++) for (let x = 0; x < bw; x++) {
    let r = 0, g = 0, b = 0, a = 0, n = 0;
    const S = 4; for (let j = 0; j < S; j++) for (let i = 0; i < S; i++) {
      const u = Math.min(im.w - 1, Math.floor((x + (i + 0.5) / S) * sx)), v = Math.min(im.h - 1, Math.floor((y + (j + 0.5) / S) * sy)), k = (v * im.w + u) * 4;
      let al = im.px[k + 3] ? 1 : 0;
      if (opts.emblem) { const lum = im.px[k] + im.px[k + 1] + im.px[k + 2]; al = im.px[k + 3] > 100 && lum > 60 ? 1 : 0; }
      r += im.px[k] * al; g += im.px[k + 1] * al; b += im.px[k + 2] * al; a += al; n++;
    }
    if (a) { const X = bx + x, Y = by + y; if (X >= 0 && Y >= 0 && X < N && Y < N) over(c, X, Y, r / a / 255, g / a / 255, b / a / 255, a / n); }
  }
}
// a dark outline round whatever is drawn (reads on light and dark taskbars)
function outline(c, w, col = [0, 0, 0], alpha = 0.85) {
  const A = new Float32Array(N * N); for (let i = 0; i < N * N; i++) A[i] = c[i * 4 + 3];
  const o = canvas();
  for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {
    let m = 0; for (let j = -w; j <= w; j++) for (let i = -w; i <= w; i++) { const X = x + i, Y = y + j; if (X < 0 || Y < 0 || X >= N || Y >= N || i * i + j * j > w * w) continue; m = Math.max(m, A[Y * N + X]); }
    if (m) over(o, x, y, col[0] / 255, col[1] / 255, col[2] / 255, m * alpha);
  }
  for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) { const k = (y * N + x) * 4, a = c[k + 3]; if (a) over(o, x, y, c[k] / a, c[k + 1] / a, c[k + 2] / a, a); }
  return o;
}
const fit = (im, maxW, maxH) => { const k = Math.min(maxW / im.w, maxH / im.h); return [Math.round(im.w * k), Math.round(im.h * k)]; };
function socket(c) { disc(c, 128, 128, 124, [80, 200, 230], 0.95); disc(c, 128, 128, 112, [4, 12, 24], 1); }
const CANDS = {
  box() { const c = canvas(), im = load(process.env.ICON_BOX || 'box_c'), [w, h] = fit(im, 236, 236); blit(c, im, (N - w) >> 1, (N - h) >> 1, w, h); return outline(c, 4); },
  socket() { const c = canvas(); socket(c); blit(c, load('secid_0'), 40, 40, 176, 176, { emblem: true }); return c; },
  socketbox() { const c = canvas(); socket(c); const im = load(process.env.ICON_BOX || 'box_c'), [w, h] = fit(im, 172, 172); blit(c, im, (N - w) >> 1, ((N - h) >> 1) + 4, w, h); return c; },
};
// box-filter downscale of a premultiplied canvas to s px -> straight RGBA bytes
function down(c, s) {
  const o = new Uint8Array(s * s * 4), f = N / s;
  for (let y = 0; y < s; y++) for (let x = 0; x < s; x++) {
    let r = 0, g = 0, b = 0, a = 0, n = 0;
    for (let j = Math.floor(y * f); j < Math.floor((y + 1) * f); j++) for (let i = Math.floor(x * f); i < Math.floor((x + 1) * f); i++) { const k = (j * N + i) * 4; r += c[k]; g += c[k + 1]; b += c[k + 2]; a += c[k + 3]; n++; }
    const k = (y * s + x) * 4; if (a) { o[k] = r / a * 255; o[k + 1] = g / a * 255; o[k + 2] = b / a * 255; } o[k + 3] = a / n * 255;
  }
  return o;
}
const crcT = []; for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; crcT[n] = c >>> 0; }
const crc = d => { let c = 0xFFFFFFFF; for (const x of d) c = crcT[(c ^ x) & 255] ^ (c >>> 8); return (c ^ 0xFFFFFFFF) >>> 0; };
const chunk = (t, d) => { const l = Buffer.alloc(4); l.writeUInt32BE(d.length); const td = Buffer.concat([Buffer.from(t), d]); const c = Buffer.alloc(4); c.writeUInt32BE(crc(td)); return Buffer.concat([l, td, c]); };
function png(px, w, h) {
  const raw = Buffer.alloc((w * 4 + 1) * h); for (let y = 0; y < h; y++) Buffer.from(px.buffer, px.byteOffset + y * w * 4, w * 4).copy(raw, y * (w * 4 + 1) + 1);
  const ih = Buffer.alloc(13); ih.writeUInt32BE(w, 0); ih.writeUInt32BE(h, 4); ih[8] = 8; ih[9] = 6;
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ih), chunk('IDAT', zlib.deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]);
}
if (mode === '--sheet') {   // each candidate: 256 px, then 48 / 32 / 16 px at 1:1, on a light and a dark strip
  const names = Object.keys(CANDS), CW = 256 + 48 + 32 + 16 + 50, W = 10 + names.length * (CW + 10), H = 276 * 2;
  const sheet = new Uint8Array(W * H * 4);
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const v = y < 276 ? 230 : 32; sheet.set([v, v, v, 255], (y * W + x) * 4); }
  names.forEach((nm, i) => {
    const c = CANDS[nm](), x0 = 10 + i * (CW + 10);
    for (const band of [0, 276]) {
      let x = x0;
      for (const s of [256, 48, 32, 16]) {
        const p = down(c, s), y0 = band + 10 + (256 - s);
        for (let y = 0; y < s; y++) for (let xx = 0; xx < s; xx++) { const k = (y * s + xx) * 4, a = p[k + 3] / 255, o = ((y0 + y) * W + x + xx) * 4; for (let q = 0; q < 3; q++) sheet[o + q] = sheet[o + q] * (1 - a) + p[k + q] * a; }
        x += s + 10;
      }
    }
  });
  fs.writeFileSync(out, png(sheet, W, H)); console.log(out, names.join(' | '));
} else if (mode === '--ico') {   // ICO: every size as an embedded PNG (Vista+ reads them; windres copies the file as is)
  const c = CANDS[pick || 'box'](), sizes = [16, 24, 32, 48, 64, 128, 256], imgs = sizes.map(s => png(down(c, s), s, s));
  const hdr = Buffer.alloc(6 + 16 * sizes.length); hdr.writeUInt16LE(0, 0); hdr.writeUInt16LE(1, 2); hdr.writeUInt16LE(sizes.length, 4);
  let off = hdr.length;
  sizes.forEach((s, i) => { const e = 6 + i * 16; hdr[e] = s & 255; hdr[e + 1] = s & 255; hdr.writeUInt16LE(1, e + 4); hdr.writeUInt16LE(32, e + 6); hdr.writeUInt32LE(imgs[i].length, e + 8); hdr.writeUInt32LE(off, e + 12); off += imgs[i].length; });
  fs.writeFileSync(out, Buffer.concat([hdr, ...imgs])); console.log(out, pick || 'box', sizes.join('/'));
} else console.log('usage: see the top of tools/exeicon.js');
