// UI入口和原生帧协议回归。无需设备。
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const dir=path.join(__dirname,'../source/main/web_server/www');
const p=require(path.join(dir,'eink_pipeline.js'));
const app=fs.readFileSync(path.join(dir,'app.js'),'utf8'),html=fs.readFileSync(path.join(dir,'index.html'),'utf8');
const modes=app.match(/const photoModes = Object\.freeze\(\[([\s\S]*?)\]\);/)[1];
assert.deepEqual([...modes.matchAll(/id:'([^']+)'/g)].map(m=>m[1]),['standard','art','text']);
assert.equal((html.match(/v-for="m in photoModes"/g)||[]).length,1);
assert.ok(html.includes('历史算法对照')&&html.includes("changeInkEngine('standard-old')")&&html.includes("changeInkEngine('legacy')"));
assert.ok(!html.includes('v-for="s in renderStyles"')&&!html.includes('v-model="inkEngine"'));
assert.ok(!html.includes('<option :value="2">省时'));
assert.ok(app.includes('savedPolicy===2?0:savedPolicy'));
const src=new Uint8ClampedArray(480*720*4);
for(let i=0;i<480*720;i++){const k=Math.floor(i/(480*120));src.set([...[[255,255,255],[0,0,0],[230,168,198],[250,200,20],[40,95,67],[90,140,180]][k],255],4*i);}
for(const engine of ['standard','art','text']){
 const q=p.quantize(src,{engine,colors:p.MEASURED_COLORS,autoGraphic:false});
 assert.ok(q.ids.slice(0,57600).every(i=>i===1));
 assert.ok(q.ids.slice(57600,115200).every(i=>i===0));
 assert.ok(q.ids.every(i=>[0,1,2,3,5,6].includes(i)));
 assert.equal(p.makeFrame(q.ids).body.length,172800);
 if(engine==='text')assert.ok(q.graphic);
 const gray=p.quantize(src,{engine,gray:true,colors:p.MEASURED_COLORS,autoGraphic:false});
 assert.ok(gray.ids.every(i=>i===0||i===1));
}
console.log('PASS three UI modes, historical comparisons, refresh alias, black/white protection, grayscale, original 4bpp frame');
