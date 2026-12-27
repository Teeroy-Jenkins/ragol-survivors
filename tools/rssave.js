// Reads and edits the Ragol Survivors save (save.dat, RSGF = 59456 bytes or the old RSG4 = 268, layout = SaveData in src/common.h).
// RSGF starts with the RSG4 fields; what this tool doesn't show (records, recipe book, history...) is written back byte for byte.
// The save is the raw struct: no checksum, no signature, no encryption. Edit it while the game is closed.
//
// Where it lives:
//   xemu   E:\UDATA\52530001\save.dat inside xemu's hard-disk image (default; path from xemu.toml, like _modtools/savetool.js)
//   PC     Documents\My Games\Ragol Survivors\save.dat (pass --file path\to\save.dat)
//
//   node tools/rssave.js show [--file F]                 the save as JSON (names instead of indices)
//   node tools/rssave.js export save.json [--file F]     the same JSON into a file, to edit by hand
//   node tools/rssave.js import save.json [--file F]     write an edited JSON back (backs the old save up first)
//   node tools/rssave.js set KEY=VALUE ... [--file F]    change single fields, e.g.
//        meseta=999999   classes.HUmar.materials.Power=10   classes.FOmarl.cleared=Normal,Hard   (= Forest; clearedCave, clearedMine, clearedRuins)
//        mags.Farlla.level=100 (sets its EXP)   equippedMag=Golla   cells=all   opts.autoPB=true
//   node tools/rssave.js pull out.dat                    copy save.dat out of the xemu disk as is
//   node tools/rssave.js push in.dat                     copy a save.dat of the same size into the xemu disk
//   [--dry]  build and print the result, write nothing
// Backups go to savebackup/<time>.dat next to this tools folder. Close xemu before writing: it locks the disk image.
// Any other version is upgraded by the game: start it once, then edit.
'use strict';
const fs = require('fs'), path = require('path'), cp = require('child_process');

// ---------------------------------------------------------------- layout (src/common.h, src/data.c)
const FORMATS = { 0x52534734: 268, 0x52534746: 59456 }; // "RSG4", "RSGF" (SAVE_MAGIC): size of each
const LATER = ['Cave', 'Mine', 'Ruins'], CLEARED_MORE = 616; // RSGF: cleared_more[stage][class]
const CLASSES = ['HUmar', 'HUnewearl', 'HUcast', 'HUcaseal', 'RAmar', 'RAmarl', 'RAcast', 'RAcaseal', 'FOmar', 'FOmarl', 'FOnewm', 'FOnewearl'];
const MATS = ['Power', 'Mind', 'HP', 'Defense', 'Evade', 'Luck', 'TP']; // save order (MAT_*), max 10 each
const DIFFS = ['Normal', 'Hard', 'Very Hard', 'Ultimate'];
const SECIDS = ['Viridia', 'Greenill', 'Skyly', 'Bluefull', 'Purplenum', 'Pinkal', 'Redria', 'Oran', 'Yellowboze', 'Whitill'];
const MAGS = ['Farlla', 'Estlla', 'Golla', 'Pilla', 'Leilla', 'Mylla']; // by Photon Blast (g_mags order)
const CELLS = ['Cell of MAG 502', 'Cell of MAG 213', 'Parts of RoboChao', 'Heart of Opa Opa', 'Heart of Pian', 'Heart of Chao',
  'Heart of Chu Chu', 'Heart of KAPU KAPU', 'Heart of Angel', 'Heart of Devil', 'Heart of YN-0117', 'Kit of MARK3',
  'Kit of MASTER SYSTEM', 'Kit of GENESIS', 'Kit of SEGA SATURN', 'Kit of DREAMCAST', 'Kit of Hamburger', 'Heart of Deva',
  'Heart of Rati', 'Heart of Savitri', 'Heart of Rukmin', 'Heart of Pushan', 'Heart of Diwari', 'Heart of Sato', 'Heart of Bhima',
  'Heart of Nidra', "Rappy's Beak", 'D-Photon Core', 'Dragon Scale', "Panther's Spirit"];
