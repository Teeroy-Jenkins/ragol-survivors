// Leaps in a crowd (0.9.8.3): node tools/leaptest.js <test exe>
// Hildebear and Delsaber mark where they come down and must slam there. Eight crowded bot runs side by side (Ruins from
// 4:00, Forest from 8:00, four classes, the bot can't die, nothing drawn, about a minute): of each foe's leaps that ended,
// no more than 2% (Delsaber: 4%, see LIMIT) may end without a slam unless rock or knockback stopped it, and a mark must be gone before a leap ends
// without a slam (RS_LEAPSTAT).
'use strict';
const path = require('path'), os = require('os'), fs = require('fs'), cp = require('child_process');

const root = path.join(__dirname, '..');
if (process.argv.length < 3) { console.error('usage: node tools/leaptest.js <test exe>'); process.exit(2); }
const exe = path.resolve(root, process.argv[2]);
const work = fs.mkdtempSync(path.join(os.tmpdir(), 'rs_leaptest_'));
const AREAS = [['Ruins', 3, 240], ['Forest', 0, 480]], CLASSES = [0, 3, 6, 9], FOES = ['Hildebear', 'Delsaber'];
const KEYS = ['leaps', 'slams', 'rock', 'push', 'other', 'stay', 'far'], MIN_LEAPS = 100;
// % of leaps. Delsaber: 2.4 - 2.8% measured since the stronger knockback of 0.9.9.1 (CFG_KNOCK_NUDGE 45 / CFG_KNOCK_HEAVY 220),
// under 2% with the old 35 / 140; the user kept the knockback (2026-12-24)
const LIMIT = { Hildebear: 2, Delsaber: 4 };

const run = job => new Promise((done, failed) => {
    const env = { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy', RS_NODRAW: '1', RS_GOD: '1', RS_LEAPSTAT: '1',
        RS_AREA: String(job.area), RS_T0: String(job.t0) };
    const args = ['--assets', path.join(root, 'assets'), '--save', path.join(work, `save_${job.area}_${job.cls}.dat`), '--auto', '420', '--fast', '--seed', '11', '--class', String(job.cls)];
    cp.execFile(exe, args, { env, cwd: root, timeout: 180000, maxBuffer: 1 << 26 }, (err, out) => {
        for (const foe of FOES) {
            const m = new RegExp(`^LEAP ${foe} ` + KEYS.map(k => k + ' ([\\d.]+)').join(' '), 'm').exec(out);
            if (err || !m) return failed(new Error(`area ${job.area} class ${job.cls}: ${err ? err.message : 'no LEAP line for ' + foe}`));
            job[foe] = Object.fromEntries(KEYS.map((k, n) => [k, +m[n + 1]]));
        }
        done();
    });
});

(async () => {
    const jobs = AREAS.flatMap(([, area, t0]) => CLASSES.map(cls => ({ area, t0, cls })));
    await Promise.all(jobs.map(run));
    let fails = 0;
    const check = (ok, what) => { if (!ok) { fails++; console.log('FAIL ' + what); } };
    for (const foe of FOES) {
        const l = jobs.map(j => j[foe]), sum = k => l.reduce((a, s) => a + s[k], 0), n = sum('leaps'), of = k => `${sum(k)} (${(100 * sum(k) / n).toFixed(1)}%)`;
        console.log(`${foe.padEnd(9)} ${n} leaps: ${of('slams')} slam, stopped by rock ${of('rock')}, knockback ${of('push')}, other foes or anything else ${of('other')}; slams at most ${Math.max(...l.map(s => s.far)).toFixed(1)} px off the mark`);
        check(n >= MIN_LEAPS, `${foe}: too few leaps to judge (${n}, need ${MIN_LEAPS})`);
        check(sum('other') <= n * LIMIT[foe] / 100, `${foe}: ${(100 * sum('other') / n).toFixed(1)}% of the leaps end without a slam and neither rock nor knockback stopped them (limit ${LIMIT[foe]}%)`);
        check(sum('stay') === 0, `${foe}: ${sum('stay')} leaps end without a slam with the mark still up`);
    }
    fs.rmSync(work, { recursive: true, force: true });
    console.log(fails ? `${fails} checks failed` : `PASS (${jobs.length} runs)`);
    process.exit(fails ? 1 : 0);
})().catch(e => { console.error(e.message); process.exit(1); });
