// Compares two BMP screenshots (the game's save_bmp output, uncompressed 24/32-bit) pixel by pixel (2026-12-19).
// Usage: node tools/bmpdiff.js a.bmp b.bmp [out.bmp]  -> "diff pixels N (max channel delta M)", exit 1 if N > 0.
// out.bmp (optional): a copy of a with the differing pixels painted magenta.
const fs = require('fs');
function load(p) {
  const b = fs.readFileSync(p);
  if (b.toString('latin1', 0, 2) !== 'BM') throw new Error(p + ': not a BMP');
  const off = b.readUInt32LE(10), w = b.readInt32LE(18), h = b.readInt32LE(22), bpp = b.readUInt16LE(28), comp = b.readUInt32LE(30);
  if ((bpp !== 24 && bpp !== 32) || (comp !== 0 && comp !== 3)) throw new Error(p + ': unsupported BMP (' + bpp + ' bpp, compression ' + comp + ')');
  return { b, off, w, h: Math.abs(h), bpp, stride: Math.ceil(w * bpp / 32) * 4 };
}
const [a, c] = [load(process.argv[2]), load(process.argv[3])];
if (a.w !== c.w || a.h !== c.h) { console.log(`size differs: ${a.w}x${a.h} vs ${c.w}x${c.h}`); process.exit(1); }
let n = 0, md = 0; const out = process.argv[4] ? Buffer.from(a.b) : null;
for (let y = 0; y < a.h; y++) for (let x = 0; x < a.w; x++) {
  const ia = a.off + y * a.stride + x * a.bpp / 8, ic = c.off + y * c.stride + x * c.bpp / 8;
  let d = 0; for (let k = 0; k < 3; k++) d = Math.max(d, Math.abs(a.b[ia + k] - c.b[ic + k]));
  if (d) { n++; if (d > md) md = d; if (out) { out[ia] = 255; out[ia + 1] = 0; out[ia + 2] = 255; } }
}
if (out) fs.writeFileSync(process.argv[4], out);
console.log(`diff pixels ${n} (max channel delta ${md})`);
process.exit(n > 0 ? 1 : 0);
