// medians of tools/bossfight.sh logs: node tools/bossmedian.js a.log [b.log ...]
const fs = require('fs'), by = {};
for (const f of process.argv.slice(2)) for (const l of fs.readFileSync(f, 'utf8').split('\n')) {
  const m = l.match(/area (\d+): ([\d.]+) s(?: \(phase 1 ([\d.]+) s, phase 2 ([\d.]+) s\))?/); if (!m) continue;
  (by[m[1]] = by[m[1]] || { t: [], p1: [], p2: [] }).t.push(+m[2]); if (m[3]) { by[m[1]].p1.push(+m[3]); by[m[1]].p2.push(+m[4]); } }
const med = a => { if (!a.length) return NaN; const s = [...a].sort((x, y) => x - y), h = s.length >> 1; return s.length & 1 ? s[h] : (s[h - 1] + s[h]) / 2; };
for (const [a, v] of Object.entries(by)) console.log(`area ${a}: ${v.t.length} fights, median ${med(v.t).toFixed(1)} s` + (v.p1.length ? ` (phase 1 ${med(v.p1).toFixed(1)}, phase 2 ${med(v.p2).toFixed(1)})` : '') + `, range ${Math.min(...v.t).toFixed(0)}-${Math.max(...v.t).toFixed(0)}`);
