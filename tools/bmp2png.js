// node tools/bmp2png.js in.bmp out.png [scale]   (24-bit BMP from main.c save_bmp -> PNG, optional downscale)
const fs = require('fs'), path = require('path'); const R = require(path.resolve(__dirname, '../../../_npc_previews/tools/render.js'));
const [i, o, sc] = process.argv.slice(2), S = +(sc || 1), b = fs.readFileSync(i), off = b.readUInt32LE(10), w = b.readInt32LE(18), h0 = b.readInt32LE(22), h = Math.abs(h0), bpp = b.readUInt16LE(28) / 8, st = (w * bpp + 3) & ~3;
const W = Math.floor(w / S), H = Math.floor(h / S), img = new Uint8Array(W * H * 4);
for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const sy = Math.floor(y * S), sx = Math.floor(x * S), row = h0 > 0 ? h - 1 - sy : sy, p = off + row * st + sx * bpp; img.set([b[p + 2], b[p + 1], b[p], 255], (y * W + x) * 4); }
fs.writeFileSync(o, R.png(img, W, H));