const OPTS = { autoPB: 1, hideDamageNumbers: 2, noShake: 4, fullscreen: 8, promptKeys: 16, promptPad: 32, noVignette: 64, noGpu: 128 };
const NC = 12, NM = 6, NMAT = 7;
const O = { magic: 0, size: 4, meseta: 8, mats: 12, cleared: 96, volVer: 108, opts: 109, runs: 112, kills: 116, best: 120,
  lastClass: 124, lastSecid: 125, lastDiff: 126, volume: 127, magExp: 128, magEq: 152, clsTime: 156, magTime: 204, cells: 228,
  clsSkin: 232, clsHair: 244, magCol: 256, magLook: 262 };
const MAG_STEP = 150, MAG_MAX = 200;
const magExpAt = (lv) => MAG_STEP * lv * (lv - 1) / 2;
const magLevel = (exp) => { let lv = 1; while (lv < MAG_MAX && exp >= magExpAt(lv + 1)) lv++; return lv; };
const pick = (list, v, what) => { if (typeof v === 'number' || /^\d+$/.test(v)) return +v; const i = list.findIndex(x => x.toLowerCase() === String(v).toLowerCase()); if (i < 0) throw new Error(`unknown ${what} "${v}" (${list.join(', ')})`); return i; };

function decode(b) {
  const magic = b.length >= 8 ? b.readUInt32LE(O.magic) : 0;
  if (FORMATS[magic] !== b.length || b.readUInt32LE(O.size) !== b.length)
    throw new Error(`not an RSGF or RSG4 save (${b.length} bytes, magic ${magic.toString(16)}): start the game once to upgrade it`);
  const s = {
    meseta: b.readUInt32LE(O.meseta), runs: b.readUInt32LE(O.runs), totalKills: b.readUInt32LE(O.kills), bestTimeSeconds: b.readUInt32LE(O.best),
    lastClass: CLASSES[b[O.lastClass]] ?? b[O.lastClass], lastSectionId: SECIDS[b[O.lastSecid]] ?? b[O.lastSecid], lastDifficulty: DIFFS[b[O.lastDiff]] ?? b[O.lastDiff],
    volume: { music: (b[O.volume] & 15) - 1, sfx: (b[O.volume] >> 4) - 1, note: '-1 = platform default, 0-10' },
    opts: Object.fromEntries(Object.entries(OPTS).map(([k, m]) => [k, !!(b[O.opts] & m)])),
    classes: {}, equippedMag: MAGS[b[O.magEq]] ?? b[O.magEq], mags: {},
    cells: CELLS.filter((_, i) => b.readUInt32LE(O.cells) & (1 << i)),
  };
  CLASSES.forEach((c, i) => {
    s.classes[c] = {
      materials: Object.fromEntries(MATS.map((m, k) => [m, b[O.mats + i * NMAT + k]])),
      cleared: DIFFS.filter((_, d) => b[O.cleared + i] & (1 << d)),
      playSeconds: b.readUInt32LE(O.clsTime + i * 4), skin: b[O.clsSkin + i], hair: b[O.clsHair + i],
    };
    if (b.length > 268) LATER.forEach((st, a) => { s.classes[c]['cleared' + st] = DIFFS.filter((_, d) => b[CLEARED_MORE + a * NC + i] & (1 << d)); });
  });
  MAGS.forEach((m, i) => {
    const exp = b.readUInt32LE(O.magExp + i * 4);
    s.mags[m] = { level: magLevel(exp), exp, equippedSeconds: b.readUInt32LE(O.magTime + i * 4), color: b[O.magCol + i], look: b[O.magLook + i] };
  });
  return s;
}

