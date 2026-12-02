const assert=require('node:assert/strict');
const p=require('../source/main/web_server/www/eink_pipeline.js');
let rgba=new Uint8ClampedArray(4*5*7);for(let i=0;i<rgba.length;i+=4)rgba.set([76,132,200,255],i);
assert.equal(p.resizeLinear(rgba,5,7,5,7),rgba);
const resized=p.resizeLinear(rgba,5,7,19,11);
for(let i=0;i<resized.length;i+=4)for(let c=0;c<4;c++)assert.ok(Math.abs(resized[i+c]-[76,132,200,255][c])<=1);
const t=p.gamutCoverage();assert.equal(t.length,32768);assert.ok(t.every(x=>x>=-1&&x<=3));for(let i=0;i<4;i++)assert.ok(t.includes(i));
console.log('Default palette RGB grid coverage',t.filter(x=>x>=0).length,'/ 32768 (out of gamut uses nearest ink)');
const w=480,h=720,graphic=new Uint8ClampedArray(w*h*4);for(let i=0;i<w*h;i++){let c=((i%w)%16<8?0:255);graphic.set([c,c,c,255],i*4);}
assert.ok(p.isGraphic(graphic,w,h));
let q=p.quantize(graphic,{engine:'fine'});assert.ok(q.graphic);assert.ok(q.ids.every(x=>x===0||x===1));assert.equal(p.makeFrame(q.ids).body.length,172800);
assert.throws(()=>p.quantize(graphic,{engine:'fine',canceled:()=>true}),{name:'AbortError'});
console.log('Exact resize, flat resize, tetra coverage, graphic path, frame, cancel passed');
