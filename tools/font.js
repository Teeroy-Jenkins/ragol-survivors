// node tools/font.js [--bmf <pso_font.bmf>] [--ttf "<Family>" --px <size>] [--out src/font_pixel.h] [--preview shots/font.png]
//
// Builds the game's pixel font (src/font_pixel.h): ASCII 32..126, proportional, 1 bit per pixel.
//
// Sources:
//  --bmf  PSO's own text font from the disc (dvd/pso_font.bmf, the default). Format ("TN" v2):
//         u32 magic/version, u32 size, u8 x8 metrics, then u32 offsets (one per glyph, glyph i = char i+32
//         for ASCII), each glyph = h, w, advance, x offset, top (rows above the baseline), then a nibble stream
//         (low nibble first) of runs scanned row-major over w*h, alternating gap / ink starting with a gap;
//         a 15 means the run continues into the next nibble.
//  --ttf  any installed font family (e.g. Dotum, once Windows' "Korean Supplemental Fonts" feature is
//         installed), drawn by GDI without anti-aliasing at --px pixels, so fonts with embedded bitmaps
//         (Dotum/Gulim at 11-13 px) come out as their hand-made pixel versions.
const fs = require('fs'), path = require('path'), cp = require('child_process'), os = require('os');
const kernTable = require('./kern.js');   // px more for pairs that would touch
const arg = (k, d) => { const i = process.argv.indexOf(k); return i > 0 ? process.argv[i + 1] : d; };
const ROOT = path.join(__dirname, '..');
const OUT = arg('--out', path.join(ROOT, 'src', 'font_pixel.h'));
const PREVIEW = arg('--preview', null);
const BASE = 13;          // baseline row inside the 16-px text cell (the old 8x16 font had caps on rows 2..12)

let glyphs = [], srcName;
if (require.main !== module) module.exports = { fontTables };   // for the PSSP patcher
else main();

function main() {
if (arg('--ttf')) {
  const fam = arg('--ttf'), px = +arg('--px', 12);
  srcName = `${fam} ${px}px (GDI, no anti-aliasing)`;
  glyphs = fromTTF(fam, px);
} else {
  const f = arg('--bmf', path.join(ROOT, '..', '..', 'dvd', 'pso_font.bmf'));
  srcName = 'PSO pso_font.bmf (Xbox disc)';
  glyphs = fromBMF(fs.readFileSync(f));
}
writeHeader();
if (PREVIEW) preview();
}

function fromBMF(b) {
  if (b.toString('latin1', 0, 2) !== 'TN') throw new Error('not a PSO TN font');
  const out = [];
  for (let i = 0; i < 95; i++) {
    const o = b.readUInt32LE(16 + i * 4), e = b.readUInt32LE(20 + i * 4), d = b.subarray(o, e);
    const h = d[0], w = d[1], adv = d[2], xoff = (d[3] << 24) >> 24, top = (d[4] << 24) >> 24;
    const px = [];
    let ink = 0, run = 0;
    for (let k = 5; k < d.length; k++) for (const n of [d[k] & 15, d[k] >> 4]) {
      run += n;
      if (n === 15) continue;                    // 15 = the run goes on into the next nibble
      for (let j = 0; j < run; j++) px.push(ink);
      ink ^= 1; run = 0;
    }
    if (px.length < w * h) console.warn("glyph", i + 32, "short", px.length, w * h);
    const rows = [];
    for (let y = 0; y < h; y++) { let r = 0; for (let x = 0; x < w; x++) if (px[y * w + x]) r |= 1 << (31 - x); rows.push(r >>> 0); }
    out.push({ w, h, adv, xoff, top: i === 63 ? -1 : top, rows });   // '_' stores top 255 = 1 row under the baseline
  }
  return out;
}

