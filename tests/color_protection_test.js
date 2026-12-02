const assert=require('node:assert/strict'),p=require('../source/main/web_server/www/eink_pipeline.js');
// Dense swatches incl. saturated yellow, forest green, blue and true white.
const rgba=new Uint8ClampedArray(480*720*4),samples=[[249,206,22],[245,181,28],[19,93,58],[53,104,150],[255,255,255],[25,25,25]];
for(let y=0;y<720;y++)for(let x=0;x<480;x++)rgba.set([...samples[Math.floor(y/120)],255],(y*480+x)*4);
const q=p.quantize(rgba,{engine:'fine',style:'illustration',autoGraphic:false});
let white=0,yellow=0,green=0;for(let i=0;i<480*240;i++){white+=q.ids[i]===1;yellow+=q.ids[i]===2;}for(let i=480*240;i<480*360;i++)green+=q.ids[i]===6;
assert.ok(white/(480*240)<.05,'saturated yellow must not leak white excessively');assert.ok(yellow/(480*240)>.65,'retain yellow coverage');assert.ok(green>0,'green coverage');assert.equal(p.makeFrame(q.ids).body.length,172800);
console.log({yellowWhiteFraction:white/(480*240),yellowCoverage:yellow/(480*240),greenCoverage:green/(480*120)});
