// Ultimate backgrounds (ULTIMATE_PLAN.md Task 5): run a stage bake script with PSO's Ultimate map textures in place of
// the normal ones. PSO's Ultimate texture banks (scene/map_a<stage>NN.xvm) keep the normal banks' layout (same index =
// same surface, recoloured), so the user-approved layouts bake unchanged: only the read of scene/map_<x> is redirected
// to scene/map_a<x> when that file exists.   node tools/ultbg.js <script.js> [its args]   (env ULT_KEEP=boss01,... keeps those banks normal)
const fs = require('fs'), path = require('path');
const keep = (process.env.ULT_KEEP || '').split(',').filter(Boolean);
const redirect = p => { if (typeof p !== 'string') return p; const m = p.replace(/\\/g, '/').match(/^(.*\/scene\/)map_(forest|cave|machine|ancient|boss|darkfalz)([^/]*)$/);
  if (!m || keep.some(k => (m[2] + m[3]).startsWith(k))) return p; const q = m[1] + 'map_a' + m[2] + m[3]; return fs.existsSync(q) ? (process.env.ULT_LOG && console.error('ult:', path.basename(q)), q) : p; };
for (const fn of ['readFileSync', 'existsSync', 'statSync']) { const o = fs[fn]; fs[fn] = function (p, ...a) { return o.call(fs, redirect(p), ...a); }; }
const script = path.resolve(process.argv[2]); process.argv.splice(1, 2, script);
require(script);
