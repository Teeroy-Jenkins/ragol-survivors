// Controller unplugged: a run pauses, a level-up and the demo drop it. node tools/padtest.js [exe]  (default rs_test0983.exe)
const { execFile } = require('child_process');
const fs = require('fs'), path = require('path'), os = require('os');
const root = path.join(__dirname, '..'), exe = path.resolve(root, process.argv[2] || 'rs_test0983.exe');
const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'padtest-'));
const [ST_RUN, ST_LEVELUP, ST_PAUSE] = [0, 1, 3];

function run(name, env, args, secs) {   // -> the hook's lines: [{ state, after, t }]
    return new Promise((done) => {
        const e = { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy', RS_GPU: '0', RS_NODRAW: '1', RS_GOD: '1', ...env };
        execFile(exe, ['--save', path.join(dir, name + '.dat'), '--fast', '--seed', '7', '--class', '0', ...args], { env: e, cwd: dir, timeout: secs * 1000, maxBuffer: 1 << 26 },
            (err, out) => done([...out.matchAll(/PADLOST state=(\d+) after=(\d+) t=([\d.]+)/g)].map((m) => ({ state: +m[1], after: +m[2], t: +m[3] }))));
    });
}

let fails = 0;
function check(name, ok, got) { if (!ok) fails++; console.log((ok ? 'PASS  ' : 'FAIL  ') + name + (ok ? '' : '  -> ' + JSON.stringify(got))); }

(async () => {
    const [inRun, lvup, paused, demo] = await Promise.all([
        run('run', { RS_PADLOST: '5' }, ['--auto', '12'], 50),
        run('levelup', { RS_PADLOST: '0,' + ST_LEVELUP }, ['--class', '9', '--auto', '60'], 50),   // (class 9: first level-up at 49 s)
        run('paused', { RS_PAUSE: '3', RS_PADLOST: '0,' + ST_PAUSE }, ['--auto', '12'], 50),
        // no --auto (that is not the demo): the title starts it at once; the game never quits by itself, so it is stopped
        run('demo', { RS_DEMO: '1', RS_PADLOST: '5' }, [], 20),
    ]);
    const two = (r) => r.length === 2;
    check('in a run: paused, and still paused 1 s later', two(inRun) && inRun.every((l) => l.state === ST_PAUSE), inRun);
    check('during a level-up: the window stays, no pause after the choice', two(lvup) && lvup[0].state === ST_LEVELUP && lvup[1].state === ST_RUN, lvup);
    check('pause already open: stays open', two(paused) && paused.every((l) => l.state === ST_PAUSE), paused);
    check('in the demo: keeps running', two(demo) && demo.every((l) => l.state !== ST_PAUSE) && demo[1].t > demo[0].t, demo);
    fs.rmSync(dir, { recursive: true, force: true });
    console.log(fails ? `padtest FAIL (${fails})` : 'padtest PASS');
    process.exit(fails ? 1 : 0);
})();
