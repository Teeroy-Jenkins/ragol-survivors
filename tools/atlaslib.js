// Read / merge / decode the sprite atlas format written by tools/sprites.js (sprites.dat, eq_<L>.dat).
//   header: "RSP2", u32 ngroups, u32 nsprites, u32 dataSize
//   groups: 256 x RGB (768 bytes) each
//   sprites (48 bytes): name[32], u16 w, u16 h, i16 ax, i16 ay, u16 group, u16 pad, u32 dataOffset
//   data, then optionally "VAR1", u32 count, per group: u16 group, u8 nvar, u8 hairStart, u8 hairN, u8 r, g, b,
//   nvar x 768 palettes, nvar x 24 labels
'use strict';
const HDR = 16, PAL = 768, ENT = 48;

function read(buf) {
  if (buf.toString('latin1', 0, 4) !== 'RSP2') throw new Error('not an RSP2 atlas');
  const ng = buf.readUInt32LE(4), ns = buf.readUInt32LE(8), ds = buf.readUInt32LE(12);
  const palAt = HDR, tabAt = palAt + ng * PAL, datAt = tabAt + ns * ENT, varAt = datAt + ds;
  const groups = [];
  for (let g = 0; g < ng; g++) groups.push({ pal: buf.subarray(palAt + g * PAL, palAt + (g + 1) * PAL), vars: null, name: null });
  const sprites = [];
  for (let i = 0; i < ns; i++) {
    const t = tabAt + i * ENT, name = buf.toString('latin1', t, t + 32).replace(/\0.*$/s, '');
    const s = { name, w: buf.readUInt16LE(t + 32), h: buf.readUInt16LE(t + 34), ax: buf.readInt16LE(t + 36), ay: buf.readInt16LE(t + 38),
      g: buf.readUInt16LE(t + 40), off: buf.readUInt32LE(t + 44) };
    sprites.push(s);
    if (!groups[s.g].name) groups[s.g].name = name.split('_').slice(0, name.startsWith('en_u_') ? 3 : 2).join('_');   // = sprites.js groupOf
  }
  sprites.forEach((s, i) => { const end = i + 1 < ns ? sprites[i + 1].off : ds; s.blob = buf.subarray(datAt + s.off, datAt + end); });
  let varBlock = null;
  if (varAt + 8 <= buf.length && buf.toString('latin1', varAt, varAt + 4) === 'VAR1') {
    const n = buf.readUInt32LE(varAt + 4); let o = varAt + 8; varBlock = [];
    for (let k = 0; k < n; k++) {
      const g = buf.readUInt16LE(o), nv = buf[o + 2], len = 8 + nv * PAL + nv * 24;
      const e = { g, raw: buf.subarray(o, o + len), nv };
      groups[g].vars = e; varBlock.push(e); o += len;
    }
  }
  return { groups, sprites, varBlock, dataSize: ds };
}

// concatenate atlases (each one's groups must be its own): same bytes as one sprites.js run over all of them
function merge(bufs) {
  const parts = bufs.map(read);
  const names = new Set();
  for (const p of parts) for (const g of p.groups) { if (names.has(g.name)) throw new Error('group ' + g.name + ' is in two jobs'); names.add(g.name); }
  const ng = parts.reduce((a, p) => a + p.groups.length, 0), ns = parts.reduce((a, p) => a + p.sprites.length, 0), ds = parts.reduce((a, p) => a + p.dataSize, 0);
  const hdr = Buffer.alloc(HDR); hdr.write('RSP2'); hdr.writeUInt32LE(ng, 4); hdr.writeUInt32LE(ns, 8); hdr.writeUInt32LE(ds, 12);
  const pals = [], tabs = [], datas = [], vars = []; let gOff = 0, dOff = 0, nVar = 0;
  parts.forEach((p, pi) => {
    const b = bufs[pi], ngp = p.groups.length, nsp = p.sprites.length;
    pals.push(b.subarray(HDR, HDR + ngp * PAL));
    const tab = Buffer.from(b.subarray(HDR + ngp * PAL, HDR + ngp * PAL + nsp * ENT));
    for (let i = 0; i < nsp; i++) { tab.writeUInt16LE(tab.readUInt16LE(i * ENT + 40) + gOff, i * ENT + 40); tab.writeUInt32LE(tab.readUInt32LE(i * ENT + 44) + dOff, i * ENT + 44); }
    tabs.push(tab);
    const datAt = HDR + ngp * PAL + nsp * ENT; datas.push(b.subarray(datAt, datAt + p.dataSize));
    for (const v of p.varBlock || []) { const r = Buffer.from(v.raw); r.writeUInt16LE(v.g + gOff, 0); vars.push(r); nVar++; }
    gOff += ngp; dOff += p.dataSize;
  });
  const vh = []; if (nVar) { vh.push(Buffer.from('VAR1'), Buffer.alloc(4)); vh[1].writeUInt32LE(nVar); }
  return Buffer.concat([hdr, ...pals, ...tabs, ...datas, ...vh, ...vars]);
}

