// The held weapons after a change of class (1.0.3): node tools/looktest.js <exe> [class ...]
// One session, two runs: the first with another class, the second with the class under test, both going through every weapon look
// and facing (RS_EQCYCLE). Now and then the same frame is drawn by the graphics card and by the CPU (RS_GPUCMP); the CPU keeps no
// sprites from earlier runs, so the character must look the same in both. A run without a run before it is the yardstick.
'use strict';
const path = require('path'), os = require('os'), fs = require('fs'), cp = require('child_process');

const root = path.join(__dirname, '..');
if (process.argv.length < 3) { console.error('usage: node tools/looktest.js <exe> [class ...]'); process.exit(2); }
const exe = path.resolve(root, process.argv[2]), only = process.argv.slice(3).map(Number);
const NAMES = ['HUmar', 'HUnewearl', 'HUcast', 'HUcaseal', 'RAmar', 'RAmarl', 'RAcast', 'RAcaseal', 'FOmar', 'FOmarl', 'FOnewm', 'FOnewearl'];
const work = fs.mkdtempSync(path.join(os.tmpdir(), 'rs_looktest_'));
const SECS = 14, W = 96, H = 110;   // a run's length; the box around the character that is compared
const NEAR = 40;                    // colour steps two pixels may differ by (the card and the CPU round light differently)
const LIMIT = 200;                  // pixels in the box that may differ more than that (RAmarl's ring, the shimmer behind an enemy: up to 165; another class's body: 400 and more)

function load(p) {
    const b = fs.readFileSync(p), off = b.readUInt32LE(10), w = b.readInt32LE(18), h = b.readInt32LE(22), bpp = b.readUInt16LE(28) / 8, stride = Math.ceil(w * bpp / 4) * 4;
    return { w, h: Math.abs(h), at: (x, y, k) => b[off + (h > 0 ? h - 1 - y : y) * stride + x * bpp + k] };
}
function differ(a, c) {
    let n = 0; const x0 = (a.w - W) >> 1, y0 = (a.h >> 1) - 85;
    for (let y = y0; y < y0 + H; y++) for (let x = x0; x < x0 + W; x++) if ([0, 1, 2].some(k => Math.abs(a.at(x, y, k) - c.at(x, y, k)) > NEAR)) n++;
    return n;
}
const run = (cls, before) => new Promise((done, failed) => {
    const dir = path.join(work, `${cls}_${before.join('_')}`); fs.mkdirSync(path.join(dir, 'shots'), { recursive: true });
    const env = { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy', RS_GPU: '1', RS_GPUCMP: '1', RS_GOD: '1', RS_STILL: '1', RS_EQCYCLE: '1', RS_FXALPHA: '0', RS_AREA: '3',
        RS_ENDAT: String(SECS), RS_CLASSES: [...before, cls].join(',') };
    const args = ['--assets', path.join(root, 'assets'), '--save', path.join(dir, 'save.dat'), '--auto', String((before.length + 1) * (SECS + 12)), '--shots', '0.35', '--fast', '--seed', '5'];
    cp.execFile(exe, args, { env, cwd: dir, timeout: 600000, maxBuffer: 1 << 26 }, (err, out) => {
        if (err) return failed(new Error(`${NAMES[cls]}: ${err.message}`));
        const shots = []; let runs = 0, over = false;   // the pictures taken during the last run
        for (const l of out.split('\n')) {
            if (l.startsWith('RUN START')) { runs++; over = false; } else if (l.startsWith('run over')) over = true;
            const m = /^shot shots\/shot_(\d+)/.exec(l); if (m && runs === before.length + 1 && !over) shots.push(m[1]);
        }
        const bad = shots.map(n => ({ n, d: differ(load(path.join(dir, `shots/shot_${n}.bmp`)), load(path.join(dir, `shots/shot_${n}_cpu.bmp`))) }));
        done({ dir, shots: bad.length, bad: bad.filter(b => b.d > LIMIT), max: Math.max(0, ...bad.map(b => b.d)) });
    });
});

(async () => {
    const list = only.length ? only : NAMES.map((_, i) => i), jobs = list.flatMap(c => [[c, []], [c, [(c + 5) % 12]]]); let fails = 0, next = 0;
    const res = new Array(jobs.length);
    await Promise.all(Array.from({ length: Math.min(8, jobs.length) }, async () => { while (next < jobs.length) { const i = next++; res[i] = await run(...jobs[i]); } }));
    jobs.forEach(([c, b], i) => {
        const r = res[i], ok = r.shots >= 25 && !r.bad.length; if (!ok) fails++;
        console.log(`${ok ? 'ok  ' : 'FAIL'} ${NAMES[c].padEnd(9)} ${(b.length ? 'after ' + NAMES[b[0]] : 'first run').padEnd(15)} ${r.shots} pictures, ${r.bad.length} wrong, at most ${r.max} pixels differ${ok ? '' : '  ' + r.dir + ' ' + r.bad.slice(0, 5).map(x => x.n).join(' ')}`);
    });
    if (!fails) fs.rmSync(work, { recursive: true, force: true });
    console.log(fails ? `${fails} of ${jobs.length} failed` : `PASS (${jobs.length} sessions)`);
    process.exit(fails ? 1 : 0);
})().catch(e => { console.error(e.message); process.exit(1); });
