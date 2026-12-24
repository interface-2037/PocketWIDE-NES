import sys
from PIL import Image
o=sys.argv[1]; cols=int(sys.argv[2]); ims=[Image.open(p) for p in sys.argv[3:]]
w=max(i.width for i in ims);h=max(i.height for i in ims);r=(len(ims)+cols-1)//cols
s=Image.new('RGB',(cols*(w+4),r*(h+4)),(255,0,255))
for k,i in enumerate(ims): s.paste(i,((k%cols)*(w+4),(k//cols)*(h+4)))
s.save(o)
