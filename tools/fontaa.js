// node tools/fontaa.js [--out src/font_aa.h] [--preview shots/font_aa.png]
//
// Smooth (anti-aliased) fonts for big menu text and tight captions, from Windows' Tahoma, drawn by GDI+
// with grayscale anti-aliasing (AntiAliasGridFit). ASCII 32..126, 8-bit coverage per pixel.
// The pixel font (tools/font.js, PSO's own) stays for everything else.
//
// Fonts (index = FA_* in common.h):
//   0 FA_MENU   Tahoma Bold 22 px   main menu entries
//   1 FA_SMALL  Tahoma Bold 12 px   class captions in the character grids (the pixel font is too wide there)
//   2 FA_BODY   Tahoma 14 px        main menu info card
//
// Letters are drawn grid-fitted, on whole pixels, so the spacing is whole pixels too: the natural advance rounded, plus a
// table (tools/kern.js) that evens out the gap of each letter pair.
const fs = require('fs'), path = require('path'), cp = require('child_process'), os = require('os');
const kernTable = require('./kern.js');
const arg = (k, d) => { const i = process.argv.indexOf(k); return i > 0 ? process.argv[i + 1] : d; };
const ROOT = path.join(__dirname, '..');
const OUT = arg('--out', path.join(ROOT, 'src', 'font_aa.h'));
const PREVIEW = arg('--preview', null);
const FONTS = [['Tahoma', 22, 'Bold'], ['Tahoma', 12, 'Bold'], ['Tahoma', 14, 'Regular']];
const CELL = 64;

function render(fam, px, style) {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'rsfaa'));
  const ps1 = path.join(tmp, 'f.ps1'), dump = path.join(tmp, 'f.txt');
  fs.writeFileSync(ps1, `
Add-Type -AssemblyName System.Drawing
$f = New-Object System.Drawing.Font('${fam}', ${px}, [System.Drawing.FontStyle]::${style}, [System.Drawing.GraphicsUnit]::Pixel)
if ($f.Name -ne '${fam}') { Write-Error "font '${fam}' is not installed"; exit 1 }
$sf = [System.Drawing.StringFormat]::GenericTypographic
$sf.FormatFlags = $sf.FormatFlags -bor [System.Drawing.StringFormatFlags]::MeasureTrailingSpaces
$ff = $f.FontFamily; $st = $f.Style
$asc = $ff.GetCellAscent($st) * ${px} / $ff.GetEmHeight($st)
$sb = New-Object System.Text.StringBuilder
[void]$sb.AppendLine("asc $asc")
for ($c = 32; $c -lt 127; $c++) {
  $s = [string][char]$c
  $bm = New-Object System.Drawing.Bitmap(${CELL}, ${CELL})
  $g = [System.Drawing.Graphics]::FromImage($bm); $g.Clear([System.Drawing.Color]::Black)
  $g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit
  $g.DrawString($s, $f, [System.Drawing.Brushes]::White, 8, 8, $sf)
  $adv = $g.MeasureString($s, $f, 200, $sf).Width
  $g.Dispose()
  $gp = New-Object System.Drawing.Drawing2D.GraphicsPath   # the outline's own margins, before grid fitting
  $gp.AddString($s, $ff, [int]$st, 1000, (New-Object System.Drawing.PointF(0, 0)), $sf); $bb = $gp.GetBounds(); $gp.Dispose()
  [void]$sb.Append("g $c $adv $($bb.X * ${px} / 1000) $($bb.Right * ${px} / 1000)")
  for ($y = 0; $y -lt ${CELL}; $y++) { $r = New-Object System.Text.StringBuilder; for ($x = 0; $x -lt ${CELL}; $x++) { [void]$r.Append($bm.GetPixel($x, $y).G.ToString('x2')) }; [void]$sb.Append(" " + $r.ToString()) }
  [void]$sb.AppendLine(); $bm.Dispose()
}
[IO.File]::WriteAllText('${dump.replace(/\\/g, '/')}', $sb.ToString())
`);
  cp.execFileSync('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', ps1], { stdio: 'inherit' });
  const lines = fs.readFileSync(dump, 'utf8').trim().split(/\r?\n/);
  const asc = +lines[0].split(' ')[1], base = Math.round(8 + asc);
  const glyphs = [];
  for (const l of lines.slice(1)) {
    const p = l.split(' '), adv = Math.round(+p[2]), lsb = +p[3], rsb = +p[2] - p[4], rows = p.slice(5).map(r => { const a = []; for (let x = 0; x < CELL; x++) a.push(parseInt(r.substr(x * 2, 2), 16)); return a; });
    let x0 = CELL, x1 = -1, y0 = CELL, y1 = -1;
    rows.forEach((r, y) => r.forEach((v, x) => { if (v > 8) { x0 = Math.min(x0, x); x1 = Math.max(x1, x); y0 = Math.min(y0, y); y1 = Math.max(y1, y); } }));
    if (x1 < 0) { glyphs.push({ w: 0, h: 0, adv, xoff: 0, yoff: 0, a: [] }); continue; }
    const a = [];
    for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) a.push(rows[y][x] > 8 ? rows[y][x] : 0);
    glyphs.push({ w: x1 - x0 + 1, h: y1 - y0 + 1, adv, xoff: x0 - 8, yoff: y0 - base, a, lsb, rsb });
  }
  return { asc: Math.round(asc), glyphs, name: `${fam} ${style} ${px}px` };
}

