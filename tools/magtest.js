// MAG run options and records (0.9.8.4): node tools/magtest.js <test exe>   (about 5 s)
// 1. the unlock table at every level against the approved design (typed in here on purpose, not read from config.h)
// 2. what a run really starts with; RAcaseal's +1 / +1 on top
// 3. made-up saves of older versions upgrade: nothing old changes, the MAG records start from the run history
'use strict';
const path = require('path'), os = require('os'), fs = require('fs'), cp = require('child_process');
const root = path.join(__dirname, '..');
if (process.argv.length < 3) { console.error('usage: node tools/magtest.js <test exe>'); process.exit(2); }
const exe = path.resolve(root, process.argv[2]), work = fs.mkdtempSync(path.join(os.tmpdir(), 'rs_magtest_'));
let bad = 0;
const check = (name, ok, got) => { console.log((ok ? 'PASS  ' : 'FAIL  ') + name + (ok || got === undefined ? '' : '  -> ' + got)); if (!ok) bad++; };
// every start gets its own scratch save: without --save the game opens (and upgrades) the player's real one
const run = (args, env) => new Promise((done, failed) => args.includes("--save") ? cp.execFile(exe, ['--assets', path.join(root, 'assets'), ...args],
    { cwd: root, timeout: 60000, maxBuffer: 1 << 26, env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy', ...env } }, (err, out) => err ? failed(new Error(args.join(' ') + ': ' + err.message)) : done(out)) : failed(new Error('a start without --save')));

const NAMES = ['Farlla', 'Estlla', 'Golla', 'Pilla', 'Leilla', 'Mylla & Youlla'];
const TABLE = [   // reroll, rare reroll, banish
    [[20, 50, 95, 155], [65, 110, 140, 170], [35, 80, 125, 180]], [[20, 35, 80, 125], [65, 110, 140, 170], [50, 95, 155, 180]],
    [[20, 35, 80, 125], [50, 95, 140, 170], [65, 110, 155, 180]], [[20, 65, 95, 125], [50, 110, 140, 170], [35, 80, 155, 180]],
    [[20, 50, 95, 140], [35, 80, 125, 170], [65, 110, 155, 180]], [[20, 65, 95, 155], [35, 80, 125, 170], [50, 110, 140, 180]]];
const at = (m, lv) => [...TABLE[m].map(l => l.filter(x => lv >= x).length), lv >= 10 ? 1 : 0];

async function table() {
    const got = NAMES.map(() => []);
    for (const l of (await run(['--save', path.join(work, 'table.dat')], { RS_MAGTABLE: '1' })).split('\n')) { const v = /^UNL (.*?)\r?$/.exec(l); if (v) { const n = v[1].split(' ').map(Number); got[n[0]][n[1]] = n.slice(2); } }
    NAMES.forEach((name, m) => {
        const wrong = []; for (let lv = 1; lv <= 200; lv++) if (String(got[m][lv]) !== String(at(m, lv))) wrong.push(lv);
        const first = u => got[m].findIndex(x => x && x[u]);
        check(`${name}: 200 levels as designed`, !wrong.length, 'Lv ' + wrong.slice(0, 5));
        check(`${name}: Skip Lv10, 1st reroll Lv20, 3 rerolls by Lv100, all 4 / 4 / 4, 4th banish last at Lv180`, first(3) === 10 && first(0) === 20 && got[m][100][0] >= 3
            && String(got[m][200]) === '4,4,4,1' && String(got[m][179]) === '4,4,3,1' && String(got[m][180]) === '4,4,4,1' && String(got[m][9]) === '0,0,0,0');
    });
}
async function starts() {
    const cases = [[0, 9, 0], [0, 10, 0], [0, 20, 0], [0, 97, 0], [0, 200, 0], [3, 97, 4], [5, 1, 6], [5, 1, 7], [2, 200, 7]];
    await Promise.all(cases.map(async ([m, lv, cls]) => {
        const out = await run(['--auto', '5', '--fast', '--seed', '1', '--class', String(cls), '--save', path.join(work, `r${m}_${lv}_${cls}.dat`)], { RS_MAG: `${m}:${lv}`, RS_RUNOPT: '1', RS_NODRAW: '1' });
        const r = /^RUNOPT (\S+) mag \d+ Lv\d+: reroll (\d) rare (\d) banish (\d) skip (\d)/m.exec(out), w = at(m, lv);
        if (r && r[1] === 'RAcaseal') { w[0]++; w[2]++; }
        check(`run start, ${NAMES[m]} Lv${lv}, ${r && r[1]}: ${w.join(' / ')}`, r && r.slice(2).map(Number).join() === w.join(), r && r[0]);
    }));
}

// ---- saves (layout: src/common.h)
const VE = 57920, VD = 24468, VC = 23700, VB = 23316, VA = 3968, MAGIC = { [VE]: 0x52534745, [VD]: 0x52534744, [VC]: 0x52534743, [VB]: 0x52534742 };
const REC = 256, NOW = VE + 6 * REC, HIST = VA + 12 * 932, RUN = 204;
function old(size, runs, count = runs.length) {   // every byte filled, so a field that moves or gets lost shows
    const b = Buffer.alloc(size); for (let i = 0; i < size; i++) b[i] = (i * 7 + (i >> 8)) & 0x3F;
    b.writeUInt32LE(MAGIC[size], 0); b.writeUInt32LE(size, 4); b.writeUInt32LE(4321, 8);
    b.fill(0, HIST, HIST + 40 * RUN);
    runs.forEach((r, i) => { const o = HIST + i * RUN; b[o] = r.cls; b[o + 1] = r.area || 0; b[o + 3] = r.clear ? 1 : 0; b[o + 5] = r.mag; b.writeUInt16LE(r.time, o + 12); b.writeUInt32LE(r.kills, o + 20); b.writeUInt16LE(r.pbs, o + PBO); });
    b.writeUInt32LE(count, HIST + 40 * RUN);
    return b;
}
const PBO = 12 + 4 + 8 * 4 + 24 + 16 + 64 + 4 + 2;   // RunSummary.pb_casts
const rec = (b, m) => { const o = VE + m * REC, u = i => b.readUInt32LE(o + 4 * i); return { runs: u(0), clears: u(1), kills: u(2), pbs: u(3), cls: [...Array(12)].map((_, i) => u(4 + i)), looks: [...Array(48)].reduce((a, _, i) => a + u(16 + i), 0) }; };
async function upgrade(name, size, runs, count) {
    const f = path.join(work, name.replace(/\W/g, '') + '.dat'), b = old(size, runs, count); fs.writeFileSync(f, b);
    const out = await run(['--save', f], { RS_SAVETEST: '0' }), a = fs.readFileSync(f);
    check(`${name}: loads and is saved as the new version`, /^SAVE from=dat meseta=4321 note=-/m.test(out) && a.length === NOW && a.readUInt32LE(0) === 0x52534746 && a.readUInt32LE(4) === NOW, out.trim());
    // (RSGB: the longest runs were already filled in from the history by older versions)
    const from = 8, to = size; let diff = -1; for (let i = from; i < to && diff < 0; i++) if (a[i] !== b[i]) diff = i;
    if (a.length !== NOW) return;
    check(`${name}: every old byte kept`, diff < 0, 'byte ' + diff);
    const valid = runs.slice(0, 40), wrong = [];
    for (let m = 0; m < 6; m++) {
        const g = rec(a, m), mine = valid.filter(r => r.mag === m), sum = k => mine.reduce((s, r) => s + r[k], 0);
        const w = { runs: mine.length, clears: mine.filter(r => r.clear).length, kills: sum('kills'), pbs: sum('pbs'), cls: [...Array(12)].map((_, c) => mine.filter(r => r.cls === c).reduce((s, r) => s + r.time, 0)), looks: 0 };
        if (JSON.stringify(g) !== JSON.stringify(w)) wrong.push(`${NAMES[m]} ${JSON.stringify(g)} want ${JSON.stringify(w)}`);
    }
    check(`${name}: MAG records match the history`, !wrong.length, wrong[0]);
    const again = await run(['--save', f], { RS_SAVETEST: '0' });
    check(`${name}: the upgraded save loads as current, unchanged`, /^SAVE from=dat meseta=4321/m.test(again) && fs.readFileSync(f).equals(a));
}
async function saves() {
    const r = (mag, cls, time, kills, pbs, clear) => ({ mag, cls, time, kills, pbs, clear });
    const some = [r(0, 4, 900, 5000, 12, 1), r(0, 4, 300, 800, 3, 0), r(3, 8, 1200, 9001, 40, 1), r(0, 0, 100, 50, 0, 0), r(5, 11, 65535, 70000, 65535, 0)];
    const full = [...Array(40)].map((_, i) => r(i % 9, i % 14, 60 * i, 100 * i, i, i % 3 === 0));   // MAG 6-8 and characters 12-13 don't exist
    await Promise.all([
        upgrade('RSGE with 5 runs', VE, some), upgrade('RSGE without runs', VE, []), upgrade('RSGE, full history with bad numbers', VE, full), upgrade('RSGE, impossible run count', VE, full, 4000000000),
        upgrade('RSGD with 5 runs', VD, some), upgrade('RSGC with 5 runs', VC, some), upgrade('RSGB with 5 runs', VB, some)]);
}
(async () => {
    await Promise.all([table(), starts(), saves()]);
    fs.rmSync(work, { recursive: true, force: true });
    console.log(bad ? `FAIL (${bad})` : 'PASS'); process.exit(bad ? 1 : 0);
})().catch(e => { console.error(e.message); process.exit(1); });
