// node tools/crop.js in.bmp out.png x y w h scale  (test screenshot crop, nearest-neighbour upscale)
const fs = require('fs'), zlib = require('zlib');
const [inf, out, X, Y, W, H, K] = process.argv.slice(2); const x0 = +X, y0 = +Y, w = +W, h = +H, k = +(K || 2);
const b = fs.readFileSync(inf), off = b.readUInt32LE(10), bw = b.readInt32LE(18), bh = b.readInt32LE(22), bpp = b.readUInt16LE(28) / 8;
const bpr = Math.ceil(bw * bpp / 4) * 4, OW = w * k, OH = h * k, raw = Buffer.alloc((OW * 3 + 1) * OH);
for (let y = 0; y < OH; y++) for (let x = 0; x < OW; x++) {
  const sx = x0 + Math.floor(x / k), sy = y0 + Math.floor(y / k), row = bh > 0 ? Math.abs(bh) - 1 - sy : sy, p = off + row * bpr + sx * bpp, o = y * (OW * 3 + 1) + 1 + x * 3;
  raw[o] = b[p + 2]; raw[o + 1] = b[p + 1]; raw[o + 2] = b[p];
}
const crc = (buf) => { let c, t = []; for (let n = 0; n < 256; n++) { c = n; for (let j = 0; j < 8; j++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0; } c = -1; for (const v of buf) c = t[(c ^ v) & 255] ^ (c >>> 8); return (c ^ -1) >>> 0; };
const chunk = (ty, d) => { const l = Buffer.alloc(4); l.writeUInt32BE(d.length); const td = Buffer.concat([Buffer.from(ty), d]); const c = Buffer.alloc(4); c.writeUInt32BE(crc(td)); return Buffer.concat([l, td, c]); };
const ih = Buffer.alloc(13); ih.writeUInt32BE(OW, 0); ih.writeUInt32BE(OH, 4); ih[8] = 8; ih[9] = 2;
fs.writeFileSync(out, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ih), chunk('IDAT', zlib.deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]));
