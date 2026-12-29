// node tools/xbetitle.js default.xbe src/titleimage.xbx     gives the finished program what dashboards read from a retail game:
//   the title in the certificate (nxdk's makefile cuts it at the first space), a title ID of its own (nxdk gives every
//   program FFFF0002; ours is the name of the save folder, E:\UDATA\52530001) and the title image, as section $$XTIMAGE.
// Runs after every cxbe (tools/cxbe.sh). The section is only read from the file when somebody asks for it: no memory used.
'use strict';
const fs = require('fs'), crypto = require('crypto'), [file, image] = process.argv.slice(2);
const TITLE = 'Ragol Survivors', TITLE_ID = 0x52530001, NAME = '$$XTIMAGE';
let x = fs.readFileSync(file); const img = fs.readFileSync(image), u = (o) => x.readUInt32LE(o), w = (o, v) => x.writeUInt32LE(v >>> 0, o), up = (v, a) => Math.ceil(v / a) * a;
if (x.toString('latin1', 0, 4) !== 'XBEH' || img.toString('latin1', 0, 4) !== 'XPR0' || img.length !== img.readUInt32LE(4)) throw new Error('not an XBE and a title image');
const base = u(0x104), cert = u(0x118) - base, count = u(0x11C), table = u(0x120) - base;
x.fill(0, cert + 0x0C, cert + 0x5C); x.write(TITLE, cert + 0x0C, 'utf16le'); w(cert + 8, TITLE_ID);

// the headers grow into the free rest of their page: a copy of the section table with one more entry, its two page counters, its name
const old = u(0x108), t = up(old, 4), refs = t + (count + 1) * 56, name = refs + 4, end = name + NAME.length + 1;
let first = Infinity, raw = 0, va = 0;
for (let i = 0; i < count; i++) { const s = table + i * 56, n = u(s + 20) - base; if (x.toString('latin1', n, n + NAME.length) === NAME) throw new Error(`${file} already has a title image`); first = Math.min(first, u(s + 12)); raw = Math.max(raw, u(s + 12) + u(s + 16)); va = Math.max(va, u(s + 4) + u(s + 8)); }
if (end > first) throw new Error('no room left in the headers');
x.fill(0, old, end); x.copy(x, t, table, table + count * 56);
raw = up(Math.max(raw, x.length), 0x1000); va = up(va, 0x1000);   // pages of its own
const s = t + count * 56, sum = crypto.createHash('sha1').update(Buffer.from(Uint32Array.of(img.length).buffer)).update(img).digest();
[0x38, va, img.length, raw, img.length, base + name, 0, base + refs, base + refs + 2].forEach((v, i) => w(s + i * 4, v));   // 0x38 as in retail games: an inserted file, read-only, not loaded at the start
sum.copy(x, s + 36); x.write(NAME, name, 'latin1');
w(0x108, end); w(0x10C, up(va + img.length - base, 0x20)); w(0x11C, count + 1); w(0x120, base + t);
fs.writeFileSync(file, Buffer.concat([x, Buffer.alloc(raw - x.length), img, Buffer.alloc(up(img.length, 0x1000) - img.length)]));
console.log(`[ TITLE    ] ${TITLE}, ${TITLE_ID.toString(16)}, image ${img.length} bytes`);
