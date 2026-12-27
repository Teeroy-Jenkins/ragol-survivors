// Red box runners (0.9.8.4): node tools/runnertest.js <test exe>
// You chase each of the four runners in its own stage (RS_RUNNERTEST), a new spot every 10 s, 4 game minutes x 3 seeds, all
// side by side (about 10 s). A runner may never be faster than its own speed, blink through rock or stand stuck, and all
// but the blinking Sinow Gold must stay catchable.
'use strict';
const path = require('path'), os = require('os'), fs = require('fs'), cp = require('child_process');
const root = path.join(__dirname, '..');
if (process.argv.length < 3) { console.error('usage: node tools/runnertest.js <test exe>'); process.exit(2); }
const exe = path.resolve(root, process.argv[2]), work = fs.mkdtempSync(path.join(os.tmpdir(), 'rs_runnertest_'));
const FOES = [['Al Rappy', 0, 4], ['Pouilly Slime', 1, 20], ['Sinow Gold', 2, 32], ['La Dimenian', 3, 46]];
const run = (foe, area, id, seed) => new Promise((done, failed) => cp.execFile(exe,
    ['--assets', path.join(root, 'assets'), '--save', path.join(work, `s${area}${seed}.dat`), '--auto', '240', '--fast', '--seed', String(seed), '--class', '4'],
    { cwd: root, timeout: 120000, maxBuffer: 1 << 26, env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy', RS_NODRAW: '1', RS_AREA: String(area), RS_RUNNERTEST: String(id) } },
    (err, out) => {
        const a = /^RUNNER .*?: frames (\d+) .*? faster than its speed ([\d.]+)% .*? through rock (\d+), .*? stuck ([\d.]+)%/m.exec(out), b = /^RUNCATCH .*?: chases (\d+), within 60 px (\d+)/m.exec(out);
        if (err || !a) return failed(new Error(`${foe} seed ${seed}: ${err ? err.message : 'no RUNNER line'}`));
        done({ fast: +a[2], rock: +a[3], stuck: +a[4], chases: b ? +b[1] : 0, caught: b ? +b[2] : 0 });
    }));
(async () => {
    let bad = 0;
    await Promise.all(FOES.map(async ([foe, area, id]) => {
        const r = await Promise.all([1, 3, 5].map(s => run(foe, area, id, s)));
        const fast = Math.max(...r.map(x => x.fast)), rock = r.reduce((a, x) => a + x.rock, 0), stuck = Math.max(...r.map(x => x.stuck));
        const got = 100 * r.reduce((a, x) => a + x.caught, 0) / Math.max(1, r.reduce((a, x) => a + x.chases, 0));
        const ok = fast <= 0.05 && rock === 0 && stuck <= 0.5 && (id === 32 || got >= 80);
        if (!ok) bad++;
        console.log(`${ok ? 'PASS' : 'FAIL'}  ${foe.padEnd(13)} too fast ${fast}% of the time, ${rock} blinks through rock, stuck ${stuck}%, within reach in ${got.toFixed(0)}% of chases`);
    }));
    fs.rmSync(work, { recursive: true, force: true });
    console.log(bad ? 'FAIL' : 'PASS (12 runs)'); process.exit(bad ? 1 : 0);
})().catch(e => { console.error(e.message); process.exit(1); });
