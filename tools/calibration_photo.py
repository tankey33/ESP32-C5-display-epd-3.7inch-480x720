"""Generate exact card maps or sample a rectified camera photo. Requires Pillow.
Usage: python tools/calibration_photo.py --out calibration
       python tools/calibration_photo.py --card 0 --photo photo.jpg --corners x0,y0 x1,y1 x2,y2 x3,y3 --out analysis
Corners: screen top-left, top-right, bottom-right, bottom-left, after EXIF transpose.
Optional --white x,y (external neutral white reference in photo; 9x9 area).
Without reference, samples are camera RGB only, NOT calibrated reflectance.
"""
import argparse,json,statistics
from pathlib import Path
from PIL import Image,ImageOps
INK=(0,1,2,3,5,6); COLORS={0:'#373735',1:'#b9b8ad',2:'#c2a33b',3:'#aa4436',5:'#426896',6:'#4b7951'}
PAIRS=((0,1),(0,2),(2,1),(3,1),(5,1),(6,1),(2,3),(5,6)); BAYER=(0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5)
def pixel(card,x,y):
    if card==0:return INK[y//240*2+x//240]
    if card==1:
        a,b=PAIRS[y//90];return b if BAYER[y%4*4+x%4]<(x//60*16+3)//7 else a
    return INK[x//80] if (x+y)&1 else INK[y//120]
def points(s):return tuple(map(float,s.split(',')))
def manifest(card):
    cols,rows=((2,3),(8,8),(6,6))[card];out=[]
    for y in range(rows):
        for x in range(cols):
            box=(x*480//cols,y*720//rows,(x+1)*480//cols,(y+1)*720//rows)
            a,b=(box[0],box[1]); counts={str(i):0 for i in INK}
            for yy in range(b,box[3]):
                for xx in range(a,box[2]):counts[str(pixel(card,xx,yy))]+=1
            total=sum(counts.values());out.append(dict(row=y+1,col=x+1,box=box,coverage={i:n/total for i,n in counts.items() if n}))
    return out
def linear(v):return v/3294.6 if v<=10 else ((v/255+.055)/1.055)**2.4
def srgb(v):return round(255*(12.92*v if v<=.0031308 else 1.055*v**(1/2.4)-.055))
def sample(im,box):
    crop=im.crop(box);p=list(crop.getdata());return [sum(linear(t[i]) for t in p)/len(p) for i in range(3)]
def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--out',type=Path,default=Path('calibration'));ap.add_argument('--card',type=int,choices=range(3),default=0);ap.add_argument('--photo',type=Path);ap.add_argument('--corners',type=points,nargs=4);ap.add_argument('--white',type=points);a=ap.parse_args();a.out.mkdir(parents=True,exist_ok=True)
    if not a.photo:
        for card in range(3):
            im=Image.new('RGB',(480,720));im.putdata([tuple(bytes.fromhex(COLORS[pixel(card,x,y)][1:])) for y in range(720) for x in range(480)]);im.save(a.out/f'card{card}.png');(a.out/f'card{card}.json').write_text(json.dumps(manifest(card),indent=2))
        return
    im=ImageOps.exif_transpose(Image.open(a.photo)).convert('RGB');white=None
    if a.white:
        x,y=map(round,a.white)
        if not(4<=x<im.width-4 and 4<=y<im.height-4):ap.error('white reference outside image')
        white=sample(im,(x-4,y-4,x+5,y+5))
        if min(white)<.08 or max(white)>.95:ap.error('white reference too dark or near clipping')
    if not a.corners:ap.error('provide four screen corners, TL TR BR BL')
    tl,tr,br,bl=a.corners
    if any(not(0<=x<im.width and 0<=y<im.height) for x,y in a.corners):ap.error('corner outside image')
    # Pillow QUAD uses UL LL LR UR; transform maps the full screen to physical portrait.
    # QUAD is bilinear, not true homography. For perspective use OpenCV if available.
    try:
        import cv2,numpy as np
        m=cv2.getPerspectiveTransform(np.float32([tl,tr,br,bl]),np.float32([[0,0],[479,0],[479,719],[0,719]]));rect=Image.fromarray(cv2.warpPerspective(np.array(im),m,(480,720)))
        method='homography'
    except ImportError:
        rect=im.transform((480,720),Image.Transform.QUAD,(*tl,*bl,*br,*tr),Image.Resampling.BILINEAR);method='bilinear approximation'
    rect.save(a.out/'rectified.png');patches=manifest(a.card)
    for p in patches:
        x0,y0,x1,y1=p['box'];dx=(x1-x0)//5;dy=(y1-y0)//5
        rgb=sample(rect,(x0+dx,y0+dy,x1-dx,y1-dy));p['camera_linear_rgb']=rgb;p['camera_rgb']=[srgb(v) for v in rgb]
        if white:p['white_relative_rgb']=[srgb(max(0,min(1,v/w))) for v,w in zip(rgb,white)]
    (a.out/'photo-analysis.json').write_text(json.dumps(dict(card=a.card,rectification=method,white_reference_linear=white,patches=patches,warning='Camera RGB estimate, not spectrophotometer; no waveform inference.'),indent=2))
if __name__=='__main__':main()
