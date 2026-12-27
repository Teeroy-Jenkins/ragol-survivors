// research: dumps dvd/pm_mdl.bml (PSO Photon Blast resource) into <outdir>: node tools/pbdump.js <PSO mod root> <outdir>
const fs=require('fs'),path=require('path');const ROOT=process.argv[2],OUT=process.argv[3];
const R=require(path.join(ROOT,'_npc_previews/tools/render.js')),L=require(path.join(ROOT,'_modtools/lib.js'));
const buf=fs.readFileSync(path.join(ROOT,'dvd/pm_mdl.bml'));
const n=buf.readUInt32LE(4);let o=0x800;const files={};
for(let i=0;i<n;i++){const h=0x40+i*0x40,name=buf.toString('latin1',h,h+0x20).replace(/\0.*$/s,'');const cs=buf.readUInt32LE(h+0x20),ts=buf.readUInt32LE(h+0x2C);
files[name]=L.prsDecompress(buf.subarray(o,o+cs));o=(o+cs+0x1F)&~0x1F;if(ts){files[name.replace(/\.\w+$/,'')+'.xvm']=L.prsDecompress(buf.subarray(o,o+ts));o=(o+ts+0x1F)&~0x1F;}}
for(const k in files)console.log(k,files[k].length);
for(const k in files)if(k.endsWith('.xvm')){R.decodeXVM(files[k]).forEach((t,i)=>{fs.writeFileSync(path.join(OUT,k.replace('.xvm','')+'_'+i+'.png'),R.png(t.px,t.w,t.h));console.log(' ',k,i,t.w+'x'+t.h,'fmt',t.fmt);});}
fs.writeFileSync(path.join(OUT,'files.json'),JSON.stringify(Object.keys(files)));
for(const k in files)fs.writeFileSync(path.join(OUT,k),files[k]);
