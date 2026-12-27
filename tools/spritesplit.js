#!/usr/bin/env node
// Splits sprites.dat (tools/sprites.js) into a smaller core + sprite packs, for the Xbox's 64 MB (GPU_DRAFT.md,
// stage 2 memory route C, user choice 2026-12-18). A pure byte copy: no sprite is re-rendered, every pixel stays.
//
//   node tools/spritesplit.js <in sprites.dat> <out dir>          writes <out>/sprites.dat + <out>/spk_<name>.dat
//   node tools/spritesplit.js --check <full sprites.dat> <out dir> proves every sprite's bytes are unchanged
//
// The core keeps the header, all palettes, ALL sprite records (names, sizes, anchors: lookups, layouts and
// cosmetics labels work for every sprite at any time) and the variant block. Only pixel data moves:
//   pack 0  menu        the large menu art (plbig_ hhbig_ hdbig_ hfbig_ magbig_ secidbig_)
//   pack 1-4 forest, cave, mine, ruins   that stage's enemies (en_<name>_...)
//   pack 5-16 cls_A..cls_L                one class's body, hair, head, face and barrier overlays
//   pack 17-20 uforest..uruins  Ultimate (ULTIMATE_PLAN.md, 2026-12-20): that stage's en_u_ sprites. An Ultimate run loads
//                               this pack INSTEAD of the normal one (Xbox: 2-4 MB free in play), so every en_<stage enemy>
//                               sprite without an Ultimate model gets an alias record en_u_<rest> here (same pixels,
//                               copied into this pack); gfx.c looks up en_u_ first on Ultimate.
//   pack 21  falz3              Dark Falz form 3 (Ultimate phase 5), loaded when phase 5 starts (the stage pack freed)
// The aliases are appended after the input's records (the input's own records keep their order and ids).
// A packed record has pad = 2 + pack index and off = the offset inside the pack's data. gfx.c loads a pack when a
// sprite of it is first drawn, and gfx_packs_run / gfx_packs_menu (game start / back to the menus) free the rest.
// Pack file: "RSK1", u32 pack index, u32 sprite count of the core (a mismatched pair is refused), u32 data size, data.
'use strict';
const fs = require('fs'), path = require('path');

const PACKS = ['menu', 'forest', 'cave', 'mine', 'ruins', ...'ABCDEFGHIJKL'.split('').map(l => 'cls_' + l), 'uforest', 'ucave', 'umine', 'uruins', 'falz3'];
// stage of each enemy sprite base (src/data.c g_enemies order; the x-variants are Mine elites, balclaw the Ruins')
const STAGE_ENEMIES = [
  'booma gobooma gigobooma rappy alrappy monest mothmant wolf barbwolf hildebear hildeblue dragon',
  'evilshark palshark guilshark poisonlily narlily grassassassin nanodragon pofuilly pouilly panarms migium hidoom derolle',
  'dubchic gillchic canane canadine sinowbeat garanz volopt sinowgold dubswitch vomonitor vopillar xcanane xcanadine',
  'dimenian sodimenian claw delsaber chaossorcerer darkbelra chaosbringer darkgunner darvant falz1 ladimenian bulclaw falz2 balclaw',
];
const ENEMY_STAGE = {};
STAGE_ENEMIES.forEach((l, s) => l.split(' ').forEach(e => { ENEMY_STAGE[e] = s; }));
const MENU_PREFIX = ['plbig_', 'hhbig_', 'hdbig_', 'hfbig_', 'magbig_', 'secidbig_'];

// pack index for a sprite name, -1 = stays in the core
function packOf(name) {
  if (MENU_PREFIX.some(p => name.startsWith(p))) return 0;
  if (name.startsWith('en_falz3_')) return 21;
  let m = /^en_u_([a-z0-9]+)_/.exec(name);
  if (m) return ENEMY_STAGE[m[1]] !== undefined ? 17 + ENEMY_STAGE[m[1]] : -1;
  m = /^en_([a-z0-9]+)_/.exec(name);
  if (m) return ENEMY_STAGE[m[1]] !== undefined ? 1 + ENEMY_STAGE[m[1]] : -1;
  m = /^(?:pl|hh|hd|hf)_([A-L])(?:_|$)/.exec(name) || /^br_[a-z0-9]+_([A-L])_/.exec(name);
  if (m) return 5 + m[1].charCodeAt(0) - 65;
  return -1;
}

const REC = 48;   // SpriteRec: name[32] w h ax ay group pad off
function read(file) {
  const b = Buffer.isBuffer(file) ? file : fs.readFileSync(file);
  if (b.toString('latin1', 0, 4) !== 'RSP2') throw new Error(file + ': not an RSP2 sprite file');
  const ng = b.readUInt32LE(4), ns = b.readUInt32LE(8), ds = b.readUInt32LE(12);
  const r0 = 16 + ng * 768, d0 = r0 + ns * REC;
  const recs = [];
  for (let i = 0; i < ns; i++) {
    const o = r0 + i * REC;
    recs.push({ i, o, name: b.toString('latin1', o, o + 32).replace(/\0.*/s, ''), pad: b.readUInt16LE(o + 42), off: b.readUInt32LE(o + 44) });
  }
  // a sprite's bytes run to the next distinct offset (records may share data)
  const offs = [...new Set(recs.map(r => r.off))].sort((a, c) => a - c);
  const end = new Map(); offs.forEach((o, k) => end.set(o, k + 1 < offs.length ? offs[k + 1] : ds));
  for (const r of recs) r.len = end.get(r.off) - r.off;
  return { b, ng, ns, ds, r0, d0, recs };
}