const fonts = FONTS.map(([f, p, s]) => render(f, p, s));
let alpha = [], tabs = [];
for (const F of fonts) {
  // cap height = rows above the baseline of 'H' (the draw call puts y at the top of the caps)
  const H = F.glyphs['H'.charCodeAt(0) - 32];
  const cap = -H.yoff;
  tabs.push({ F, cap, rows: F.glyphs.map(g => { const o = alpha.length; alpha.push(...g.a); return `{${g.w},${g.h},${g.adv},${g.xoff},${g.yoff + cap},${o}}`; }) });
}
// inked = at least 96 of 255 covered: the faint anti-aliasing fringe may overlap
const kern = fonts.map(F => kernTable(F.glyphs.map(g => ({ adv: g.adv, lsb: g.lsb, rsb: g.rsb, rows: Array.from({ length: g.h }, (_, y) => {
  const cols = []; for (let x = 0; x < g.w; x++) if (g.a[y * g.w + x] >= 96) cols.push(g.xoff + x);
  return { y: g.yoff + y, l: cols[0], r: cols[cols.length - 1] };
}).filter(r => r.l !== undefined) }))));
const hdr = `// generated by tools/fontaa.js from Windows' Tahoma (GDI+ grayscale anti-aliasing) - do not edit
// ${tabs.map((t, i) => `font ${i}: ${t.F.name}, cap height ${t.cap}`).join('; ')}
// glyph: w, h, advance (px), x offset, y offset from the top of the capitals, offset into s_faa_alpha (8-bit coverage)
typedef struct { unsigned char w, h, adv; signed char xoff, y; unsigned int off; } FaaGlyph;
static const unsigned char s_faa_cap[${tabs.length}] = { ${tabs.map(t => t.cap).join(', ')} };
static const FaaGlyph s_faa_glyph[${tabs.length}][95] = {
${tabs.map(t => '  {\n' + t.rows.map(r => '    ' + r + ',').join('\n') + '\n  },').join('\n')}
};
// px added between two letters: [font][left - 32][right - 32], char - '0' (tools/kern.js)
static const char s_faa_kern[${tabs.length}][95][96] = {
${kern.map(k => '  {\n' + k.map(r => '    "' + r + '",').join('\n') + '\n  },').join('\n')}
};
static const unsigned char s_faa_alpha[${alpha.length}] = {
${alpha.reduce((a, v, i) => (i % 32 ? a[a.length - 1] += ',' + v : a.push(String(v)), a), []).map(l => '  ' + l + ',').join('\n')}
};
`;
fs.writeFileSync(OUT, hdr);
console.log(`${OUT}: ${tabs.length} fonts, ${alpha.length} bytes of coverage`);

if (PREVIEW) {
  const R = require(path.resolve(ROOT, '../../_npc_previews/tools/render.js'));
  const W = 640, H = 160, img = new Uint8Array(W * H * 4);
  for (let i = 0; i < W * H; i++) img.set([10, 20, 50, 255], i * 4);
  const lines = [[0, 'Go to Ragol  MAG  Materials  Records'], [1, 'HUnewearl HUcaseal RAcaseal FOnewearl FOnewm'], [2, 'Choose a class and descend to the Forest. 0123456789']];
  let y = 10;
  for (const [fi, s] of lines) {
    const t = tabs[fi]; let x = 8;
    for (let i = 0; i < s.length; i++) {
      const c = s.charCodeAt(i) - 32, g = t.F.glyphs[c];
      for (let yy = 0; yy < g.h; yy++) for (let xx = 0; xx < g.w; xx++) {
        const a = g.a[yy * g.w + xx] / 255, o = ((y + g.yoff + t.cap + yy) * W + Math.floor(x) + g.xoff + xx) * 4;
        for (let k = 0; k < 3; k++) img[o + k] = img[o + k] * (1 - a) + 255 * a;
      }
      x += g.adv + (i + 1 < s.length ? kern[fi][c].charCodeAt(s.charCodeAt(i + 1) - 32) - 48 : 0);
    }
    y += t.cap + 26;
  }
  fs.writeFileSync(PREVIEW, R.png(img, W, H));
}