function fromTTF(fam, px) {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'rsfont'));
  const ps1 = path.join(tmp, 'f.ps1'), dump = path.join(tmp, 'f.txt');
  fs.writeFileSync(ps1, `
Add-Type -AssemblyName System.Drawing, System.Windows.Forms
$f = New-Object System.Drawing.Font('${fam.replace(/'/g, "''")}', ${px}, [System.Drawing.FontStyle]::Regular, [System.Drawing.GraphicsUnit]::Pixel)
if ($f.Name -ne '${fam.replace(/'/g, "''")}') { Write-Error "font '${fam}' is not installed (got $($f.Name))"; exit 1 }
$fl = [System.Windows.Forms.TextFormatFlags]::NoPadding -bor [System.Windows.Forms.TextFormatFlags]::NoPrefix
$asc = [int][Math]::Round($f.FontFamily.GetCellAscent(0) * $px / $f.FontFamily.GetEmHeight(0))
$sb = New-Object System.Text.StringBuilder
[void]$sb.AppendLine("asc $asc")
for ($c = 32; $c -lt 127; $c++) {
  $s = [string][char]$c
  $bm = New-Object System.Drawing.Bitmap(64, 64)
  $g = [System.Drawing.Graphics]::FromImage($bm); $g.Clear([System.Drawing.Color]::Black)
  [System.Windows.Forms.TextRenderer]::DrawText($g, $s, $f, (New-Object System.Drawing.Point(8, 8)), [System.Drawing.Color]::White, [System.Drawing.Color]::Black, $fl)
  $adv = [System.Windows.Forms.TextRenderer]::MeasureText($g, $s, $f, (New-Object System.Drawing.Size(64, 64)), $fl).Width
  $g.Dispose()
  [void]$sb.Append("g $c $adv")
  for ($y = 0; $y -lt 64; $y++) { $r = ''; for ($x = 0; $x -lt 64; $x++) { $r += $(if ($bm.GetPixel($x, $y).R -gt 127) { '1' } else { '0' }) }; [void]$sb.Append(" $r") }
  [void]$sb.AppendLine(); $bm.Dispose()
}
[IO.File]::WriteAllText('${dump.replace(/\\/g, '/')}', $sb.ToString())
`);
  cp.execFileSync('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', ps1], { stdio: 'inherit' });
  const lines = fs.readFileSync(dump, 'utf8').trim().split(/\r?\n/);
  const out = [], raw = [];
  for (const l of lines.slice(1)) {
    const p = l.split(' '), adv = +p[2], bm = p.slice(3);
    let x0 = 64, x1 = -1, y0 = 64, y1 = -1;
    bm.forEach((r, y) => { for (let x = 0; x < 64; x++) if (r[x] === '1') { x0 = Math.min(x0, x); x1 = Math.max(x1, x); y0 = Math.min(y0, y); y1 = Math.max(y1, y); } });
    raw.push({ bm, adv, x0, x1, y0, y1 });
  }
  const base = raw['H'.charCodeAt(0) - 32].y1 + 1;    // baseline = under the H (font metrics vary with GDI leading)
  for (const { bm, adv, x0, x1, y0, y1 } of raw) {
    if (x1 < 0) { out.push({ w: 0, h: 0, adv, xoff: 0, top: 0, rows: [] }); continue; }
    const rows = [];
    for (let y = y0; y <= y1; y++) { let r = 0; for (let x = x0; x <= x1; x++) if (bm[y][x] === '1') r |= 1 << (31 - (x - x0)); rows.push(r >>> 0); }
    out.push({ w: x1 - x0 + 1, h: y1 - y0 + 1, adv, xoff: x0 - 8, top: base - y0, rows });
  }
  return out;
}

// ---- the three tables
function tables(glyphs) {
let bits = [], tab = [];
for (const g of glyphs) { tab.push([g.w, g.h, g.adv, g.xoff, BASE - g.top, bits.length]); bits.push(...g.rows); }
const kern = kernTable(glyphs.map(g => ({ adv: g.adv, rows: g.rows.map((r, y) => ({ ink: r, y: y - g.top, l: g.xoff + Math.clz32(r), r: g.xoff + Math.clz32(r & -r) })).filter(r => r.ink) })));
return { tab, kern, bits };
}

// The same three tables as they lie in the program (little endian, 8 bytes per glyph).
function fontTables(bmf) {
  const { tab, kern, bits } = tables(fromBMF(bmf)), glyphs = Buffer.alloc(tab.length * 8), b = Buffer.alloc(bits.length * 4);
  tab.forEach(([w, h, adv, xoff, y, at], i) => { glyphs[i * 8] = w; glyphs[i * 8 + 1] = h; glyphs[i * 8 + 2] = adv; glyphs.writeInt8(xoff, i * 8 + 3); glyphs.writeInt8(y, i * 8 + 4); glyphs.writeUInt16LE(at, i * 8 + 6); });
  bits.forEach((v, i) => b.writeUInt32LE(v, i * 4));
  return { glyphs, kern: Buffer.from(kern.map(r => r + '\0').join(''), 'latin1'), bits: b };
}

