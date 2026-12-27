// node pngcrop.js <out.png> <scale> <in.png> x y w h [<in.png> x y w h ...]  (RGB screenshots; crops side by side, nearest zoom)
const fs = require('fs'), zlib = require('zlib');
function read(f) {
  const b = fs.readFileSync(f); let o = 8, w, h, ct; const idat = [];
  while (o < b.length) { const l = b.readUInt32BE(o), t = b.toString('latin1', o + 4, o + 8); if (t === 'IHDR') { w = b.readUInt32BE(o + 8); h = b.readUInt32BE(o + 12); ct = b[o + 17]; } if (t === 'IDAT') idat.push(b.subarray(o + 8, o + 8 + l)); o += 12 + l; }
  const bp = ct === 6 ? 4 : 3, raw = zlib.inflateSync(Buffer.concat(idat)), st = w * bp, px = new Uint8Array(w * h * 3); let prev = new Uint8Array(st);
  for (let y = 0; y < h; y++) {
    const ft = raw[y * (st + 1)], line = raw.subarray(y * (st + 1) + 1, (y + 1) * (st + 1)), cur = new Uint8Array(st);
    for (let x = 0; x < st; x++) { const a = x >= bp ? cur[x - bp] : 0, bb = prev[x], c = x >= bp ? prev[x - bp] : 0; let v = line[x];
      if (ft === 1) v += a; else if (ft === 2) v += bb; else if (ft === 3) v += (a + bb) >> 1; else if (ft === 4) { const p = a + bb - c, pa = Math.abs(p - a), pb = Math.abs(p - bb), pc = Math.abs(p - c); v += pa <= pb && pa <= pc ? a : pb <= pc ? bb : c; }
      cur[x] = v & 255; }
    for (let x = 0; x < w; x++) for (let k = 0; k < 3; k++) px[(y * w + x) * 3 + k] = cur[x * bp + k];
    prev = cur;
  }
  return { w, h, px };
}
const [out, sc] = [process.argv[2], +process.argv[3]], A = process.argv.slice(4), crops = [];
for (let i = 0; i < A.length; i += 5) crops.push({ img: read(A[i]), x: +A[i + 1], y: +A[i + 2], w: +A[i + 3], h: +A[i + 4] });
const W = crops.reduce((s, c) => s + c.w * sc + 4, 0), H = Math.max(...crops.map(c => c.h * sc));
const raw = Buffer.alloc((W * 3 + 1) * H, 40); for (let y = 0; y < H; y++) raw[y * (W * 3 + 1)] = 0;
let ox = 0;
for (const c of crops) { for (let y = 0; y < c.h * sc; y++) for (let x = 0; x < c.w * sc; x++) { const s = ((c.y + (y / sc | 0)) * c.img.w + c.x + (x / sc | 0)) * 3, d = y * (W * 3 + 1) + 1 + (ox + x) * 3; raw[d] = c.img.px[s]; raw[d + 1] = c.img.px[s + 1]; raw[d + 2] = c.img.px[s + 2]; } ox += c.w * sc + 4; }
const crcT = []; for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; crcT[n] = c >>> 0; }
const crc = d => { let c = 0xFFFFFFFF; for (const x of d) c = crcT[(c ^ x) & 255] ^ (c >>> 8); return (c ^ 0xFFFFFFFF) >>> 0; };
const chunk = (t, d) => { const l = Buffer.alloc(4); l.writeUInt32BE(d.length); const td = Buffer.concat([Buffer.from(t), d]); const c = Buffer.alloc(4); c.writeUInt32BE(crc(td)); return Buffer.concat([l, td, c]); };
const ih = Buffer.alloc(13); ih.writeUInt32BE(W, 0); ih.writeUInt32BE(H, 4); ih[8] = 8; ih[9] = 2;
fs.writeFileSync(out, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ih), chunk('IDAT', zlib.deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]));
