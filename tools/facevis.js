// node tools/facevis.js [sprites.dat]: per human class / facing / size, how many face-layer pixels change between the
// 5 faces (skin b, PSO default) and are still visible after the hair layer (each hairstyle) is drawn on top.
const fs = require('fs');
const b = fs.readFileSync(process.argv[2] || 'assets/sprites.dat');
const ng = b.readUInt32LE(4), ns = b.readUInt32LE(8), ds = b.readUInt32LE(12);
const recOff = 16 + ng * 768, dataOff = recOff + ns * 48, need = dataOff + ds;
const spr = new Map();
for (let i = 0; i < ns; i++) {
  const o = recOff + i * 48, name = b.toString('latin1', o, o + 32).replace(/\0.*$/, '');
  spr.set(name, { w: b.readUInt16LE(o + 32), h: b.readUInt16LE(o + 34), ax: b.readInt16LE(o + 36), ay: b.readInt16LE(o + 38), g: b.readUInt16LE(o + 40), off: b.readUInt32LE(o + 44) });
}
const vars = new Map();
if (b.toString('latin1', need, need + 4) === 'VAR1') {
  let o = need + 8; const cnt = b.readUInt32LE(need + 4);
  for (let k = 0; k < cnt; k++) { const g = b.readUInt16LE(o), nv = b[o + 2]; vars.set(g, { nv, pal: o + 8 }); o += 8 + nv * 792; }
}
// decode -> Map(key "x,y" relative to anchor -> index)
function decode(s) {
  const m = new Map(), base = dataOff + s.off;
  for (let r = 0; r < s.h; r++) {
    let p = base + b.readUInt32LE(base + r * 4); const n = b.readUInt16LE(p); p += 2;
    for (let k = 0; k < n; k++) { const sx = b.readUInt16LE(p), len = b.readUInt16LE(p + 2); for (let q = 0; q < len; q++) m.set((sx + q - s.ax) + ',' + (r - s.ay), b[p + 4 + q]); p += 4 + len; }
  }
  return m;
}
const rgb = (g, v, i) => { const V = vars.get(g); const o = V ? V.pal + Math.min(v, V.nv - 1) * 768 + i * 3 : 16 + g * 768 + i * 3; return [b[o], b[o + 1], b[o + 2]]; };
const diff = (a, c) => Math.abs(a[0] - c[0]) + Math.abs(a[1] - c[1]) + Math.abs(a[2] - c[2]) > 24;
const names = { A: 'HUmar', B: 'HUnewearl', D: 'RAmar', L: 'RAmarl', K: 'FOmar', G: 'FOmarl', H: 'FOnewm', I: 'FOnewearl' };
for (const sz of ['', 'big']) {
  console.log(`\n== ${sz ? 'big (menus, drawn at 2x)' : 'in-run'}: changed face pixels visible (min..max over the 10 hairstyles), by facing 0-7 (0 = toward camera)`);
  for (const L of Object.keys(names)) {
    const row = [];
    for (let d = 0; d < 8; d++) {
      const f = spr.get(`hf${sz}_${L}_${d}`); if (!f) { row.push('-'); continue; }
      const fm = decode(f);
      // pixels whose colour differs between any two faces (skin b: v = face*4 + 1)
      const ch = new Set();
      for (const [k, i] of fm) { const c0 = rgb(f.g, 1, i); for (let fc = 1; fc < 5; fc++) if (diff(c0, rgb(f.g, fc * 4 + 1, i))) { ch.add(k); break; } }
      let lo = 1e9, hi = 0;
      for (let h = 0; h < 10; h++) {
        const hs = spr.get(`hh${sz}_${L}_${String(h).padStart(2, '0')}_${d}`); const hm = hs ? decode(hs) : new Map();
        let n = 0; for (const k of ch) if (!hm.has(k)) n++;
        lo = Math.min(lo, n); hi = Math.max(hi, n);
      }
      row.push(lo === hi ? `${lo}` : `${lo}..${hi}`);
    }
    console.log(names[L].padEnd(10), row.map(x => x.padStart(7)).join(' '));
  }
}