// ---- header
function writeHeader() {
const { tab, kern, bits } = tables(glyphs);
const hdr = `// generated by tools/font.js from ${srcName} - do not edit
// ASCII 32..126, proportional; rows are u32 bitmaps, bit 31 = leftmost pixel.
// y = row of the glyph's top inside the 16-px text cell (baseline on row ${BASE}).
static const struct { unsigned char w, h, adv; signed char xoff, y; unsigned short bits; } s_fglyph[95] = {
${tab.map((t, i) => `    {${t}},` + (i % 1 === 0 ? ` // '${String.fromCharCode(i + 32).replace('\\', 'backslash')}'` : '')).join('\n')}
};
// px added between two letters that would touch: [left - 32][right - 32], char - '0' (tools/kern.js)
static const char s_fkern[95][96] = {
${kern.map(r => '    "' + r + '",').join('\n')}
};
static const unsigned int s_fbits[${bits.length}] = {
${bits.map(v => '0x' + v.toString(16).padStart(8, '0')).reduce((a, v, i) => (i % 8 ? a[a.length - 1] += ',' + v : a.push(v), a), []).map(l => '    ' + l + ',').join('\n')}
};
`;
fs.writeFileSync(OUT, hdr);
console.log(`${OUT}: ${glyphs.length} glyphs, ${bits.length} rows, from ${srcName}`);
}

// ---- preview PNG (white on navy, scale 2)
function preview() {
  const lines = ['The quick brown fox jumps over the lazy dog.', 'THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG',
    '0123456789 !"#$%&\'()*+,-./:;<=>?@[\\]^_`{|}~', 'Survive 15:00, then beat the Dragon.  Lv8 > Lv9  +20% EXP'];
  const W = 640, H = lines.length * 20 + 8, S = 2, img = Buffer.alloc(W * H * 3);
  for (let i = 0; i < W * H; i++) { img[i * 3] = 10; img[i * 3 + 1] = 20; img[i * 3 + 2] = 50; }
  lines.forEach((s, li) => {
    let x = 6;
    for (const ch of s) {
      const g = glyphs[ch.charCodeAt(0) - 32];
      g.rows.forEach((r, ry) => { for (let cx = 0; cx < g.w; cx++) if (r & (1 << (31 - cx))) {
        const px = x + g.xoff + cx, py = 4 + li * 20 + BASE - g.top + ry;
        if (px >= 0 && px < W && py >= 0 && py < H) img.fill(255, (py * W + px) * 3, (py * W + px) * 3 + 3);
      } });
      x += g.adv;
    }
  });
  const zlib = require('zlib'), raw = Buffer.alloc((W * S * 3 + 1) * H * S);
  for (let y = 0; y < H * S; y++) for (let x = 0; x < W * S; x++) img.copy(raw, y * (W * S * 3 + 1) + 1 + x * 3, ((y / S | 0) * W + (x / S | 0)) * 3, ((y / S | 0) * W + (x / S | 0)) * 3 + 3);
  const crcT = []; for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; crcT[n] = c >>> 0; }
  const crc = d => { let c = 0xFFFFFFFF; for (const x of d) c = crcT[(c ^ x) & 255] ^ (c >>> 8); return (c ^ 0xFFFFFFFF) >>> 0; };
  const chunk = (t, d) => { const l = Buffer.alloc(4); l.writeUInt32BE(d.length); const td = Buffer.concat([Buffer.from(t), d]); const c = Buffer.alloc(4); c.writeUInt32BE(crc(td)); return Buffer.concat([l, td, c]); };
  const ih = Buffer.alloc(13); ih.writeUInt32BE(W * S, 0); ih.writeUInt32BE(H * S, 4); ih[8] = 8; ih[9] = 2;
  fs.writeFileSync(PREVIEW, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ih), chunk('IDAT', zlib.deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]));
  console.log('preview', PREVIEW);
}
