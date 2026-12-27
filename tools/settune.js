// Sets g_items fields in src/data.c: node tools/settune.js "Name:field=value,field=value" ...
// fields: dmg cd area speed dur cnt prc (the numeric columns of the ItemDef rows)
const fs = require('fs'), path = require('path'), p = path.join(__dirname, '..', 'src', 'data.c');
let s = fs.readFileSync(p, 'utf8');
const F = { dmg: 0, cd: 1, area: 2, speed: 3, dur: 4, cnt: 5, prc: 6 };
for (const arg of process.argv.slice(2)) {
    const ci = arg.lastIndexOf(':'), name = arg.slice(0, ci), sets = arg.slice(ci + 1);
    const re = new RegExp('(\\{ "' + name.replace(/[.*+?^${}()|[\]\\&]/g, '\\$&') + '",\\s*"[^"]*",\\s*"[^"]*",\\s*K_\\w+,)([^,]+,[^,]+,[^,]+,[^,]+,[^,]+,[^,]+,[^,]+)(,)');
    const m = s.match(re); if (!m) throw new Error('no row ' + name);
    const cols = m[2].split(',');
    for (const kv of sets.split('/')) { const [f, v] = kv.split('='); const i = F[f]; const w = cols[i].length; cols[i] = (' ' + v).padEnd(w); }
    s = s.replace(re, (a, b, c, d) => b + cols.join(',') + d);
    console.log(name, '->', cols.map(x => x.trim()).join(' '));
}
fs.writeFileSync(p, s);
