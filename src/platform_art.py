# Builds the PocketWIDE NES platform art (Platforms/_images/pocketwide_nes.bin, 521x165, 16-bit,
# stored rotated 90 degrees counter-clockwise) and PNG previews. Usage: python3 platform_art.py <out-prefix>
import sys
from PIL import Image, ImageDraw, ImageFont
W,H=521,165
im=Image.new('L',(W,H),0); d=ImageDraw.Draw(im)
F='/usr/share/fonts/opentype/inter/'
# icon: 16:9 screen with a 4:3 picture inside and arrows out to the edges
x0,y0,w,h=36,38,160,90
d.rounded_rectangle([x0,y0,x0+w,y0+h],radius=6,outline=150,width=3)
iw=int(h*4/3)-28; ih=h-28; ix=x0+(w-iw)//2; iy=y0+14
d.rectangle([ix,iy,ix+iw,iy+ih],fill=235)
# wide-fill bands either side
for bx in (x0+8, ix+iw+6):
    bw=ix-6-(x0+8)
    d.rectangle([bx,iy,bx+bw,iy+ih],fill=70)
# arrows pointing outward
cy=iy+ih//2
for sgn,ax in ((-1,ix-10),(1,ix+iw+10)):
    tip=ax+sgn*14
    d.polygon([(tip,cy),(ax,cy-9),(ax,cy+9)],fill=200)
# stand
d.rectangle([x0+w//2-18,y0+h+6,x0+w//2+18,y0+h+9],fill=110)
# wordmark
tx=226
f1=ImageFont.truetype(F+'Inter-Medium.otf',46); f2=ImageFont.truetype(F+'InterDisplay-Black.otf',46)
d.text((tx,40),'Pocket',font=f1,fill=200)
pw=d.textlength('Pocket',font=f1)
d.text((tx+pw+1,40),'WIDE',font=f2,fill=255)
f3=ImageFont.truetype(F+'InterDisplay-Bold.otf',26)
d.text((tx+2,98),'N  E  S',font=f3,fill=235)
f4=ImageFont.truetype(F+'Inter-Regular.otf',13)
d.text((tx+2,134),'by Interface 2037',font=f4,fill=120)
im.save(sys.argv[1]+'.png')
im.resize((W*2,H*2),Image.NEAREST).save(sys.argv[1]+'_2x.png')
# encode: storage = display rotated 90 deg counter-clockwise, 16-bit LE, low byte = 255 - brightness (255 = black)
st=im.rotate(90,expand=True)
data=bytearray()
for p in st.getdata(): data+=bytes((255-p,0))
assert len(data)==171930
open(sys.argv[1]+'.bin','wb').write(data)