// palette indices of a sprite (0 = transparent)
function indices(s) {
  const out = new Uint8Array(s.w * s.h), b = s.blob;
  for (let y = 0; y < s.h; y++) {
    let o = b.readUInt32LE(y * 4); const ns = b.readUInt16LE(o); o += 2;
    for (let k = 0; k < ns; k++) { const x = b.readUInt16LE(o), len = b.readUInt16LE(o + 2); o += 4; out.set(b.subarray(o, o + len), y * s.w + x); o += len; }
  }
  return out;
}
// RGBA with the group's main palette (what tools/sprites.js --preview draws)
function rgba(atlas, s) {
  const ix = indices(s), pal = atlas.groups[s.g].pal, px = new Uint8Array(s.w * s.h * 4);
  for (let i = 0; i < ix.length; i++) if (ix[i]) { const c = ix[i] * 3; px[i * 4] = pal[c]; px[i * 4 + 1] = pal[c + 1]; px[i * 4 + 2] = pal[c + 2]; px[i * 4 + 3] = 255; }
  return px;
}
// sprites_preview.png / .txt exactly as tools/sprites.js --preview writes them
function preview(atlas) {
  const order = atlas.sprites.map(s => ({ s })).sort((a, b) => b.s.h - a.s.h || b.s.w - a.s.w);
  const AW = 1024; let x = 0, y = 0, rowH = 0;
  for (const o of order) { const s = o.s; if (x + s.w > AW) { x = 0; y += rowH + 1; rowH = 0; } o.x = x; o.y = y; x += s.w + 1; rowH = Math.max(rowH, s.h); }
  const AH = y + rowH, out = new Uint8Array(AW * AH * 4);
  for (let i = 0; i < AW * AH; i++) out.set([255, 0, 255, 255], i * 4);
  for (const o of order) { const s = o.s, px = rgba(atlas, s);
    for (let yy = 0; yy < s.h; yy++) for (let xx = 0; xx < s.w; xx++) { const k = (yy * s.w + xx) * 4; if (px[k + 3]) out.set(px.subarray(k, k + 4), ((o.y + yy) * AW + o.x + xx) * 4); } }
  const txt = order.map(o => `${o.s.name} ${o.x} ${o.y} ${o.s.w} ${o.s.h} ${o.s.ax} ${o.s.ay}`).join('\n') + '\n';
  return { rgba: out, w: AW, h: AH, txt };
}
module.exports = { read, merge, indices, rgba, preview };
// a smaller atlas with only the sprites keep(name) wants (their groups, palettes and variant palettes come along)
function subset(buf, keep) {
  const a = read(buf), sp = a.sprites.filter(s => keep(s.name)), gl = [...new Set(sp.map(s => s.g))], gi = new Map(gl.map((g, i) => [g, i]));
  const hdr = Buffer.alloc(16), tab = Buffer.alloc(sp.length * 48), blobs = []; let off = 0;
  sp.forEach((s, i) => { const t = i * 48; tab.write(s.name.slice(0, 31), t, 'latin1'); tab.writeUInt16LE(s.w, t + 32); tab.writeUInt16LE(s.h, t + 34);
    tab.writeInt16LE(s.ax, t + 36); tab.writeInt16LE(s.ay, t + 38); tab.writeUInt16LE(gi.get(s.g), t + 40); tab.writeUInt32LE(off, t + 44); blobs.push(s.blob); off += s.blob.length; });
  hdr.write('RSP2'); hdr.writeUInt32LE(gl.length, 4); hdr.writeUInt32LE(sp.length, 8); hdr.writeUInt32LE(off, 12);
  const vs = gl.filter(g => a.groups[g].vars).map(g => { const r = Buffer.from(a.groups[g].vars.raw); r.writeUInt16LE(gi.get(g), 0); return r; });
  const vh = vs.length ? [Buffer.from('VAR1'), Buffer.alloc(4)] : []; if (vs.length) vh[1].writeUInt32LE(vs.length);
  return Buffer.concat([hdr, ...gl.map(g => a.groups[g].pal), tab, ...blobs, ...vh, ...vs]);
}
module.exports.subset = subset;
