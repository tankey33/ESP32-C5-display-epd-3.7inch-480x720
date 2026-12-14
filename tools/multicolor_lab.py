#!/usr/bin/env python3
"""离线多色索引实验。绝不访问串口、网络、SPI 或写入屏幕 LUT。"""
import argparse
import hashlib
import json
import re
from pathlib import Path
import numpy as np
from PIL import Image, ImageOps

W,H=480,720
PANEL='EPD037A02'
CONTROLLER='JD7601'
SCHEMA='hueleaf-multicolor-lab-v1'

def sha(data):
    return hashlib.sha256(data).hexdigest()

def checked_profile(path):
    """结构和哈希完整性检查不等于波形电气安全认证。"""
    path=Path(path)
    if path.stat().st_size>131072: raise ValueError('profile too large')
    p=json.loads(path.read_text(encoding='utf-8-sig'))
    if not isinstance(p,dict) or p.get('schema')!=SCHEMA: raise ValueError('unknown schema')
    if p.get('panel')!=PANEL or p.get('controller')!=CONTROLLER or p.get('size')!=[W,H]:
        raise ValueError('panel/controller/geometry mismatch')
    for k in ('source','panel_revision','palette_measurement','license','initial_state','restore_sequence_reference'):
        if not isinstance(p.get(k),str) or not p[k].strip(): raise ValueError('missing '+k)
    limits=p.get('temperature_c')
    if not isinstance(limits,list) or len(limits)!=2 or any(type(v) not in (int,float) for v in limits) or not (-50<=limits[0]<limits[1]<=100):
        raise ValueError('invalid temperature range metadata')
    phases=p.get('phases')
    if not isinstance(phases,list) or len(phases) not in (2,3): raise ValueError('expected 2 or 3 ordered phases')
    for q in phases:
        if not isinstance(q,dict): raise ValueError('invalid phase')
        f=q.get('file',''); digest=q.get('sha256','')
        if not isinstance(f,str) or not re.fullmatch(r'[A-Za-z0-9_-]{1,64}\.lut',f) or not isinstance(digest,str) or not re.fullmatch('[a-f0-9]{64}',digest):
            raise ValueError('invalid LUT name or hash')
        lut=path.parent/f
        if lut.is_symlink() or lut.stat().st_size!=799 or sha(lut.read_bytes())!=digest:
            raise ValueError('LUT length/hash mismatch: '+f)
    colors=p.get('colors')
    if not isinstance(colors,list) or not 7<=len(colors)<=256: raise ValueError('expected 7..256 measured colors')
    ids=set(); tuples=set(); rgb=set()
    for c in colors:
        if not isinstance(c,dict): raise ValueError('invalid color entry')
        i=c.get('id'); r=c.get('rgb'); v=c.get('phase_codes')
        if type(i) is not int or not 0<=i<=255 or i in ids: raise ValueError('invalid/duplicate index')
        if not isinstance(r,list) or len(r)!=3 or any(type(x) is not int or not 0<=x<=255 for x in r) or tuple(r) in rgb:
            raise ValueError('invalid/duplicate measured RGB')
        if not isinstance(v,list) or len(v)!=len(phases) or any(type(x) is not int or not 0<=x<=15 for x in v) or tuple(v) in tuples:
            raise ValueError('invalid/duplicate phase tuple')
        ids.add(i); rgb.add(tuple(r)); tuples.add(tuple(v))
    return p

def oklab(rgb):
    c=np.asarray(rgb,dtype=np.float32)/255.0
    lin=np.where(c<=0.04045,c/12.92,((c+0.055)/1.055)**2.4)
    m=np.array([[.4122214708,.5363325363,.0514459929],[.2119034982,.6806995451,.1073969566],[.0883024619,.2817188376,.6299787005]],np.float32)
    n=np.array([[.2104542553,.7936177850,-.0040720468],[1.9779984951,-2.4285922050,.4505937099],[.0259040371,.7827717662,-.8086757660]],np.float32)
    return np.cbrt(lin@m.T)@n.T

def quantize(rgb, colors):
    """使用实测原生候选选色，不做空间抖动；分块避免大矩阵。"""
    if rgb.shape!=(H,W,3): raise ValueError('expected portrait 480x720 RGB')
    measured=np.array([c['rgb'] for c in colors],np.uint8)
    ids=np.array([c['id'] for c in colors],np.uint8)
    pl=oklab(measured)
    q=oklab(rgb.reshape(-1,3)); out=np.empty(W*H,np.uint8)
    for off in range(0,len(q),2048):
        d=q[off:off+2048,None,:]-pl[None,:,:]
        scores=np.sum(d*d,axis=2)
        out[off:off+len(scores)]=np.argmin(scores,axis=1).astype(np.uint8)
    return ids[out].reshape(H,W),measured[out].reshape(H,W,3)

def phase_blocks(ids,colors,phase):
    """仅主机干运行：按 HueLeaf 竖屏 makeFrame 的列序分块编码。"""
    if ids.shape!=(H,W) or ids.dtype!=np.uint8: raise ValueError('invalid index frame')
    lut=np.full(256,255,np.uint8)
    for c in colors: lut[c['id']]=c['phase_codes'][phase]
    # 先验证全帧再产出，避免错误中间输出。
    if np.any(lut[np.unique(ids)]>15): raise ValueError('unknown color index')
    for x in range(W-1,-1,-1):
        v=lut[ids[:,x]]
        yield ((v[::2]<<4)|v[1::2]).tobytes()

def summarize(ids,p):
    out=[]
    for k in range(len(p['phases'])):
        digest=hashlib.sha256(); count=0
        for block in phase_blocks(ids,p['colors'],k):
            digest.update(block); count+=len(block)
        assert count==W*H//2
        out.append({'phase':k+1,'bytes':count,'dry_run_sha256':digest.hexdigest(),'lut_sha256':p['phases'][k]['sha256']})
    return out

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--profile',required=True,type=Path,help='外部提供的面板专用实测色板及相位资料 JSON')
    ap.add_argument('--image',required=True,type=Path)
    ap.add_argument('--out',required=True,type=Path,help='新的离线报告目录（不会覆盖既有文件）')
    a=ap.parse_args(); p=checked_profile(a.profile)
    with Image.open(a.image) as im:
        im=ImageOps.exif_transpose(im).convert('RGBA')
        base=Image.new('RGBA',im.size,(255,255,255,255)); base.alpha_composite(im)
        im=ImageOps.fit(base.convert('RGB'),(W,H),Image.Resampling.LANCZOS)
        ids,preview=quantize(np.array(im),p['colors'])
    report={'schema':SCHEMA,'hardware_write':False,'electrical_compatibility_verified':False,'panel':PANEL,'controller':CONTROLLER,'profile_sha256':sha(a.profile.read_bytes()),'source':p['source'],'phase_count':len(p['phases']),'palette_entries':len(p['colors']),'index_bytes':ids.size,'index_sha256':sha(ids.tobytes()),'phases':summarize(ids,p),'used_colors':{str(i):int(n) for i,n in zip(*np.unique(ids,return_counts=True))}}
    a.out.mkdir(parents=True,exist_ok=False)
    (a.out/'photo.index8.dryrun').write_bytes(ids.tobytes())
    Image.fromarray(preview).save(a.out/'preview-simulation.png')
    (a.out/'report.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    print('Offline simulation only. Not a flash image. '+str(a.out))

if __name__=='__main__': main()
