// Burst guns (0.9.8.3): node tools/bursttest.js <ref exe> <test exe> [ref exe with RS_CDK]
// Mechgun, its evolution and H&S25 Justice (Lv8) on a crowd nothing dies in: every round a cast promises must be fired
// (RS_BURSTSTAT), the gun alone is not weaker than the reference, and 30 fps plays like 60. RS_CDK = cooldown factor.
// A Hunter loses no rounds in the reference, so his damage must stay within 4% of it; the Rangers lost some (they shoot
// faster), so they may gain (printed) but not fall more than 4% below.
// The reference has no RS_CDK: give a third exe (0.9.8.2 plus only that hook) to see its damage with shorter cooldowns.
'use strict';
const path = require('path'), os = require('os'), fs = require('fs'), cp = require('child_process');

const root = path.join(__dirname, '..');
if (process.argv.length < 4) { console.error('usage: node tools/bursttest.js <ref exe> <test exe> [ref exe with RS_CDK]'); process.exit(2); }
const [ref, test, refCdk] = process.argv.slice(2).map(p => path.resolve(root, p));
const work = fs.mkdtempSync(path.join(os.tmpdir(), 'rs_bursttest_'));
// [class number, name, full = also 30 fps, shorter cooldowns and the rounds checks]
const CLASSES = [[0, 'HUmar', true], [4, 'RAmar', true], [5, 'RAmarl', false]];
const SEEDS = [11, 23, 37], GUNS = [['Mechgun', '7:0:8'], ['Mechgun evolved', '7:1:8'], ['H&S25 Justice', '33:0:8']];

let runs = 0;
const run = job => new Promise((done, failed) => {
    const env = { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy', RS_NODRAW: '1', RS_STILL: '1',
        RS_CROWD: '80', RS_CROWD_HP: '5000000', RS_CROWD_R0: '40', RS_CROWD_R1: '280', RS_SOLO: job.item,
        RS_CDK: String(job.cdk), RS_FPS: String(job.fps), RS_BURSTSTAT: '1' };
    const args = ['--save', path.join(work, `save${runs++}.dat`), '--auto', '60', '--fast', '--seed', String(job.seed), '--class', String(job.cls)];
    cp.execFile(job.exe, args, { env, timeout: 120000 }, (err, out) => {
        const d = /^CROWD slot 0 \d+ \d+ (\d+)/m.exec(out), b = /^BURST promised (\d+) fired (\d+) running (\d+)/m.exec(out);
        if (err || !d) return failed(new Error(`${job.exe} class ${job.cls} ${job.item} seed ${job.seed}: ${err ? err.message : 'no damage line'}`));
        job.dmg = +d[1];
        if (b) { [job.promised, job.fired, job.running] = b.slice(1).map(Number); job.lost = job.promised - job.fired - job.running; }
        done();
    });
});

(async () => {
    const jobs = [];
    const add = (who, exe, cls, item, cdk, fps) => SEEDS.forEach(seed => jobs.push({ who, exe, cls, item, cdk, fps, seed }));
    for (const [cls, , full] of CLASSES) for (const [, item] of GUNS) {
        add('test', test, cls, item, 1, 60);
        add('ref', ref, cls, item, 1, 60);
        if (!full) continue;
        add('test', test, cls, item, 1, 30);
        for (const fps of [60, 30]) add('test', test, cls, item, 0.6, fps);
        add('test', test, cls, item, 0.4, 20);   // rounds only: a slow frame and a very short cooldown, a burst barely fits
        if (refCdk) add('ref', refCdk, cls, item, 0.6, 60);
    }
    let next = 0;
    await Promise.all(Array.from({ length: Math.min(14, os.cpus().length) }, async () => { while (next < jobs.length) await run(jobs[next++]); }));

    const of = (who, cls, item, cdk, fps) => jobs.filter(j => j.who === who && j.cls === cls && j.item === item && j.cdk === cdk && j.fps === fps);
    const sum = (l, k) => l.reduce((a, j) => a + j[k], 0);
    const pct = (a, b) => (a / b - 1) * 100, fmt = v => (v >= 0 ? '+' : '') + v.toFixed(1) + '%';
    let fails = 0;
    const check = (ok, what) => { if (!ok) { fails++; console.log('FAIL ' + what); } };
    // every round a cast promised is fired, or still waiting when the run ends (never more than two bursts)
    const rounds = (l, at) => {
        check(l.every(j => j.lost === 0), `${at}: ${(100 * sum(l, 'lost') / sum(l, 'promised')).toFixed(1)}% of the rounds lost`);
        check(l.every(j => j.running <= 24), at + ': rounds pile up');
    };
    for (const [cls, who, full] of CLASSES) for (const [gun, item] of GUNS) for (const cdk of full ? [1, 0.6, 0.4] : [1]) {
        const name = `${who} ${gun}`, before = of('ref', cls, item, cdk, 60), dmg = {};
        for (const fps of cdk === 0.4 ? [20] : full ? [60, 30] : [60]) {
            const l = of('test', cls, item, cdk, fps), at = `${name}, cooldown x${cdk}, ${fps} fps`;
            dmg[fps] = sum(l, 'dmg') / l.length;
            if (l.some(j => j.promised === undefined)) { check(false, at + ': no BURST line'); continue; }
            check(sum(l, 'fired') > 0, at + ': no rounds fired');
            if (full) rounds(l, at);
        }
        if (cdk === 0.4) continue;
        const was = before.length ? sum(before, 'dmg') / before.length : 0;
        console.log(`${name.padEnd(23)} cooldown x${String(cdk).padEnd(3)}  damage 60 fps ${dmg[60].toFixed(0)}` +
            (full ? `, 30 fps ${dmg[30].toFixed(0)} (${fmt(pct(dmg[30], dmg[60]))})` : '') +
            (was ? `, before ${was.toFixed(0)} (${fmt(pct(dmg[60], was))})` : ''));
        if (cdk === 1) {
            const diff = pct(dmg[60], was), hunter = cls === 0;
            check(diff >= -4 && (!hunter || diff <= 4), `${name}: ${fmt(diff)} against the reference (limit ${hunter ? '4%' : '-4%'})`);
        }
        if (full) check(Math.abs(pct(dmg[30], dmg[60])) <= 6, `${name}, cooldown x${cdk}: 30 fps ${fmt(pct(dmg[30], dmg[60]))} against 60 fps (limit 6%)`);
    }
    fs.rmSync(work, { recursive: true, force: true });
    console.log(fails ? `${fails} checks failed` : `PASS (${jobs.length} runs)`);
    process.exit(fails ? 1 : 0);
})().catch(e => { console.error(e.message); process.exit(1); });