function encode(s, base) {
  const b = Buffer.from(base);
  const u32 = (o, v) => b.writeUInt32LE(Math.max(0, Math.min(0xFFFFFFFF, Math.floor(+v))) >>> 0, o);
  const u8 = (o, v) => { v = Math.floor(+v); if (!(v >= 0 && v <= 255)) throw new Error('byte out of range: ' + v); b[o] = v; };
  u32(O.meseta, s.meseta); u32(O.runs, s.runs); u32(O.kills, s.totalKills); u32(O.best, s.bestTimeSeconds);
  u8(O.lastClass, pick(CLASSES, s.lastClass, 'class')); u8(O.lastSecid, pick(SECIDS, s.lastSectionId, 'section ID')); u8(O.lastDiff, pick(DIFFS, s.lastDifficulty, 'difficulty'));
  const vol = (v) => Math.max(0, Math.min(11, +v + 1));
  b[O.volume] = vol(s.volume.music) | (vol(s.volume.sfx) << 4);
  let opts = 0; for (const [k, m] of Object.entries(OPTS)) if (s.opts[k] === true || s.opts[k] === 'true') opts |= m; b[O.opts] = opts;
  CLASSES.forEach((c, i) => {
    const cs = s.classes[c]; if (!cs) return;
    MATS.forEach((m, k) => u8(O.mats + i * NMAT + k, Math.min(10, cs.materials[m])));
    const bits = (v) => (Array.isArray(v) ? v : String(v).split(',').filter(Boolean)).reduce((a, d) => a | (1 << pick(DIFFS, d.trim(), 'difficulty')), 0);
    b[O.cleared + i] = bits(cs.cleared);
    if (b.length > 268) LATER.forEach((st, a) => { if (cs['cleared' + st] !== undefined) b[CLEARED_MORE + a * NC + i] = bits(cs['cleared' + st]); });
    u32(O.clsTime + i * 4, cs.playSeconds); u8(O.clsSkin + i, cs.skin); u8(O.clsHair + i, cs.hair);
  });
  u8(O.magEq, pick(MAGS, s.equippedMag, 'MAG'));
  const oldMags = decode(base).mags;
  MAGS.forEach((m, i) => {
    const ms = s.mags[m]; if (!ms) return;
    let exp = +ms.exp;
    if (+ms.level !== oldMags[m].level && exp === oldMags[m].exp) exp = magExpAt(Math.max(1, Math.min(MAG_MAX, +ms.level))); // level edited
    u32(O.magExp + i * 4, exp); u32(O.magTime + i * 4, ms.equippedSeconds); u8(O.magCol + i, ms.color); u8(O.magLook + i, ms.look);
  });
  const cells = s.cells === 'all' ? CELLS : s.cells === 'none' ? [] : Array.isArray(s.cells) ? s.cells : String(s.cells).split(',');
  u32(O.cells, cells.reduce((a, c) => a | (1 << pick(CELLS, String(c).trim(), 'MAG cell')), 0) >>> 0);
  return b;
}

