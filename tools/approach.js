#!/usr/bin/env node
// Approach / single-target / crowd benchmark (2026-12-12 hard pass). Every item alone, in RS_NEUTRAL mode (no class, ID or
// role multiplier), at the tiers of tools/crowddps.sh:
//   SP    stopping power: foes (Gobooma) walk in from just off-screen at the tier's spawn rate; binary search for the foe HP
//         at which only half of them die (leaks and survivors count as misses); SP = that HP x rate (HP per second the item stops before it touches you).
//         Instant hits, range and AOE all show up here, which is what keeps you alive.
//   ST    single-target DPS: one Gobooma with 10M HP that walks up to you.
//   CR    dense-crowd DPS (RS_CROWD 80 foes in a 40-280 px ring, tier HP).
//   tpc   hits per cast (AOE size), dist = mean kill distance in px at the SP foe HP.
// Usage: node tools/approach.js [exe] [out.csv] [jobs] [filter: comma list of tier:item, e.g. E1:34,L8:5]
const { execFile } = require('child_process');
const fs = require('fs'), path = require('path');
const root = path.join(__dirname, '..');
const exe = path.resolve(root, process.argv[2] || 'rs_crowd.exe');
const outf = path.resolve(root, process.argv[3] || 'approach.csv');
const jobs = +(process.argv[4] || require('os').cpus().length);
const filter = process.argv[5] ? new Set(process.argv[5].split(',')) : null;

// item names from data.c (g_items order)
const data = fs.readFileSync(path.join(root, 'src/data.c'), 'utf8');
const block = data.slice(data.indexOf('const ItemDef g_items'), data.indexOf('const ComboDef g_combos'));
const names = [...block.matchAll(/^\s*\{ "([^"]+)",/gm)].map(m => m[1]);

const base = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 19, 20, 21, 40, 41, 42, 43, 63];
const evo2 = [0, 10, 16, 40, 42, 63];
const combos = [30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 50, 51, 52, 53, 54];
// tier: spawn rate (Forest Normal wave rate at that time), stage foe HP (as crowddps.sh), item spec
const tiers = {
  L1: { rate: 1.5, hp: 45, spec: i => `${i}:0:1` },
  L8: { rate: 4.5, hp: 280, spec: i => `${i}:0` },
  E1: { rate: 6.5, hp: 750, spec: i => `${i}:1` },
  E2: { rate: 6.5, hp: 750, spec: i => `${i}:2` },
  CB: { rate: 6.5, hp: 750, spec: i => `${i}:0` },
};
const tasks = [];
for (const i of base) for (const t of ['L1', 'L8', 'E1']) tasks.push([t, i]);
for (const i of evo2) tasks.push(['E2', i]);
for (const i of combos) tasks.push(['CB', i]);
const todo = filter ? tasks.filter(([t, i]) => filter.has(`${t}:${i}`)) : tasks;

function run(env, secs) {
  return new Promise(res => {
    execFile(exe, ['--save', path.join(require('os').tmpdir(), 'rs_no_save.dat'), '--auto', String(secs), '--fast', '--seed', '11', '--class', '0'],
      { env: { ...process.env, SDL_VIDEODRIVER: 'dummy', RS_NODRAW: '1', RS_NEUTRAL: '1', RS_STILL: '1', ...env }, maxBuffer: 1 << 24 },
      (err, out) => res(out || ''));
  });
}
const stat = out => { const m = out.match(/STAT slot 0 \d+ \d+ dmg (\d+) hits (\d+) casts (\d+) over (\d+)/); return m ? { dmg: +m[1], hits: +m[2], casts: +m[3], over: +m[4] } : { dmg: 0, hits: 0, casts: 0, over: 0 }; };
const appr = out => { const m = out.match(/APPROACH kills (\d+) leaks (\d+) spawned (\d+) meandist ([\d.]+)/); return m ? { kills: +m[1], leaks: +m[2], spawned: +m[3], dist: +m[4] } : { kills: 0, leaks: 1, spawned: 1, dist: 0 }; };

async function measure([tier, item]) {
  const T = tiers[tier], spec = T.spec(item);
  const kf = async hp => { const o = await run({ RS_SOLO: spec, RS_APPROACH: String(T.rate), RS_CROWD_HP: String(hp) }, 45); const a = appr(o); return { f: a.kills / Math.max(1, a.spawned), a, s: stat(o) }; };
  // geometric bisection on foe HP for kill fraction 0.5
  let lo = T.hp / 64, hi = T.hp * 64, last = null;
  for (let k = 0; k < 9; k++) { const mid = Math.sqrt(lo * hi); const r = await kf(mid); last = { hp: mid, ...r }; if (r.f >= 0.5) lo = mid; else hi = mid; }
  const hp50 = Math.sqrt(lo * hi);
  const st = stat(await run({ RS_SOLO: spec, RS_CROWD: '1', RS_DUMMY: '1', RS_CROWD_HP: '10000000' }, 20));
  const cr = stat(await run({ RS_SOLO: spec, RS_CROWD: '80', RS_CROWD_R0: '40', RS_CROWD_R1: '280', RS_CROWD_HP: String(T.hp) }, 30));
  return { tier, item, name: names[item], sp: hp50 * T.rate, hp50, st: st.dmg / 20, cr: cr.dmg / 30,
           tpc: cr.casts ? cr.hits / cr.casts : 0, dist: last.a.dist };
}

(async () => {
  const rows = []; let next = 0;
  const worker = async () => { while (next < todo.length) { const t = todo[next++]; const r = await measure(t); rows.push(r); process.stderr.write(`${rows.length}/${todo.length} ${r.tier} ${r.name} SP ${r.sp.toFixed(0)} ST ${r.st.toFixed(0)}\n`); } };
  await Promise.all(Array.from({ length: Math.min(jobs, todo.length) }, worker));
  const order = Object.keys(tiers);
  rows.sort((a, b) => order.indexOf(a.tier) - order.indexOf(b.tier) || b.sp - a.sp);
  const csv = ['tier,item,name,sp,hp50,st_dps,crowd_dps,hits_per_cast,kill_dist']
    .concat(rows.map(r => [r.tier, r.item, `"${r.name}"`, r.sp.toFixed(0), r.hp50.toFixed(0), r.st.toFixed(0), r.cr.toFixed(0), r.tpc.toFixed(2), r.dist.toFixed(0)].join(',')));
  fs.writeFileSync(outf, csv.join('\n') + '\n');
  console.log(`wrote ${outf} (${rows.length} rows)`);
})();
