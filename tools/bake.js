// Parallel, incremental sprite bake: runs tools/sprites.js as one process per JOB (a class, an enemy, the MAGs, ...)
// on all CPU cores and keeps every job's result in a cache, so a change to one thing only re-renders that thing.
// The merged sprites.dat has the same sprites as a single `node tools/sprites.js` run, except that the barrier overlays
// (br_) come after the classes instead of inside each one (the game finds sprites by name).
//
//   node tools/bake.js                     render jobs that have no cache yet, merge -> assets/
//   node tools/bake.js pl_A en_booma       re-render these jobs (prefixes work: pl_ = every class, en_ = enemies)
//   node tools/bake.js --all               re-render everything (core + equip packs)
//   node tools/bake.js pl_A --out <dir>    STAGE: render into <dir>/.jobs, merge into <dir> (cache + assets untouched)
//   node tools/bake.js --install <dir>     the staged jobs become the cache, merged into assets/
//   options: -j N (parallel jobs, default cores - 2, max 20), --preview (sprites_preview.png/.txt), --list
// Jobs: mag ws_ pl_A..pl_L br_ (barrier overlays, all classes) box fbox prop warp secid en_<name>... (sprites.dat) and eq_A..eq_L (equip packs, eq_<L>.dat).
// Every env var is passed to the jobs (NO_BARRIERS, MAG_PSO, ...). Side files under src/ (mag_place.h, props.h,
// equip_looks.h) are written by their jobs as before, staged or not.
// Compare two atlases / make before-after sheets: tools/atlasdiff.js.
'use strict';
const fs = require('fs'), path = require('path'), os = require('os'), { spawn, execFileSync } = require('child_process');
const A = require('./atlaslib.js');
const HERE = __dirname, HOME = path.join(HERE, '..'), CACHE = path.join(HOME, 'bake_cache'), ASSETS = path.join(HOME, 'assets');
const SPRITES = path.join(HERE, 'sprites.js');
const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); if (i < 0) return d; const v = args[i + 1]; args.splice(i, 2); return v; };
const flag = k => { const i = args.indexOf(k); if (i < 0) return false; args.splice(i, 1); return true; };
const OUT = opt('--out', null), INSTALL = opt('--install', null), J = +opt('-j', Math.min(20, Math.max(1, os.cpus().length - 2)));
const ALL = flag('--all'), PREVIEW = flag('--preview'), LIST = flag('--list');
const R = require(path.join(HOME, '..', '..', '_npc_previews', 'tools', 'render.js'));

const CORE = JSON.parse(execFileSync(process.execPath, [SPRITES, '--only', '-', '--list-jobs'], { encoding: 'utf8' }).match(/^JOBS (.*)$/m)[1]);
const PACKS = 'ABCDEFGHIJKL'.split('').map(l => 'eq_' + l);
const JOBS = [...CORE, ...PACKS];
if (LIST) { console.log(JOBS.join(' ')); process.exit(0); }

const jobDir = (root, j) => path.join(root, j);
const jobFile = j => j.startsWith('eq_') ? j + '.dat' : 'sprites.dat';
const cached = (root, j) => fs.existsSync(path.join(jobDir(root, j), jobFile(j)));
// rough cost for scheduling (biggest first); replaced by the measured time of the last run when known
const TIMES = path.join(CACHE, 'times.json'), times = fs.existsSync(TIMES) ? JSON.parse(fs.readFileSync(TIMES, 'utf8')) : {};
const guess = j => times[j] ?? (j.startsWith('eq_') ? 300 : j.startsWith('pl_') ? 25 : j === 'en_dragon' ? 20 : j === 'mag' ? 60 : 5);

// A finished job gets its real name: written to the drive first (a power cut must not leave an empty file behind a finished name),
// and tried again for a minute, because a virus scanner can have a new file open.
async function finish(tmp, dir) {
  for (let i = 0; ; i++) {
    try {
      for (const n of fs.readdirSync(tmp)) { const h = fs.openSync(path.join(tmp, n), 'r+'); try { fs.fsyncSync(h); } finally { fs.closeSync(h); } }
      fs.rmSync(dir, { recursive: true, force: true }); fs.renameSync(tmp, dir); return;
    } catch (e) { if (i >= 120 || !['EPERM', 'EBUSY', 'EACCES', 'ENOTEMPTY'].includes(e.code)) throw e; await new Promise(r => setTimeout(r, 500)); }
  }
}