// ---------------------------------------------------------------- xemu disk (qcow2 + FATX partition E), from _modtools/savetool.js
const SAVE_PATH = 'UDATA/52530001/save.dat';
function xemuConfig() {
  const toml = fs.readFileSync(process.env.XEMU_TOML || path.join(process.env.APPDATA, 'xemu', 'xemu', 'xemu.toml'), 'utf8');
  const m = /^hdd_path\s*=\s*'([^']*)'/m.exec(toml); if (!m) throw new Error('xemu.toml: no hdd_path'); return m[1];
}
const xemuRunning = () => { try { return /xemu\.exe/i.test(cp.execSync('tasklist /FI "IMAGENAME eq xemu.exe" /NH', { encoding: 'utf8' })); } catch (e) { return false; } };
class Qcow {
  constructor(file, rw) {
    this.rw = !!rw;
    try { this.fd = fs.openSync(file, rw ? 'r+' : 'r'); } catch (e) { if (e.code === 'EBUSY' || e.code === 'EPERM') throw new Error('xemu has the disk image locked: close xemu and run this again'); throw e; }
    const h = Buffer.alloc(72); fs.readSync(this.fd, h, 0, 72, 0);
    if (h.readUInt32BE(0) !== 0x514649FB) throw new Error('not a qcow2 image: ' + file);
    if (Number(h.readBigUInt64BE(8)) !== 0 || h.readUInt32BE(32) !== 0 || h.readUInt32BE(60) !== 0) throw new Error('qcow2 image uses a backing file, encryption or snapshots: not supported');
    this.cs = 1 << h.readUInt32BE(20);
    const l1Size = h.readUInt32BE(36), l1Off = Number(h.readBigUInt64BE(40));
    this.l1 = Buffer.alloc(l1Size * 8); fs.readSync(this.fd, this.l1, 0, this.l1.length, l1Off);
    this.l2 = new Map();
  }
  map(goff) {
    const c = Math.floor(goff / this.cs), n = this.cs / 8;
    const l2off = Number(this.l1.readBigUInt64BE(Math.floor(c / n) * 8) & 0x00FFFFFFFFFFFE00n);
    if (!l2off) return { host: 0 };
    let t = this.l2.get(l2off);
    if (!t) { t = Buffer.alloc(this.cs); fs.readSync(this.fd, t, 0, this.cs, l2off); this.l2.set(l2off, t); }
    const e = t.readBigUInt64BE((c % n) * 8);
    if (e & (1n << 62n)) throw new Error('compressed qcow2 cluster: not supported');
    return { host: (e & 1n) ? 0 : Number(e & 0x00FFFFFFFFFFFE00n), own: !!(e >> 63n) };
  }
  read(goff, len) {
    const out = Buffer.alloc(len);
    for (let done = 0; done < len;) { const o = goff + done, inC = o % this.cs, n = Math.min(len - done, this.cs - inC), m = this.map(o); if (m.host) fs.readSync(this.fd, out, done, n, m.host + inC); done += n; }
    return out;
  }
  write(goff, buf) { // only into clusters that already exist: no image metadata changes
    for (let done = 0; done < buf.length;) { const o = goff + done, inC = o % this.cs, n = Math.min(buf.length - done, this.cs - inC), m = this.map(o);
      if (!m.host || !m.own) throw new Error('disk cluster not allocated at 0x' + o.toString(16)); fs.writeSync(this.fd, buf, done, n, m.host + inC); done += n; }
  }
  close() { if (this.rw) fs.fsyncSync(this.fd); fs.closeSync(this.fd); }
}
class FatxE {
  constructor(q) {
    this.q = q; this.base = 0xABE80000; const len = 0x1312D6000;
    const sb = q.read(this.base, 0x1000);
    if (sb.toString('latin1', 0, 4) !== 'FATX') throw new Error('no FATX partition E in the disk image');
    this.csz = sb.readUInt32LE(8) * 512; this.root = sb.readUInt32LE(12);
    const nCl = Math.floor(len / this.csz); this.ent = nCl < 0xFFF0 ? 2 : 4;
    this.fat = this.base + 0x1000; this.data = this.fat + ((nCl * this.ent + 0xFFF) & ~0xFFF);
  }
  off(c) { return this.data + (c - 1) * this.csz; }
  chain(c) { const r = [], end = this.ent === 2 ? 0xFFF0 : 0xFFFFFFF0; while (c && c < end) { r.push(c); const b = this.q.read(this.fat + c * this.ent, this.ent); c = this.ent === 2 ? b.readUInt16LE(0) : b.readUInt32LE(0); if (r.length > 1e6) throw new Error('FAT loop'); } return r; }
  dir(c) { const ents = [];
    for (const cl of this.chain(c)) { const b = this.q.read(this.off(cl), this.csz);
      for (let o = 0; o < b.length; o += 0x40) { const nl = b[o]; if (nl === 0xFF || nl === 0) return ents; if (nl === 0xE5 || nl > 42) continue;
        ents.push({ name: b.toString('latin1', o + 2, o + 2 + nl), isDir: !!(b[o + 1] & 0x10), cluster: b.readUInt32LE(o + 0x2C), size: b.readUInt32LE(o + 0x30) }); } }
    return ents; }
  find(p) { let c = this.root, e = null; for (const part of p.split('/').filter(Boolean)) { e = this.dir(c).find(x => x.name.toLowerCase() === part.toLowerCase()); if (!e) return null; c = e.cluster; } return e; }
  readFile(e) { return Buffer.concat(this.chain(e.cluster).map(cl => this.q.read(this.off(cl), this.csz))).subarray(0, e.size); }
  writeFile(e, buf) { if (buf.length !== e.size) throw new Error('file size must not change'); const ch = this.chain(e.cluster);
    for (let i = 0; i * this.csz < buf.length; i++) this.q.write(this.off(ch[i]), buf.subarray(i * this.csz, Math.min(buf.length, (i + 1) * this.csz))); }
}

