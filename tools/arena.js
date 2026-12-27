// Bakes the Forest boss arena (PSO's Dragon room, map_boss01) textures (personal use only).
//   node tools/arena.js [--dvd <dir>] [--out assets] [--preview]
// Output: assets/arena_floor.bmp (512x512 seamless: the arena's cracked sandy dirt with soft shade noise)
//         assets/arena_rock.bmp  (256x256 seamless: the cliff rock around the arena)
// game.c / gfx_arena draw the floor rectangle, the cliff wall above it and the rock rim around it.
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.resolve(__dirname, '..', '..', '..');
const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const DVD = opt('--dvd', path.join(ROOT, 'dvd'));
const OUT = opt('--out', path.join(__dirname, '..', 'assets'));
const R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js'));
const tex = R.decodeXVM(fs.readFileSync(path.join(DVD, 'scene', 'map_boss01.xvm')));
// map_boss01.xvm: 1 = cliff rock (512), 10 = arena dirt with grass flecks (512)

let seed = 777;
const rnd = () => { seed ^= seed << 13; seed >>>= 0; seed ^= seed >>> 17; seed ^= seed << 5; seed >>>= 0; return seed / 4294967296; };
function noise(N, cells) {
  const g = new Float32Array(cells * cells).map(() => rnd());
  const at = (x, y) => g[((y % cells + cells) % cells) * cells + ((x % cells + cells) % cells)];
  const s = t => t * t * (3 - 2 * t);
  return (px, py) => { const fx = px * cells / N, fy = py * cells / N, x0 = Math.floor(fx), y0 = Math.floor(fy), tx = s(fx - x0), ty = s(fy - y0);
    const a = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * tx, b = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * tx; return a + (b - a) * ty; };
}
const samp = (t, x, y, sc = 1) => { const u = ((Math.floor(x / sc) % t.w) + t.w) % t.w, v = ((Math.floor(y / sc) % t.h) + t.h) % t.h, k = (v * t.w + u) * 4; return [t.px[k], t.px[k + 1], t.px[k + 2]]; };
const ramp = (v, lo, hi) => { const t = Math.min(1, Math.max(0, (v - lo) / (hi - lo))); return t * t * (3 - 2 * t); };

function bake(N, fn) {
  const img = new Float32Array(N * N * 3);
  for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) { const c = fn(x, y); img.set(c, (y * N + x) * 3); }
  return img;
}
function write(name, img, N) {
  const row = (N * 3 + 3) & ~3, bmp = Buffer.alloc(54 + row * N), rgba = new Uint8Array(N * N * 4);
  bmp.write('BM'); bmp.writeUInt32LE(bmp.length, 2); bmp.writeUInt32LE(54, 10); bmp.writeUInt32LE(40, 14);
  bmp.writeInt32LE(N, 18); bmp.writeInt32LE(N, 22); bmp.writeUInt16LE(1, 26); bmp.writeUInt16LE(24, 28); bmp.writeUInt32LE(row * N, 34);
  for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {
    const s = (y * N + x) * 3, d = 54 + (N - 1 - y) * row + x * 3, c = [0, 1, 2].map(k => Math.min(255, Math.max(0, Math.round(img[s + k]))));
    bmp[d] = c[2]; bmp[d + 1] = c[1]; bmp[d + 2] = c[0]; rgba.set([...c, 255], (y * N + x) * 4);
  }
  fs.mkdirSync(OUT, { recursive: true });
  fs.writeFileSync(path.join(OUT, name + '.bmp'), bmp);
  if (args.includes('--preview')) fs.writeFileSync(path.join(__dirname, '..', 'shots', name + '_preview.png'), R.png(rgba, N, N));
  console.log(name + '.bmp', N, 'x', N);
}

// floor: dirt with shade noise; calmed + darkened like the Forest floor
{
  const N = 512, DIRT = tex[10], nC = noise(N, 4), nS = noise(N, 8), nS2 = noise(N, 32);
  const img = bake(N, (x, y) => {
    let c = samp(DIRT, x, y);
    const sh = 0.8 + 0.25 * nS(x, y) + 0.08 * nS2(x, y);
    return c.map(v => v * sh);
  });
  const m = [0, 0, 0]; for (let i = 0; i < N * N; i++) for (let k = 0; k < 3; k++) m[k] += img[i * 3 + k] / (N * N);
  for (let i = 0; i < N * N; i++) for (let k = 0; k < 3; k++) img[i * 3 + k] = (m[k] + (img[i * 3 + k] - m[k]) * 0.85) * 0.5 * [1.08, 1.0, 0.86][k];   // darker + warmer (sandy, like the Dragon room)
  write('arena_floor', img, N);
}
// rock: the cliff texture at half scale (more detail per screen pixel), cooler and darker than the floor
{
  const N = 256, ROCK = tex[1];
  const img = bake(N, (x, y) => { const a = samp(ROCK, x * 2, y * 2), b = samp(ROCK, x * 2 + 1, y * 2 + 1); return a.map((v, i) => (v + b[i]) / 2); });
  for (let i = 0; i < N * N; i++) { const l = (img[i * 3] * 3 + img[i * 3 + 1] * 6 + img[i * 3 + 2]) / 10; for (let k = 0; k < 3; k++) img[i * 3 + k] = (img[i * 3 + k] * 0.55 + l * 0.45) * 0.62; }
  write('arena_rock', img, N);
}