function runJob(j, root) {
  const dir = jobDir(root, j), tmp = dir + '.tmp';
  fs.rmSync(tmp, { recursive: true, force: true }); fs.mkdirSync(tmp, { recursive: true });
  const env = { ...process.env };
  const a = [SPRITES, '--out', tmp];
  if (j.startsWith('eq_')) { a.push('--only', j, '--packs'); env.PACKS_ONLY = '1'; if (j !== 'eq_A') env.NO_EQUIP_HEADER = '1'; }
  else { a.push('--only', j); if (j.startsWith('pl_')) env.NO_CLASS_BARRIERS = '1'; }
  const t0 = Date.now(), log = fs.openSync(path.join(tmp, 'log.txt'), 'w');
  return new Promise((res, rej) => {
    const p = spawn(process.execPath, ['--max-old-space-size=8192', ...a], { env, stdio: ['ignore', log, log] });
    p.on('exit', code => {
      fs.closeSync(log);
      const secs = (Date.now() - t0) / 1000;
      if (code !== 0 || !fs.existsSync(path.join(tmp, jobFile(j)))) return rej(new Error(`job ${j} failed (exit ${code}), log: ${path.join(tmp, 'log.txt')}`));
      finish(tmp, dir).then(() => { times[j] = Math.round(secs); res(secs); }, rej);
    });
  });
}

async function runAll(list, root) {
  const queue = [...list].sort((a, b) => guess(b) - guess(a)); let done = 0;
  const t0 = Date.now(); console.log(`rendering ${list.length} job(s), ${Math.min(J, list.length)} at a time`);
  const worker = async () => { while (queue.length) { const j = queue.shift(); const s = await runJob(j, root);
    console.log(`  ${String(++done).padStart(2)}/${list.length} ${j.padEnd(14)} ${s.toFixed(0).padStart(4)} s   (${((Date.now() - t0) / 1000).toFixed(0)} s)`); } };
  await Promise.all(Array.from({ length: Math.min(J, list.length) }, worker));
  fs.mkdirSync(CACHE, { recursive: true }); fs.writeFileSync(TIMES, JSON.stringify(times, null, 1));
}

// merged atlases from the job results: staged ones (stage) first, then the cache
function writeMerged(outDir, stage, onlyChangedPacks) {
  const from = j => stage && cached(stage, j) ? stage : CACHE;
  const missing = JOBS.filter(j => !cached(from(j), j));
  if (missing.length) throw new Error('no result for job(s) ' + missing.join(' ') + ': run node tools/bake.js ' + missing.join(' '));
  fs.mkdirSync(outDir, { recursive: true });
  const dat = A.merge(CORE.map(j => fs.readFileSync(path.join(from(j), j, 'sprites.dat'))));
  fs.writeFileSync(path.join(outDir, 'sprites.dat'), dat);
  const atlas = A.read(dat);
  console.log(`sprites.dat: ${atlas.sprites.length} sprites, ${atlas.groups.length} palettes, ${(dat.length / 1048576).toFixed(2)} MB -> ${outDir}`);
  for (const j of PACKS) { if (onlyChangedPacks && from(j) !== stage) continue; fs.copyFileSync(path.join(from(j), j, j + '.dat'), path.join(outDir, j + '.dat')); }
  if (PREVIEW) { const p = A.preview(atlas); fs.writeFileSync(path.join(outDir, 'sprites_preview.png'), R.png(p.rgba, p.w, p.h)); fs.writeFileSync(path.join(outDir, 'sprites_preview.txt'), p.txt); console.log('preview written'); }
}

(async () => {
  if (INSTALL) {   // staged jobs -> cache -> assets
    const st = path.join(INSTALL, '.jobs'); if (!fs.existsSync(st)) throw new Error('nothing staged in ' + INSTALL);
    for (const j of fs.readdirSync(st).filter(j => JOBS.includes(j) && cached(st, j))) { fs.rmSync(jobDir(CACHE, j), { recursive: true, force: true }); fs.mkdirSync(CACHE, { recursive: true }); fs.renameSync(path.join(st, j), jobDir(CACHE, j)); console.log('installed', j); }
    writeMerged(ASSETS, null, false);
    return;
  }
  const pick = args.length ? JOBS.filter(j => args.some(a => j.startsWith(a))) : [];
  const bad = args.filter(a => !JOBS.some(j => j.startsWith(a))); if (bad.length) throw new Error('unknown job(s): ' + bad.join(' ') + ' (see --list)');
  const stage = OUT && path.resolve(OUT) !== path.resolve(ASSETS) ? path.join(OUT, '.jobs') : null;
  const todo = ALL ? JOBS : [...new Set([...pick, ...JOBS.filter(j => !cached(CACHE, j) && !(stage && cached(stage, j)))])];
  if (todo.length) await runAll(todo, stage || CACHE);
  if (stage) {   // staged: the jobs rendered now (plus anything missing from the cache) go to the stage
    writeMerged(OUT, stage, true);
    console.log(`staged; compare: node tools/atlasdiff.js assets/sprites.dat ${path.join(OUT, 'sprites.dat')} --sheet <png>; install: node tools/bake.js --install ${OUT}`);
  } else writeMerged(ASSETS, null, false);
})().catch(e => { console.error(String(e.message || e)); process.exit(1); });
