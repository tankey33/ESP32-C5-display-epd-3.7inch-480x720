const assert=require('node:assert/strict'),p=require('../source/main/web_server/www/eink_pipeline.js'),profile=require('../docs/calibration-2026.12.02.2.json');
assert.deepEqual(p.MEASURED_COLORS,profile.palette);
for(let a=0;a<6;a++)for(let b=a+1;b<6;b++){
  let prior=-1;for(let k=0;k<=64;k++){const t=k/64,x=p.effectiveMix(a,b,t);assert.ok(x>=prior-1e-8&&x>=-1e-8&&x<=1+1e-8);assert.ok(Math.abs(x+p.effectiveMix(b,a,1-t)-1)<1e-8);prior=x;}
  assert.equal(p.effectiveMix(a,b,0),0);assert.equal(p.effectiveMix(a,b,1),1);
}
assert.ok(p.effectiveMix(0,1,.5)<.5,'black-white measured curve');
const rgba=new Uint8ClampedArray(480*720*4),colors=[[250,200,25],[30,95,60],[255,255,255],[0,0,0],[90,140,190],[205,153,118]];
for(let i=0;i<480*720;i++)rgba.set([...colors[Math.floor(i/(480*120))],255],i*4);
const hashes=new Set();for(const engine of Object.keys(p.PHOTO_MODES)){
  const q=p.quantize(rgba,{engine,autoGraphic:false,colors:p.MEASURED_COLORS});assert.equal(q.ids.length,345600);assert.ok(q.ids.every(id=>[0,1,2,3,5,6].includes(id)));assert.equal(p.makeFrame(q.ids).body.length,172800);assert.ok(q.ids.slice(0,57600).filter(id=>id===1).length<5760);assert.ok(q.ids.slice(57600,115200).some(id=>id===6));if(engine==='text')assert.ok(q.graphic);hashes.add(require('node:crypto').createHash('sha256').update(q.ids).digest('hex'));
}assert.ok(hashes.size>=5,'modes must have distinct output');console.log('measured profile, monotone curves, all 7 modes, frame contract, distinct mode hashes passed');
