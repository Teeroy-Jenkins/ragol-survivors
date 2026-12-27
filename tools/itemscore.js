#!/usr/bin/env node
// Item power ranking + every fusion against its better evolved ingredient (0.9.8.2; a fusion should land at 1.2-1.5).
// Usage: node tools/approach.js rs_crowd.exe approach.csv && node tools/itemscore.js approach.csv
const fs = require('fs');
const L=f=>fs.readFileSync(f,'utf8').trim().split('\n').slice(1).map(l=>{const m=l.match(/^(\w+),(\d+),"([^"]+)",(.*)$/);const v=m[4].split(',').map(Number);return{t:m[1],i:+m[2],n:m[3],sp:v[0],st:v[2],cr:v[3]}});
const R={};for(const f of process.argv.slice(2))for(const r of L(f))R[r.t+r.i]=r;
const P={30:[0,6],31:[2,4],32:[1,3],33:[5,7],34:[8,42],35:[9,11],36:[12,43],37:[14,15],38:[16,17],39:[20,21],50:[40,41],51:[6,63],52:[10,15],53:[13,18],54:[19,42]};
const S=r=>Math.pow(Math.max(r.sp,50)/1000,.4)*Math.pow(r.cr/4000,.4)*Math.pow(Math.max(r.st,5)/100,.2);
for(const t of ['E2','E1','CB'])console.log(t,Object.values(R).filter(r=>r.t==t).sort((a,b)=>S(b)-S(a)).map(r=>r.n+' '+S(r).toFixed(2)).join(', '));
for(const c in P){const q=R['CB'+c],ps=P[c].map(i=>R['E1'+i]).filter(Boolean);const b=ps.sort((x,y)=>S(y)-S(x))[0];console.log(q.n.padEnd(20),'score',S(q).toFixed(2),'better',b.n,S(b).toFixed(2),'ratio',(S(q)/S(b)).toFixed(2),'sp',(q.sp/b.sp).toFixed(2),'cr',(q.cr/b.cr).toFixed(2),'st',(q.st/b.st).toFixed(2),' x'+(1.25*S(b)/S(q)).toFixed(2))}