// en_u_ alias records for the stage sprites that have no Ultimate render (see the header)
function withAliases(S) {
  const have = new Set(S.recs.map(r => r.name)), extra = [];
  for (const r of S.recs) { const m = /^en_([a-z0-9]+)_(.*)$/.exec(r.name);
    if (!m || m[1] === 'u' || m[1] === 'falz3' || ENEMY_STAGE[m[1]] === undefined) continue;
    const an = 'en_u_' + m[1] + '_' + m[2]; if (have.has(an)) continue;
    if (an.length > 31) throw new Error('alias name too long: ' + an);
    extra.push({ src: r, name: an }); }
  if (!extra.length) return S;
  const recBytes = Buffer.alloc(extra.length * REC);
  extra.forEach((e, k) => { S.b.copy(recBytes, k * REC, e.src.o, e.src.o + REC); recBytes.fill(0, k * REC, k * REC + 32); recBytes.write(e.name, k * REC, 'latin1'); });
  const b = Buffer.concat([S.b.subarray(0, S.d0), recBytes, S.b.subarray(S.d0)]); b.writeUInt32LE(S.ns + extra.length, 8);
  return read(b);
}
function split(inFile, outDir) {
  const S = withAliases(read(inFile));
  if (S.recs.some(r => r.pad)) throw new Error(inFile + ' is already split');
  const align = S.recs.every(r => r.off % 4 === 0) ? 4 : 1;
  const parts = Array.from({ length: PACKS.length + 1 }, () => ({ chunks: [], size: 0, at: new Map(), n: 0 }));   // [0] core, [k+1] pack k
  const out = Buffer.from(S.b);   // records rewritten in place
  for (const r of S.recs) {
    const p = packOf(r.name), P = parts[p + 1];
    let at = P.at.get(r.off);
    if (at === undefined) {
      at = P.size; P.at.set(r.off, at);
      P.chunks.push(S.b.subarray(S.d0 + r.off, S.d0 + r.off + r.len));
      P.size += r.len;
      const pad = (align - P.size % align) % align;
      if (pad) { P.chunks.push(Buffer.alloc(pad)); P.size += pad; }
    }
    P.n++;
    out.writeUInt16LE(p < 0 ? 0 : 2 + p, r.o + 42);
    out.writeUInt32LE(at, r.o + 44);
  }
  fs.mkdirSync(outDir, { recursive: true });
  const core = parts[0], tail = S.b.subarray(S.d0 + S.ds);   // the VAR1 block (and anything after the data)
  out.writeUInt32LE(core.size, 12);
  fs.writeFileSync(path.join(outDir, 'sprites.dat'), Buffer.concat([out.subarray(0, S.d0), ...core.chunks, tail]));
  const MB = x => (x / 1048576).toFixed(2);
  const rows = [['core (sprites.dat)', core.n, S.d0 + core.size + tail.length]];
  PACKS.forEach((name, k) => {
    const P = parts[k + 1], h = Buffer.alloc(16);
    h.write('RSK1', 0, 'latin1'); h.writeUInt32LE(k, 4); h.writeUInt32LE(S.ns, 8); h.writeUInt32LE(P.size, 12);
    fs.writeFileSync(path.join(outDir, `spk_${name}.dat`), Buffer.concat([h, ...P.chunks]));
    rows.push([`spk_${name}.dat`, P.n, 16 + P.size]);
  });
  for (const [n, c, s] of rows) console.log(n.padEnd(20), String(c).padStart(6), 'sprites', MB(s).padStart(6), 'MB');
  console.log('input'.padEnd(20), String(S.ns).padStart(6), 'sprites', MB(S.b.length).padStart(6), 'MB');
}

function check(fullFile, outDir) {
  const F = withAliases(read(fullFile)), C = read(path.join(outDir, 'sprites.dat'));
  if (F.ns !== C.ns || F.ng !== C.ng) throw new Error('record / palette counts differ');
  if (!F.b.subarray(16, F.r0).equals(C.b.subarray(16, C.r0))) throw new Error('palettes differ');
  if (!F.b.subarray(F.d0 + F.ds).equals(C.b.subarray(C.d0 + C.ds))) throw new Error('variant block differs');
  const packs = PACKS.map((name, k) => {
    const b = fs.readFileSync(path.join(outDir, `spk_${name}.dat`));
    if (b.toString('latin1', 0, 4) !== 'RSK1' || b.readUInt32LE(4) !== k || b.readUInt32LE(8) !== C.ns) throw new Error(name + ': bad pack header');
    return b.subarray(16, 16 + b.readUInt32LE(12));
  });
  let bytes = 0;
  for (let i = 0; i < F.ns; i++) {
    const f = F.recs[i], c = C.recs[i];
    // all record fields but pad + off identical
    if (!F.b.subarray(f.o, f.o + 42).equals(C.b.subarray(c.o, c.o + 42))) throw new Error('record differs: ' + f.name);
    const want = F.b.subarray(F.d0 + f.off, F.d0 + f.off + f.len);
    const src = c.pad ? packs[c.pad - 2] : C.b.subarray(C.d0, C.d0 + C.ds);
    if (c.pad && c.pad - 2 !== packOf(c.name)) throw new Error('wrong pack: ' + c.name);
    if (!src.subarray(c.off, c.off + f.len).equals(want)) throw new Error('pixel data differs: ' + f.name);
    bytes += f.len;
  }
  console.log(`check OK: ${F.ns} sprites, ${(bytes / 1048576).toFixed(2)} MB of sprite data byte-identical, records + palettes + variants identical`);
}

const a = process.argv.slice(2);
if (a[0] === '--check' && a.length === 3) check(a[1], a[2]);
else if (a.length === 2) split(a[0], a[1]);
else { console.log('usage: spritesplit.js <in sprites.dat> <out dir> | --check <full sprites.dat> <out dir>'); process.exit(1); }
