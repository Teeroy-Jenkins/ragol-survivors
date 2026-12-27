// Before/after summary of a crowd sweep (crowd retune 2026-12-12): top-3 / average per stage, spread + best 6 per class, evolved ranking.
// node tools/trimcheck.js   (after node tools/crowdreport.js crowddps.csv shots/crowd_dps 45 crowddps_base.csv)
const R = require('../shots/crowd_dps/items.json').rows.filter(r => r.secid === 'Yellowboze' && !/^needs/.test(r.lock) && r.before != null);
const m = a => a.reduce((x, y) => x + y, 0) / a.length;
for (const t of ['Lv1', 'Lv8', 'Evolved', 'Evolution II', 'Combo']) {
    const by = {}; for (const r of R.filter(r => r.tier === t)) (by[r.cls] = by[r.cls] || []).push(r);
    const top = (a, k) => m(a.map(r => r[k]).sort((x, y) => y - x).slice(0, 3));
    const rb = m(Object.values(by).map(a => top(a, 'before'))), rn = m(Object.values(by).map(a => top(a, 'dps')));
    const ab = m(Object.values(by).map(a => m(a.map(r => r.before)))), an = m(Object.values(by).map(a => m(a.map(r => r.dps))));
    console.log(t.padEnd(13), 'top3', Math.round(rb), '->', Math.round(rn), (rn / rb).toFixed(2), ' avg', Math.round(ab), '->', Math.round(an), (an / ab).toFixed(2));
}
for (const r of require('../shots/crowd_dps/classes.json').rows) console.log(r.cls.padEnd(10), 'spread', r['Evolved spread % before'], '->', r['Evolved spread %'], ' best6', r['best 6 avg before'], '->', r['best 6 avg'], (r['best 6 avg'] / r['best 6 avg before']).toFixed(2));
for (const cl of [...new Set(R.map(r => r.cls))]) { const l = R.filter(r => r.tier === 'Evolved' && r.cls === cl).sort((a, b) => b.dps - a.dps); console.log(cl, l.slice(0, 6).map(r => r.base + (r.lock ? '*' : '') + ' ' + r.dps).join(', ')); }
