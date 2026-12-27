#!/usr/bin/env node
// Bot runs over stages x classes with build-aware picks (0.9.8.2; needs build_crowd.sh). Compare builds, not absolute times: the bot is weak.
// Usage: node tools/sweep.js <spec,...> [runs per class 3] [jobs 18] [exe rs_crowd.exe]     spec = area:difficulty:materials:MAG
//   stages:       node tools/sweep.js 0:0:5:50,1:0:5:50,2:0:5:50,3:0:5:50
//   difficulties: node tools/sweep.js 0:0:10:100,0:1:10:100,0:2:10:100,0:3:10:200
const { execFile } = require('child_process'), path = require('path'), fs = require('fs'), os = require('os');
const root = path.join(__dirname, '..'), [specs, N = 3, J = 18, exe = 'rs_crowd.exe'] = process.argv.slice(2);
if (!specs) { console.log('see the header for usage'); process.exit(1); }
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'rssweep-'));   // a scratch save: the user's own is never read
const jobs = [];
for (const s of specs.split(',')) for (let c = 0; c < 12; c++) for (let k = 0; k < +N; k++) jobs.push({ s, c, seed: 101 + 2 * k });
const one = j => new Promise(res => {
  const [area, diff, m, mag] = j.s.split(':');
  execFile(path.resolve(root, exe), ['--auto', '2400', '--fast', '--seed', '' + j.seed, '--class', '' + j.c, '--save', path.join(tmp, 'save.dat')], { cwd: root, maxBuffer: 1 << 24, timeout: 120000,
    env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy', RS_BAL: '1', RS_NODRAW: '1', RS_BOTPICK: '1', RS_AREA: area, RS_DIFF: diff, RS_MATS: Array(7).fill(m).join(','), RS_MAG: '0:' + mag } }, (e, o) => {
    const r = (o || '').match(/run over: (\S+), (CLEARED|died) at (\d+):(\d+).*?(?:killed by (.*))?$/m), b = (o || '').match(/BAL evo (\d+) combo (\d+).*boss_reached (\d)/);
    if (r) Object.assign(j, { ok: r[2] === 'CLEARED', t: +r[3] * 60 + +r[4], by: r[5], fused: b ? +b[2] : 0, boss: b ? +b[3] : 0 }); res();
  });
});
let i = 0; const mmss = t => Math.floor(t / 60) + ':' + String(t % 60).padStart(2, '0'), med = a => a.sort((x, y) => x - y)[a.length >> 1];
Promise.all(Array.from({ length: +J }, async () => { while (i < jobs.length) await one(jobs[i++]); })).then(() => {
  fs.rmSync(tmp, { recursive: true, force: true });
  for (const s of specs.split(',')) {
    const r = jobs.filter(j => j.s === s && j.t != null), d = r.filter(x => !x.ok), by = {}; d.forEach(x => by[x.by] = (by[x.by] || 0) + 1);
    console.log(s.padEnd(12), `runs ${r.length}/${12 * N} clears ${r.length - d.length} boss ${r.filter(x => x.boss).length} fused ${r.filter(x => x.fused).length} median death ${d.length ? mmss(med(d.map(x => x.t))) : '-'} |`,
      Object.entries(by).sort((a, b) => b[1] - a[1]).slice(0, 4).map(x => x.join(' ')).join(', '));
  }
});