// ---------------------------------------------------------------- storage: --file F or the xemu disk
function store(file) {
  if (file) return { where: path.resolve(file), read: () => fs.readFileSync(file), write: (b) => fs.writeFileSync(file, b) };
  const hdd = xemuConfig();
  const open = (rw) => { const q = new Qcow(hdd, rw), fx = new FatxE(q), e = fx.find(SAVE_PATH);
    if (!e) { q.close(); throw new Error(`no ${SAVE_PATH} on the xemu disk (${hdd}): play Ragol Survivors in xemu once first`); } return { q, fx, e }; };
  return {
    where: `xemu disk ${hdd} -> E:\\${SAVE_PATH.replace(/\//g, '\\')}`,
    read: () => { const { q, fx, e } = open(false); try { return fx.readFile(e); } finally { q.close(); } },
    write: (b) => { if (xemuRunning()) throw new Error('xemu is running: close it first (it caches and locks the disk)');
      const { q, fx, e } = open(true); try { fx.writeFile(e, b); } finally { q.close(); } },
  };
}
function backup(buf) {
  const dir = path.join(__dirname, '..', 'savebackup'); fs.mkdirSync(dir, { recursive: true });
  const f = path.join(dir, new Date().toISOString().replace(/[:.]/g, '-') + '.dat'); fs.writeFileSync(f, buf); return f;
}
function setPath(obj, key, val) {
  const parts = key.split('.'); let o = obj;
  for (const p of parts.slice(0, -1)) { const k = Object.keys(o).find(x => x.toLowerCase() === p.toLowerCase()); if (k === undefined || typeof o[k] !== 'object') throw new Error('no field ' + key); o = o[k]; }
  const last = parts[parts.length - 1], k = Object.keys(o).find(x => x.toLowerCase() === last.toLowerCase()) ?? (key === 'cells' ? 'cells' : undefined);
  if (k === undefined) throw new Error('no field ' + key);
  o[k] = Array.isArray(o[k]) && val !== 'all' && val !== 'none' ? val.split(',').map(x => x.trim()).filter(Boolean) : val;
}

function main() {
  const args = process.argv.slice(2), flag = (n) => { const i = args.indexOf(n); if (i < 0) return undefined; const v = args[i + 1]; args.splice(i, 2); return v; };
  const dry = args.includes('--dry'); if (dry) args.splice(args.indexOf('--dry'), 1);
  const file = flag('--file'), [cmd, ...rest] = args, st = store(file);
  const commit = (b, old) => {
    if (dry) { console.log(JSON.stringify(decode(b), null, 2)); console.log('(--dry: nothing written)'); return; }
    if (b.equals(old)) { console.log('no change'); return; }
    console.log('backup: ' + backup(old)); st.write(b); console.log('written: ' + st.where);
  };
  switch (cmd) {
    case 'show': console.log('# ' + st.where); console.log(JSON.stringify(decode(st.read()), null, 2)); break;
    case 'export': { if (!rest[0]) throw new Error('export <out.json>'); fs.writeFileSync(rest[0], JSON.stringify(decode(st.read()), null, 2) + '\n'); console.log('exported ' + st.where + ' -> ' + rest[0]); break; }
    case 'import': { if (!rest[0]) throw new Error('import <in.json>'); const old = st.read(); commit(encode(JSON.parse(fs.readFileSync(rest[0], 'utf8')), old), old); break; }
    case 'set': { if (!rest.length) throw new Error('set KEY=VALUE ...'); const old = st.read(), s = decode(old);
      for (const kv of rest) { const i = kv.indexOf('='); if (i < 1) throw new Error('expected KEY=VALUE: ' + kv); setPath(s, kv.slice(0, i), kv.slice(i + 1)); }
      commit(encode(s, old), old); break; }
    case 'pull': { if (file) throw new Error('pull copies from the xemu disk: no --file'); if (!rest[0]) throw new Error('pull <out.dat>'); fs.writeFileSync(rest[0], st.read()); console.log('copied -> ' + rest[0]); break; }
    case 'push': { if (file) throw new Error('push copies into the xemu disk: no --file'); if (!rest[0]) throw new Error('push <in.dat>');
      const b = fs.readFileSync(rest[0]); decode(b); commit(b, st.read()); break; }
    default: console.log(fs.readFileSync(__filename, 'utf8').split('\n').filter(l => l.startsWith('//')).map(l => l.slice(3)).join('\n'));
  }
}
try { main(); } catch (e) { console.error('error: ' + e.message); process.exit(1); }
