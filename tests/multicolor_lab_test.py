#!/usr/bin/env python3
"""合成测试数据仅验证转换器；绝非可用面板 LUT，不写入任何硬件。"""
from pathlib import Path
import sys,tempfile,json,copy
import numpy as np
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import multicolor_lab as m

def reject(f):
    try: f()
    except (ValueError,FileNotFoundError): return
    raise AssertionError('invalid input accepted')

with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp)
    phases=[]
    for k in range(3):
        data=bytes([k])*799; name=f'test{k}.lut'; (d/name).write_bytes(data)
        phases.append({'file':name,'sha256':m.sha(data)})
    # 任意 55 个数学色样，测试代码能力而非屏幕表现。
    colors=[{'id':i,'rgb':[i*4,(i*19)%256,(i*37)%256],'phase_codes':[i%16,(i//16)%16,i%7]} for i in range(55)]
    p=dict(schema=m.SCHEMA,panel=m.PANEL,controller=m.CONTROLLER,size=[480,720],source='SYNTHETIC TEST ONLY',panel_revision='TEST',palette_measurement='synthetic',license='test only',initial_state='synthetic',restore_sequence_reference='synthetic',temperature_c=[20,25],phases=phases,colors=colors)
    f=d/'test.json'
    def read(obj):
        f.write_text(json.dumps(obj));return m.checked_profile(f)
    assert len(read(p)['colors'])==55
    rgb=np.array([c['rgb'] for c in colors],np.uint8)
    a=np.tile(rgb[np.arange(m.W)%55][None,:,:],(m.H,1,1))
    ids,preview=m.quantize(a,colors)
    assert np.array_equal(a,preview) and len(np.unique(ids))==55
    for k in range(3):
        phase=b''.join(m.phase_blocks(ids,colors,k)); assert len(phase)==172800
        v=colors[(m.W-1)%55]['phase_codes'][k]; assert phase[0]==v*17
        v=colors[0]['phase_codes'][k]; assert phase[-1]==v*17
    assert len(m.summarize(ids,p))==3
    # 每个字节的半字节顺序及不同 x/y。
    ids=np.zeros((m.H,m.W),np.uint8); ids[0,-1]=2; ids[1,-1]=5; ids[-2,0]=7; ids[-1,0]=8
    assert b''.join(m.phase_blocks(ids,colors,0))[0]==0x25
    assert b''.join(m.phase_blocks(ids,colors,0))[-1]==0x78
    ids[0,0]=255;reject(lambda:next(m.phase_blocks(ids,colors,0)))
    for field,value in [('panel','GDEH037E01'),('controller','OTHER'),('size',[720,480]),('temperature_c',[30,20]),('schema','wrong')]:
        q=copy.deepcopy(p);q[field]=value;reject(lambda:read(q))
    for field,value in [('id',0),('phase_codes',[0,0,0]),('rgb',[0,0,0]),('phase_codes',[16,1,1])]:
        q=copy.deepcopy(p);q['colors'][1][field]=value;reject(lambda:read(q))
    q=copy.deepcopy(p);q['phases'][0]['file']='../test0.lut';reject(lambda:read(q))
    q=copy.deepcopy(p);q['phases'][0]['sha256']='0'*64;reject(lambda:read(q))
    (d/'test0.lut').write_bytes(b'x');reject(lambda:read(p))
print('PASS synthetic 55-color exact mapping, 3 x 172800-byte dry-run planes, ordering, invalid index, panel/metadata/path/hash/length rejection. No hardware output.')
