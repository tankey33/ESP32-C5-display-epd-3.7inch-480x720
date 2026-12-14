/* 浏览器六色流程：sRGB 转线性光、降噪及色域投影、就近选墨色和可调扩散。
 * 预览和打包使用同一组墨色 ID，校准 RGB 仅模拟面板观感，不修改驱动 LUT。
 * 浏览器优先使用 Worker，环境不支持时回退到分段执行。 */
(function (root, factory) {
  const api = factory();
  if (typeof module === 'object' && module.exports) module.exports = api;
  else root.EinkPipeline = api;
})(typeof globalThis !== 'undefined' ? globalThis : this, function () {
  'use strict';
  const WIDTH = 480, HEIGHT = 720, FRAME_BYTES = WIDTH * HEIGHT / 2;
  const FORMAT = 'otp6-v1';
  let panelRotation = 0, rotationEpoch = 1;
  function setPanelRotation(degrees, epoch = rotationEpoch) {
    if (![0,90,180,270].includes(degrees)) throw new Error('不支持的整屏安装方向');
    panelRotation = degrees; rotationEpoch = epoch;
  }
  function sourceIndex(x, y) {
    return panelRotation === 90 ? (WIDTH-1-x)*HEIGHT+y : panelRotation === 270 ? x*HEIGHT+HEIGHT-1-y : panelRotation === 180 ? (HEIGHT - 1 - y) * WIDTH + WIDTH - 1 - x : y * WIDTH + x;
  }

  const COLORS = Object.freeze([
    { id: 0, name: '黑', css: '#111412' },
    { id: 1, name: '白', css: '#f4f3e8' },
    { id: 2, name: '黄', css: '#e7c83f' },
    { id: 3, name: '红', css: '#c63b35' },
    { id: 5, name: '蓝', css: '#315eae' },
    { id: 6, name: '绿', css: '#398451' },
  ].map(Object.freeze));
  const clamp = (x, lo, hi) => Math.max(lo, Math.min(hi, x));
  const linear = Float32Array.from({ length: 256 }, (_, i) => {
    const v = i / 255;
    return v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4;
  });
  function buildPalette(colors) { return COLORS.map((c, i) => {
    c = {...c, css: colors?.[i] || c.css};
    const rgb = [1, 3, 5].map(i => parseInt(c.css.slice(i, i + 2), 16));
    const lin = rgb.map(v => linear[v]);
    return { ...c, rgb, lin, luminance: .2126 * lin[0] + .7152 * lin[1] + .0722 * lin[2] };
  }); }
  const palette = buildPalette();
  const validInk = id => Number.isInteger(id) && (id === 0 || id === 1 || id === 2 || id === 3 || id === 5 || id === 6);
  const MODES = Object.freeze({ fast: .55, standard: .85, best: 1 });
  const canceledError = () => Object.assign(new Error('预览已更新'), { name: 'AbortError' });

  // Project unrepresentable source colors to the six-ink linear RGB hull.
  // This removes impossible residuals BEFORE diffusion; representable mixtures
  // retain full error gain. Coordinates use the same weights as ink selection.
  function sixInkHull(style, palette) {
    const w=(style==='illustration'?[1,1,1]:[.3,.5,.2]).map(Math.sqrt);
    const points=palette.map(c=>c.lin.map((v,i)=>v*w[i])),faces=[];
    for(let i=0;i<6;i++)for(let j=i+1;j<6;j++)for(let k=j+1;k<6;k++) {
      const a=points[i],b=points[j],c=points[k],u=b.map((v,n)=>v-a[n]),v=c.map((v,n)=>v-a[n]);
      let normal=[u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]];
      const norm=Math.hypot(...normal);if(norm<1e-10)continue;
      normal=normal.map(v=>v/norm);
      const sides=points.map(p=>normal.reduce((sum,v,n)=>sum+v*(p[n]-a[n]),0));
      if(Math.min(...sides)<-1e-8&&Math.max(...sides)>1e-8)continue;
      if(Math.max(...sides)>1e-8)normal=normal.map(v=>-v);
      const dot=(a,b)=>a.reduce((sum,v,i)=>sum+v*b[i],0);
      const uu=dot(u,u),uv=dot(u,v),vv=dot(v,v);
      const edges=[[a,b],[b,c],[c,a]].map(([a,b])=>{const d=b.map((v,i)=>v-a[i]);return {a,d,n:dot(d,d)};});
      faces.push({a,u,v,normal,uu,uv,vv,det:uu*vv-uv*uv,edges});
    }
    return {w,faces};
  }
  function projectSixColor(r,g,b,hull,out) {
    const x=r*hull.w[0],y=g*hull.w[1],z=b*hull.w[2];
    let outside=false;
    for(const f of hull.faces) {
      if(f.normal[0]*(x-f.a[0])+f.normal[1]*(y-f.a[1])+f.normal[2]*(z-f.a[2])>1e-8){outside=true;break;}
    }
    if(!outside){out[0]=r;out[1]=g;out[2]=b;return;}
    let distance=Infinity,bx=x,by=y,bz=z;
    for(const f of hull.faces) {
      const h=f.normal[0]*(x-f.a[0])+f.normal[1]*(y-f.a[1])+f.normal[2]*(z-f.a[2]);
      const qx=x-h*f.normal[0],qy=y-h*f.normal[1],qz=z-h*f.normal[2];
      const tx=qx-f.a[0],ty=qy-f.a[1],tz=qz-f.a[2];
      const tu=tx*f.u[0]+ty*f.u[1]+tz*f.u[2],tv=tx*f.v[0]+ty*f.v[1]+tz*f.v[2];
      const s=(tu*f.vv-tv*f.uv)/f.det,t=(tv*f.uu-tu*f.uv)/f.det;
      if(s>=0&&t>=0&&s+t<=1) {
        const d=(x-qx)**2+(y-qy)**2+(z-qz)**2;
        if(d<distance){distance=d;bx=qx;by=qy;bz=qz;}
      } else for(const e of f.edges) {
        const u=clamp(((x-e.a[0])*e.d[0]+(y-e.a[1])*e.d[1]+(z-e.a[2])*e.d[2])/e.n,0,1);
        const qx=e.a[0]+u*e.d[0],qy=e.a[1]+u*e.d[1],qz=e.a[2]+u*e.d[2];
        const d=(x-qx)**2+(y-qy)**2+(z-qz)**2;
        if(d<distance){distance=d;bx=qx;by=qy;bz=qz;}
      }
    }
    out[0]=bx/hull.w[0];out[1]=by/hull.w[1];out[2]=bz/hull.w[2];
  }
  // Source-domain bilateral filter: 3x3, range-weighted, before quantization.
  // One browser-side RGB row, no frame buffer on the MCU. Do not filter IDs:
  // removing output dots would destroy the deliberate spatial color mixture.
  function sixColorRow(rgba, y, row, range) { const {width:WIDTH,height:HEIGHT}=logicalSize();
    for (let x=0;x<WIDTH;x++) {
      const center=(y*WIDTH+x)*4;
      let r=0,g=0,b=0,total=0;
      for(let dy=-1;dy<=1;dy++) {
        const yy=y+dy;if(yy<0||yy>=HEIGHT)continue;
        for(let dx=-1;dx<=1;dx++) {
          const xx=x+dx;if(xx<0||xx>=WIDTH)continue;
          const j=(yy*WIDTH+xx)*4;
          const delta=Math.max(Math.abs(rgba[j]-rgba[center]),Math.abs(rgba[j+1]-rgba[center+1]),
            Math.abs(rgba[j+2]-rgba[center+2]),Math.abs(rgba[j+3]-rgba[center+3]));
          const w=range[delta]*(dx===0?2:1)*(dy===0?2:1);
          if(!w)continue;
          const a=rgba[j+3]/255;
          r+=w*(linear[rgba[j]]*a+1-a);g+=w*(linear[rgba[j+1]]*a+1-a);b+=w*(linear[rgba[j+2]]*a+1-a);total+=w;
        }
      }
      row[x*3]=r/total;row[x*3+1]=g/total;row[x*3+2]=b/total;
    }
  }
  // Only two error rows are kept. Full-strength linear-light diffusion preserves
  // the mean ink coverage for gray, pink and other spatially mixed colors.
  const TO_SRGB = Uint8Array.from({length:4097}, (_, i) => {
    const v = i / 4096;
    return Math.round(255 * (v <= .0031308 ? 12.92*v : 1.055*v**(1/2.4)-.055));
  });
  const luma = (r,g,b) => .2126*r + .7152*g + .0722*b;
  const PRESETS = {
    photo: { levels:.55, saturation:1.13, gamma:.96, sharp:.24, protect:.8 },
    illustration: { levels:.6, saturation:1.21, gamma:1, sharp:.16, protect:.35 },
    document: { levels:.7, saturation:0, gamma:1, sharp:.55, protect:0 },
    portrait: { levels:.3, saturation:1.04, gamma:.94, sharp:.12, protect:1 },
  };

  function preprocess(input, width, height, preset) {
    const cfg = PRESETS[preset];
    if (!cfg) return input;
    const n = width * height, luminance = new Float32Array(n);
    const histogram = new Uint32Array(256);
    const output = new Uint8ClampedArray(input.length);
    for (let i = 0; i < n; i++) {
      const k = i*4, a = input[k+3]/255;
      const y = luma(linear[input[k]], linear[input[k+1]], linear[input[k+2]])*a + 1-a;
      luminance[i] = y;
      histogram[Math.floor(y*255)]++;
    }
    const percentile = target => {
      let count = 0;
      for (let i = 0; i < 256; i++) {
        count += histogram[i];
        if (count >= target*n) return i/255;
      }
      return 1;
    };
    const lo = percentile(.015), hi = percentile(.985);
    const levels = hi-lo > .2 ? cfg.levels : 0;
    for (let i = 0; i < n; i++) {
      const k = i*4, alpha = input[k+3]/255, y = luminance[i], x = i%width;
      const r=input[k], g=input[k+1], b=input[k+2];
      const skin = r > 65 && r > g && g > b && r-b > 14 ? cfg.protect : 0;
      const blur = (luminance[x ? i-1 : i] + luminance[x+1 < width ? i+1 : i] +
        luminance[i >= width ? i-width : i] + luminance[i+width < n ? i+width : i])/4;
      const level = levels ? clamp((y-lo)/(hi-lo),0,1) : y;
      const detail = clamp((y-blur)*cfg.sharp, -.12, .12) * (1-skin*.55);
      const mapped = clamp((y+(level-y)*levels)**cfg.gamma + detail, 0, 1);
      for (let c = 0; c < 3; c++) {
        const source = linear[input[k+c]]*alpha + 1-alpha;
        const sat = cfg.saturation + (1-cfg.saturation)*skin;
        output[k+c] = TO_SRGB[Math.round(clamp(mapped + (source-y)*sat, 0, 1)*4096)];
      }
      output[k+3] = 255;
    }
    return output;
  }

  function logicalSize(){return panelRotation%180?{width:720,height:480}:{width:480,height:720};} function* quantizeLegacy(rgba, options = {}) { const {width:WIDTH,height:HEIGHT}=logicalSize();
    const { gray = false, quality = 'best', style = 'photo', canceled = () => false } = options;
    if (!Object.hasOwn(MODES, quality)) throw new Error('未知混色质量');
    if (!['photo', 'illustration', 'flat'].includes(style)) throw new Error('未知呈现风格');
    if (!rgba || rgba.length !== WIDTH * HEIGHT * 4) throw new Error('裁剪图尺寸必须为 480×720');
    rgba = preprocess(rgba, WIDTH, HEIGHT, options.preset);
    const denoise = options.denoise ??'off';
    if (!['off','balanced','strong'].includes(denoise)) throw new Error('未知六色降噪等级');
    const colors = options.colors;
    const palette = Array.isArray(colors) && colors.length === 6 &&
      colors.every(color => /^#[0-9a-f]{6}$/i.test(color)) ? buildPalette(colors) : buildPalette();
    const algorithm = options.algorithm || 'floyd';
    const strength = clamp(Number(options.strength ?? 100), 0, 100) / 100;
    const cap = clamp(Number(options.errorCap ?? .55), .05, 1);
    const bayer = [0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5];
    const kernels = {
      floyd: [[1,0,7/16],[-1,1,3/16],[0,1,5/16],[1,1,1/16]],
      atkinson: [[1,0,1/8],[2,0,1/8],[-1,1,1/8],[0,1,1/8],[1,1,1/8],[0,2,1/8]],
      stucki: [[1,0,8/42],[2,0,4/42],[-2,1,2/42],[-1,1,4/42],[0,1,8/42],[1,1,4/42],[2,1,2/42],
        [-2,2,1/42],[-1,2,2/42],[0,2,4/42],[1,2,2/42],[2,2,1/42]],
    };
    const kernel = kernels[algorithm];
    const clean = style !== 'flat' && denoise !== 'off';
    const strong = denoise === 'strong';
    const filtered = clean ? new Float32Array(WIDTH*3) : null;
    const hull = clean && !gray ? sixInkHull(style, palette) : null, projected = clean ? new Float64Array(3) : null;
    const range = clean ? Float32Array.from({length:256},(_,d)=>d>(strong?48:32)?0:Math.exp(-d*d/(2*(strong?20:12)**2))) : null;
    const inks = gray ? palette.slice(0, 2) : palette;
    const mono = gray;
    const gain = style === 'flat' ? 0 : (gray ? 1 : MODES[quality]);
    const ids = new Uint8Array(WIDTH * HEIGHT);
    const preview = new Uint8ClampedArray(ids.length * 4);
    const rows = gain && kernel ? Array.from({length:3}, () => new Float32Array((WIDTH+4)*3)) : null;
    for (let y = 0; y < HEIGHT; y++) {
      if (canceled()) throw canceledError();
      if(clean) sixColorRow(rgba,y,filtered,range);
      const dir = options.serpentine !== false && (y & 1) ? -1 : 1;
      const current = rows?.[0];
      for (let step = 0; step < WIDTH; step++) {
        const x = dir === 1 ? step : WIDTH - 1 - step;
        const i = y * WIDTH + x, e = (x + 2) * 3, src = i * 4;
        const alpha = rgba[src + 3] / 255;
        let r = linear[rgba[src]] * alpha + (1 - alpha);
        let g = linear[rgba[src + 1]] * alpha + (1 - alpha);
        let b = linear[rgba[src + 2]] * alpha + (1 - alpha);
        if(clean) {r=filtered[x*3];g=filtered[x*3+1];b=filtered[x*3+2];}
        // A neutral source must not become a complementary yellow/blue pattern.
        // Gate by SOURCE color, not error-perturbed color, to avoid oscillation.
        const encode=v=>255*(v<=.0031308?12.92*v:1.055*v**(1/2.4)-.055);
        const chroma=clean ? encode(Math.max(r,g,b))-encode(Math.min(r,g,b)) : 0;
        const neutral=clean && chroma<=(strong?20:12);
        const pixelMono=mono||neutral;
        const blend=clean ? clamp((chroma-(strong?20:12))/20,0,1) : 1;
        const colorGain=blend*blend*(3-2*blend);
        const neutralBias=clean && !pixelMono ? 1-colorGain : 0;
        if(hull && !neutral) {projectSixColor(r,g,b,hull,projected);[r,g,b]=projected;}
        if (gray || neutral) r = g = b = .2126 * r + .7152 * g + .0722 * b;
        if (gain && algorithm === 'bayer') {
          const offset = (bayer[(y & 3)*4 + (x & 3)] / 16 - .47) * .27 * strength * gain;
          r += offset; g += offset; b += offset;
        }
        if (current) {
          if(pixelMono) {const v=.2126*current[e]+.7152*current[e+1]+.0722*current[e+2];r+=v;g+=v;b+=v;}
          else {r+=current[e];g+=current[e+1];b+=current[e+2];}
        }
        let best = inks[0], distance = Infinity;
        for (const ink of inks) {
          if(neutral && ink.id!==0 && ink.id!==1)continue;
          const dr = r - ink.lin[0], dg = g - ink.lin[1], db = b - ink.lin[2];
          const d = pixelMono ? (r - ink.luminance) ** 2 :
            (style === 'illustration' ? dr * dr + dg * dg + db * db :
              .3 * dr * dr + .5 * dg * dg + .2 * db * db);
          const score=d+(neutralBias && ink.id!==0 && ink.id!==1 ? .5*neutralBias*neutralBias : 0);
          if (score < distance) { best = ink; distance = score; }
        }
        ids[i] = best.id;
        preview[src] = best.rgb[0]; preview[src + 1] = best.rgb[1];
        preview[src + 2] = best.rgb[2]; preview[src + 3] = 255;
        if (rows) {
          const luminanceError=.2126*(r-best.lin[0])+.7152*(g-best.lin[1])+.0722*(b-best.lin[2]);
          for (let c = 0; c < 3; c++) {
            const value = c === 0 ? r : c === 1 ? g : b;
            let residual=value-(pixelMono ? best.luminance : best.lin[c]);
            if(clean && !pixelMono) residual=luminanceError+(residual-luminanceError)*colorGain;
            const error = clamp(residual, -cap, cap) * strength * gain;
            for (const [dx, dy, weight] of kernel) rows[dy][e + dir * dx * 3 + c] += error * weight;
          }
        }
      }
      if (rows) { const row = rows.shift(); row.fill(0); rows.push(row); }
      if ((y & 15) === 15) yield (y + 1) / HEIGHT;
    }
    return { ids, preview };
  }
  // 反射色估计值，作为校准起点。设备色号沿用 OTP 协议。
  const PANEL_COLORS = Object.freeze(['#373735','#b9b8ad','#c2a33b','#aa4436','#426896','#4b7951']);
  function toLab(r,g,b) {
    const l=Math.cbrt(.4122214708*r+.5363325363*g+.0514459929*b);
    const m=Math.cbrt(.2119034982*r+.6806995451*g+.1073969566*b);
    const s=Math.cbrt(.0883024619*r+.2817188376*g+.6299787005*b);
    return [.2104542553*l+.793617785*m-.0040720468*s,
      1.9779984951*l-2.428592205*m+.4505937099*s,.0259040371*l+.7827717662*m-.808675766*s];
  }
  function fromLab(L,a,b) {
    const l=(L+.3963377774*a+.2158037573*b)**3;
    const m=(L-.1055613458*a-.0638541728*b)**3;
    const s=(L-.0894841775*a-1.291485548*b)**3;
    return [4.0767416621*l-3.3077115913*m+.2309699292*s,
      -1.2684380046*l+2.6097574011*m-.3413193965*s,-.0041960863*l-.7034186147*m+1.707614701*s];
  }
  const TETRA = [[0,1,2,3],[0,1,2,5],[0,1,5,4],[0,1,4,3]];
  const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
  const dot=(a,b)=>a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
  const subtract=(a,b)=>[a[0]-b[0],a[1]-b[1],a[2]-b[2]];
  let lastGamut;
  function gamutFor(inks) {
    const key=inks.map(ink=>ink.css).join();
    if(lastGamut?.key===key) return lastGamut;
    const origin=inks[0].lin;
    const matrices=TETRA.map((tetra)=>{
      const [a,b,c]=tetra.slice(1).map(i=>subtract(inks[i].lin,origin));
      const rows=[cross(b,c),cross(c,a),cross(a,b)];
      const determinant=dot(a,rows[0]);
      return Math.abs(determinant)<1e-9 ? null : rows.map(row=>row.map(x=>x/determinant));
    });
    const locate=(r,g,b)=>{
      r-=origin[0];g-=origin[1];b-=origin[2];
      for(let i=0;i<4;i++) {
        const m=matrices[i]; if(!m) continue;
        const a=m[0][0]*r+m[0][1]*g+m[0][2]*b;
        const c=m[1][0]*r+m[1][1]*g+m[1][2]*b;
        const d=m[2][0]*r+m[2][1]*g+m[2][2]*b;
        if(Math.min(a,c,d)>=-1e-5 && a+c+d<=1.00001) return i;
      }
      return -1;
    };
    const table=new Int8Array(32768);
    for(let r=0;r<32;r++)for(let g=0;g<32;g++)for(let b=0;b<32;b++)
      table[(r*32+g)*32+b]=locate(r/31,g/31,b/31);
    return lastGamut={key,locate,table};
  }
  const KERNELS={
    floyd:[[1,0,7],[-1,1,3],[0,1,5],[1,1,1]],
    sierra:[[1,0,5],[2,0,3],[-2,1,2],[-1,1,4],[0,1,5],[1,1,4],[2,1,2],[-1,2,2],[0,2,3],[1,2,2]],
    stucki:[[1,0,8],[2,0,4],[-2,1,2],[-1,1,4],[0,1,8],[1,1,4],[2,1,2],[-2,2,1],[-1,2,2],[0,2,4],[1,2,2],[2,2,1]],
    jarvis:[[1,0,7],[2,0,5],[-2,1,3],[-1,1,5],[0,1,7],[1,1,5],[2,1,3],[-2,2,1],[-1,2,3],[0,2,5],[1,2,3],[2,2,1]],
  };
  // 离线生成的周期 void-and-cluster 64x64 阈值；不改变经典路径。
  const threshold=(()=>{const raw=atob('ww+UBCMMXwbuDWMD0AjtAMUGgwHTCrEHsAIuDgUE9gaxCuYEHAkkAGIHwwGuCgwGIQkaDcwEaA8jBIsNaQC8CNcDlA44CJwJGQ8mC58IPwQ6ByUA2AOmCoUCOQinCXYFUQJPCj4EBgjCD5wEQgG6BcAJfASqDoIDbQdfAkUKwQH2DckJmwJKCRoAqQpwDqIMewlwD98FaA1GAS8LVwjRD3YDhQyPBvwDXAviDDwIbQDHDowGxArAALoHRAYwC9cEgAoJAckLQQWSAOgMhAGvDjIN/QUFCf8OGwFdBucDvA3WCJsGjQ7iAZAJwgI5BwULQg8/ABoGlwrgAIENOAZ5CJMFqgNeDSsPkAftBYMEOwKhC0cDqAggBPwOVQWMCf0BrQvcACUPrg2uCWkDyw8SBcMLlgJTCDUOMQzHAt0OBgLyDPsGFgPlDQIEVAmVBmQCzQkjA8wLdAQRDVsKKQwVAyMPKABVCzkFLA2yC2IOygiHAloN5Ad6DBEJZA94Cw0BuQwSC5oGAwJlC0oB9A/uB50GfgDpDFQKCgdLANMNWgeXBQcK6AeeAr8FHwdxAUwJpwPBDbwBaQW8A/EJEQibBSMJgQ/1BWEKkwffD7wEEAvNB3IPtgFxB4kFog9nAeEHvgXdDHsIbQO9B38AbQWxA8EGYAs1BJcBtgXpAhAEvAevAnsAtghbBGoM5wgcDa8DmQrXDgAFpwG9C8EDjgwCA4MOwgGbBC8MiwA4DhgLqwwjBg0KZwujCPwP7wDqC8UNkAFSCwEAfQzKAhEBDAw6DncAMgWqDf4JrgD1CIQEuAufAnQKVwE2DisGag8WCnEM+AG/D7IJmg52B+cMKApqDhYHQA+dCiAOlAXGAvcJSgXjDeoCRAmtB64P0glTBkII6ApWDRYJnA9wCogIUARBApwHzQ4eANQGjAyvBJoCSwe4AwsFmwj3DqEJygWHCHADuga5CnIIwQKcDJ4Gog7ZCSgH0w9lBPgI8gp1AboE3Q0zCNcASAWsAhYLMgDBBEgJRQzvBCgDBAF8B50OSgBQCNQBNgwCBrYNMgJFBVsBEA+cANgFLwf0A5oBsAYjDXYPMAFHBQ0E9w02CWwGCAtKD88JGg7gBuEBfwQDDToKjw3cAdQOyANMC04OFwQEAhMNxwCFBUYMCAJgDVMH2gJ3CT0G2QoPDQMJzw1PBroP6wHiBccNKgjWCcwMJwa2C2EP6wYCC50A/QNsCuUM+Qj1C2MEigrjAocLkw4XBbUCJQn9Cg8IugsZAnIDMQ1kAO0HTwGzDCsDaQt2DhwHTQEEBUMIeAyzBRYAvwdvCvYFwgiQA7oNkwmTBksD0w4qDAkAVQ56A2MHGgSGARkIoAuyA/sIJwuqAccPvwNZAnEK8QROA0cNuwgAD1wHYQMkDmMCqQddD/wMKQAJCP8J+QvcBTYDVA2xCZIPvQVeCngOhwVRBJ8KBgZeCJAAvgPgCnoPDAPLCRAH7A+lAlYMMQFeD84KxAdNANILJgVkCtcH0QVyCzECNQ9zDLIFPQ44CrEA5Q50BnMEngsUB+kIvwAHDpoJXwFABnYEjQtUAI4GJAXdCWIB7AioBdUN7AE6D+EAGQ6GBoYAowdsAa4I2AIRDO4Iog1iAlQPIQxBCc0NWAbcC6ABWA3DBIAJEg7kBqcEdQJKDvcDeA9/CDoBRwT1D+sI/AQLCmoAZAn/AkUH7gxgAs8HDwCtDVQF7w6uDB0EQQesD8EKGAK3DFYI1g/2CrsNxAOABkwMVAPJBEcH0giHCh4FPgxPBLUOxQz/Br8B2Q+tAAwKDARVB3UFmAJcAI0HBgTXCucAUghaA2MLNAm4DMEFMgfcClgC2Q1nDAADDgEtDacG7AtMBGcPswEWBR4JPA2gCngDcwlEAecH3QUADCoDMQnyDe4Etgk3AyQBRAecCyQCdw4/CUgLygw6BMwBWg92AjkJwgrbBRUEawvSBwgFqgYqDZYBCw9pCssM9wjwDXAFHg8lDDQGXgDiDuABLQr0AEoNEAaYCcMGSAqPB9gOpgFmCLANRgbaCvcLFA/RAs8Fhg9BDMUCVwu9Ab0NIwBsBZEH8QCeDiwG/wxNBAIPZwrJB2sBLQaKAMAO6wd2Cw0HeA37AjoASw4yCVgDww7UC6QICwuLA04IvgS0DxIC9QkqB2cC3g0RBRUI0wMcDLoIdQO5DpAEbwBQDswDAQvmBSUDPgooAf8H7wMiBykKewEeCIcG5QSkDg4KAwjiCiwPxQNODCoLDQJpCGcJoQBaBfgC9w8bCqMNuwKECbEFswCoBKoPsgcYCmINIAHuBaoCIgBCDikG3QD2CzMDYAYUAVkL4QPtCJQKCg1zBt4PHQUoCwIC5gjQC1IFyAwzAmoJnw+zBKAMVA52AB4MrAReDkUL0wB0DcEIfgNFAnEG2gzqCMQCZAelBGMP7wuhBvMNLgwTBCQHTQVSDKkDYQ7RDK0I2AsxBm4CtgRtDHAIUAp8DYsElwnRDlIHBAufDWgIzw7eDLsAMQ+YAegC8gcdAOYMZgeWD5IBFweTCLAOIQDRC1cHXgJTCawFvgHYCOAMZgOSCTEEBwfvDx8FNA4dAdkFbgrMDT4A8AkfA4kBNAiWCQMAWgvkCPYAyQp+B+kBPgODCvUAJg/1BusK+w7QA4MG/QdSAuQMbQGKBcUJtwLsBHsGogdgBMIJpQsmDiYKSQarArsJhA2JA68KdQS/BkYFBQ6MA9AK4g8BBLcGQQDIB00PAwuxDHUAXApzCMULIQKzD3EFkwweB2QOLARtDaIFLg9qAiMOigSbD2EG4QmbDvoEGw0YCWUDigF3B/kA7Qv7D7cKYgTwCIgDhA8EAAMMUwonAoEMewXmBlMBsAQiDyoEWAvSBZoAWAyPAp4NIgu0CNIAtwclDawJyguoDi0FgAJhAfMF+gI4DO4D3AafCS8EXQiLAmEL+AXRCPsKZwOIB+8M+QU3CB4CZgwaAdUFRwjzA5ELJw5uBb8MVgngAisFYgCYDksM6AYyC8MH7A1QA30OHQiLD4YDUQ2mCPIL6gBJCIEOVQlVD8AH7gmVAY8Elg5OBiAC0g3kAqMKdwY/DSQIGQoLDmgHOw+kAKsNSgwDAaAOyATuAcEPuQCJDHwBxAn+ArQLXAlWBOYNNAvhDxQAqwcVAuYJWw/pBVwNQAqYByUGEwKyDUsBCATQBQoJcgE/C1YAWwn4CvYBEgf4DRkDCgW8Bv8B4wPXBbAPXww6CX0LPwVMBxgBoQilA5sL8A5nBOEIlAF8Be4K4QI5BkMJjwqKB08NpgnVB6AEngr9Bo8OXwBDDVkHZAPaCGkCpgaZDMgKogSBAHQIogFjDjwDggvUCd8EwwgRDzIK+ww9BSwHyw3bBAsDzg6hBdsJ1gyMAXwKRg2TC2EAAgi8AgkEiQBID0YEqgzGD44JKQIVBgwAzgx8A78JlQ4gCJYEfg8uA2AB+AumA14G2g52DdUDzQXNCgwFNw/wAJsKfg14BGYOvgItB8ELtgOkBo0M/ggeAaEPlAK0DJQGcwBQAucOpANyCpEGZQz+B7oA0gOfC5oIGA9cBOUITA4wCrMGhg1lCnoIoQFtBucEzwD9DZ0HaAqxD4oLgQbIATQNUQBWC8sGRg5rBTgAMwthAkUI2ADVD4wILQKFBiYM7wejBbcJtgC5CNIOeQ2qCXcPPAROBRIMEwj7BZUKNQNqCzII/wvgCP8A/Q9VAiYJSQ1RDwAGAAB5BwYDYgamDH8B2w6NBVYCLAzfCb8N8QfPCncMQwNDBYICZwimBCIMGwcBCdYNDwT0CbIIig/5DBsFYgnVC6gCkQziCTIEWg6yAQgDfw9RC4IG9QT2AvUBBgtDABkHwQ7UA54AZQ5lB7cPPQTUBZECzQwwBSELOwS4BigCvQraBB8OFwsAASwFuweeA2gLegcVD1YFdwuDAhwEAgmGDt0GqA3RAOoOlwNrCtQCmgWtAZ4MvQJ4Bz0KywFvBjcOlQSLB84NMADvChoJFQdjDEAEnAHxDB8JJgbMBxAOzgkXAvUKkg1OCfMEEwFzDYEJIg5wB+QJZwB1DssLogklCFEMpwITCekP8ws3AjkNfAk5ABoDMAkrAY4PHgZ5AEQL5gFwCeUK4AV9DRABZg/WC+YH7g6KBioBKwSuDh8LHgNWCocBZwXKBgQPnQNrDe4AYwgsCjAPjgsSATwMRQMfDVIGbghrBFQCMAxSCiMCaga7A6wBNg+LCK4FkQGsA5UPLQFpDekGigMhCigIPQ9vBIsGdA55A/sLSQciDSIIRA9mBNIMMgPdCIkH2QRJCSIGpgCLCg4FlQ3ECxgIiAAhB/UMkQ+eCNkLhAL+BHgK5AUWDhIDgQd6BfgDxA/OCCcFXAE/D6UM1wadBWQIlwyyDroK0wvaBusCYAznDTwG3QdUBP0JWQWMAAkOuQVzAYYK6gxRCOkNYQRjCvYEdgEECq8Fxwc0APgPWgzWAfEKhw53A08M0whIA34J0wVQD9AERQmwA7gAIwrJDBsI8Q9KAqgLywQcAFMOqwrwBrkCTQq/C8YDEgCQCm8P2gChBLAHPQFoBawNewSNCioJSQC6DAkLTwLhDsAISwsEBCkH3QvyAPQFsAlYAPkO2wIXDBsONAKgDXsLJATOAsAGYQ1KBE8IMALdDw4A+w1IAm4MuAGWC2MGoQ2tBOQBKAaCABIJ2AbbDPIJswgBAogNkwDEDjwHYwkTDp4HXAPRDQIKlgPNDwsJlQDlBxEChQ5dAycHJQ4BBhkMTQeiAqYNaQnwAr0PLALlBmMNRAhkBugIoQMOB30JJAYQCgwOmQhrAMoJ1AzOBm8FsgqfB2wESQpLCCEO1gKnB9YObQlIDS0LSA7RAzwP1QIFBv4LjQRfCNwMzgV/AqkEnQv5AQAJwAszBnkCYgoFDSEP8AV/C3YIvwTMADwJhQEcBVIPGABhDA0FnAgHC1UDRAWLCz4Bcw/SCpYAow6xBDMB1wszBZAP6gWPAYMLpw7ZA/0MZgYTD68AIAXKCgYBqwveA+oG8QI4BTkBmQdGC9UAjw+IBvcKkgM2AfkPNAqtBggNgAVXACoOdAznBusDlwLMCR8B7Q7tDK0KzA+AAwENxwnpB1cGRw7dA98OtQBXCpwCuwymBU4EJw2CCKYCFg9zBxwC3gprA/QNwgfrAJkJcwLCC60DrQnPBs8P1AiGBZ0BbQ9YCFUKfwxmCSkEBw30ByADQw5LCRgMIwiFDagAFAQKD2kHoghZAegEbAuMB4cMOgX6BvwB8QN/BggIOgvEAUIEtgr+AF0HOwyQDfYItg5GB5sJDAKmC30GggrHDC4J+QMCDTYILgr9At0EkQ14CEEBdAdODTsDSAxDAl0OxgnoCzcAwg24BcUBbg74BEQCFwozAFgE+QYWAikFzwjjCm8CRgoNA4MPggmxDT0Abg8QA94IBQwRCskNGQGXDsgFigzADUADiAnoBfUH9ATtAyoAww0sCNIPFQHAA4sFFwCoBoIOvAB6BjMPMQsqBrYPKAVsDt8KJwCqBJUHNQY3DSYEPwekAh8PoAbFCo0I8AvKDsQFvAyYCg8OQQNXD1sMBwZfDT4FHAt9A/oFgQh+BJIKRA67BVoAnwSHCSQDGAdAAmoI8g+iC3oCOAGUD2IMUAZLCjED0QSUBw4OeQtlD6kJrws8BU0MGgIvCU4AHwwdCtMBCQb0CP4NKwteA8oADglABU0LawiZA24Amw3EBngBzQikD/wAEwarCT0H5gAuCLQBWw7WBgIBqw70C54BUw1LAt8HiA/DDIAIKAxMDwkKdAWrAYYEFw7sCmEJhgJ+C7UBoQ43DO8J+QIXCIgBcQRmAsgI5gNsDUgHkgQXA+AHOQS1DD4PpAFNCGgMmg99CnkOAQELDbwJ5A9/BVMDjAvCBHsHwgMPDN0BZw59BFQLiwkLBIQM/AipAlYHFQqxBtMEUwuDA70GTAH3BBELnwAmDTMHKwp+Bn8DXwWmBzIOpwh+BfcGsAAdDcwFtQp7DXUH6w/pCf0AXA6oCvQMvg5vCeUCowYhBeoJcgKHBH8HLQMaDAYHwAQ1AtQH9glmDX4C8AraDYoIegqQBaQM7gK5DxUApQe/CikNVwT2D3oAdQmSDq8BGgrjDqMCeQafAw0JDg9AAKgMQQ/pABINtwNsAB0LGwRJD78IfQL6DnIGKQGvDKsF4gJBCPIFXQIPB80ABAycCn0Abg38BhEOgAG+CMIF0gGcDj0LrQwMAVkPNwlTAEIGwAKCD44A7QagCIwNaAbgBCcPLgHeBbELbwMhCIMM6wW2BzYNiQsFCC0OIgUlC+0ChghbC/IGJwobBvMOdAmfDPIBTAq7BPoLaAODCDQEewryDggMdwGgD14LXgXKDYMH/g8iBIgLpQXdClgPDwrGDeID4whNBmoEWwdXBXMOhgxdBLgHTQ3fA1oKjAK1CwUC4AksA5AIZw2WCv4BDwXqDREADgQkCdsAPww/AmEHWQ04BEwCiA6xAeYLuQS0B0wDQwacDSYHTAC+CbMOtwuAAFEGBgnSBPoJ6APGCGMBUgMnCTgCNQgXAQYNlwTWAK8H1goHAAMPVwI1DEIDTAjrCVUBswt2Ce8BBQ9mBRIIHg5eDO8Geg7QAGkGKQ/OC9cCbQqiBqMP2AQzCrEORwHzCTIGtQ0BCD0JCQNkDScB3A90C28BfA77B0ENQgJjBY4HuQ1EAzANBQAdDpAG5A7ADP4FJAyADrQJmAOXBqcMEQP8BX8NXAgfCv8NGwvtAS8PAgcuBYsORQY0DHQAwwqTBI4BWgliBfoD2glsB0UE8wi4DtUBlgx7AvgGqgXxCNoPtQSBCgoALwUXD6sGtAqsCFEFngm2AscF+gq9A1kJqQ8JAikLvgbRBx0M1wHYCVoEfwo2AO4GyQL+DmEIawmZD3ABCgzNA6kFmQCYBtQEVQ2BA7sKCwGvCAoEUAnbD6EHogPfDOcKpw/AAZoNlwBdC5UFSAjmCpsDvg2VC9oDsgAQDJMDtgwuBw8LPQJ5BKIA+AzJAwcMTw8cAdIGkAzZABMKBQXJDg4DjgpJBZMCrgdfD4IFmQ0sCxUFjQCuC3AEagqCBwAC2A9/CcsH5QviAGAJrAz0AuENKwcuDVABNwa7Dk8AEAgYAwIMlggPBhYNSQM1ARUOhgmXByYC+gzGB4QGhQl1D2gBOg1sCQIOlgfMDsgG4ghpBAEKMA4qBToIDQ2oAx0JPAHQD6sItw1zC1EB7AMcCM0BBgpdDVoC7AYUDgYFOw2QC90CbQ5cAnkPWgbaBwwPCQUuAkMLRgMUDLgJIwUGDtAG4gSZDjwC4wnmDyAHpARwAHEP/QQ7CowO6AF4BQwIjgQ0AzYG3guFA3UKcAIZAFANUQeNAW4LCgM+BgAOmgsLBoAMaACJBkoD8wwrCQYMjA9QB8YF6Q61A0IJZgBiCFsGNgTACvIIiAXWAzcLqQD9CEEKoAWzDZQI8wGXC5ICOwnOAPwKhQdfBKMLDAlCDDsGDAt0AY4IHQOnC70AQwxrDtUIZQC4D6kB4QW9DC4LjgXlDwAEpQgcD0IAIwfKATAEuQczDp4ELwrIDhgGxgDEBCIDJwxACJkBdQu/Dk4KWgGUDGsHKwADDjIMzwEEB3sMhw8CAOMGEQRrD0wGNQ1dCokP4APiDSYAvAWxAnsO6gMUDdEGKA/3BZ0NwQlsAqwKOAdtC88E0AmVCP0O2AfNAnEJ/AtGAnMKcAxoCWkPRwqNAkkLBwnRAW4HsgJ3ClEOegkbAIUKBA0SBncErgJDDzYFeg1sAxIKLwi4BIoOwwPDAvAHYA7tCuUAtQecA0MB9wdBBnkMtQgSD0gBUQorCOYCXwkxAB4LEgTMBpgPpAXxAf4MtgbgDfUDLwG9BFIOwwCZBrQN3AQEBlkDGgjwDJ4FCAFFD7IMcwWpC2wIRA3xBmQE7Q+KAuoHrw0RB/8I/wr6AXgGyA93AgwNuAoKBucJ2gu6Aa4E0wnLDiMLNwX9CwED6gGMCgAHOA3HBLcB9Q3nC94EVw72B24DqQxuBHIJCA/fAL8COgzqCt4GPAr2DDcEpAeoAdUOowBwC2gEaA6uBgoIygNEALwPBwROAWsCXQyRBeUJvgDbC7MD9wBfDvoHyAsQBRcJyABgB4sBgA1QBdcIlQwUBrgCcA24CAEPswmUDdYFVgPPC5EJvg8cBoAHEAI1CiwBQgvvDUgAMAiPA34KrAefBaYPNgKRCPwC2woxDn4I+wlMDW8H2gFNCd4CIAyJCtQNqAfjBTUL0A7bCEoHRQ7jBE8Jng/FBRwKWQSHAMgNxwY7C8YOsQgoBOgPTgIBDqoAMQeBBIEBnAZgALcEew8HAbMHUwWrAKEK5QObDDkP3AjYAREG+AlkDEoGQQ7jDC0JcQC5C10FUw8vAB8G7gvvAiEE7AX6D9UKpA3UAM4EXgkOAsYMoAklBQUDMgFfCx4N5wINCGsMIQNSDYkJ8gJLD8YEtAK8C3IArwYmCEcLlQlvDjMMHgp0A8QMbwhAC1IJHA71Ag4MqQjXDdkCpQYCBd4OhgcEA/APFgHyBMcBHgSJDkAHlANyDJQJowR+AUYPzAgtDD8BXAV7A48IVga9Dk8DxgYFAW8NogpsD1UEjQZHAA0LggGmDlkGkgdHDCUB3gk/Bi8OYAoODRMDjAXpA9AHgQLKDxkLDAdJDh8CSQTPDLUG5g73AYMF1QmRAMYLeAKkCokESgsICVQH5Av5CQMGyQjoDfQBFAilDgUH5Ao5AvwNIAo+B+AOCQ2TAeMLOQp8D4UIowMhBjEIKwIqCgkPEwc0BSAJWwLpCrUFzgNCDdMH4wG0BBkJNwFgD7sLHwA7Bd8I2gXjAMsD4wcXBrMKLAAlBDYHlAurD2UIGA1RCQoOXQGZBSENzwJiD4QDZQ37AIQKcAZmC94A2QwBBeIHRwb7Aw0AIgk5C18HZQVbAJkEcQtADnwAUAzYDaoIkQNyDekLFgTqDxAA7Q2XCA4LOQOlDysM3waWDTEKZQafDrAMnwHxDe0JMg8JDGUB/w+9CCUKqQ34AE0D9AYfBAgAAAhTDNkGaQ5dAEoIOAs+As0EyQ+ZAkQExA0vA+wJpwBiCxsPmAztBGgCtAOEDlsN3gfeAagJTgeyBOEKLwbfAWUJwgA+CJoMNwqrBPEOVgHnBa8JRgCaA1QI0AFXA4MJCwhBBIEL0wJkBRUJPg3VBI4CiAzzBxoF+QpPDh0GFAqAD5UDOgKkCcsKYQX+BlQMCQl9B50MWAm0BXEItQ9sDNAChAjnAV8KxQ9aCLoJLgYPA5IMnAXFDikDSQGvD/AEVg7zCrAFJQKfBvwHzAK+CzUHdQ1gBVAL6w77BOsNEwuVAtsGGQ2JCFIAPAs/A6oHkA5nBtkBIA/6CLMCvgz7AcMFjwu+B1IE3A44A7gNyQC3DkwFNQAaD9gKIwEaB20EjwWKDQgH8QUvDcEAFgx6AXkKqA/bA5gLBwgADc0GDQxRA14HBg/HA44NDwE4CewMGQQ0D50CLAl1DM4HhQDvBY0P7AB+DoAECQf4Dv8FAAq0ACQLrgM9DDsBkQp6BI0NxwhNDkUBwQw6Bq4BigktBLwK3wLrC5YGGAQ5Dg8CdgqODo8JNAGkCwMDhAdYBd8NxQjTBo8ANQlNAvwJOwC3CGYKWAHVDI0JTwuXDxgFWQqlAD0IpwohAckGSwRADRAJ4guBBaUJzAptAoMNyQEVDJEE5A2wCK0F1gepDjcHWwXEACQK6wT0Cp0InQ8BDNkHIAZ3DTsIsAEbCYALEA1VCEUAjgM4D4UEDwmsDv8DbwtlAgcFcQ5qDbcFRw+YBCgOdAJVBowEYwDKB18D4gY7Dh0CVAYEDqsD8w/GAcYKcQJyB2ADfQHTDNsHJwR4CXQPJQfcAkMKkw/yA4QAqgtxA+MPqQatApMNLQAwB1MCPg5UAbkJ6gTCDmoD4QaJAuUFOQw7B6oKVw3wASIKUAAtDxYImgpkAUMHIAugA1cMxQf+Cs4PdwgIDqcFzgFADG0InQR6C6MMfQUDClkIPA6aBPQOWQzECNcPSwWEC/MAmAh3BSAAIA0UArkG0Ay9CSoCggwECLwO9gNyBaUKjQPKBHwL5w/LAG8MQgrbDdYEDQ8+CSICMQUpCDAGiwxYB8sFKw1eBAsMFAPZCMUAkgabATUFfgy6AscLyAkPD5MK8wK6DhQJWQCHB8sCrAvABQYA0Ql2Bv4DrAAdBywOcwN2DK0O+AeGCzMJPw6CBGAIFgZKCm4BkgvvCI8Mfw5uCRcN8wYcA8sICAYHApoHoAAUC9wD2AzuD5gADQ66AxoL0gKjAXkJ4A9qBfcM9g7DCYkNWwMoCbQGeQHwAxkGgwAVDcIGSQJDBIIN7A5qAdcM3AdxDbsBNgulDT8KCgJuBscKaQEuBEsGPQNeARULKg/QDf8EhwMBB7cADQbbAS0IeACYBewHhw2+CogEhQ+SCJgNZgF1BmQLSASdCSYBfQ9bCFgOXAYTAD8IfALRCgMEHwhZDi4ATg/UCtwNDghXCUIFQQtcD7UJCgsOBikJuQOwCqECJA+WBXUIUwRWD0AJ5AT5DegJ1A9JDHkFTwc8AAQJAAv1DiQN1wmtD/cCPgvoDgUKLwIdDwsAzQsnA9wJhAXBB0QKyAJ8CBMMAwf5BDYKXAzPA5kLKw6sBhMFUgGwC8kFWApyBJsHoQwiAcAPYgOlAfkH6QTkADADQge7D+EECwddCSYD6wxVAKAHGwM9DdUGoAKbAEYIowlFDQcDuwboACcIGwLFBOELZwcZBZcN5ANEDAMFRgl8BsIM+gC0DkcCMw1yDk8FBw+IAqcNOgNAAWoHCgoLAkcJfAyyDzQHkAIoDeUBawbsApIF4AsICikOaQyyBksNkQ6FC5QAVQz6DQoB8QtIBogKGA4bDLkBfQhOC+EMFAXZDjME3ws=');
    return Float32Array.from({length:4096},(_,i)=>(raw.charCodeAt(i*2)+256*raw.charCodeAt(i*2+1)+.5)/4096-.5);
  })();
  const sinc=x=>Math.abs(x)<1e-8?1:Math.sin(Math.PI*x)/(Math.PI*x);
  function weights(source,target){
    const ratio=source/target,k=Math.max(1,ratio),radius=3*k;
    return Array.from({length:target},(_,i)=>{
      const center=(i+.5)*ratio-.5, pairs=[];let sum=0;
      for(let j=Math.ceil(center-radius);j<=Math.floor(center+radius);j++){
        const d=(j-center)/k,w=sinc(d)*sinc(d/3);if(!w)continue;
        pairs.push([clamp(j,0,source-1),w]);sum+=w;
      }
      return pairs.map(([index,w])=>[index,w/sum]);
    });
  }
  function* lanczosSteps(rgba,sw,sh,dw,dh,canceled=()=>false){
    if(!Number.isInteger(sw)||!Number.isInteger(sh)||sw<1||sh<1||sw*sh>8000000||rgba?.length!==sw*sh*4||dw<1||dh<1||dw*dh>1000000)throw new Error('无效的重采样尺寸');
    if(sw===dw&&sh===dh)return rgba;
    const wx=weights(sw,dw),wy=weights(sh,dh),tmp=new Float32Array(dw*sh*3),out=new Uint8ClampedArray(dw*dh*4);
    for(let y=0;y<sh;y++){
      if(canceled())throw canceledError();
      for(let x=0;x<dw;x++){
        let r=0,g=0,b=0;
        for(const [sx,w] of wx[x]){const j=(y*sw+sx)*4,a=rgba[j+3]/255;r+=w*(linear[rgba[j]]*a+1-a);g+=w*(linear[rgba[j+1]]*a+1-a);b+=w*(linear[rgba[j+2]]*a+1-a);}
        const j=(y*dw+x)*3;tmp[j]=r;tmp[j+1]=g;tmp[j+2]=b;
      }
      if((y&31)===31)yield .6*(y+1)/sh;
    }
    for(let y=0;y<dh;y++){
      if(canceled())throw canceledError();
      for(let x=0;x<dw;x++){
        let r=0,g=0,b=0;
        for(const [sy,w] of wy[y]){const j=(sy*dw+x)*3;r+=w*tmp[j];g+=w*tmp[j+1];b+=w*tmp[j+2];}
        const j=(y*dw+x)*4;out[j]=TO_SRGB[Math.round(clamp(r,0,1)*4096)];out[j+1]=TO_SRGB[Math.round(clamp(g,0,1)*4096)];out[j+2]=TO_SRGB[Math.round(clamp(b,0,1)*4096)];out[j+3]=255;
      }
      if((y&31)===31)yield .6+.4*(y+1)/dh;
    }
    return out;
  }
  function resizeLinear(rgba,sw,sh,dw,dh){let it=lanczosSteps(rgba,sw,sh,dw,dh),s;do{s=it.next();}while(!s.done);return s.value;}
  function isGraphic(rgba,width,height){
    const colors=new Set();let edges=0,compared=0;
    for(let y=0;y<height;y+=3)for(let x=0;x<width;x+=3){const i=(y*width+x)*4;colors.add((rgba[i]>>3)*1024+(rgba[i+1]>>3)*32+(rgba[i+2]>>3));
      if(colors.size>80)return false;
      if(x+1<width){let j=i+4;edges+=Math.max(Math.abs(rgba[i]-rgba[j]),Math.abs(rgba[i+1]-rgba[j+1]),Math.abs(rgba[i+2]-rgba[j+2]))>55;compared++;}
      if(y+1<height){let j=i+width*4;edges+=Math.max(Math.abs(rgba[i]-rgba[j]),Math.abs(rgba[i+1]-rgba[j+1]),Math.abs(rgba[i+2]-rgba[j+2]))>55;compared++;}
    }
    return colors.size<=80&&edges/Math.max(1,compared)>.018;
  }

  // 相机取样的暂定设备色板；不是仪器反射率。旧色板保留供回退和经典模式。
  const MEASURED_COLORS=Object.freeze(["#201d2b","#aab4bb","#baaf2c","#822a26","#224687","#375d4d"]);
  const MIX_STEPS=Object.freeze([0,.125,.3125,.4375,.5625,.6875,.875,1]);
  // B阶梯按各行端点拟合有效覆盖率；C矩阵仅采用对称性足够的色对。保守正则化，不推断电压波形。
  const MEASURED_CURVES=Object.freeze({"0,1":[0.0,0.0702,0.194,0.2877,0.4217,0.5737,0.8275,1.0],"0,2":[0.0,0.0846,0.2386,0.3809,0.5368,0.6794,0.8966,1.0],"2,1":[0.0,0.0715,0.1969,0.2992,0.4291,0.59,0.8248,1.0],"3,1":[0.0,0.071,0.1772,0.2531,0.3918,0.5419,0.8035,1.0],"4,1":[0.0,0.089,0.2158,0.3181,0.4387,0.5672,0.833,1.0],"5,1":[0.0,0.1148,0.2834,0.3994,0.5267,0.6393,0.8686,1.0],"2,3":[0.0,0.0,0.1389,0.3354,0.5159,0.6961,0.8793,1.0],"4,5":[0.0,0.0,0.2254,0.4539,0.6269,0.7233,0.9063,1.0],"0,3":[0.0,0.1119,0.2798,0.3918,0.5168,0.6548,0.8619,1.0],"0,4":[0.0,0.1134,0.2835,0.3969,0.5219,0.6585,0.8634,1.0],"3,4":[0.0,0.1147,0.2867,0.4014,0.5264,0.6617,0.8647,1.0],"3,5":[0.0,0.1295,0.3238,0.4533,0.5783,0.6988,0.8795,1.0]});
  const PHOTO_MODES=Object.freeze({
    standard:{tone:.48,wL:1,wC:1.25,edge:.60,sharpness:.18,vivid:1,protect:.65,noise:.08},
    fine:{tone:.42,wL:1,wC:1.4,edge:.60,sharpness:.30,vivid:1,protect:.75,noise:.08},
    art:{tone:.35,wL:.85,wC:1.9,edge:.72,sharpness:.18,vivid:1.03,protect:1,noise:.06},
    sharp:{tone:.42,wL:.95,wC:1.55,edge:.78,sharpness:.60,vivid:1,protect:.85,noise:.07},
    portrait:{tone:.60,wL:1.1,wC:1.2,edge:.50,sharpness:.12,vivid:.96,protect:.50,noise:.06},
    vivid:{tone:.35,wL:.85,wC:1.95,edge:.70,sharpness:.23,vivid:1.10,protect:.95,noise:.06},
    text:{tone:0,wL:1,wC:1.6,edge:1,sharpness:0,vivid:1,protect:1,noise:0}
  });
  function effectiveMix(a,b,t,measured=true){
    let curve=measured?MEASURED_CURVES[a+','+b]:null,reverse=false;
    if(!curve&&measured){curve=MEASURED_CURVES[b+','+a];reverse=!!curve;}
    if(!curve)return t;
    let x=reverse?1-t:t,k=0;while(k<6&&x>MIX_STEPS[k+1])k++;
    const f=curve[k]+(curve[k+1]-curve[k])*(x-MIX_STEPS[k])/(MIX_STEPS[k+1]-MIX_STEPS[k]);
    return reverse?1-f:f;
  }
  let recipeCache;
  function recipesFor(inks,mode,measured,n){
    const key=inks.map(i=>i.css).join(',')+'|'+JSON.stringify(mode)+'|'+measured+'|'+n;
    if(recipeCache?.key===key)return recipeCache;
    const recipes=[],pure=inks.map(i=>toLab(...i.lin));
    for(let a=0;a<6;a++)for(let b=a;b<6;b++){
      if(a===b){recipes.push({a,b,t:0,lab:pure[a]});continue;}
      for(let k=1;k<32;k++){
        const t=k/32,f=effectiveMix(a,b,t,measured),rgb=inks[a].lin.map((v,c)=>((1-f)*v**(1/n)+f*inks[b].lin[c]**(1/n))**n);
        recipes.push({a,b,t,lab:toLab(...rgb),linearLab:toLab(...inks[a].lin.map((v,c)=>(1-t)*v+t*inks[b].lin[c]))});
      }
    }
    // 粉紫、肤色、青色和暗部的有限三墨色配方；三色响应由实拍双墨曲线推算，尚非实测。
    if(!mode.old)for(const [a,b,c] of [[1,3,4],[1,2,3],[1,4,5],[1,2,5],[0,3,4],[0,4,5],[0,2,3],[0,2,5]]){
      for(let i=1;i<8;i++)for(let j=1;j<8-i;j++){
        const w=[i/8,j/8,(8-i-j)/8],ix=[a,b,c],rgb=[0,0,0];
        for(const [u,v] of [[0,1],[0,2],[1,2]]){
          const sum=w[u]+w[v],f=effectiveMix(ix[u],ix[v],w[v]/sum,measured);
          for(let z=0;z<3;z++)rgb[z]+=sum*.5*((1-f)*inks[ix[u]].lin[z]**(1/n)+f*inks[ix[v]].lin[z]**(1/n))**n;
        }
        recipes.push({a,b,c,t:w[1],weights:w,lab:toLab(...rgb),linearLab:toLab(...rgb.map((_,z)=>w.reduce((acc,t,k)=>acc+t*inks[ix[k]].lin[z],0)))});
      }
    }
    // 缓存配方属性，避免建表中重复计算。
    const size=32,table=new Uint16Array(size**3),second=new Uint16Array(size**3);
    for(const r of recipes){
      const fraction=k=>r.weights?r.weights[[r.a,r.b,r.c].indexOf(k)]||0:(r.a===k?1-r.t:r.b===k?r.t:0);
      r.white=fraction(1);r.black=fraction(0);r.yellow=fraction(2);r.red=fraction(3);r.blue=fraction(4);r.green=fraction(5);r.chroma=Math.hypot(r.lab[1],r.lab[2]);if(r.linearLab){r.pastelLab=r.lab.map((v,i)=>v*.45+r.linearLab[i]*.55);r.pastelChroma=Math.hypot(r.pastelLab[1],r.pastelLab[2]);}
    }
    const distance=(l,A,B,r)=>{
      const C=Math.hypot(A,B),purple=!mode.old&&A>.025&&B<-.015;
      // 三墨色的空间响应未经仪器标定；对粉紫色采用更保守的线性/双墨模型折衷。
      const q=purple&&r.linearLab?r.pastelLab:r.lab,Q=purple&&r.linearLab?r.pastelChroma:r.chroma;
      const chroma=clamp((C-.035)/.12,0,1),white=r.white,black=r.black;
      let d=mode.wL*(l-q[0])**2+mode.wC*((A-q[1])**2+(B-q[2])**2);
      // 仅惩罚饱和色的非必要白点，深彩色仍允许适量黑点。
      const warm=B>.045&&A>-.09,green=A<-.045&&B>-.045;
      // 保留浅粉/淡紫的白墨成分；只对强暖色、绿色增加抑白，避免人物肤色被压成红棕。
      d+=mode.protect*chroma*(white*(mode.old?.035:(purple?.009:.035))+black*.009*clamp((l-.25)/.35,0,1));
      if(!mode.old&&r.weights)d+=purple?.0002:.002; // 同等色差优先更少墨色，降低颗粒。
      if(C>.045&&Q>.02)d+=mode.protect*chroma*.025*(1-clamp((A*q[1]+B*q[2])/(C*Q),-1,1));
      if(mode.daily){
        // Mint/pastel green: penalize yellow-only and favor true green/white/blue.
        if(A<-.018&&B>-.055&&B<.08&&l>.48)d+=.045*r.yellow*Math.min(1,-A/.06)+.018*r.red;
        // Brown / orange: preserve yellow + red shading rather than one solid red ink.
        if(A>.025&&B>.025&&l<.64)d+=.012*r.red*r.red+.004*r.white;
      }
      return d;
    };
    // 按感知空间L,a,b建表，不把相机 RGB 当目标显示空间。
    for(let l=0;l<size;l++)for(let a=0;a<size;a++)for(let b=0;b<size;b++){
      const L=l/31,A=a/31*.8-.4,B=b/31*.8-.4;let d=Infinity,d2=Infinity,k=0,k2=0;
      for(let i=0;i<recipes.length;i++){const v=distance(L,A,B,recipes[i]);if(v<d){d2=d;k2=k;d=v;k=i;}else if(v<d2){d2=v;k2=i;}}
      const j=(l*32+a)*32+b;table[j]=k;second[j]=k2;
    }
    return recipeCache={key,recipes,pure,table,second,distance};
  }
  function* quantizeMeasured(rgba,o){
    const {width,height}=logicalSize(),size=width*height;if(rgba?.length!==size*4)throw new Error('裁剪图尺寸必须匹配屏幕');
    const colors=Array.isArray(o.colors)&&o.colors.length===6&&o.colors.every(c=>/^#[0-9a-f]{6}$/i.test(c))?o.colors:MEASURED_COLORS;
    const inks=buildPalette(colors),measured=colors.every((v,i)=>v.toLowerCase()===MEASURED_COLORS[i]);
    const base=PHOTO_MODES[o.engine==='standard-old'?'standard':o.engine]||PHOTO_MODES.fine,mode={...base,old:o.engine==='standard-old'};
    for(const k of ['tone','wL','wC','edge','sharpness','vivid','noise'])if(o[k]!=null&&o[k]!==''&&Number.isFinite(Number(o[k])))mode[k]=clamp(Number(o[k]),k==='wL'||k==='wC'?.1:0,k==='wL'||k==='wC'||k==='vivid'?2:k==='noise'?.25:1);
    const flat=o.engine==='text'||o.style==='flat'||(o.autoGraphic!==false&&isGraphic(rgba,width,height)),n=clamp(Number(o.dotGain??1),1,2);
    const cfg=o.adjust||{},exp=2**((cfg.exposure||0)/50),contrast=1+(cfg.contrast||0)/100,sat=1+(cfg.saturation||0)/100;
    const L=new Float32Array(size),A=new Float32Array(size),B=new Float32Array(size),ids=new Uint8Array(size),preview=new Uint8ClampedArray(size*4);
    const black=toLab(...inks[0].lin)[0],white=toLab(...inks[1].lin)[0];
    for(let y=0;y<height;y++){
      if(o.canceled?.())throw canceledError();for(let x=0;x<width;x++){
        const i=y*width+x,j=i*4,alpha=rgba[j+3]/255;let r=linear[rgba[j]]*alpha+1-alpha,g=linear[rgba[j+1]]*alpha+1-alpha,b=linear[rgba[j+2]]*alpha+1-alpha;
        const lum=luma(r,g,b),m=clamp((lum*exp-.25)*contrast+.25+(cfg.brightness||0)/220+(cfg.shadows||0)/100*.45*(1-lum)**2+(cfg.highlights||0)/100*.45*lum*lum,0,1);
        const q=toLab(clamp(m+(r-lum)*sat,0,1),clamp(m+(g-lum)*sat,0,1),clamp(m+(b-lum)*sat,0,1));
        // 亮度软压缩到面板范围；保留高饱和色相，不把高亮黄直接推入白色。
        L[i]=flat?q[0]:q[0]+mode.tone*(black+(white-black)*q[0]-q[0]);A[i]=o.gray?0:q[1]*mode.vivid;B[i]=o.gray?0:q[2]*mode.vivid;
      }if((y&31)===31)yield .2*(y+1)/height;
    }
    const model=flat?{pure:inks.map(i=>toLab(...i.lin))}:recipesFor(inks,mode,measured,measured?1:n);const {recipes,pure,table,second,distance}=model;
    const at=(x,y)=>L[clamp(y,0,height-1)*width+clamp(x,0,width-1)];
    for(let y=0;y<height;y++){
      if(o.canceled?.())throw canceledError();for(let x=0;x<width;x++){
        const i=y*width+x,l=L[i],a=A[i],b=B[i],left=at(x-1,y),right=at(x+1,y),up=at(x,y-1),down=at(x,y+1),grad=Math.hypot(right-left,down-up);
        const target=flat?l:clamp(l+clamp((l-(left+right+up+down)*.25)*mode.sharpness,-.035,.035),0,1);
        const neutral=o.gray||Math.hypot(a,b)<.018;let chosen=0;
        const j=i*4,r0=rgba[j],g0=rgba[j+1],b0=rgba[j+2],range=Math.max(r0,g0,b0)-Math.min(r0,g0,b0);
        const unadjusted=!(cfg.exposure||cfg.brightness||cfg.contrast||cfg.highlights||cfg.shadows||cfg.saturation);
        // 保护原始纯白文字、近黑边框，不对其引入彩色或黑白噪点；保留手动曝光控制。
        if(!mode.old&&unadjusted&&range<=15&&Math.min(r0,g0,b0)>=238){chosen=1;}
        else if(!mode.old&&unadjusted&&range<=14&&Math.max(r0,g0,b0)<=24&&rgba[j+3]===255){chosen=0;}
        else if(flat){let best=Infinity;for(let k=0;k<(neutral?2:6);k++){const q=pure[k],d=(target-q[0])**2+mode.wC*((a-q[1])**2+(b-q[2])**2);if(d<best){best=d;chosen=k;}}}
        else if(neutral){ // 中性区域专用黑白响应，避免蓝紫/青色杂点。
          const f=clamp((target-black)/(white-black||1),0,1);const q=fromLab(black+(white-black)*f,0,0);const targetY=luma(...q),dY=inks[1].luminance-inks[0].luminance;let t=clamp((targetY-inks[0].luminance)/(dY||1),0,1),lo=0,hi=1;
          for(let k=0;k<10;k++){const m=(lo+hi)/2,f=effectiveMix(0,1,m,measured);
            const yn=measured?f:(((1-f)*inks[0].luminance**(1/n)+f*inks[1].luminance**(1/n))**n-inks[0].luminance)/(dY||1);if(yn<t)lo=m;else hi=m;}
          let duty=(lo+hi)/2;const amount=clamp(Number(o.strength??100)/100,0,1);duty=(duty<.5?0:1)+(duty-(duty<.5?0:1))*amount;
          chosen=threshold[(y&63)*64+(x&63)]+.5<duty?1:0;
        }else{
          const u=[clamp(Math.round(target*31),0,31),clamp(Math.round((a+.4)/.8*31),0,31),clamp(Math.round((b+.4)/.8*31),0,31)],idx=(u[0]*32+u[1])*32+u[2];
          let best=Infinity,recipe=recipes[table[idx]];const candidates=[table[idx],second[idx]];
          // 邻近格补充候选，减小32³查表边界的色阶突变。
          for(const [axis,stride] of [[0,1024],[1,32],[2,1]])for(const sign of [-1,1])if(u[axis]+sign>=0&&u[axis]+sign<32)candidates.push(table[idx+sign*stride]);
          for(const k of candidates){for(let j=Math.max(0,k-1);j<=Math.min(recipes.length-1,k+1);j++){const r=recipes[j],d=distance(target,a,b,r);if(d<best){best=d;recipe=r;}}}
          let t=recipe.t;
          // 边缘减少点阵覆盖扰动。强度0代表纯色近邻；默认100保留配比。
          const mix=clamp(Number(o.strength??100)/100,0,1),edge=clamp(grad/.25,0,1)*mode.edge;
          t=(t<.5?0:1)+(t-(t<.5?0:1))*mix;
          const rank=threshold[(y&63)*64+(x&63)]+.5;
          const jitter=(threshold[((y+19)&63)*64+((x+37)&63)])*mode.noise*(1-edge);
          if(recipe.weights){
            // 三色共享同一阈值，不使用独立随机判断；累计概率保证每种墨色覆盖率。
            const w=recipe.weights.slice();let dominant=0;for(let k=1;k<3;k++)if(w[k]>w[dominant])dominant=k;
            const m=mix*(1-edge*.16);for(let k=0;k<3;k++)w[k]=w[k]*m+(k===dominant?1-m:0);
            chosen=rank<w[0]?recipe.a:rank<w[0]+w[1]?recipe.b:recipe.c;
          }else{
            if(!mode.old){ // 接近纯墨时取消少量随机扰动；减轻平坦色块上的孤立墨点。
              if(t<.025)t=0;else if(t>.975)t=1;
              chosen=rank<clamp(t+(t>0&&t<1?jitter*.45:0),0,1)?recipe.b:recipe.a;
            }else chosen=rank<clamp(t+jitter,0,1)?recipe.b:recipe.a;
          }
        }
        ids[i]=inks[chosen].id;preview.set(inks[chosen].rgb,i*4);preview[i*4+3]=255;
      }if((y&15)===15)yield .2+.8*(y+1)/height;
    }return {ids,preview,graphic:flat};
  }

  function* quantizeV2(rgba,o) {
    const {width,height}=logicalSize(),size=width*height;
    if(rgba?.length!==size*4)throw new Error('裁剪图尺寸必须匹配屏幕');
    const colors=Array.isArray(o.colors)&&o.colors.length===6&&o.colors.every(c=>/^#[0-9a-f]{6}$/i.test(c))?o.colors:PANEL_COLORS;
    const inks=buildPalette(colors),labs=inks.map(i=>toLab(...i.lin)),gamut=gamutFor(inks);
    const hull=sixInkHull(o.style,inks), projected=new Float64Array(3);
    const diffusion=clamp(Number(o.strength??100),0,100)/100,cap=clamp(Number(o.errorCap??.55),.05,1);
    const input=new Float32Array(size*3),L=new Float32Array(size),labsIn=new Float32Array(size*2);
    const preset=o.engine||'fine',settings=o.adjust||{},exp=2**((settings.exposure||0)/50),contrast=1+(settings.contrast||0)/100;
    const saturation=1+(settings.saturation||0)/100,hi=(settings.highlights||0)/100,sh=(settings.shadows||0)/100;
    const typ=o.tone==='off'?0:clamp(Number(o.tone??.35),0,1), black=inks[0].luminance,white=inks[1].luminance;
    const flat=o.style==='flat'||(o.autoGraphic!==false&&isGraphic(rgba,width,height));
    const vivid=Number(o.vivid??(preset==='vivid'?1.18:1));
    for(let y=0;y<height;y++){
      if(o.canceled?.())throw canceledError();
      for(let x=0;x<width;x++){
        const i=y*width+x,k=i*4,j=i*3,a=rgba[k+3]/255;
        let r=linear[rgba[k]]*a+1-a,g=linear[rgba[k+1]]*a+1-a,b=linear[rgba[k+2]]*a+1-a,l=luma(r,g,b);
        const mapped=clamp((l*exp-.25)*contrast+.25+(settings.brightness||0)/220+sh*.45*(1-l)**2+hi*.45*l*l,0,1);
        const t=flat?mapped:mapped+typ*(black+(white-black)*mapped-mapped);
        r=clamp(t+(r-l)*saturation,0,1);g=clamp(t+(g-l)*saturation,0,1);b=clamp(t+(b-l)*saturation,0,1);
        if(o.gray)r=g=b=t;
        const lab=toLab(r,g,b);L[i]=lab[0];labsIn[i*2]=lab[1]*vivid;labsIn[i*2+1]=lab[2]*vivid;
        input[j]=r;input[j+1]=g;input[j+2]=b;
      }
      if((y&31)===31)yield .2*(y+1)/height;
    }
    const n=clamp(Number(o.dotGain??1),1,2),domain=inks.map(ink=>ink.lin.map(v=>v**(1/n))),ids=new Uint8Array(size),preview=new Uint8ClampedArray(size*4);
    const rows=Array.from({length:3},()=>new Float32Array((width+4)*3)),taps=KERNELS[o.algorithm]||KERNELS.floyd,weight=taps.reduce((s,t)=>s+t[2],0);
    const strength=clamp(Number(o.sharpness??(preset==='sharp'?.6:.35)),0,1),edge=clamp(Number(o.edge??.6),0,1),wl=clamp(Number(o.wL??1),.1,2),wc=clamp(Number(o.wC??1.5),.1,2);
    const noise=clamp(Number(o.noise??(preset==='sharp'?.10:.14)),0,.25),minDist=Array.from({length:5},(_,k)=>{
      const candidates=TETRA[k]||[0,1,2,3,4,5];let min=Infinity;for(let a=0;a<candidates.length;a++)for(let b=0;b<a;b++)min=Math.min(min,Math.hypot(...labs[candidates[a]].map((v,c)=>v-labs[candidates[b]][c])));return Number.isFinite(min)?min:0;});
    const at=(x,y)=>L[clamp(y,0,height-1)*width+clamp(x,0,width-1)];
    const all=[0,1,2,3,4,5],mono=[0,1];
    for(let y=0;y<height;y++){
      if(o.canceled?.())throw canceledError();const dir=o.serpentine!==false&&(y&1)?-1:1;
      for(let step=0;step<width;step++){
        const x=dir===1?step:width-1-step,i=y*width+x,j=i*3,e=(x+2)*3;
        const l=L[i],left=at(x-1,y),right=at(x+1,y),up=at(x,y-1),down=at(x,y+1),grad=Math.hypot(right-left,down-up);
        const blur=.36*l+.12*(left+right+up+down)+.04*(at(x-1,y-1)+at(x+1,y-1)+at(x-1,y+1)+at(x+1,y+1));
        const sharp=flat?l:clamp(l+clamp((l-blur)*strength,-.035,.035),Math.max(0,Math.min(l,left,right,up,down)-.008),Math.min(1,Math.max(l,left,right,up,down)+.008));
        let rgb=(strength||vivid!==1)&&!flat?fromLab(sharp,labsIn[i*2],labsIn[i*2+1]):[input[j],input[j+1],input[j+2]];
        rgb=rgb.map(v=>clamp(v,0,1));
        // 先投影到可实现的线性光色域，再扩散残差；灰度和纯色图形保持原路径。
        const neutral=o.gray||Math.max(...rgb)-Math.min(...rgb)<.018;
        if(!flat&&!neutral&&hull.faces.length){
          // 对有明确色相的暗色适度向可显示的同色墨靠拢，避免大面积绿色/蓝色被黑墨吞没。
          const lab=toLab(...rgb),chroma=Math.hypot(lab[1],lab[2]);
          if(chroma>.035){
            let anchor=2,similarity=-1;
            for(let k=2;k<6;k++){const q=labs[k],c=Math.hypot(q[1],q[2]);if(c<.01)continue;const cosine=(lab[1]*q[1]+lab[2]*q[2])/(chroma*c);if(cosine>similarity){similarity=cosine;anchor=k;}}
            if(similarity>.85&&lab[0]<labs[anchor][0]){const mix=.45*clamp((chroma-.035)/.055,0,1)*clamp((similarity-.85)/.15,0,1);rgb=rgb.map((v,c)=>v+(inks[anchor].lin[c]-v)*mix);}
          }
          projectSixColor(rgb[0],rgb[1],rgb[2],hull,projected);rgb=Array.from(projected,v=>clamp(v,0,1));}
        const u=rgb.map(v=>Math.round(v*31)),index=(u[0]*32+u[1])*32+u[2];
        let tetra=gamut.table[index];if(tetra<0)tetra=gamut.locate(...rgb);
        const cand=neutral?mono:flat?all:(TETRA[tetra]||all);
        const value=rgb.map((v,c)=>v**(1/n)+(flat?0:rows[0][e+c]));
        const query=toLab(...value.map(v=>clamp(v,0,1)**n));
        if(!flat&&!neutral)query[0]+=threshold[(y&63)*64+(x&63)]*noise*minDist[tetra>=0?tetra:4]/(1+grad*10);
        let best=cand[0],cost=Infinity;
        for(const k of cand){const q=labs[k],d=wl*(query[0]-q[0])**2+wc*((query[1]-q[1])**2+(query[2]-q[2])**2);if(d<cost){cost=d;best=k;}}
        ids[i]=inks[best].id;preview.set(inks[best].rgb,i*4);preview[i*4+3]=255;
        if(!flat){const keep=1-clamp(grad/.30,0,1)*edge;
          for(let c=0;c<3;c++){const err=clamp(value[c]-domain[best][c],-cap,cap)*keep*diffusion/weight;for(const [dx,dy,w] of taps)rows[dy][e+dir*dx*3+c]+=err*w;}
        }
      }
      const row=rows.shift();row.fill(0);rows.push(row);if((y&15)===15)yield .2+.8*(y+1)/height;
    }
    return {ids,preview,graphic:flat};
  }

  // 从稳定的经典结果出发，仅在源图平坦区抑制孤立的异色墨点。
  function* quantizeClean(rgba, options) {
    const {width,height}=logicalSize();
    const seed=quantizeLegacy(rgba,{...options,colors:options.colors || PANEL_COLORS});
    let progress=seed.next();
    while(!progress.done){yield progress.value*.85;progress=seed.next();}
    const result=progress.value;
    const inks=buildPalette(options.colors || PANEL_COLORS);
    const lookup=Array.from({length:7},(_,id)=>inks.find(ink=>ink.id===id));
    const original=result.ids.slice();
    for(let y=1;y<height-1;y++){
      if(options.canceled?.()) throw canceledError();
      for(let x=1;x<width-1;x++){
        const i=y*width+x, k=i*4, ink=original[i];
        const adjacent=[i-1,i+1,i-width,i+width];
        const replacement=original[adjacent[0]];
        if(ink<2||replacement<2||replacement===ink||!adjacent.every(j=>original[j]===replacement)) continue;
        if(!adjacent.every(j=>Math.max(Math.abs(rgba[j*4]-rgba[k]),
            Math.abs(rgba[j*4+1]-rgba[k+1]),Math.abs(rgba[j*4+2]-rgba[k+2]))<=7)) continue;
        const a=lookup[ink],b=lookup[replacement];
        const rgb=[linear[rgba[k]],linear[rgba[k+1]],linear[rgba[k+2]]];
        const error=(rgb, ref)=>.3*(rgb[0]-ref[0])**2+.5*(rgb[1]-ref[1])**2+.2*(rgb[2]-ref[2])**2;
        const mixed=b.lin.map((v,c)=>(v*4+a.lin[c])/5);
        if(error(rgb,b.lin)>error(rgb,mixed)) continue;
        result.ids[i]=replacement;
        result.preview.set(b.rgb,k);
      }
      if((y&15)===15) yield .85+.15*(y+1)/height;
    }
    return result;
  }

  // Proposed six-ink reflectance estimates, user-supplied initial values. Not measured on this unit.
  // BEGIN GENERATED DISPLAY THEME
  const COUNTDOWN_THEME=Object.freeze({"inkIds":[0,1,2,3,5,6],"defaultPhotoColors":["#232328","#c8c8be","#d7b900","#a5231e","#1e3c96","#236441"],"categories":[{"id":0,"name":"周末","ink":6,"lead":5,"rank":3},{"id":1,"name":"生日 / 纪念日","ink":2,"lead":30,"rank":1},{"id":2,"name":"法定假期","ink":3,"lead":30,"rank":0},{"id":3,"name":"发薪日 / 账单日","ink":5,"lead":7,"rank":2},{"id":4,"name":"自定义倒数日","ink":0,"lead":14,"rank":4}],"geometry":{"header":84,"listTop":84,"listHeight":636,"baseRow":106,"left":20,"right":460,"nameX":44,"nameY":25,"valueY":28,"dateY":59,"barY":78,"barHeight":14,"categoryWidth":10,"categoryHeight":64,"footerY":692,"titleFont":32,"nameFont":30,"smallFont":18,"valueFont":48,"unitFont":22}});
  const DEFAULT_PHOTO_COLORS=Object.freeze(COUNTDOWN_THEME.defaultPhotoColors);
  // END GENERATED DISPLAY THEME
  const DAILY_MODES=Object.freeze({standard:{gamma:.89,saturation:1.15,sharpness:.45,diffusion:.8,tone:.86,wL:1,wC:1.4,protect:.6,old:false},art:{gamma:.86,saturation:1.30,sharpness:.4,diffusion:.5,tone:.88,wL:.9,wC:1.75,protect:.8,old:false},text:{gamma:1,saturation:1,sharpness:0,diffusion:0,tone:.8,wL:1,wC:1.5,protect:0,old:false}});
  function recommendMode(rgba,width,height){
    const colors=new Set();let edge=0,flat=0,n=0,neutral=0;
    for(let y=0;y<height;y+=3)for(let x=0;x<width;x+=3){const i=(y*width+x)*4,j=(y*width+Math.min(x+2,width-1))*4,k=(Math.min(y+2,height-1)*width+x)*4;
      const r=rgba[i],g=rgba[i+1],b=rgba[i+2];colors.add((r>>4)*256+(g>>4)*16+(b>>4));neutral+=Math.max(r,g,b)-Math.min(r,g,b)<20;
      const d=Math.max(...[0,1,2].map(c=>Math.max(Math.abs(rgba[i+c]-rgba[j+c]),Math.abs(rgba[i+c]-rgba[k+c]))));edge+=d>55;flat+=d<12;n++;
    }
    return colors.size<35&&neutral/n>.65&&edge/n>.015?'text':flat/n>.46||colors.size<180?'art':'standard';
  }
  function* quantizeDaily(rgba,o){
    const {width,height}=logicalSize(),size=width*height;if(rgba?.length!==size*4)throw new Error('裁剪图尺寸必须匹配屏幕');
    const colors=Array.isArray(o.colors)&&o.colors.length===6&&o.colors.every(c=>/^#[0-9a-f]{6}$/i.test(c))?o.colors:DEFAULT_PHOTO_COLORS;
    const inks=buildPalette(colors),measured=colors.every((v,i)=>v.toLowerCase()===MEASURED_COLORS[i]);
    const mode={...DAILY_MODES[o.engine]},text=o.engine==='text'||o.style==='flat',gray=!!o.gray;
    for(const k of ['tone','wL','wC','sharpness'])if(o[k]!=null&&o[k]!==''&&Number.isFinite(Number(o[k])))mode[k]=clamp(Number(o[k]),k==='wL'||k==='wC'?.1:0,k==='wL'||k==='wC'?2:1);
    const cfg=o.adjust||{},manual=!!(cfg.exposure||cfg.brightness||cfg.contrast||cfg.highlights||cfg.shadows||cfg.saturation),exp=2**((cfg.exposure||0)/50),contrast=1+(cfg.contrast||0)/100;
    const strength=text?0:mode.diffusion*clamp(Number(o.strength??100)/100,0,1),cap=clamp(Number(o.errorCap??.55),.05,1)*.15;
    const rgb=new Float32Array(size*3),lum=new Float32Array(size),hist=new Uint32Array(256);
    const L=new Float32Array(size),A=new Float32Array(size),B=new Float32Array(size);
    const pure=inks.map(i=>toLab(...i.lin)),black=pure[0][0],white=pure[1][0];
    for(let y=0;y<height;y++){
      if(o.canceled?.())throw canceledError();for(let x=0;x<width;x++){
        const i=y*width+x,j=i*4,a=rgba[j+3]/255,at=i*3;
        for(let c=0;c<3;c++)rgb[at+c]=linear[rgba[j+c]]*a+1-a;
        lum[i]=luma(rgb[at],rgb[at+1],rgb[at+2]);hist[Math.round(lum[i]*255)]++;
      }if((y&63)===63)yield .08*(y+1)/height;
    }
    let lo=0,hi=255,acc=0;while(lo<255&&(acc+=hist[lo])<size*.005)lo++;acc=0;while(hi>0&&(acc+=hist[hi])<size*.005)hi--;
    // Avoid blowing out already narrow/flat illustrations, and preserve white/black endpoints.
    const levels=!text&&hi-lo>=64?.55:0,low=lo/255,high=hi/255;
    const get=(x,y)=>clamp(y,0,height-1)*width+clamp(x,0,width-1);
    for(let y=0;y<height;y++){
      if(o.canceled?.())throw canceledError();for(let x=0;x<width;x++){
        const i=y*width+x,k=i*3,base=lum[i],j=i*4;let r=rgb[k],g=rgb[k+1],b=rgb[k+2];
        if(o.engine==='art'&&!text){let wr=0,wg=0,wb=0,sum=0;
          for(let dy=-1;dy<=1;dy++)for(let dx=-1;dx<=1;dx++){const z=get(x+dx,y+dy)*3,dist=(r-rgb[z])**2+(g-rgb[z+1])**2+(b-rgb[z+2])**2,w=1/(1+dx*dx+dy*dy)/(1+dist*160);wr+=w*rgb[z];wg+=w*rgb[z+1];wb+=w*rgb[z+2];sum+=w;}
          r=.35*r+.65*wr/sum;g=.35*g+.65*wg/sum;b=.35*b+.65*wb/sum;
        }
        const v=luma(r,g,b),avg=(lum[get(x-1,y)]+lum[get(x+1,y)]+lum[get(x,y-1)]+lum[get(x,y+1)])*.25;
        const lev=v+levels*(clamp((v-low)/Math.max(.1,high-low),0,1)-v);
        const m=clamp((lev**mode.gamma*exp-.25)*contrast+.25+(cfg.brightness||0)/220+(cfg.shadows||0)/100*.45*(1-v)**2+(cfg.highlights||0)/100*.45*v*v+clamp((base-avg)*mode.sharpness,-.045,.045),0,1);
        const skin=rgba[j]>rgba[j+1]&&rgba[j+1]>rgba[j+2]&&rgba[j]>90&&rgba[j]-rgba[j+1]<95&&rgba[j+1]-rgba[j+2]<65;
        const pastel=Math.max(r,g,b)-Math.min(r,g,b)<.33&&v>.35;
        const sat=(1+(cfg.saturation||0)/100)*(skin&&o.engine==='standard'?1.04:pastel?1.04:mode.saturation);
        const q=toLab(clamp(m+(r-v)*sat,0,1),clamp(m+(g-v)*sat,0,1),clamp(m+(b-v)*sat,0,1));
        L[i]=q[0]+mode.tone*(black+(white-black)*q[0]-q[0]);A[i]=gray?0:q[1];B[i]=gray?0:q[2];
      }if((y&31)===31)yield .08+.25*(y+1)/height;
    }
    const model=text||gray?null:recipesFor(inks,{...mode,daily:true},measured,1);
    const ids=new Uint8Array(size),preview=new Uint8ClampedArray(size*4),rows=[new Float32Array((width+2)*3),new Float32Array((width+2)*3)];
    for(let y=0;y<height;y++){
      if(o.canceled?.())throw canceledError();const dir=y%2&&o.serpentine!==false?-1:1;
      for(let step=0;step<width;step++){
        const x=dir===1?step:width-1-step,i=y*width+x,j=i*4,e=(x+1)*3,l=L[i],a=A[i],b=B[i],C=Math.hypot(a,b),range=Math.max(rgba[j],rgba[j+1],rgba[j+2])-Math.min(rgba[j],rgba[j+1],rgba[j+2]);
        const grad=Math.max(...[get(x-1,y),get(x+1,y),get(x,y-1),get(x,y+1)].map(k=>Math.hypot(l-L[k],a-A[k],b-B[k]))),flat=grad<.018;
        let chosen=0,target=null,allowed=null,recipe;
        if(!manual&&rgba[j+3]===255&&range<=15&&Math.min(rgba[j],rgba[j+1],rgba[j+2])>=238)chosen=1;
        else if(!manual&&rgba[j+3]===255&&range<=14&&Math.max(rgba[j],rgba[j+1],rgba[j+2])<=24)chosen=0;
        else if(o.engine==='art'&&grad>.07&&l<black+.12&&C<.08)chosen=0;
        else if(text){let best=Infinity;for(let k=0;k<(gray||C<.018?2:6);k++){const q=pure[k],d=(l-q[0])**2+mode.wC*((a-q[1])**2+(b-q[2])**2);if(d<best){best=d;chosen=k;}}}
        else if(gray||C<.018){allowed=[0,1];const f=clamp((l-black)/(white-black||1),0,1);target=pure[0].map((v,k)=>v+(pure[1][k]-v)*f);if(flat){chosen=threshold[(y&63)*64+(x&63)]+.5<f?1:0;target=null;}}
        else {
          const u=[clamp(Math.round(l*31),0,31),clamp(Math.round((a+.4)/.8*31),0,31),clamp(Math.round((b+.4)/.8*31),0,31)],idx=(u[0]*32+u[1])*32+u[2];let best=Infinity;
          const candidates=[model.table[idx],model.second[idx]];for(const [axis,stride] of [[0,1024],[1,32],[2,1]])for(const sign of [-1,1])if(u[axis]+sign>=0&&u[axis]+sign<32)candidates.push(model.table[idx+sign*stride]);
          for(const k of candidates)for(let z=Math.max(0,k-1);z<=Math.min(model.recipes.length-1,k+1);z++){const q=model.recipes[z],d=model.distance(l,a,b,q);if(d<best){best=d;recipe=q;}}
          allowed=recipe.weights?[recipe.a,recipe.b,recipe.c]:recipe.a===recipe.b?[recipe.a]:[recipe.a,recipe.b];const weights=recipe.weights||[1-recipe.t,recipe.t];
          // Map to the achievable nominal mixture before diffusing; fit perceptual recipe with measured curves, diffuse linear coverage only.
          target=[0,0,0];for(let k=0;k<allowed.length;k++)for(let c=0;c<3;c++)target[c]+=weights[k]*inks[allowed[k]].lin[c];
          if(allowed.length===1){chosen=allowed[0];target=null;}
          else if(flat){const rank=threshold[(y&63)*64+(x&63)]+.5;let p=0;chosen=allowed[allowed.length-1];for(let k=0;k<allowed.length;k++){p+=weights[k];if(rank<p){chosen=allowed[k];break;}}target=null;}
          else target=toLab(...target);
        }
        if(target){const q=target.map((v,k)=>v+clamp(rows[0][e+k],-cap,cap));let best=Infinity;
          for(const k of allowed){const p=pure[k],d=(q[0]-p[0])**2+mode.wC*((q[1]-p[1])**2+(q[2]-p[2])**2);if(d<best){best=d;chosen=k;}}
          const gain=strength*(flat?.25:1);for(const [dx,dy,w] of KERNELS.floyd){const nx=x+dx*dir;if(nx<0||nx>=width||y+dy>=height)continue;const ni=(y+dy)*width+nx;if(Math.hypot(l-L[ni],a-A[ni],b-B[ni])>.15)continue;const at=(nx+1)*3;for(let c=0;c<3;c++)rows[dy][at+c]=clamp(rows[dy][at+c]+clamp(q[c]-pure[chosen][c],-cap,cap)*gain*w/16,-cap,cap);}
        }
        ids[i]=inks[chosen].id;preview.set(inks[chosen].rgb,j);preview[j+3]=255;
      }
      rows.push(rows.shift());rows[1].fill(0);if((y&15)===15)yield .33+.67*(y+1)/height;
    }
    return {ids,preview,graphic:text};
  }

  function* quantizeSteps(rgba, options={}) {
    if(options.engine==='clean') return yield* quantizeClean(rgba,options);
    if(!options.engine||options.engine==='legacy')
      return yield* quantizeLegacy(rgba,options);
    const {width,height}=logicalSize();
    if(options.sourceWidth&&options.sourceHeight&&(options.sourceWidth!==width||options.sourceHeight!==height)){
      const resize=lanczosSteps(rgba,options.sourceWidth,options.sourceHeight,width,height,options.canceled);
      let step=resize.next();while(!step.done){yield step.value*.25;step=resize.next();}rgba=step.value;
      const run=(options.engine==='v2'?quantizeV2:DAILY_MODES[options.engine]?quantizeDaily:quantizeMeasured)(rgba,options);step=run.next();while(!step.done){yield .25+step.value*.75;step=run.next();}return step.value;
    }
    return yield* (options.engine==='v2'?quantizeV2:DAILY_MODES[options.engine]?quantizeDaily:quantizeMeasured)(rgba,options);
  }

  function quantize(rgba, options) {
    const it = quantizeSteps(rgba, options);
    let step;
    do { step = it.next(); } while (!step.done);
    return step.value;
  }
  async function quantizeAsync(rgba, options) {
    if (typeof window !== 'undefined' && typeof Worker !== 'undefined') {
      try {
        return await new Promise((resolve, reject) => {
          const worker = new Worker('/eink_worker.js?v=202612144');
          const finish = (fn, value) => { worker.terminate(); fn(value); };
          worker.onerror = event => { event.preventDefault(); finish(reject, new Error('Worker 无法处理图片')); };
          worker.onmessage = ({data}) => {
            if (options?.canceled?.()) return finish(reject, canceledError());
            if (data.error) return finish(reject, new Error(data.error));
            if (data.progress !== undefined) options?.onProgress?.(data.progress);
            else finish(resolve, data);
          };
          const { canceled, onProgress, ...settings } = options || {};
          worker.postMessage({rgba, settings, rotation: panelRotation});
        });
      } catch (error) {
        if (error.name === 'AbortError') throw error;
      }
    }
    const it = quantizeSteps(rgba, options);
    for (;;) {
      const step = it.next();
      if (step.done) return step.value;
      options?.onProgress?.(step.value);
      await new Promise(resolve => setTimeout(resolve, 0));
    }
  }
  function checksum(bytes) {
    let hash = 0x811c9dc5;
    for (const byte of bytes) hash = Math.imul(hash ^ byte, 0x01000193) >>> 0;
    return hash.toString(16).padStart(8, '0');
  }
  function makeFrame(ids, quality = 'best') {
    if (!Object.hasOwn(MODES, quality)) throw new Error('未知混色质量');
    if (!ids || ids.length !== WIDTH * HEIGHT) throw new Error('像素数量错误');
    const body = new Uint8Array(FRAME_BYTES), counts = new Uint32Array(7);
    let offset = 0;
    for (let x = WIDTH - 1; x >= 0; x--) {
      for (let y = 0; y < HEIGHT; y += 2) {
        const a = ids[sourceIndex(x, y)], b = ids[sourceIndex(x, y + 1)];
        if (!validInk(a) || !validInk(b)) throw new Error('六色帧包含无效色号');
        body[offset++] = (a << 4) | b; counts[a]++; counts[b]++;
      }
    }
    return { rotationEpoch, body, counts, format: FORMAT, quality, pass: 0, checksum: checksum(body) };
  }
  function previewIds(ids, colors) {
    if (!(ids instanceof Uint8Array) || ids.length !== WIDTH * HEIGHT) throw new Error('像素数量错误');
    const lookup = [];
    for (const color of colors ? buildPalette(colors) : palette) lookup[color.id] = color.rgb;
    const preview = new Uint8ClampedArray(ids.length * 4);
    for (let i = 0; i < ids.length; i++) {
      const rgb = lookup[ids[i]];
      if (!rgb) throw new Error('六色预览包含无效色号');
      preview.set(rgb, i * 4); preview[i * 4 + 3] = 255;
    }
    return preview;
  }
  function composeRegion(base, next, region) { const {width:WIDTH,height:HEIGHT}=logicalSize();
    if (!(base instanceof Uint8Array) || !(next instanceof Uint8Array) || base.constructor !== next.constructor ||
        base.length !== WIDTH * HEIGHT || next.length !== base.length) throw new Error('区域更新需要完整基准画面');
    const {x, y, width, height} = region || {};
    if (![x,y,width,height].every(Number.isInteger) || x < 0 || y < 0 || width < 1 || height < 1 ||
        x + width > WIDTH || y + height > HEIGHT) throw new Error('更新区域超出屏幕');
    const result = base.slice();
    for (let row = y; row < y + height; row++) {
      const start = row * WIDTH + x;
      result.set(next.subarray(start, start + width), start);
    }
    return result;
  }
  async function verifyBaseline(baseline) {
    if (!baseline || !Number.isInteger(baseline.id) || !Number.isInteger(baseline.generation) || baseline.generation < 1) {
      throw new Error('请先完整发送一次画面，建立区域更新基准');
    }
    const job = await request('/api/job', {cache:'no-store'}, 4000);
    if (!job.ok || job.phase !== 'idle' || job.err !== 0 || job.id !== baseline.id ||
        job.display_generation !== baseline.generation || job.current_display_generation !== baseline.generation) {
      throw new Error('屏幕基准已变化，请重新发送完整画面');
    }
    return job;
  }
  // Read bodies before clearing the timer, so a stalled response also times out.
  async function request(url, options = {}, timeoutMs = 15000) {
    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), timeoutMs);
    try {
      const res = await fetch(url, { ...options, signal: controller.signal });
      const body = await res.text();
      if (!res.ok) throw new Error(body && !body.trimStart().startsWith('<') ? body : `HTTP ${res.status}`);
      return JSON.parse(body);
    } catch (err) {
      if (err.name === 'AbortError') throw Object.assign(new Error('设备响应超时，请检查连接及设备日志'),
        { name: 'TimeoutError', retryable: true });
      throw err;
    } finally { clearTimeout(timer); }
  }
  async function sendFrame(frame, onPhase = () => {}, mode = 'photo', saveToAlbum = true) {
    if (!frame || frame.format !== FORMAT || frame.pass !== 0 || !(frame.body instanceof Uint8Array) ||
        frame.body.length !== FRAME_BYTES || !Object.hasOwn(MODES, frame.quality) ||
        checksum(frame.body) !== frame.checksum || (frame.baseGeneration !== undefined &&
          (!Number.isInteger(frame.baseGeneration) || frame.baseGeneration < 1))) {
      throw new Error('帧格式或校验值错误');
    }
    onPhase('正在发送六色画面，请等待屏幕完成刷新…');
    const accepted = await request('/api/frame', {
      method: 'POST',
      headers: { 'Content-Type': 'application/octet-stream', 'X-Eink-Format': frame.format,
        'X-Eink-Rotation-Epoch': String(frame.rotationEpoch), 'X-Eink-Pass': '0', 'X-Eink-Mode': mode, 'X-Eink-Storage': saveToAlbum ? 'album' : 'display', 'X-Eink-Quality': frame.quality, 'X-Eink-Checksum': frame.checksum,
        ...(frame.baseGeneration ? {'X-Eink-Base-Generation': String(frame.baseGeneration)} : {}) },
      body: frame.body,
    }, 240000);
    if (!accepted.ok || !Number.isInteger(accepted.id) || accepted.id <= 0) throw new Error('设备协议不匹配，请更新固件并刷新网页');
    if (accepted.phase === 'error' || accepted.err) throw new Error(`屏幕刷新失败 (${accepted.err})`);
    let completed = accepted;
    if (accepted.phase !== 'idle') {
      onPhase('图片已接收，屏幕刷新中…');
      completed = await waitForJob(accepted.id, 180000);
    }
    if (completed.kind !== 'frame' || completed.sequence !== FORMAT || completed.err !== 0 ||
        completed.completed_mask !== 1 || completed.plane_fnv?.length !== 1 ||
        completed.plane_fnv[0] !== frame.checksum ||
        !Number.isInteger(completed.display_generation) || completed.display_generation < 1)
      throw new Error('六色刷新完成凭据不匹配，请更新固件并刷新网页');
    return completed;
  }
  async function waitForJob(id, timeoutMs) {
    const deadline = Date.now() + timeoutMs;
    while (Date.now() < deadline) {
      const job = await request('/api/job', { cache: 'no-store' }, Math.min(15000, deadline - Date.now()));
      if (!job.ok || job.id !== id) throw new Error('刷新任务已变化，请重新发送');
      if (job.phase === 'error' || job.err) throw new Error(`屏幕刷新失败 (${job.err})`);
      if (job.phase === 'idle') return job;
      if (job.phase !== 'refresh' && job.phase !== 'receiving') throw new Error('设备返回未知刷新状态');
      await new Promise(resolve => setTimeout(resolve, 700));
    }
    throw new Error('屏幕刷新超时，请返回设备日志');
  }
  async function clearScreen() {
    const job = await request('/api/clear', {
      method: 'POST', body: '',
    });
    if (!job.ok || !Number.isInteger(job.id) || job.id <= 0 || job.kind !== 'clear-screen' ||
        job.sequence !== 'otp6-clear-v1')
      throw new Error('全局清屏请求协议不匹配');
    const completed = await waitForJob(job.id, 180000);
    if (completed.kind !== 'clear-screen' || completed.sequence !== 'otp6-clear-v1' ||
        completed.err !== 0 || completed.completed_mask !== 1 ||
        !Number.isInteger(completed.display_generation) || completed.display_generation < 1)
      throw new Error('全局清屏完成凭据不匹配');
    return completed;
  }
  return Object.freeze({ WIDTH, HEIGHT, FRAME_BYTES, FORMAT, COLORS,
    setPanelRotation, quantize, quantizeAsync, quantizeSteps, toLab, fromLab, PANEL_COLORS, MEASURED_COLORS, COUNTDOWN_THEME, DEFAULT_PHOTO_COLORS, DAILY_MODES, recommendMode, PHOTO_MODES, effectiveMix, checksum, makeFrame,
    previewIds, composeRegion, verifyBaseline, sendFrame, waitForJob, clearScreen, resizeLinear, isGraphic, gamutCoverage:colors=>{const g=gamutFor(buildPalette(colors||PANEL_COLORS));return g.table.slice();} });
});
