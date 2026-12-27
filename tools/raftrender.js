// render map_boss02 objects 0+1 (the raft) at a given pitch: node raftrender.js out.png pitchDeg yawDeg
const fs=require('fs'),path=require('path');
const ROOT=require('path').resolve(__dirname, '..', '..', '..').replace(/\\/g, '/');
const R=require(ROOT+'/_npc_previews/tools/render.js'),L=require(ROOT+'/_modtools/lib.js'),mapObj=require(ROOT+'/homebrew/ragol-survivors/tools/mapobj.js');
const [out,pd,yd]=process.argv.slice(2);
const b=fs.readFileSync(ROOT+'/dvd/scene/map_boss02n.rel'),tex=R.decodeXVM(fs.readFileSync(ROOT+'/dvd/scene/map_boss02.xvm'));
const root=L.relRoot(b),so=b.readUInt32LE(root+16);let tris=[];
for(const k of [0,1]){const e=b.readUInt32LE(so+32)+k*16;tris=tris.concat(mapObj.tris(b,b.readUInt32LE(e)).map(t=>({...t,obj:k})));}
// FOLD=A|B (user 2026-12-11): the end aprons (low, almost flat, beyond the deck rim) fold 90 deg down at the deck
// edge (Z1, under the rim face that ends at y YTOP) into the raft's end wall, then 90 deg under the raft at Z2.
// B: the north end's part past Z2 is dropped (user's blacked-out area).
const FOLD=process.env.FOLD, Z1=90, Z2=+(process.env.FOLD_W||11)+90, YTOP=-12;
if(FOLD){ const apron=t=>t.obj===0&&Math.min(...t.p.map(v=>v[1]))<-14&&Math.max(...t.p.map(v=>Math.abs(v[2])))>80;
  const fv=v=>{const sg=Math.sign(v[2]),u=Math.abs(v[2]);
    if(u<=Z1)return [v[0],YTOP,sg*u];
    if(u<=Z2)return [v[0],YTOP-(u-Z1),sg*Z1];
    return [v[0],YTOP-(Z2-Z1),sg*(Z1-(u-Z2))];};
  const NS=+(process.env.FOLD_NORTH||1), avg=t=>t.p.reduce((a,v)=>a+v[2],0)/3;   // NS = sign of z at the image top
  if(FOLD==='B')tris=tris.filter(t=>!(apron(t)&&Math.sign(avg(t))===NS&&Math.abs(avg(t))>Z2));
  tris=tris.map(t=>apron(t)?{...t,p:t.p.map(v=>fv(v))}:t);
}
// WATER_Y=y: clip everything below that model height (the raft sits that deep in the water); the clipped-off part
// is written to <out>.sub.raw so the mock can show it faintly through the murk
const clipBelow=(list,wy)=>{const out=[];for(const t of list){const P=t.p.map((p,i)=>({p,uv:t.uv[i]}));let poly=[];
  for(let i=0;i<3;i++){const a=P[i],b=P[(i+1)%3],ia=a.p[1]>=wy,ib=b.p[1]>=wy;if(ia)poly.push(a);
    if(ia!==ib){const k=(wy-a.p[1])/(b.p[1]-a.p[1]);poly.push({p:a.p.map((v,q)=>v+(b.p[q]-v)*k),uv:a.uv&&b.uv?a.uv.map((v,q)=>v+(b.uv[q]-v)*k):null});}}
  for(let i=1;i+1<poly.length;i++)out.push({...t,p:[poly[0].p,poly[i].p,poly[i+1].p],uv:[poly[0].uv,poly[i].uv,poly[i+1].uv]});}return out;};
const WY=process.env.WATER_Y!==undefined?+process.env.WATER_Y:null, allTris=tris;
if(WY!==null)tris=clipBelow(tris,WY);
let mn=[1e9,1e9,1e9],mx=[-1e9,-1e9,-1e9];for(const t of allTris)for(const v of t.p)for(let q=0;q<3;q++){mn[q]=Math.min(mn[q],v[q]);mx[q]=Math.max(mx[q],v[q]);}
console.log('bbox',mn.map(v=>v.toFixed(1)),mx.map(v=>v.toFixed(1)));
const p=(+pd)*Math.PI/180,c=Math.cos(p),s=Math.sin(p),ya=(+yd||0)*Math.PI/180,cy=Math.cos(ya),sy=Math.sin(ya);
const cx=(mn[0]+mx[0])/2,cz=(mn[2]+mx[2])/2;
const xf=list=>list.map(t=>({...t,p:t.p.map(v=>{let x=v[0]-cx,y=v[1],z=v[2]-cz;[x,z]=[x*cy-z*sy,x*sy+z*cy];return [x,y*c-z*s,y*s+z*c];})}));
const tt=xf(tris);const SC=140;const mark=[{p:[[-SC,-SC,-999],[-SC+0.01,-SC,-999],[-SC,-SC+0.01,-999]],uv:[null,null,null],tex:-1},{p:[[SC,SC,-999],[SC-0.01,SC,-999],[SC,SC-0.01,-999]],uv:[null,null,null],tex:-1}];tt.push(...mark);
const W=640,H=640,img=R.render(tt,tex,W,H,0);const bg=[img[0],img[1],img[2]];for(let i=0;i<W*H;i++){if(img[i*4]===bg[0]&&img[i*4+1]===bg[1]&&img[i*4+2]===bg[2])img[i*4+3]=0;}fs.writeFileSync(out,R.png(img,W,H));fs.writeFileSync(out+'.raw',Buffer.from(img));
if(WY!==null){const full=R.render([...xf(allTris),...mark],tex,W,H,0);for(let i=0;i<W*H;i++)if(full[i*4]===bg[0]&&full[i*4+1]===bg[1]&&full[i*4+2]===bg[2])full[i*4+3]=0;fs.writeFileSync(out+'.full.raw',Buffer.from(full));}
