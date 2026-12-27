// Turns crowddps.csv (tools/crowddps.sh) into summary JSON files for the comparison page + a text summary.
// node tools/crowdreport.js [csv] [outdir] [secs] [base csv]   (base csv = the same sweep on an older build -> 'before' columns)
const fs = require('fs'), path = require('path');
const csv = process.argv[2] || 'crowddps.csv', out = process.argv[3] || 'shots/crowd_dps', secs = +(process.argv[4] || 45), baseCsv = process.argv[5];
const T = secs - 1.5;   // the clock starts ~1.5 s into an --auto run (measured: 60 s run -> t 58.5)
const src = fs.readFileSync(path.join(__dirname, '..', 'src', 'data.c'), 'utf8');
const ia = src.indexOf('const ItemDef g_items'), ib = src.indexOf('};', ia);
const items = [...src.slice(ia, ib).matchAll(/^\s*\{ "([^"]+)",\s*"[^"]*",\s*"([^"]*)",\s*(K_\w+)/gm)].map(m => ({ name: m[1], evo: m[2], kind: m[3] }));
const evo2 = {}; for (const m of src.slice(src.indexOf('const Evo2Def'), src.indexOf('const char *item_slot_name')).matchAll(/\{ (I_\w+),\s*U_\w+,\s*"([^"]+)"/g)) evo2[m[1]] = m[2];
const IENUM = ['I_SABER','I_SWORD','I_DAGGER','I_PARTISAN','I_SLICER','I_HANDGUN','I_RIFLE','I_MECHGUN','I_SHOT','I_FOIE','I_GIFOIE','I_RAFOIE','I_BARTA','I_RABARTA','I_ZONDE','I_GIZONDE','I_GRANTS','I_MEGID','I_RESTA','I_DTRAP','I_FTRAP','I_CTRAP'];
const E2IDX = { 0: 'I_SABER', 10: 'I_GIFOIE', 16: 'I_GRANTS', 40: 'I_KATANA', 42: 'I_BAZOOKA', 63: 'I_LAUNCHER' };
const CLS = ['HUmar','HUnewearl','HUcast','HUcaseal','RAmar','RAmarl','RAcast','RAcaseal','FOmar','FOmarl','FOnewm','FOnewearl'];
const ROLE = c => c < 4 ? 'Hunter' : c < 8 ? 'Ranger' : 'Force';
const ANDROID = c => [2, 3, 6, 7].includes(c);
const SID = ['Viridia','Greenill','Skyly','Bluefull','Purplenum','Pinkal','Redria','Oran','Yellowboze','Whitill'];
const KIND = { K_WEAPON: 'Melee', K_GUN: 'Gun', K_TECH: 'Technique', K_TRAP: 'Trap' };
const LOCK = { 1: 'Hunter', 40: 'Hunter', 41: 'Hunter', 6: 'Ranger', 42: 'Ranger', 63: 'Ranger', 11: 'Force', 13: 'Force', 16: 'Force', 17: 'Force' };
const TIER = { L1: 'Lv1', L8: 'Lv8', E1: 'Evolved', E2: 'Evolution II', CB: 'Combo' };
const PB = ['Farlla', 'Estlla', 'Golla', 'Pilla'], PBCH = [1.2, 1.2, 0.6, 0.6];
const melee = [0,1,2,3,4,30,31,32,40,41,50], guns = [5,6,7,8,33,34,42,51,63], traps = [19,20,21,39,54];
const idsFor = it => melee.includes(it) ? [1,0,2,7,8,3] : guns.includes(it) ? [0,1,4,6,8,3] : traps.includes(it) ? [0,8] : [0,3,5,9,8];
const readCsv = f => fs.readFileSync(f, 'utf8').trim().split(/\r?\n/).slice(1).map(l => l.split(','));
const toRaw = ls => { const o = {}; for (const [c, s, cfg, it, ev, lv, dmg, kills, casts] of ls) o[[c, s, cfg, it].join('|')] = { dmg: +dmg, kills: +kills, casts: +casts }; return o; };
const lines = readCsv(csv);
let raw = toRaw(lines);   // key cls|sid|cfg|item -> {dmg, kills, casts}
const rawBase = baseCsv ? toRaw(readCsv(baseCsv)) : null;
function getBase(c, s, cfg, it) { const keep = raw; raw = rawBase; const r = get(c, s, cfg, it); raw = keep; return r; }
function get(c, s, cfg, it) {   // fill the IDs that were not run: android Force ID -> Yellowboze, untouched kind -> the neutral run
    let e = s; if (ANDROID(c) && [3, 5, 9].includes(e)) e = 8;
    let r = raw[[c, e, cfg, it].join('|')];
    if (!r) { const n = it < 0 ? 0 : idsFor(it)[0]; r = raw[[c, (it < 0 && e !== 3) || it >= 0 ? n : e, cfg, it].join('|')]; }
    return r;
}
const label = (it, cfg) => cfg === 'E1' ? items[it].evo : cfg === 'E2' ? evo2[E2IDX[it]] : items[it].name;
const cfgs = new Set(lines.filter(l => l[2][0] !== 'P').map(l => l[2] + '|' + l[3]));
const rows = [], pbRows = [];
for (let c = 0; c < 12; c++) for (let s = 0; s < 10; s++) {
    for (const k of cfgs) {
        const [cfg, its] = k.split('|'), it = +its;
        const r = get(c, s, cfg, it); if (!r) continue;
        const row = { cls: CLS[c], role: ROLE(c), secid: SID[s], tier: TIER[cfg], item: label(it, cfg), base: items[it].name, kind: KIND[items[it].kind],
            lock: LOCK[it] && LOCK[it] !== ROLE(c) ? `needs ${LOCK[it]} unlock` : (LOCK[it] ? 'class unique' : ''), dps: Math.round(r.dmg / T), kpm: Math.round(r.kills / T * 60) };
        if (rawBase) { const b = getBase(c, s, cfg, it); if (b) { row.before = Math.round(b.dmg / T); row.change_pct = row.before ? Math.round((row.dps / row.before - 1) * 100) : null; } }
        rows.push(row);
    }
    for (let p = 0; p < 4; p++) {
        const r = get(c, s, 'PB' + p, -1); if (!r) continue;
        const per = r.dmg / Math.max(1, r.casts), fill30 = 30 / (PBCH[p] * (1 + 0.02 * 29));
        pbRows.push({ cls: CLS[c], secid: SID[s], pb: PB[p], per_cast: Math.round(per), per_min_lv30: Math.round(per * 60 / fill30), charge_s_lv30: +fill30.toFixed(1) });
    }
}
const mean = a => a.length ? a.reduce((x, y) => x + y, 0) / a.length : 0;
const tiers = ['Lv1', 'Lv8', 'Evolved', 'Evolution II', 'Combo'];
const sameItem = new Map();
for (const r of rows) { const k = r.tier + '|' + r.item; if (!sameItem.has(k)) sameItem.set(k, { kind: r.kind }); const o = sameItem.get(k); (o[r.cls] = o[r.cls] || []).push(r.dps); }
const classRows = CLS.map((cn, c) => {
    const o = { cls: cn, role: ROLE(c) };
    for (const t of tiers) { const rs = rows.filter(r => r.cls === cn && r.tier === t); o[t] = Math.round(mean(rs.map(r => r.dps))); o[t + ' (own role)'] = Math.round(mean(rs.filter(r => !/^needs/.test(r.lock)).map(r => r.dps))); }
    const pbs = pbRows.filter(r => r.cls === cn); o['PB per cast'] = Math.round(mean(pbs.map(r => r.per_cast))); o['PB per min'] = Math.round(mean(pbs.map(r => r.per_min_lv30)));
    // same-item factor: this class's damage on each item (Lv8 and up) / the average of every class that can use it
    for (const kind of ['Melee', 'Gun', 'Technique', 'Trap', 'All']) {
        const rat = [];
        for (const [k, byc] of sameItem) { if (k.startsWith('Lv1|') || (kind !== 'All' && byc.kind !== kind) || !byc[cn]) continue;
            rat.push(mean(byc[cn]) / mean(CLS.filter(x => byc[x]).map(x => mean(byc[x])))); }
        o['same items ' + kind] = rat.length ? Math.round(mean(rat) * 100) : null;
    }
    {   const it = {}; for (const r of rows.filter(r => r.cls === cn && !/^needs/.test(r.lock) && ['Evolved', 'Evolution II', 'Combo'].includes(r.tier))) (it[r.item] = it[r.item] || []).push(r.dps);
        const top = Object.entries(it).map(([i, a]) => [i, mean(a)]).sort((a, b) => b[1] - a[1]).slice(0, 6);
        o['best 6 avg'] = Math.round(mean(top.map(t => t[1]))); o['best 6'] = top.map(t => t[0]).join(', ');
        if (rawBase) { const ib = {}; for (const r of rows.filter(r => r.cls === cn && !/^needs/.test(r.lock) && ['Evolved', 'Evolution II', 'Combo'].includes(r.tier) && r.before != null)) (ib[r.item] = ib[r.item] || []).push(r.before);
            const tb = Object.entries(ib).map(([i, a]) => [i, mean(a)]).sort((a, b) => b[1] - a[1]).slice(0, 6);
            o['best 6 avg before'] = Math.round(mean(tb.map(t => t[1]))); o['best 6 before'] = tb.map(t => t[0]).join(', ');
            const ev = rows.filter(r => r.cls === cn && r.tier === 'Evolved' && !/^needs/.test(r.lock) && r.before != null);
            o['Evolved (own role) before'] = Math.round(mean(ev.map(r => r.before)));
            const sp = a => { const v = a.map(r => r.dps), m = mean(v); return m ? +(Math.sqrt(mean(v.map(x => (x - m) ** 2))) / m * 100).toFixed(0) : null; };
            const spB = a => { const v = a.map(r => r.before), m = mean(v); return m ? +(Math.sqrt(mean(v.map(x => (x - m) ** 2))) / m * 100).toFixed(0) : null; };
            const ev8 = ev.filter(r => r.secid === 'Yellowboze');   // +3% to everything, so the spread is not skewed by an ID
            o['Evolved spread %'] = sp(ev8); o['Evolved spread % before'] = spB(ev8); } }
    o.items = new Set(rows.filter(r => r.cls === cn && r.tier === 'Lv8').map(r => r.base)).size;
    return o;
});
// Section ID effect vs a neutral ID (one that touches nothing the item does), per item, then averaged:
// on every item the class can use, and on the items of the kind the ID buffs (Pinkal: Grants line only)
// Mylla & Youlla deals no damage itself: x2.5 for 4 s = 6 s of extra damage from your whole build, estimated with the
// best-6 build above (charge 0.6, Lv30 like the other blasts)
for (const o of classRows) { const fill = 30 / (0.6 * 1.58), per = 1.5 * 4 * o['best 6 avg'] * 6;
    for (const sn of SID) pbRows.push({ cls: o.cls, secid: sn, pb: 'Mylla & Youlla (est.)', per_cast: Math.round(per), per_min_lv30: Math.round(per * 60 / fill), charge_s_lv30: +fill.toFixed(1) }); }
const BUFF = { Viridia: ['Melee'], Greenill: ['Gun'], Skyly: ['Melee'], Bluefull: ['Technique'], Purplenum: ['Gun'], Pinkal: ['Grants'],
    Redria: ['Gun'], Oran: ['Melee'], Yellowboze: ['Melee', 'Gun', 'Technique', 'Trap'], Whitill: ['Technique'] };
const NEUTRAL = { Melee: 'Greenill', Gun: 'Viridia', Technique: 'Viridia', Trap: 'Viridia' };
const secRows = [];
for (const cn of CLS) for (const sn of SID) for (const t of ['Lv8', 'Evolved', 'Combo']) {
    const mine = rows.filter(r => r.cls === cn && r.tier === t && r.secid === sn);
    const rel = mine.map(r => { const n = rows.find(q => q.cls === cn && q.tier === t && q.item === r.item && q.secid === NEUTRAL[r.kind]); return { r, x: n && n.dps ? r.dps / n.dps - 1 : 0 }; });
    const hit = rel.filter(o => BUFF[sn].includes(o.r.kind) || (sn === 'Pinkal' && /Grants|Mercurius|Soul Banish/.test(o.r.item)));
    secRows.push({ cls: cn, secid: sn, tier: t, avg_dps: Math.round(mean(mine.map(r => r.dps))), all_items_pct: +(mean(rel.map(o => o.x)) * 100).toFixed(1),
        buffed_items_pct: hit.length ? +(mean(hit.map(o => o.x)) * 100).toFixed(1) : null, buffed_items: hit.length });
}
const meta = [
    { label: 'Test', value: `tools/crowddps.sh: the player stands still while 80 Goboomas whose HP matches when you would have that build (Forest Normal, +-40%: Lv1 45 = ~1:00, Lv8 280 = ~6:00, evolved / Evolution II / combos / blasts 750 = ~11:00) are kept in a 40-280 px ring; killed foes respawn at once. ${secs} s per run (${T} s counted), seed 11, Normal, no units / MAG / materials; Lv1, Lv8, evolved = Lv8 + evolution. Only the tested item's damage counts (overkill is not). RAmarl / FOmarl also hold Resta Lv8 so their signature runs.` },
    ...(baseCsv ? [{ label: 'Before', value: 'before / change_pct = the same sweep on the build before the 2026-12-12 crowd retune (' + baseCsv + ')' }] : []),
    { label: 'Script', value: fs.readFileSync(__filename, 'utf8'), type: 'code', lang: 'javascript' },
];
fs.mkdirSync(out, { recursive: true });
const w = (f, r) => fs.writeFileSync(path.join(out, f), JSON.stringify({ rows: r, meta }));
w('items.json', rows); w('classes.json', classRows); w('secids.json', secRows); w('pbs.json', pbRows);
console.log(rows.length, 'item rows', pbRows.length, 'pb rows');
console.table(classRows);
