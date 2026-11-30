"""离线生成 Noto Sans CJK SC Bold 原生字号字形。"""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import sys

font_file, output = sys.argv[1:]
characters = ''.join(map(chr,range(32,127)))+'°'
rows = ['/* Noto Sans CJK SC Bold，许可见 QUOTE-FONT-OFL.txt。 */']
table = []
for scale in (1,2,3,4,5,6,7,8,9,10):
    size = 16*scale
    font = ImageFont.truetype(font_file,size)
    charset = characters if scale<=3 else '0123456789:-°C'
    if scale == 2:
        charset += '年月日周一二三四五六天气时钟晴阴多云雨雪风湿度空气质量我的行程待办事项历上的今签目的地到达出发座位检票口登机中央象台'
    for ch in sorted(set(charset)):
        width = max(1,round(font.getlength(ch)))
        stride = (width+7)//8
        im = Image.new('L',(width,size))
        ImageDraw.Draw(im).text((0,size*0.81),ch,font=font,anchor='ls',fill=255)
        data = [sum((1<<(7-bit)) for bit in range(8)
                    if x*8+bit<width and im.getpixel((x*8+bit,y))>=112)
                for y in range(size) for x in range(stride)]
        name = f'ng_{scale}_{ord(ch)}'
        rows.append(f'static const uint8_t {name}[] = '+'{'+','.join(map(str,data))+'};')
        table.append(f'    {{{scale*65536+ord(ch)},{width},{size},{stride},{name}}},')
rows += ['static const native_glyph_t native_glyphs[] = {',*table,'};']
Path(output).write_text('\n'.join(rows)+'\n',encoding='utf-8')
