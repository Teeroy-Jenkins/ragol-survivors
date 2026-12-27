// Red boxes per run: node tools/redboxtest.js <exe built with -DRS_BENCH, or it draws every frame: 10x slower> [seeds = 2] [KEY=VALUE env ...]
// Two bots that can't be hurt play each stage to 15:00 with three characters (48 runs = about 45 s): a cautious one that goes
// after runners when the way is clear (RS_HUNT=1) and one that runs straight at every runner in view (RS_HUNT=2, it catches
// most). Checked against src/config.h:
//   plan    boxes dropped + runners that got away for good = CFG_REDBOX_EARLY / _LATE (before 8:00 within 20%, then within 1.3)
//   replaced  the share of runners that got away and are replaced = CFG_REDBOX_AGAIN (chased) / _AGAIN_IDLE (not), 3 sigma
// "dropped" is for information (cautious / direct bot): how many boxes a run gives is up to the player. AREA=0-3: one stage only.
'use strict';
const path = require('path'), os = require('os'), fs = require('fs'), cp = require('child_process');
const root = path.join(__dirname, '..');
if (process.argv.length < 3) { console.error('usage: node tools/redboxtest.js <exe built with -DRS_BENCH> [seeds]'); process.exit(2); }
const exe = path.resolve(process.argv[2]), extra = process.argv.slice(3), seeds = +(extra.find(a => /^\d+$/.test(a)) || 2);
const env = Object.fromEntries(extra.filter(a => a.includes('=')).map(a => a.split(/=(.*)/s).slice(0, 2)));
const cfg = fs.readFileSync(path.join(root, 'src/config.h'), 'utf8');
const list = n => { const m = new RegExp('#define ' + n + '\\s*\\{([^}]*)\\}').exec(cfg); return m ? m[1].split(',').map(parseFloat) : null; };
const EARLY = list('CFG_REDBOX_EARLY'), LATE = list('CFG_REDBOX_LATE');
const num = n => parseFloat(new RegExp('#define ' + n + '\\s+([\\d.]+)').exec(cfg)[1]);
const AREAS = ['Forest', 'Cave', 'Mine', 'Ruins'], CLASSES = [0, 4, 8];   // HUmar, RAmar, FOmar
const work = fs.mkdtempSync(path.join(os.tmpdir(), 'rs_redboxtest_'));
const run = (area, cls, seed, hunt) => new Promise((done, failed) => cp.execFile(exe,
    ['--assets', path.join(root, 'assets'), '--save', path.join(work, `s${area}_${cls}_${seed}_${hunt}.dat`), '--auto', '898', '--fast', '--seed', String(seed), '--class', String(cls)],
    { cwd: work, timeout: 170000, maxBuffer: 1 << 26, env: { ...process.env, PATH: root + path.delimiter + 'C:/msys64/mingw64/bin' + path.delimiter + process.env.PATH, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy', RS_NODRAW: '1', RS_GOD: '1', RS_HUNT: String(hunt), RS_AREA: String(area), ...env } },
    (err, out) => {
        if (err) return failed(new Error(`${AREAS[area]} class ${cls} seed ${seed}: ${err.message.slice(0, 200)}`));
        const ev = [...out.matchAll(/^RBOX (\w+) (\d+) (\d+)/gm)].map(m => [m[1], +m[2], +m[3]]);
        const at = (w, a, b) => ev.filter(e => e[0] === w && e[2] >= a && e[2] < b).length;
        const op = ev.filter(e => e[0] === 'open').map(e => e[2]); let gap = 0, last = 60;
        for (const t of [...op, 898]) { gap = Math.max(gap, t - last); last = Math.max(last, t); }
        done({ hunt, r0: at('runner', 0, 480), r1: at('runner', 480, 900), o0: at('open', 0, 480), o1: at('open', 480, 900), d0: at('drop', 0, 480), d1: at('drop', 480, 900),
            l0: at('lost', 0, 480) + at('lost_idle', 0, 480), l1: at('lost', 480, 900) + at('lost_idle', 480, 900),
            lost: at('lost', 0, 900), again: at('again', 0, 900), lost_idle: at('lost_idle', 0, 900), again_idle: at('again_idle', 0, 900), gap });
    }));
(async () => {
    const jobs = [], res = AREAS.map(() => []);
    for (let a = 0; a < 4; a++) if (!process.env.AREA || +process.env.AREA === a) for (const c of CLASSES) for (let s = 1; s <= seeds; s++) for (const h of [2, 1]) jobs.push([a, c, s, h]);
    const pool = Math.max(2, +process.env.POOL || Math.floor(os.cpus().length * 0.6));
    await Promise.all(Array.from({ length: pool }, async () => { for (let j; (j = jobs.shift());) res[j[0]].push(await run(...j)); }));
    const avg = (r, f) => r.reduce((s, x) => s + f(x), 0) / r.length;
    let bad = 0;
    res.forEach((r, a) => {
        if (!r.length) return;
        const part = (p, want, tol) => {
            const plan = avg(r, x => x['d' + p] + x['l' + p]), both = f => [1, 2].map(h => avg(r.filter(x => x.hunt === h), f).toFixed(1)).join(' / ');
            const ok = Math.abs(plan - want) <= tol;
            if (!ok) bad++;
            return `${ok ? 'PASS' : 'FAIL'} plan ${plan.toFixed(1)} of ${want} (dropped ${both(x => x['d' + p])}, lost ${both(x => x['l' + p])}, ${avg(r, x => x['r' + p]).toFixed(1)} runners)`;
        };
        console.log(`${AREAS[a].padEnd(6)} before 8:00: ${part(0, EARLY[a], EARLY[a] * 0.2)} | 8:00-15:00: ${part(1, LATE[a], 1.3)} | longest wait ${avg(r, x => x.gap).toFixed(0)} s`);
    });
    for (const [name, k, want] of [['chased', '', num('CFG_REDBOX_AGAIN')], ['not chased', '_idle', num('CFG_REDBOX_AGAIN_IDLE')]]) {
        const sum = f => res.flat().reduce((s, x) => s + x[f + k], 0), again = sum('again'), n = again + sum('lost');
        const ok = Math.abs(again - want * n) <= 3 * Math.sqrt(n * want * (1 - want)) + 1;
        if (!ok) bad++;
        console.log(`${ok ? 'PASS' : 'FAIL'} runners that got away, ${name}: ${n}, replaced ${again} (${n ? (100 * again / n).toFixed(0) : 0}%, config ${(100 * want).toFixed(0)}%)`);
    }
    fs.rmSync(work, { recursive: true, force: true });
    console.log(bad ? 'FAIL' : `done (${res.flat().length} runs)`); process.exit(bad ? 1 : 0);
})().catch(e => { console.error(e.message); process.exit(1); });
