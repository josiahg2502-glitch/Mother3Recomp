import sys
from PIL import Image,ImageDraw
out=sys.argv[1]; ids=sys.argv[2].split(','); cols=int(sys.argv[3]) if len(sys.argv)>3 else 2
W=1920//cols//3;H=W*9//16
o=Image.new('RGB',(3*W*cols,H*((len(ids)+cols-1)//cols)));d=ImageDraw.Draw(o)
for i,m in enumerate(ids):
    x,y=i%cols*W*3,i//cols*H
    for k,(f,c) in enumerate(((f'c3/o{m}.bmp',(0,12,384,228)),(f'ref/m{m}.bmp',None),(f'c3/m{m}.bmp',None))):
        a=Image.open(f); a=a.crop(c) if c else a
        o.paste(a.resize((W-3,H-3),Image.LANCZOS),(x+k*W,y))
    d.text((x+3,y+3),m,fill=(255,0,80))
o.save(out)
