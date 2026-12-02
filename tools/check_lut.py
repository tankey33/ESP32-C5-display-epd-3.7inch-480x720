"""只核验未来实验波形封装，不生成波形、不允许写面板寄存器。"""
import argparse, struct, zlib
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__);p.add_argument('path',type=Path);a=p.parse_args()
H=struct.Struct('<4s8sIII')
if not H.size <= a.path.stat().st_size <= H.size+65536: raise SystemExit('长度错误')
b=a.path.read_bytes();magic,controller,version,length,crc=H.unpack_from(b);data=b[H.size:]
if magic!=b'HLUT' or controller.rstrip(b'\0')!=b'JD7601' or version!=1 or not length or length!=len(data) or zlib.crc32(data)&0xffffffff!=crc: raise SystemExit('封装校验失败；保留 OTP')
print('封装 CRC 正确，但 JD7601 具体面板型号及 LUT 格式仍未确认；不可启用，保留 OTP。')
