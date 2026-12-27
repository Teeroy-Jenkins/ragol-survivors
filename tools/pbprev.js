// preview of PSO's Photon Blast magic circle (mahoujin_base.nj + its motion) on a run screenshot <outdir>/bg.png
// node tools/pbprev.js <PSO mod root> <outdir with pbdump.js output>
const fs=require('fs'),path=require('path'),zlib=require('zlib');const ROOT=process.argv[2],D=process.argv[3];
const R=require(path.join(ROOT,'_npc_previews/tools/render.js'));
const src=fs.readFileSync(path.join(ROOT,'homebrew/ragol-survivors/tools/sprites.js'),'utf8');
eval(src.slice(src.indexOf('function nodeList'),src.indexOf('function nodeMatrices')));
function chunk(buf,tag){let o=0;while(o+8<=buf.length){const t=buf.toString('latin1',o,o+4),s=buf.readUInt32LE(o+4);if(t===tag)return buf.subarray(o+8,o+8+s);o+=8+s;}}
function readPng(f){const b=fs.readFileSync(f);let o=8,w,h,idat=[];while(o<b.length){const l=b.readUInt32BE(o),t=b.toString('latin1',o+4,o+8);if(t==='IHDR'){w=b.readUInt32BE(o+8);h=b.readUInt32BE(o+12);}if(t==='IDAT')idat.push(b.subarray(o+8,o+8+l));o+=12+l;}
 const raw=zlib.inflateSync(Buffer.concat(idat)),px=new Uint8Array(w*h*4);for(let y=0;y<h;y++)for(let x=0;x<w;x++){const s=y*(w*3+1)+1+x*3;px[(y*w+x)*4]=raw[s];px[(y*w+x)*4+1]=raw[s+1];px[(y*w+x)*4+2]=raw[s+2];px[(y*w+x)*4+3]=255;}return{w,h,px};}
const c=chunk(fs.readFileSync(path.join(D,'mahoujin_base.nj')),'NJCM'),tex=R.decodeXVM(fs.readFileSync(path.join(D,'mahoujin_base.xvm'))),mot=readMotion(fs.readFileSync(path.join(D,'mahoujin_base.njm')));
const M=192,EXT=22;
function mask(f){const tris=R.buildTriangles(posed(c,mot,f),0),img=new Float32Array(M*M),sc=M/(2*EXT);
 for(const t of tris){const P=t.p.map(v=>[M/2+v[0]*sc,M/2+v[2]*sc]);const tx=tex[t.tex];const ar=(P[1][0]-P[0][0])*(P[2][1]-P[0][1])-(P[2][0]-P[0][0])*(P[1][1]-P[0][1]);if(!ar)continue;
  for(let y=0;y<M;y++)for(let x=0;x<M;x++){const px=x+.5,py=y+.5;const w0=((P[1][0]-px)*(P[2][1]-py)-(P[2][0]-px)*(P[1][1]-py))/ar,w1=((P[2][0]-px)*(P[0][1]-py)-(P[0][0]-px)*(P[2][1]-py))/ar,w2=1-w0-w1;if(w0<0||w1<0||w2<0)continue;
   let u=w0*t.uv[0][0]+w1*t.uv[1][0]+w2*t.uv[2][0],v=w0*t.uv[0][1]+w1*t.uv[1][1]+w2*t.uv[2][1];if(u<0||u>1||v<0||v>1)continue;
   const k=(Math.floor(Math.min(v,.999)*tx.h)*tx.w+Math.floor(Math.min(u,.999)*tx.w))*4;img[y*M+x]+=Math.max(tx.px[k],tx.px[k+1],tx.px[k+2])/255;}}
 return img;}
function hsv(h){h=((h%1)+1)%1;const i=Math.floor(h*6),f=h*6-i,q=1-f;return [[1,f,0],[q,1,0],[0,1,f],[0,q,1],[f,0,1],[1,0,q]][i];}
const bg=readPng(path.join(D,'bg.png'));
const CW=300,CH=200,PX=427,PY=262; // crop centred on the player's feet
const variants=[['A  PSO: tinted by the PB colour (Golla)',()=>[1,0.47,0.24]],['B  Rainbow (hue around the circle, turning)',(a,t)=>hsv(a/(2*Math.PI)+t*0.25)],['C  Rainbow + PB colour inner glow',(a,t)=>hsv(a/(2*Math.PI)+t*0.25)]];
const stages=[[0.25,'growing in'],[0.55,'full (holds ~1 s)'],[0.85,'shrinking + fading']];
const RAD=78,SQ=0.5;const OW=CW*3+40,OH=(CH+24)*3+30;const out=new Uint8Array(OW*OH*4);for(let i=0;i<OW*OH;i++){out[i*4]=20;out[i*4+1]=22;out[i*4+2]=30;out[i*4+3]=255;}
const masks=[0,6,12].map(mask);
variants.forEach(([label,col],vi)=>stages.forEach(([s,sl],si)=>{
 const ox=10+vi*(CW+10),oy=30+si*(CH+24),t=s*1.6;const scale=s<0.3?s/0.3:s>0.7?1-(s-0.7)/0.3*0.5:1,alpha=s>0.7?1-(s-0.7)/0.3:1;
 const mk=masks[si];
 for(let y=0;y<CH;y++)for(let x=0;x<CW;x++){const bx=PX-CW/2+x,by=PY-CH/2+y;const b=(by*bg.w+bx)*4,o=((oy+y)*OW+ox+x)*4;let r=bg.px[b],g=bg.px[b+1],bl=bg.px[b+2];
  const dx=(bx-PX)/(RAD*scale),dy=(by-PY)/(RAD*scale*SQ);
  if(Math.abs(dx)<1&&Math.abs(dy)<1){const mx=Math.floor((dx*0.95+1)/2*M),my=Math.floor((dy*0.95+1)/2*M);let m=Math.min(1.2,mk[my*M+mx])*alpha;const a=Math.atan2(dy,dx);const cc=col(a,t);
   if(vi===2){const d=Math.hypot(dx,dy);const gl=Math.max(0,1-d/0.55)*0.35*alpha;r+=255*gl;g+=120*gl;bl+=60*gl;}
   r+=cc[0]*255*m*0.9;g+=cc[1]*255*m*0.9;bl+=cc[2]*255*m*0.9;}
  out[o]=Math.min(255,r);out[o+1]=Math.min(255,g);out[o+2]=Math.min(255,bl);}
}));
fs.writeFileSync(path.join(D,'glyph_preview.png'),R.png(out,OW,OH));
