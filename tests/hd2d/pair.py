import sys
from PIL import Image,ImageDraw
d,out,cols=sys.argv[1],sys.argv[2],int(sys.argv[3]); ids=sys.argv[4].split(',')
W=1960//cols//2;H=W*9//16
o=Image.new('RGB',(2*W*cols,H*((len(ids)+cols-1)//cols)));dr=ImageDraw.Draw(o)
for i,m in enumerate(ids):
    x,y=i%cols*W*2,i//cols*H
    a=Image.open(f'{d}/o{m}.bmp').crop((0,12,384,228)); o.paste(a.resize((W-3,H-3),Image.LANCZOS),(x,y)); o.paste(Image.open(f'{d}/m{m}.bmp').resize((W-6,H-3),Image.LANCZOS),(x+W,y)); dr.text((x+3,y+H-14),m,fill=(255,255,0))
o.save(out)
