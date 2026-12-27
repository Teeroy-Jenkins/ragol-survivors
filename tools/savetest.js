// Safe saves (0.9.8.3): node tools/savetest.js [exe]   (default rs_test0983.exe)
// Drives the RS_SAVETEST hook (src/main.c): load, print one SAVE line, then 1-5 = +1 meseta, save, quit after that
// writing step (5 = finished, 6 = halfway through writing save.dat in place); 5x3 = three saves; wipe = the game's own
// "Clear save data". Every case has its own folder under %TEMP%.
'use strict';
const fs = require('fs'), path = require('path'), os = require('os'), cp = require('child_process');

const root = path.join(__dirname, '..');
const exe = path.resolve(root, process.argv[2] || 'rs_test0983.exe');
const work = fs.mkdtempSync(path.join(os.tmpdir(), 'rs_savetest_'));
const RESTORED = 'Save damaged: backup restored', UNREADABLE = 'Save could not be read (kept as save.bad)';

// waitAt / onWait: the game stops at that point (RS_SAVEWAIT), and goes on once onWait() is done
const run = (dir, stop, waitAt, onWait) => new Promise(done => {
    const env = { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy', RS_SAVETEST: String(stop), RS_SAVEWAIT: waitAt || '' };
    let waited = false, seen = '';
    const game = cp.execFile(exe, ['--save', path.join(dir, 'save.dat')], { env, timeout: 30000 }, (err, out) => {
        const m = /^SAVE from=(\S+) meseta=(\d+) note=(.*?)\r?$/m.exec(out);
        done({ code: err ? err.code ?? String(err.signal) : 0, out, waited, from: m && m[1], meseta: m && +m[2], note: m && m[3] });
    });
    if (waitAt) game.stdout.on('data', async t => {
        seen += t;
        if (waited || !seen.includes('SAVEWAIT ' + waitAt)) return;
        waited = true;
        await onWait();
        game.stdin.write('\n');
    });
});

// another program holding a file open (virus scanner, backup tool, cloud sync); release() lets go. share = what it
// still lets others do: None, Read, or ReadWrite (read and overwrite, but not rename or delete)
const lock = (file, share = 'None') => new Promise((held, failed) => {
    const ps = cp.spawn('powershell', ['-NoProfile', '-NonInteractive', '-Command',
        "$f = [IO.File]::Open($env:RS_LOCK, 'Open', 'Read', $env:RS_SHARE); [Console]::Out.WriteLine('held'); [Console]::Out.Flush(); $null = [Console]::In.ReadLine(); $f.Close()"],
        { env: { ...process.env, RS_LOCK: file, RS_SHARE: share } });
    const gone = new Promise(r => ps.on('exit', r));
    let err = '';
    ps.stderr.on('data', t => err += t);
    gone.then(() => failed(new Error('lock failed: ' + err)));
    ps.stdout.once('data', () => held({ release: () => { if (ps.exitCode === null) ps.stdin.end('\n'); return gone; } }));
});

const file = (d, n) => path.join(d, n);
const has = (d, n) => fs.existsSync(file(d, n));
const read = (d, n) => has(d, n) ? fs.readFileSync(file(d, n)) : Buffer.alloc(0);
const mesetaOf = b => b.length >= 12 ? b.readUInt32LE(8) : -1;
const withMeseta = (b, v) => { const c = Buffer.from(b); c.writeUInt32LE(v, 8); return c; };

let base;   // a save the game wrote itself, meseta 100
const cut = () => base.subarray(0, base.length >> 1);

let caseN = 0;
function folder(files) {
    const d = path.join(work, 'c' + (++caseN));
    fs.mkdirSync(d);
    for (const [n, b] of Object.entries(files)) fs.writeFileSync(file(d, n), b);
    return d;
}

const fails = [];
function check(name, ok, got) {
    console.log((ok ? 'PASS  ' : 'FAIL  ') + name + (ok || got === undefined ? '' : '  -> ' + got));
    if (!ok) fails.push(name);
}
const is = (r, from, meseta, note = '-') => r.code === 0 && r.from === from && r.meseta === meseta && r.note === note;
const show = r => `code ${r.code} from=${r.from} meseta=${r.meseta} note=${r.note}`;
const expect = (name, r, from, meseta, note) => check(name, is(r, from, meseta, note), show(r));

// something in the way of the renames; the returned function takes it away
const held = (name, share = 'ReadWrite') => async d => (await lock(file(d, name), share)).release;
const readOnly = name => async d => { fs.chmodSync(file(d, name), 0o444); return async () => fs.chmodSync(file(d, name), 0o666); };
const failed = r => /^SAVE failed/m.test(r.out);

const cases = [
    // a rename is blocked: the save must land all the same, every time
    ...[['save.dat held', held('save.dat')], ['save.bak held', held('save.bak')], ['save.bak read-only', readOnly('save.bak')]].map(([name, block]) => async () => {
        const d = folder({ 'save.dat': base, 'save.bak': withMeseta(base, 99) });
        const free = await block(d);
        for (let i = 1; i <= 3; i++) {
            const r = await run(d, 5);
            check(`${name}, save ${i}: saved`, r.code === 0 && !failed(r), r.out.trim().split('\n').pop());
            expect(`${name}, save ${i}: next start`, await run(d, 0), 'dat', 100 + i);
        }
        const r = await run(d, '5x3');
        check(name + ', three saves in one run: saved', r.code === 0 && !failed(r));
        expect(name + ', three saves in one run: next start', await run(d, 0), 'dat', 106);
        await free();
    }),
    // power cut halfway through writing save.dat in place: save.tmp has the whole save
    ...[['save.dat held', held('save.dat')], ['save.bak read-only', readOnly('save.bak')]].map(([name, block]) => async () => {
        const d = folder({ 'save.dat': base, 'save.bak': withMeseta(base, 99) });
        const free = await block(d);
        await run(d, 6);
        await free();
        const half = withMeseta(base, 101).subarray(0, base.length >> 1);
        check(`cut in place, ${name}: save.dat is half written`, read(d, 'save.dat').equals(half), read(d, 'save.dat').length + ' bytes');
        expect(`cut in place, ${name}: next start`, await run(d, 0), 'tmp', 101, RESTORED);
        check(`cut in place, ${name}: the cut file is kept as save.bad`, read(d, 'save.bad').equals(half));
    }),
    async () => {   // nothing may write it: the save fails, save.tmp holds it, the old save.dat stays
        const d = folder({ 'save.dat': base, 'save.bak': withMeseta(base, 99) });
        const free = await held('save.dat', 'Read')(d);
        const r = await run(d, '5x3');
        await free();
        check('held against writing too: saving fails', r.code === 0 && failed(r));
        check('held against writing too: save.dat unchanged, a whole newer save in save.tmp', read(d, 'save.dat').equals(base) && mesetaOf(read(d, 'save.tmp')) === 101 && read(d, 'save.tmp').length === base.length, `tmp ${mesetaOf(read(d, 'save.tmp'))}`);
    },
    async () => {   // save.dat unreadable and it can't be set aside: never overwritten, the saves wait in save.tmp
        const d = folder({ 'save.dat': cut(), 'save.bak': withMeseta(base, 99) });
        const free = await held('save.dat')(d);
        const r = await run(d, '5x3');
        check('bad dat held: loads bak', r.from === 'bak' && r.meseta === 99 && failed(r), show(r));
        expect('bad dat held: next start loads the newest', await run(d, 0), 'tmp', 102, RESTORED);
        await run(d, 5);
        expect('bad dat held: and after another save', await run(d, 0), 'tmp', 103, RESTORED);
        check('bad dat held: the save before is the backup', mesetaOf(read(d, 'save.bak')) === 102, mesetaOf(read(d, 'save.bak')));
        check('bad dat held: save.dat never written', read(d, 'save.dat').equals(cut()) && !has(d, 'save.bad'), read(d, 'save.dat').length + ' bytes');
        await free();
    },
    async () => {   // loaded from save.tmp and that can't be renamed: save.dat is written, save.tmp left alone
        const d = folder({ 'save.tmp': base });
        const free = await held('save.tmp')(d);
        await run(d, 6);
        check('only a held save.tmp, cut in place: save.tmp stays whole', read(d, 'save.tmp').equals(base) && read(d, 'save.dat').length === base.length >> 1, `dat ${read(d, 'save.dat').length}`);
        expect('only a held save.tmp, cut in place: next start', await run(d, 0), 'tmp', 100, RESTORED);
        const r = await run(d, 5);
        check('only a held save.tmp: saved', !failed(r) && read(d, 'save.tmp').equals(base));
        expect('only a held save.tmp: next start', await run(d, 0), 'dat', 101);
        await free();
    },
    async () => {   // held for a moment: the retry gets the rename through, and the backup is made as usual
        const d = folder({ 'save.dat': base });
        const l = await lock(file(d, 'save.dat'), 'ReadWrite');
        const r = await run(d, 5, 'move', l.release);
        await l.release();
        check('rename blocked for a moment: retried', r.waited && !failed(r) && mesetaOf(read(d, 'save.dat')) === 101 && mesetaOf(read(d, 'save.bak')) === 100 && !has(d, 'save.tmp'),
            `waited ${r.waited} bak ${mesetaOf(read(d, 'save.bak'))} tmp ${has(d, 'save.tmp')}`);
    },
    async () => {
        const d = folder({ 'save.dat': base });
        expect('good dat', await run(d, 0), 'dat', 100);
    },
    // interrupted writes (an older backup is already there)
    ...[[1, 'dat', 100], [2, 'dat', 100], [3, 'tmp', 101], [4, 'dat', 101], [5, 'dat', 101]].map(([stop, from, m]) => async () => {
        const d = folder({ 'save.dat': base, 'save.bak': withMeseta(base, 99) });
        await run(d, stop);
        if (stop >= 4) check(`stop ${stop}: bak holds 100`, mesetaOf(read(d, 'save.bak')) === 100, mesetaOf(read(d, 'save.bak')));
        expect(`stop ${stop}: next load`, await run(d, 0), from, m, from === 'dat' ? '-' : RESTORED);
    }),
    async () => {   // loaded from save.tmp: the next save must not truncate the only whole copy before it is safe
        const d = folder({ 'save.tmp': base });
        await run(d, 1);
        check('only save.tmp, stop 1 of the next save: a whole save stays', mesetaOf(read(d, 'save.dat')) === 100 && read(d, 'save.dat').length === base.length, `dat ${read(d, 'save.dat').length} bytes`);
    },
    async () => {
        const d = folder({ 'save.tmp': cut(), 'save.bak': base });
        expect('half-written tmp is skipped', await run(d, 0), 'bak', 100, RESTORED);
    },
    async () => {
        const d = folder({ 'save.dat': cut(), 'save.bak': base });
        expect('cut dat + good bak', await run(d, 0), 'bak', 100, RESTORED);
        check('cut dat + good bak: save.bad is the cut file', read(d, 'save.bad').equals(cut()));
        await run(d, 5);
        expect('cut dat + good bak: the next save works', await run(d, 0), 'dat', 101);
        check('cut dat + good bak: the next save keeps bak whole', mesetaOf(read(d, 'save.bak')) === 100);
    },
    async () => {
        const d = folder({ 'save.dat': cut() });
        expect('cut dat, nothing else', await run(d, 0), 'none', 0, UNREADABLE);
        check('cut dat, nothing else: save.bad is the cut file', read(d, 'save.bad').equals(cut()));
    },
    async () => {
        const newer = Buffer.from(base); newer.writeUInt32LE(base.readUInt32LE(0) + 1, 0);
        const d = folder({ 'save.dat': newer });
        expect('newer magic', await run(d, 0), 'none', 0, UNREADABLE);
        check('newer magic: save.bad is that file', read(d, 'save.bad').equals(newer));
    },
    async () => {
        const older = Buffer.from('older bad file');
        const d = folder({ 'save.dat': cut(), 'save.bad': older });
        await run(d, 0);
        check('older save.bad unchanged, new one is save.bad2', read(d, 'save.bad').equals(older) && read(d, 'save.bad2').equals(cut()));
    },
    async () => {   // all nine taken: the last one is replaced, never the backup
        const files = { 'save.dat': cut(), 'save.bak': base };
        for (let i = 1; i <= 9; i++) files['save.bad' + (i > 1 ? i : '')] = Buffer.from('bad ' + i);
        const d = folder(files);
        await run(d, 5);
        check('nine save.bad files: 1-8 kept, 9 replaced, no save.bad10', read(d, 'save.bad8').toString() === 'bad 8' && read(d, 'save.bad9').equals(cut()) && !has(d, 'save.bad10') && mesetaOf(read(d, 'save.bak')) === 100);
    },
    async () => {   // a 0.9.8.2 save: same format, so only the meseta may differ after a save
        const old = Buffer.from(base);
        for (let i = 12, x = 12345; i < old.length; i++) { x = (x * 1103515245 + 12345) >>> 0; old[i] = x >>> 24; }
        const d = folder({ 'save.dat': old });
        const r = await run(d, 5);
        expect('0.9.8.2 save', r, 'dat', 100);
        check('0.9.8.2 save: all bytes equal after saving except meseta', read(d, 'save.dat').equals(withMeseta(old, 101)));
    },
    async () => {   // old format (RSGD = the first 24468 bytes): upgraded on load, the old file stays as the backup
        const d0 = Buffer.from(base.subarray(0, 24468));
        d0.writeUInt32LE(0x52534744, 0); d0.writeUInt32LE(24468, 4);
        const d = folder({ 'save.dat': d0 });
        expect('old format', await run(d, 0), 'dat', 100);
        check('old format: upgraded, old file kept as bak', read(d, 'save.dat').length === base.length && mesetaOf(read(d, 'save.dat')) === 100 && read(d, 'save.bak').equals(d0));
    },
    async () => {   // "can't write": Windows ignores read-only folders, so a folder sits where save.tmp goes
        const d = folder({ 'save.dat': base });
        fs.mkdirSync(file(d, 'save.tmp'));
        const r = await run(d, 5);
        check('folder read-only: save fails, exit code 0', r.code === 0 && /^SAVE failed/m.test(r.out), `code ${r.code} ${r.out.trim()}`);
        check('folder read-only: dat unchanged', read(d, 'save.dat').equals(base));
    },
    // locked at the first load only, then free: nothing is set aside, no message, and the next save keeps it
    ...[['between', 'locked at the first load only'], ['retry', 'locked for a moment']].map(([at, name]) => async () => {
        const d = folder({ 'save.dat': base });
        const l = await lock(file(d, 'save.dat'));
        const r = await run(d, 1, at, l.release);
        await l.release();
        check(name + ': the game reached the test point', r.waited);
        expect(name, r, 'dat', 100);
        check(name + ': save.dat stays, nothing set aside', read(d, 'save.dat').equals(base) && !has(d, 'save.bad'), `dat ${read(d, 'save.dat').length} bytes, bad ${has(d, 'save.bad')}`);
    }),
    // locked the whole time: the start neither loses nor replaces it
    ...[['with a backup', 'bak', 99, { 'save.bak': 99 }], ['no backup', 'none', 0, {}]].map(([name, from, m, more]) => async () => {
        const files = { 'save.dat': base };
        for (const [n, v] of Object.entries(more)) files[n] = withMeseta(base, v);
        const d = folder(files);
        const l = await lock(file(d, 'save.dat'));
        const r = await run(d, 5);
        await l.release();
        check(`locked the whole time, ${name}: loads ${from}, saving fails`, r.code === 0 && r.from === from && r.meseta === m && /^SAVE failed/m.test(r.out), show(r));
        check(`locked the whole time, ${name}: save.dat unchanged, nothing set aside`, read(d, 'save.dat').equals(base) && !has(d, 'save.bad'));
    }),
    async () => {
        const d = folder({ 'save.dat': base, 'save.bak': withMeseta(base, 99) });
        await run(d, 'wipe');
        expect('wiped save, restart', await run(d, 0), 'dat', 0);
        check('wiped save: the backup is the wiped one too', mesetaOf(read(d, 'save.bak')) === 0, mesetaOf(read(d, 'save.bak')));
    },
];

(async () => {
    const d = folder({});
    const first = await run(d, 5);
    check('no files: from=none, then a first save', is(first, 'none', 0) && has(d, 'save.dat'), show(first));
    if (has(d, 'save.dat')) {
        base = withMeseta(read(d, 'save.dat'), 100);
        await Promise.all(cases.map(c => c()));
    }
    fs.rmSync(work, { recursive: true, force: true });
    console.log(fails.length ? `savetest FAIL (${fails.length})` : 'savetest PASS');
    process.exitCode = fails.length ? 1 : 0;
})();
