// XJ object tree inside a PSO map n.rel (pointers are file offsets): triangles in object space.
'use strict';
const path = require('path');
const ROOT = path.resolve(__dirname, '..', '..', '..');
const R = require(path.join(ROOT, '_npc_previews', 'tools', 'render.js'));
const T = (x, y, z) => { const m = R.I(); m[3] = x; m[7] = y; m[11] = z; return m; };
const S = (x, y, z) => { const m = R.I(); m[0] = x; m[5] = y; m[10] = z; return m; };
const Rx = a => { const c = Math.cos(a), s = Math.sin(a); return [1, 0, 0, 0, 0, c, -s, 0, 0, s, c, 0, 0, 0, 0, 1]; };
const Rz = a => { const c = Math.cos(a), s = Math.sin(a); return [c, -s, 0, 0, s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]; };
function tris(c, start, base) {
  const out = [], mats = [];
  const walk = (p, par) => {
    for (let first = true; first || p; first = false) {
      const f = c.readUInt32LE(p), B = 2 * Math.PI / 65536; let m = par;
      if (!(f & 1)) m = R.mul(m, T(c.readFloatLE(p + 8), c.readFloatLE(p + 12), c.readFloatLE(p + 16)));
      if (!(f & 2)) { const ax = c.readInt32LE(p + 20) * B, ay = c.readInt32LE(p + 24) * B, az = c.readInt32LE(p + 28) * B;
        m = (f & 0x20) ? R.mul(R.mul(R.mul(m, R.Ry(ay)), Rx(ax)), Rz(az)) : R.mul(R.mul(R.mul(m, Rz(az)), R.Ry(ay)), Rx(ax)); }
      if (!(f & 4)) m = R.mul(m, S(c.readFloatLE(p + 32), c.readFloatLE(p + 36), c.readFloatLE(p + 40)));
      const mesh = c.readUInt32LE(p + 4);
      if (mesh && !(f & 8)) mats.push([mesh, m]);
      const ch = c.readUInt32LE(p + 0x2C), sb = c.readUInt32LE(p + 0x30);
      if (ch && !(f & 0x10)) walk(ch, m); p = sb;
    }
  };
  walk(start, base || R.I());
  for (const [mesh, m] of mats) {
    const vi = c.readUInt32LE(mesh + 4); if (!vi) continue;
    const buf = c.readUInt32LE(vi + 4), st = c.readUInt32LE(vi + 8), cnt = c.readUInt32LE(vi + 12);
    const P = i => { const v = [0, 4, 8].map(o => c.readFloatLE(buf + i * st + o)); return [m[0] * v[0] + m[1] * v[1] + m[2] * v[2] + m[3], m[4] * v[0] + m[5] * v[1] + m[6] * v[2] + m[7], m[8] * v[0] + m[9] * v[1] + m[10] * v[2] + m[11]]; };
    const UV = i => st >= 0x18 ? [c.readFloatLE(buf + i * st + st - 8), c.readFloatLE(buf + i * st + st - 4)] : null;
    const COL = i => (st === 0x18 || st === 0x24) ? null : null;
    let tex = -1, dst = 5, mir = 0;
    for (const [po, pc, alpha] of [[0x0C, 0x10, false], [0x14, 0x18, true]]) {
      const lp = c.readUInt32LE(mesh + po), ln = c.readUInt32LE(mesh + pc);
      for (let k = 0; k < ln; k++) {
        const e = lp + k * 0x14, mp = c.readUInt32LE(e), mn = c.readUInt32LE(e + 4);
        for (let j = 0; j < mn; j++) {
          const ty = c.readUInt32LE(mp + j * 16);
          if (ty === 3) tex = c.readUInt32LE(mp + j * 16 + 4);
          if (ty === 2) dst = c.readUInt32LE(mp + j * 16 + 8);
          if (ty === 4) mir = (c.readUInt32LE(mp + j * 16 + 4) === 1 ? 1 : 0) | (c.readUInt32LE(mp + j * 16 + 8) === 1 ? 2 : 0);   // texture addressing: 1 = mirror (quarter textures, e.g. the container end caps)
        }
        const ip = c.readUInt32LE(e + 8), n = c.readUInt32LE(e + 12), I = q => c.readUInt16LE(ip + q * 2);
        for (let q = 0; q + 2 < n; q++) {
          let a = q, bb = q + 1, d = q + 2; if (q & 1) [bb, d] = [d, bb];
          if (I(a) === I(bb) || I(bb) === I(d) || I(a) === I(d) || I(a) >= cnt || I(bb) >= cnt || I(d) >= cnt) continue;
          out.push({ p: [P(I(a)), P(I(bb)), P(I(d))], uv: [UV(I(a)), UV(I(bb)), UV(I(d))], tex, alpha, add: alpha && dst === 1, dif: null, st, ...(mir ? { mir } : {}) });
        }
      }
    }
  }
  return out;
}
module.exports = { tris };
