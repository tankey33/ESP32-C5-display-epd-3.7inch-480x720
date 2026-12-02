"""生成 HueLeaf 原生像素 1bpp 字形（不复制或分发字体源文件）。
依赖 freetype-py；字体必须是 Noto Sans CJK SC，TTC 使用 --face-index。
"""
import argparse, json, struct, zlib
from pathlib import Path
import freetype
ROOT=Path(__file__).resolve().parents[1]
MAGIC=b'HLF1'
HEADER=struct.Struct('<4sIIII')
REC=struct.Struct('<IIHBBhh')
SIZES=(20,24,28,32,40,56,72,96,128)
SYMBOLS='°℃~·%‰→↑↓←±−×÷…□！？，。；：、（）《》「」『』【】“”‘’—'
ASCII=set(range(32,127))|set(map(ord,SYMBOLS))|{ord('□')}

def gb2312(level2=False):
    result=set()
    for a in range(0xb0,0xf8 if level2 else 0xd8):
        for b in range(0xa1,0xff):
            try: result.add(ord(bytes((a,b)).decode('gb2312')))
            except UnicodeDecodeError: pass
    return result

def source_chars(root):
    chars=set()
    for p in (root/'source/main').rglob('*'):
        if p.suffix not in ('.c','.h','.inc','.tsv','.TSV'): continue
        if p.name in ('glyphs.h','native_glyphs.h'):continue
        for c in p.read_text(encoding='utf-8',errors='replace'):
            if ord(c)>=0x80 and not c.isspace():chars.add(ord(c))
    return chars

def build(face, sets):
    records=[]; data=bytearray(); missing=[]
    for size,chars in sorted(sets.items()):
        face.set_pixel_sizes(0,size)
        for code in sorted(chars):
            if not face.get_char_index(code):missing.append((size,code));continue
            face.load_char(chr(code),freetype.FT_LOAD_RENDER|freetype.FT_LOAD_TARGET_LIGHT|freetype.FT_LOAD_FORCE_AUTOHINT)
            g=face.glyph; bm=g.bitmap; w,h,pitch=bm.width,bm.rows,bm.pitch
            src=bytes(bm.buffer); stride=(w+7)//8; dst=bytearray(stride*h)
            # 原生分辨率阈值化；阈值低于中灰以减少小字断笔。
            for y in range(h):
                for x in range(w):
                    if src[(y if pitch>=0 else h-1-y)*abs(pitch)+x]>=112:
                        dst[y*stride+x//8]|=128>>(x%8)
            adv=size if 0x2e80<=code<=0x9fff or 0xff01<=code<=0xff60 else max(1,(g.advance.x+32)//64)
            records.append((size<<21|code,len(data),adv,w,h,g.bitmap_left,g.bitmap_top))
            data.extend(dst)
    offset=len(records)*REC.size
    body=b''.join(REC.pack(k,o+offset,a,w,h,x,y) for k,o,a,w,h,x,y in records)+data
    return HEADER.pack(MAGIC,1,len(records),len(body),zlib.crc32(body)&0xffffffff)+body,missing

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('font');p.add_argument('--face-index',type=int,default=0);p.add_argument('--full',action='store_true');p.add_argument('--sd-text',type=Path,action='append',default=[]);p.add_argument('--output',type=Path);a=p.parse_args()
    face=freetype.Face(a.font,index=a.face_index)
    fixed=source_chars(ROOT)|ASCII
    for path in a.sd_text:
        for c in path.read_text(encoding='utf-8-sig'):
            if not c.isspace(): fixed.add(ord(c))
    common=gb2312(a.full)|fixed
    nums=set(map(ord,'0123456789:.-°%~ /+C年'))|{ord('□')}
    display=ASCII|{ord(c) for name in ('dashboard/dashboard_draw.c','screen_ui/screen_ui.c') for c in (ROOT/'source/main'/name).read_text(encoding='utf-8') if ord(c)>=0x80 and not c.isspace()}
    sets={s:(common if a.full or s in (20,28) else display) if s<=40 else nums for s in SIZES}
    data,miss=build(face,sets)
    out=a.output or (ROOT/'sdcard/FONT.BIN' if a.full else ROOT/'source/main/dashboard/native_font.bin')
    out.parent.mkdir(parents=True,exist_ok=True);out.write_bytes(data)
    print(json.dumps({'font':str(face.family_name),'style':str(face.style_name),'bytes':len(data),'glyphs':HEADER.unpack_from(data)[2],'missing':[(s,f'U+{c:04X}') for s,c in miss]},ensure_ascii=False))
if __name__=='__main__':main()
