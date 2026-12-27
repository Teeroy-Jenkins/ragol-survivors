// Prints tools/crowdquick.sh output per reference class; with a second file, shows new (old) and the change.
// node tools/tuneview.js new.csv [old.csv]
const fs = require('fs'), path = require('path');
const src = fs.readFileSync(path.join(__dirname, '..', 'src', 'data.c'), 'utf8');
const ia = src.indexOf('const ItemDef g_items'), ib = src.indexOf('};', ia);
const names = [...src.slice(ia, ib).matchAll(/^\s*\{ "([^"]+)",/gm)].map(m => m[1]);
const LOCK = { 0: [1, 40, 41], 4: [6, 42, 63], 8: [11, 13, 16, 17], 2: [] };
const load = f => { const m = {}; if (!f) return m; for (const l of fs.readFileSync(f, 'utf8').trim().split(/\r?\n/)) { const [c, cfg, it, ev, d] = l.split(','); m[c + '|' + cfg + '|' + it] = +d; } return m; };
const N = load(process.argv[2]), O = load(process.argv[3]);
const cell = (k) => { const n = N[k], o = O[k]; if (n === undefined) return ''.padStart(15); if (o === undefined || o === n) return String(n).padStart(15); return (n + ' (' + (n >= o ? '+' : '') + Math.round((n / o - 1) * 100) + '%)').padStart(15); };
for (const [c, cn] of [[0, 'HUmar'], [4, 'RAmar'], [8, 'FOmar'], [2, 'HUcast']]) {
    console.log(`\n== ${cn}` + ''.padEnd(13) + ['Lv1', 'Lv8', 'Evolved', 'Evo II', 'Boss evo', 'Boss evoII'].map(h => h.padStart(15)).join(''));
    const its = [...new Set(Object.keys(N).filter(k => k.startsWith(c + '|') && /\|(L1|E1)\|/.test(k)).map(k => +k.split('|')[2]))];
    its.sort((a, b) => (N[c + '|E1|' + b] || 0) - (N[c + '|E1|' + a] || 0));
    for (const it of its) console.log((LOCK[c].includes(it) ? '* ' : '  ') + names[it].padEnd(16) + ['L1', 'L8', 'E1', 'E2', 'B1', 'B2'].map(t => cell(c + '|' + t + '|' + it)).join(''));
    const cb = [...new Set(Object.keys(N).filter(k => k.startsWith(c + '|CB|')).map(k => +k.split('|')[2]))].sort((a, b) => N[c + '|CB|' + b] - N[c + '|CB|' + a]);
    for (const it of cb) console.log('  ' + ('[C] ' + names[it]).padEnd(16).slice(0, 16) + ''.padStart(30) + cell(c + '|CB|' + it) + ''.padStart(15) + cell(c + '|BC|' + it));
}
