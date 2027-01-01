from PIL import Image
import sys
ids=sys.argv[1].split(',');W=480;H=270
o=Image.new('RGB',(W*4,H*((len(ids)+1)//2)))
for i,m in enumerate(ids):
    a=Image.open(f'sweepE/{m}.png').convert('RGB')
    if i==0: print(a.size)
    o.paste(a.resize((W-4,H-4),0),(i%2*2*W,i//2*H)); o.paste(Image.open(f'sweepD/{m}.png').convert('RGB').resize((W-4,H-4),Image.LANCZOS),((i%2*2+1)*W,i//2*H))
o.save('cmp.png')
