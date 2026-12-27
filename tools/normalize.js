#!/usr/bin/env node
// Per-item damage fit from tools/approach.js results (2026-12-12 hard pass).
// score per tier = (SP / tier median)^0.4 x (crowd DPS / tier median)^0.4 x (ST / tier median)^0.2 (0.9.8.2: crowd DPS counts;
// it used to be measured but ignored). Fusions against their own ingredients: tools/itemscore.js.
// An item's score = weighted geomean of its tiers (L1 x0.5, L8 x1, E1 x1.5); combos are measured against the evolved
// median x COMBO_T (a combo frees a slot and costs two evolved items). Target 1, role uniques UNIQUE_T.
// New dmg = old x clamp((target / score)^(1/EXP), LO, HI). Prints the plan; --apply writes src/data.c through settune.js.
// Usage: node tools/normalize.js approach.csv [--apply] [--relative] [--damp 0.6] [--lo 0.5] [--hi 1.5]
const fs = require('fs'), path = require('path'), { execFileSync } = require('child_process');
const root = path.join(__dirname, '..');
const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? +args[i + 1] : d; };
const csv = path.resolve(root, args[0] || 'approach.csv'), apply = args.includes('--apply');
const DAMP = opt('--damp', 1), LO = opt('--lo', 0.5), HI = opt('--hi', 1.5), EXP = 0.9, UNIQUE_T = 1.15, COMBO_T = 1.25;
const uniques = new Set(['Sword', 'Katana', 'Twin Swords', 'Rifle', 'Bazooka', 'Launcher', 'Rafoie', 'Rabarta', 'Grants', 'Megid']);
const rows = fs.readFileSync(csv, 'utf8').trim().split('\n').slice(1).map(l => {
  const m = l.match(/^(\w+),(\d+),"([^"]*)",([\d.]+),([\d.]+),([\d.]+),([\d.]+),([\d.]+),([\d.]+)/);
  return { tier: m[1], item: +m[2], name: m[3], sp: Math.max(1, +m[4]), st: Math.max(1, +m[6]), cr: +m[7] };
});
const med = a => { const s = [...a].sort((x, y) => x - y); return s[s.length >> 1]; };
const M = {};
for (const t of ['L1', 'L8', 'E1', 'E2']) { const r = rows.filter(x => x.tier === t); if (r.length) M[t] = { sp: med(r.map(x => x.sp)), st: med(r.map(x => x.st)), cr: med(r.map(x => x.cr)) }; }
M.CB = { sp: M.E1.sp * COMBO_T, st: M.E1.st * COMBO_T, cr: M.E1.cr * COMBO_T };
const sc = r => Math.pow(r.sp / M[r.tier].sp, 0.4) * Math.pow(r.cr / M[r.tier].cr, 0.4) * Math.pow(r.st / M[r.tier].st, 0.2);
const W = { L1: 0.5, L8: 1, E1: 1.5, CB: 1 };
// current dmg values from data.c
const data = fs.readFileSync(path.join(root, 'src/data.c'), 'utf8');
const dmgOf = name => { const m = data.match(new RegExp('\\{ "' + name.replace(/[.*+?^${}()|[\]\\&]/g, '\\$&') + '",\\s*"[^"]*",\\s*"[^"]*",\\s*K_\\w+,\\s*([\\d.]+)')); return m ? +m[1] : null; };
const items = [...new Set(rows.map(r => r.name))];
const plan = [];
for (const name of items) {
  const rs = rows.filter(r => r.name === name && W[r.tier]);
  if (!rs.length) continue;
  let lw = 0, ws = 0; for (const r of rs) { lw += W[r.tier] * Math.log(sc(r)); ws += W[r.tier]; }
  const score = Math.exp(lw / ws), target = uniques.has(name) ? UNIQUE_T : 1;
  const raw = Math.pow(target / score, 1 / EXP), mult = Math.min(HI, Math.max(LO, Math.pow(raw, DAMP)));
  const old = dmgOf(name);
  plan.push({ name, tier: rs.map(r => r.tier).join('/'), score, target, mult, old, nw: old == null ? null : +(old * mult).toPrecision(3) });
}
if (args.includes('--relative')) {   // keep the overall level: divide by the median multiplier
  const mm = med(plan.map(p => p.mult));
  for (const p of plan) { p.mult = Math.min(HI, Math.max(LO, p.mult / mm)); p.nw = p.old == null ? null : +(p.old * p.mult).toPrecision(3); }
}
plan.sort((a, b) => a.mult - b.mult);
for (const p of plan) console.log(`${p.name.padEnd(20)} ${p.tier.padEnd(9)} score ${p.score.toFixed(2).padStart(5)} target ${p.target.toFixed(2)}  x${p.mult.toFixed(2)}  dmg ${p.old} -> ${p.nw}`);
if (apply) {
  const a = plan.filter(p => p.nw != null && Math.abs(p.mult - 1) > 0.02).map(p => `${p.name}:dmg=${p.nw}`);
  if (a.length) execFileSync('node', [path.join(__dirname, 'settune.js'), ...a], { stdio: 'inherit' });
}
