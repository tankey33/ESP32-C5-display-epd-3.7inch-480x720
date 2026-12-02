"""核验嵌入式字形包及指定 SD 文本。只读，不改 SD 或源字体。"""
import argparse, json, struct, zlib
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
P=argparse.ArgumentParser(description=__doc__)
P.add_argument('--font',type=Path,default=ROOT/'source/main/dashboard/native_font.bin')
P.add_argument('texts',nargs='*',type=Path)
a=P.parse_args();b=a.font.read_bytes();magic,v,n,sz,crc=struct.unpack_from('<4sIIII',b)
assert (magic,v,sz)==(b'HLF1',1,len(b)-20) and zlib.crc32(b[20:])&0xffffffff==crc
keys=set();prev=-1
for i in range(n):
    k,off,adv,w,h,x,y=struct.unpack_from('<IIHBBhh',b,20+i*16)
    assert prev<k and n*16<=off<=sz and off+((w+7)//8)*h<=sz and adv>0
    prev=k;keys.add(k)
paths=[p for p in (ROOT/'source/main').rglob('*') if p.suffix.lower() in ('.c','.h','.inc','.tsv') and p.name not in ('glyphs.h','native_glyphs.h')]+a.texts
required=set(range(32,127))|set(map(ord,'°℃~·%‰→↑↓←±−×÷…□'))
for p in paths:
    required.update(ord(c) for c in p.read_text(encoding='utf-8-sig',errors='replace') if ord(c)>=128 and not c.isspace())
missing=[f'U+{c:04X} {chr(c)}' for c in sorted(required) if (20<<21|c) not in keys]
print(json.dumps({'records':n,'bytes':len(b),'CRC32':f'{crc:08x}','required_at_20px':len(required),'missing':missing},ensure_ascii=False,indent=2))
raise SystemExit(bool(missing))
