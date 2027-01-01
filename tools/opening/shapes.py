"""The logos and marks of the start screens as outlines, in the original's own pixels."""


import math

def ell(cx,cy,rx,ry):
    k=.5523
    return f"M{cx+rx:.2f} {cy} C{cx+rx:.2f} {cy+k*ry:.2f} {cx+k*rx:.2f} {cy+ry:.2f} {cx} {cy+ry:.2f} C{cx-k*rx:.2f} {cy+ry:.2f} {cx-rx:.2f} {cy+k*ry:.2f} {cx-rx:.2f} {cy} C{cx-rx:.2f} {cy-k*ry:.2f} {cx-k*rx:.2f} {cy-ry:.2f} {cx} {cy-ry:.2f} C{cx+k*rx:.2f} {cy-ry:.2f} {cx+rx:.2f} {cy-k*ry:.2f} {cx+rx:.2f} {cy} Z"
def track(x0,y0,x1,y1,r=None):
    r=r or (y1-y0)/2; q=.4477*r
    return f"M{x0+r:.2f} {y0} L{x1-r:.2f} {y0} C{x1-q:.2f} {y0} {x1} {y0+q:.2f} {x1} {y0+r:.2f} L{x1} {y1-r:.2f} C{x1} {y1-q:.2f} {x1-q:.2f} {y1} {x1-r:.2f} {y1} L{x0+r:.2f} {y1} C{x0+q:.2f} {y1} {x0} {y1-q:.2f} {x0} {y1-r:.2f} L{x0} {y0+r:.2f} C{x0} {y0+q:.2f} {x0+q:.2f} {y0} {x0+r:.2f} {y0} Z"
def poly(*p): return 'M'+' L'.join(f"{x} {y}" for x,y in zip(p[::2],p[1::2]))+' Z'
def n(o): return f"M{89+o} 77 L{94+o} 77 L{94+o} 78.2 C{95+o} 77.1 {96.4+o} 76.5 {98+o} 76.5 C{101.8+o} 76.5 {104+o} 78.6 {104+o} 82 L{104+o} 89 L{99+o} 89 L{99+o} 81.6 C{99+o} 80 {98.2+o} 79.3 {97+o} 79.3 C{95.3+o} 79.3 {94+o} 80.3 {94+o} 82 L{94+o} 89 L{89+o} 89 Z"
GBP=["M64.3 57.4 C62 56.5 59.6 56.1 57 56.1 C47 56.1 39 64 39 73.6 C39 81 44 85.2 51.5 85.2 C54.4 85.2 57.2 84.7 59.6 83.6 L62 71.2 L51.5 71.2 L50.5 76.3 L55.3 76.3 L54.8 79.2 C54 79.5 53 79.6 51.8 79.6 C47.6 79.6 45 77.4 45 73.4 C45 67.4 50 62.3 57 62.3 C59 62.3 61 62.5 63.2 63.2 Z",
 poly(59.1,84.6,70.8,57,78.2,57,82.6,84.6,76.3,84.6,75,76.5,68.2,76.5,65,84.6)+' '+poly(70.7,71.3,74.2,71.3,73.3,65.6),
 poly(78.8,84.6,89.2,57,94.9,57,97.6,72.6,103.7,57,111.1,57,112.8,84.6,105.7,84.6,105.3,68.3,98.3,84.6,94.1,84.6,90.9,69,86.1,84.6),
 poly(111.4,84.6,116,57,132,57,131,63.2,121.2,63.2,120.3,68.3,129.1,68.3,128.1,74,119.4,74,118.5,79,128.8,79,127.9,84.6),
 "M139.7 57 L150 57 C154.5 57 157 59.4 157 63.1 C157 66.6 155.9 69 153.7 70.2 C155.9 71.4 156.9 73.6 156.9 76.5 C156.9 81.6 153 84.6 147.6 84.6 L135.2 84.6 Z M144.4 63.2 L143.5 68.3 L148.2 68.3 C150 68.3 151.1 67.1 151.1 65.4 C151.1 64 150.3 63.2 149 63.2 Z M142.8 74 L141.9 79.4 L147 79.4 C149.4 79.4 150.8 78.2 150.8 76.2 C150.8 74.8 149.9 74 148.5 74 Z",
 "M171.6 57.2 C178.2 57.2 181.8 62 181.8 68.3 C181.8 77.5 176 85.3 168.4 85.3 C161.8 85.3 158.2 80.5 158.2 74.2 C158.2 65 164 57.2 171.6 57.2 Z M171.4 62.8 C167.2 62.8 164.1 67.7 164.1 73.6 C164.1 77.3 165.8 79.7 168.7 79.7 C172.8 79.7 176 74.8 176 68.9 C176 65.2 174.3 62.8 171.4 62.8 Z",
 poly(179.4,57,186.2,57,189.5,65.9,194.6,57,201.7,57,191.6,72.5,189.9,84.6,184,84.6,185.9,71),
 "M43 88 L54.6 88 C56.9 88 57.9 89.6 57.9 92 C57.9 94.4 56.9 96 54.6 96 L46.15 96 L46.15 101 L43 101 Z M46.15 90.15 L46.15 93.85 L52.4 93.85 C53.4 93.85 53.8 93.2 53.8 92 C53.8 90.8 53.4 90.15 52.4 90.15 Z",
 poly(71.25,88,74.85,88,74.85,98,84.2,98,84.2,101,71.25,101),
 poly(101.9,88,106.2,88,113.1,101,109,101,104.1,91.6,100.9,97.4,104.4,97.4,104.4,101,95,101),
 poly(122.3,88,127,88,130.6,92,134.4,88,138.8,88,132.4,94.9,132.4,101,129,101,129,95.1),
 poly(152.75,88,166.25,88,166.25,90.35,156.15,90.35,156.15,92.8,162.45,92.8,162.45,95.35,156.15,95.35,156.15,98,166.25,98,166.25,101,152.75,101),
 "M182 88 L193.2 88 C195.4 88 196.3 89.5 196.3 91.7 C196.3 94.2 195.4 95.6 193.2 95.6 L192.5 95.6 L197.7 101 L193.1 101 L187.6 95.6 L185.15 95.6 L185.15 101 L182 101 Z M185.15 90.15 L185.15 93.35 L190.8 93.35 C191.8 93.35 192.2 92.8 192.2 91.75 C192.2 90.7 191.8 90.15 190.8 90.15 Z"]
NIN=[track(43.8,61.3,196.2,98.7)+' '+track(48.5,66,191.5,94),
 poly(58.9,71,65.3,71,72,82.9,72,71,77.25,71,77.25,89,72.3,89,64.2,75.7,64.2,89,58.9,89),
 poly(80.8,71,86,71,86,75,80.8,75),poly(80.8,77,86,77,86,89,80.8,89),n(0),
 poly(107.75,73,112.25,73,112.25,75,115.4,75,115.4,77,112.25,77,112.25,89,107.75,89,107.75,77,104.6,77,104.6,75,107.75,75),
 "M130.8 83 L120.3 83 C120.3 86.2 121 88 122.6 88 C124.2 88 125 86.6 125 84.75 L130.1 84.75 C129.3 87.8 126.7 89.5 122.7 89.5 C118 89.5 114.8 86.8 114.8 82.9 C114.8 79 118 76.3 122.8 76.3 C127.7 76.3 130.9 79 130.8 83 Z M120.4 81 L125 81 C125 79.2 124.2 78 122.7 78 C121.2 78 120.4 79.2 120.4 81 Z",
 n(43),
 "M159 71 L164 71 L164 88.8 L159 88.8 L159 88.2 C158 89 157 89.4 155.7 89.4 C151.7 89.4 149.1 86.8 149.1 82.9 C149.1 79 151.7 76.4 155.7 76.4 C157 76.4 158 76.8 159 77.6 Z M159 80.2 C158.8 79 158 78.4 157.2 78.4 C155.8 78.4 155 80 155 82.9 C155 85.8 155.8 87.4 157.2 87.4 C158.1 87.4 158.8 86.8 159 85.6 Z",
 ell(173.45,82.9,7.65,6.6)+' '+ell(173.6,82.9,2,5.1),
 ell(182.9,74,4.65,4.7)+' '+ell(182.9,74,3.55,3.6),
 "M181 71.5 L183.3 71.5 C184.6 71.5 185.1 72.1 185.1 73 C185.1 73.8 184.7 74.3 184 74.5 L185.3 76.5 L184.1 76.5 L182.95 74.6 L182 74.6 L182 76.5 L181 76.5 Z M182 72.3 L182 73.8 L183.1 73.8 C183.7 73.8 184 73.5 184 73.05 C184 72.6 183.7 72.3 183.1 72.3 Z"]

# HAL: body, haunch and head filled orange, then the lines
HFRAME=[track(70,40,170,123,4.6)+' '+track(72.05,42.05,167.9,120.95,2.9)]
HBODY=["M88.7 74.6 C89 71 90.5 68.5 92.6 64.5 C94.5 58.5 98.5 54.3 104.5 51 C109 48.9 113.5 48.3 119 48.3 C125 48.3 129.5 49.4 134 51.6 C139 54.2 143.5 57.2 146.3 60.3 C148.2 62.8 148.6 66 148 70 C147 74.6 143 77.9 137.4 77.9 C131.5 77.9 128 73.5 127.9 68.5 L127.6 65.6 L108.8 65.6 L108.6 75.4 L104 75.4 C103.6 78.4 102.4 80.4 100.8 82.4 L95.4 82.4 C93.8 80 93 78 92.8 75 Z"]
HTAIL=["M145.8 59.4 C149.3 60.3 151.6 63 151.7 66.6 C151.7 68.8 151.3 70.6 150.2 72 C149.8 69 149 65 147.6 62.6 Z"]
HEGG=[ell(111.6,68.6,3,2.75),ell(118.4,68.7,3,2.75),ell(124.9,68.4,3,2.75)]
HLINES=[HBODY[0],HTAIL[0],"M108.8 65.6 L129 65.6 C131 64.6 133.4 64.4 136 65.4","M108.8 71.9 L128.2 71.9","M93.6 70.4 C93.4 72.4 93 74 92.8 75.2","M95.2 74.6 L97.2 74.6","M99.8 75.4 L104 75.4","M104.2 73.4 L104 75.4","M105.4 67 C107 69.4 107.6 72 108.4 74.8"]
HDARK=["M94.4 80.4 L102 80.4 L100.8 83 L95.4 83 Z","M106.6 65 L109.4 65 L109.2 75.7 L107.6 75.7 C107.6 71.6 106.9 68.6 105.4 66.4 C105 65.7 105.6 65 106.6 65 Z","M88.4 74.9 L93.2 71.4 L92.9 75.4 Z"]
M3L=[poly(12.8,33.4,18.4,33.4,27.3,51.4,35.3,33.4,41.7,33.4,41.9,43.6,43.2,44,43,45.8,42,46.6,42.1,67.6,41.2,68.4,36,68.4,34.7,67.4,34.7,47.6,27.5,61.4,26.2,61.4,18.4,43.4,18.2,46,18.2,55,18.8,56,18.9,67.6,18,68.3,12,68.3,11,67.3,10.9,58,9.9,55,10.1,53.2,11.9,52.8,12.5,50.8,12.8,50.5),
 poly(86.7,33.7,108.7,33.7,108.7,39.6,100.75,39.6,100.75,53.5,101.3,55,101.4,67.6,100.6,68.5,94.6,68.5,93.7,67.2,93.7,56,92.3,53.4,92,51,93.8,50.2,95.3,50.2,95.3,39.6,86.7,39.6),
 poly(112,33.5,117.7,33.5,117.8,43,118.2,46.1,122,45.6,123.9,45.4,124.1,46.5,129.6,46.5,129.6,33.5,135.55,33.5,135.55,67.7,129.6,67.7,129.6,52.4,121,52.4,118.3,53.1,118.1,58.2,119.7,58.2,120,59.6,118.8,63.8,118.1,65.6,118.1,67.8,117,68.4,112,68.4,110.9,67.5,110.9,41,112,40.2),
 poly(140.2,33.6,160.6,33.6,160.6,39.1,146.2,39.1,146.2,47.6,154.9,47.6,154.9,53,146.2,53,146.2,61,147,61.8,160.4,61.8,160.7,63,160.7,67.2,160,68.2,145,68.2,144,68.9,140,68.7,139.2,67.8,139.1,53,140.2,51.8),
 "M163.9 33.5 L180.3 33.5 C183.6 33.5 185 35.5 185 38.6 L185 48.8 C185 52 183.6 53.7 180.2 53.8 L179.7 54.6 L186.9 67.2 L186.3 67.7 L179.9 67.7 L171.8 54.6 L170.3 54.6 L170.4 67.8 L169.4 68.5 L164 68.5 L163 67.6 L163 62.6 L161.9 60.8 L161.6 57.4 L163 57 L162.9 48.4 L163.9 47.8 Z M169.9 39.7 L179.2 39.7 L179.2 47.4 L169.9 47.4 Z",
 "M193.4 42 C193.6 32 200 24.8 209.6 24.8 C214.5 24.8 218.5 26.1 221.2 28.6 L223.3 30.8 L224.2 32.1 L226.6 32.8 L227 34.9 L226 36.2 L225.8 40 C225.6 44.3 223.6 46.6 219.9 48 C224.6 49.9 227 54 227 59.5 C227 69.8 219.5 76.7 209 76.7 C200.5 76.7 193.5 71.5 191.3 63 L190.1 60.3 L190.2 58.5 L192 57 L195 56 L201.6 56 L202.3 58.3 L203.2 59 L205.7 59 L205.9 61 L205.4 64.8 L206.8 65.9 L210 66.5 C213.5 66.5 215.8 63.8 215.8 60 C215.8 56 213 53.6 209 53.5 L204.9 53.5 L204.9 45.1 L209 45 C212.3 44.9 214.3 42.8 214.3 39.6 C214.3 36.3 212.2 34.3 209 34.3 C205.8 34.3 203.6 36.6 203.6 39.6 L203.6 42 Z"]

REG="M187.2 31.6 L189.4 31.6 C190.6 31.6 191.1 32.2 191.1 33.05 C191.1 33.8 190.7 34.3 190.05 34.5 L191.3 36.4 L190.2 36.4 L189.05 34.6 L188.15 34.6 L188.15 36.4 L187.2 36.4 Z M188.15 32.4 L188.15 33.8 L189.2 33.8 C189.8 33.8 190.1 33.5 190.1 33.1 C190.1 32.65 189.8 32.4 189.2 32.4 Z"

# Signs the font lacks, in thousandths of the em on its base line.
ALPHA="M250 -517 C110 -517 38 -410 38 -254 C38 -98 110 9 245 9 C325 9 380 -35 412 -105 C424 -25 446 7 492 7 C512 7 526 4 538 -2 L538 -62 C495 -54 484 -90 478 -190 C492 -290 508 -400 528 -506 L446 -506 C438 -460 430 -415 424 -378 C396 -465 336 -517 250 -517 Z M262 -447 C345 -447 384 -365 400 -262 C384 -140 338 -61 258 -61 C166 -61 124 -136 124 -254 C124 -372 168 -447 262 -447 Z"
GAMMA="M8 -506 L98 -506 L246 -112 L386 -506 L472 -506 L286 -18 L286 190 L200 190 L200 -18 Z"
DIAMOND="M180 -420 L330 -262 L180 -104 L30 -262 Z"
NOTE="M205 -716 L268 -716 C280 -610 452 -560 462 -400 C466 -340 450 -285 424 -240 C430 -370 380 -440 268 -482 L268 -92 C268 -20 200 30 128 30 C70 30 30 0 30 -46 C30 -106 92 -152 158 -152 C176 -152 192 -149 205 -142 Z"

def curve(*p):
    "through cubic pieces: start, then (c1,c2,end)*"
    o=[p[0]]
    for i in range(1,len(p),3):
        a,b,c,d=o[-1],p[i],p[i+1],p[i+2]
        for n in range(1,13):
            t=n/12;u=1-t; o.append(tuple(u**3*a[k]+3*u*u*t*b[k]+3*u*t*t*c[k]+t**3*d[k] for k in(0,1)))
    return o
def brownie():
    "The strokes of BROWNIE BROWN, as they stand in the small picture."
    L=[]
    def B(x):
        L.append([(x,70.2),(x,89)]); L.append(curve((x-1.2,70.5),(x+2.4,69.9),(x+4.9,70.6),(x+4.7,72.5),(x+4.5,74.2),(x+2.6,75.2),(x+.2,75.6)))
        L.append(curve((x+.2,75.6),(x+4.6,75.4),(x+8.3,79),(x+8.2,83),(x+8,87),(x+4,88.6),(x-1.2,88.4)))
    def R(x):
        L.append([(x,71),(x,88.9)]); L.append(curve((x-.8,71.5),(x+2.4,70.9),(x+5.6,71.5),(x+5.4,74),(x+5.2,76.4),(x+2.8,78.3),(x+.2,79)))
        L.append(curve((x+1.6,78.6),(x+2.8,82),(x+4.4,85.8),(x+6.4,88.8)))
    def O(x):
        k=.5523;a,b,y=4.9,8.9,79.5
        p=curve((x,y-b),(x+k*a,y-b),(x+a,y-k*b),(x+a,y),(x+a,y+k*b),(x+k*a,y+b),(x,y+b),(x-k*a,y+b),(x-a,y+k*b),(x-a,y),(x-a,y-k*b),(x-k*a,y-b),(x,y-b)); L.append(p[:26]); L.append(p[24:]+p[1:2])
    def bent(*p):
        for u,v in zip(p,p[1:]): L.append([u,v])
    def W(x): bent((x,71),(x+2.7,88.9)); bent((x+2.5,88.9),(x+5.5,71)); bent((x+5.5,71),(x+7.8,88.9)); bent((x+7.6,88.9),(x+10.2,71))
    def N(x): bent((x,88.9),(x+.3,71)); bent((x+.3,71),(x+7,88.9)); bent((x+7,88.9),(x+7.3,70.6))
    for o in (0,88.75): B(51.4+o);R(62.1+o);O(75.3+o);W(82+o);N(93.6+o)
    L.append([(103.6,70.2),(103.6,88.9)]); x=106.8
    L.append([(x,71.1),(x,88.9)]); L.append([(x-.5,71.7),(x+6,71.5)]); L.append([(x,75.9),(x+5.2,75.6)]); L.append([(x-.5,88.3),(x+8,88.1)])
    return L
def outline(p,w=1.15):
    "a stroke as one closed shape, with mitred bends"
    n=len(p); a=[];b=[]
    for i,(x,y) in enumerate(p):
        d=[]
        for q,r in ((i-1,i),(i,i+1)):
            if q>=0 and r<n:
                dx,dy=p[r][0]-p[q][0],p[r][1]-p[q][1]; l=math.hypot(dx,dy) or 1; d.append((-dy/l,dx/l))
        nx=sum(v[0] for v in d)/len(d); ny=sum(v[1] for v in d)/len(d); m=max(nx*nx+ny*ny,.3)
        a.append((x+nx/m*w/2,y+ny/m*w/2)); b.append((x-nx/m*w/2,y-ny/m*w/2))
    return a+b[::-1]
def sign(shape, page, dx=0.0, dy=0.0):
    """The warning's: 0 black, 2 yellow."""
    def at(*points):
        return [f"{v + (dy if n % 2 else dx):.3f}" for n, v in enumerate(points)]
    shape(page, 0, "M {} {} C {} {} {} {} {} {} L {} {} C {} {} {} {} {} {} L {} {} C {} {} {} {} {} {} Z".format(
        *at(.8, 3.6, 1.8, 1.9, 4.2, 1.9, 5.2, 3.6, 13.1, 17, 14.1, 18.7, 12.9, 20.4, 11, 20.4, -5, 20.4, -6.9, 20.4, -8.1, 18.7, -7.1, 17)))
    shape(page, 2, "M {} {} C {} {} {} {} {} {} L {} {} C {} {} {} {} {} {} L {} {} C {} {} {} {} {} {} Z".format(
        *at(2.3, 5.1, 2.6, 4.5, 3.4, 4.5, 3.7, 5.1, 11, 17.4, 11.3, 18, 11, 18.6, 10.3, 18.6, -4.3, 18.6, -5, 18.6, -5.3, 18, -5, 17.4)))
    shape(page, 0, "M {} {} C {} {} {} {} {} {} L {} {} C {} {} {} {} {} {} Z".format(
        *at(1.8, 8.8, 1.8, 7.4, 4.2, 7.4, 4.2, 8.8, 3.7, 13.6, 3.6, 14.5, 2.4, 14.5, 2.3, 13.6)))
    shape(page, 0, ell(3 + dx, 16.3 + dy, 1.15, 1.15))


def languages(shape, text, kana, reach, cyrillic):
    """The warning, the translators' page and the chapters of the other versions, see lay."""
    def warning(page, title, lines, link, asks, base=17.6):
        cap = min(10.4, 10.4 * 262 / reach(title, "bold", 10.4))
        wide = reach(title, "bold", cap)
        left = 120 - (wide + 25) / 2
        sign(shape, page, left + 8, base - 17.6)
        text(page, 0, title, "bold", left + 25, left + 25 + wide, base - (10.4 - cap) / 2, cap)
        for words, font, y, size in lines:
            text(page, 0, words, font, 0, 0, y, size, center=120)
        text(page, 1, "www.nintendo.com/healthsafety/", "plain", *link, 8.6 * (link[1] - link[0]) / 187)
        for words, font, y, size in asks:
            text(page, 0, words, font, 0, 0, y, size, center=120)

    warning("healthEs", "ADVERTENCIA SOBRE SALUD Y SEGURIDAD",
            [("ANTES DE COMENZAR A JUGAR, LEE CON ATENCI\u00d3N", "plain", 39.4, 8.6), ("EL FOLLETO DE PRECAUCIONES SOBRE SALUD Y", "plain", 55.4, 8.6),
             ("SEGURIDAD, EN EL QUE SE RECOGE INFORMACI\u00d3N", "plain", 71.4, 8.6), ("IMPORTANTE PARA TU SALUD Y SEGURIDAD.", "plain", 87.4, 8.6),
             ("PARA OBTENER UNA COPIA ADICIONAL CORRESPONDIENTE", "plain", 106.6, 6.6), ("A TU ZONA, VISITA ESTA P\u00c1GINA WEB:", "plain", 119.6, 6.6)],
            (37, 202, 133), [("Pulsa cualquier bot\u00f3n para continuar.", "bold", 151.4, 9.6)])
    warning("healthPt", "AVISO DE SA\u00daDE E SEGURAN\u00c7A",
            [("ANTES DE JOGAR, LEIA O MANUAL DE", "plain", 39.4, 8.6), ("SA\u00daDE E SEGURAN\u00c7A PARA CONHECER", "plain", 54.4, 8.6),
             ("INFORMA\u00c7\u00d5ES IMPORTANTES A", "plain", 69.4, 8.6), ("RESPEITO DE SUA SA\u00daDE E SEGURAN\u00c7A.", "plain", 84.4, 8.6),
             ("PARA LER O MANUAL ONLINE, VISITE O SITE:", "plain", 108, 6.6)],
            (28, 215, 122.4), [("Aperte o bot\u00e3o para continuar.", "bold", 148, 11)])
    warning("healthDe", "WARNUNG - GESUNDHEIT UND SICHERHEIT",
            [("BEVOR DU ZU SPIELEN BEGINNST, LIES BITTE DIE", "plain", 35.6, 8.6), ("GESUNDHEITS- UND SICHERHEITSHINWEISE", "plain", 51, 8.6),
             ("BEZ\u00dcGLICH WICHTIGER HINWEISE ZU DEINER", "plain", 66.6, 8.6), ("GESUNDHEITS UND SICHERHEIT DURCH.", "plain", 82.4, 8.6),
             ("UM EINE EXTRA-KOPIE DES TEXTES F\u00dcR DEINE REGION", "plain", 97.4, 6.6), ("ZU BEKOMMEN, BESUCHE BITTE FOLGENDE WEBSEITE:", "plain", 109.2, 6.6)],
            (28, 215, 122.4), [("Dr\u00fccke einen beliebigen Knopf oder", "bold", 142.4, 7.4), ("eine beliebige Taste, um fortzufahren.", "bold", 152.8, 7.4)], 18.6)
    warning("healthFr", "ATTENTION - SANTE ET SECURITE",
            [("AVANT DE JOUER, LISEZ LE LIVRET", "plain", 37, 8.6), ("DE PRECAUTIONS POUR DES INFORMATIONS", "plain", 55, 8.6),
             ("IMPORTANTES SUR VOTRE SANTE ET SECURITE.", "plain", 73, 8.6),
             ("POUR OBTENIR UN EXEMPLAIRE SUPPLEMENTAIRE", "plain", 93, 6.6), ("CORRESPONDANT A VOTRE REGION,", "plain", 107, 6.6),
             ("CONNECTEZ-VOUS A L'ADRESSE SUIVANTE :", "plain", 120.7, 6.6)],
            (36.7, 201, 135.6), [("Appuyez sur n'importe quel bouton pour continuer.", "bold", 152, 7.8)], 18.6)

    # Japanese, with the small kana over the harder words in gray, 3.
    sign(shape, "healthJa", 46, 3.2)
    for words, left, right, middle in (
            ("\u8b66\u544a-\u5065\u5eb7\u3068\u5b89\u5168\u306e\u305f\u3081\u306b", 60, 199, 15.4),
            ("\u3042\u305d\u3076\u307e\u3048\u306b\u53d6\u6271\u8aac\u660e\u66f8\u306e\u300c\u5b89\u5168\u306b\u4f7f\u7528", 25, 205, 44.6),
            ("\u3057\u3066\u3044\u305f\u3060\u304f\u305f\u3081\u306b\u2026\u300d\u3092\u304a\u3088\u307f\u304f\u3060\u3055\u3044\u3002", 25, 220, 60.6),
            ("\u3053\u3053\u306b\u306f\u3042\u306a\u305f\u306e\u5065\u5eb7\u3068\u5b89\u5168\u306e\u305f\u3081\u306e\u5927\u5207", 25, 215, 79.8),
            ("\u306a\u5185\u5bb9\u304c\u304b\u304b\u308c\u3066\u3044\u307e\u3059\u3002", 25, 143, 98.8),
            ("\u3053\u306e\u306a\u3044\u3088\u3046\u306f\u30db\u30fc\u30e0\u30da\u30fc\u30b8\u3067\u3082\u307f\u308b\u3053\u3068\u304c\u3067\u304d\u307e\u3059\u3002", 20, 224, 119.6),
            ("\u3064\u3065\u3051\u308b\u306b\u306f\u306a\u306b\u304b\u30dc\u30bf\u30f3\u3092\u304a\u3057\u3066\u304f\u3060\u3055\u3044\u3002", 17, 227, 150.6)):
        kana("healthJa", 0, words, left, right, middle)
    for words, left, right, middle in (
            ("\u3051\u3044\u3053\u304f", 59, 83, 5.4), ("\u3051\u3093\u3053\u3046", 95, 119, 5.4), ("\u3042\u3093\u305c\u3093", 130, 154, 5.4),
            ("\u3068\u308a\u3042\u3064\u304b\u3044\u305b\u3064\u3081\u3044\u3057\u3087", 82, 138, 35.4), ("\u3042\u3093\u305c\u3093", 153, 177, 35.4), ("\u3057\u3088\u3046", 186, 204, 35.4),
            ("\u3051\u3093\u3053\u3046", 104, 128, 70.4), ("\u3042\u3093\u305c\u3093", 134, 158, 70.4), ("\u305f\u3044\u305b\u3064", 193, 217, 70.4),
            ("\u306a\u3044\u3088\u3046", 33, 57, 89.4)):
        kana("healthJa", 3, words, left, right, middle)
    text("healthJa", 1, "www.nintendo.co.jp/anzen/", "plain", 53, 189, 134, 7.8)

    def rule(page, left, right, y):
        shape(page, 2, poly(left, y, right, y, right, y + .8, left, y + .8))

    def english(page, number):
        text(page, 0, "The", "bold", 15, 32, 16, 7.6)
        text(page, 0, "MOTHER 3", "plain", 14.2, 142.4, 36.8, 19.4, narrow=.94)
        text(page, 0, "FAN TRANSLATION", "bold", 15, 141.4, 47.9, 8.6)
        for n, line in enumerate(("THIS IS A FREE, UNOFFICIAL TRANSLATION MADE", "ENTIRELY BY MOTHER / EARTHBOUND FANS.", "PLEASE SUPPORT THIS SERIES BY PURCHASING",
                                  "OFFICIAL MERCHANDISE, INCLUDING THE", "OFFICIAL TRANSLATION IF ONE IS EVER RELEASED.")):
            text(page, 0, line, "bold", 15, 226, 66.2 + 12 * n, 6.2, justify=True)
        text(page, 0, "\u2013 The Fan Translation Team", "bold", 88, 225, 131.9, 7.7, slant=.2)
        text(page, 0, "MOTHER3.FOBBY.NET", "plain", 126, 225, 142, 6)
        text(page, 1, "English", "bold", 15, 47, 131.9, 7.5, slant=.2)
        text(page, 1, number, "bold", 15, 33, 142, 6, slant=.2)
        rule(page, 14, 168, 54.1)
        rule(page, 14, 228, 119.1)

    english("fan", "v1.3")
    english("fan12", "v1.2")

    text("fanPt", 0, "MOTHER 3", "plain", 14.2, 142.4, 36.8, 19.4, narrow=.94)
    text("fanPt", 0, "TRADU\u00c7\u00c3O DE F\u00c3S", "bold", 15, 141.4, 47.9, 7.8)
    for n, (line, right) in enumerate((("ESTA \u00c9 UMA TRADU\u00c7\u00c3O N\u00c3O OFICIAL E GRATUITA", 226), ("FEITA INTEIRAMENTE POR F\u00c3S DE MOTHER /", 226), ("EARTHBOUND. D\u00ca O SEU APOIO \u00c0 S\u00c9RIE", 226),
                                       ("ADQUIRINDO PRODUTOS OFICIAIS, COMO TAMB\u00c9M A", 226), ("TRADU\u00c7\u00c3O OFICIAL, SE UM DIA ESTA FOR LAN\u00c7ADA.", 224))):
        text("fanPt", 0, line, "bold", 15, right, 66.6 + 12 * n, 5.6 if n > 2 else 6, justify=True, narrow=.97 if n == 3 else 1)
    text("fanPt", 1, "Portugu\u00eas (BR) v1.0", "bold", 14.4, 101, 131.9, 6.6, slant=.2)
    text("fanPt", 0, "\u2013 Equipe da tradu\u00e7\u00e3o", "bold", 119, 224, 131.9, 7.5, slant=.2)
    text("fanPt", 0, "MOTHER3.FOBBY.NET", "plain", 14.6, 104, 142, 6)
    text("fanPt", 0, "/ EARTHBOUNDBRASIL.COM", "plain", 109, 225.4, 142, 6)
    rule("fanPt", 14, 149, 54.1)
    rule("fanPt", 14, 228, 119.1)

    text("fanFr", 0, "MOTHER 3", "plain", 14.2, 142.4, 36.8, 19.4, narrow=.94)
    text("fanFr", 0, "TRADUCTION FRAN\u00c7AISE", "bold", 15, 141.4, 48.3, 7.4)
    for n, line in enumerate(("CETTE TRADUCTION GRATUITE ET NON", "OFFICIELLE A \u00c9T\u00c9 R\u00c9ALIS\u00c9E EN INT\u00c9GRALIT\u00c9", "PAR DES FANS DE MOTHER / EARTHBOUND.",
                              "MERCI DE SOUTENIR LA S\u00c9RIE MOTHER", "EN ACHETANT DES PRODUITS OFFICIELS.")):
        text("fanFr", 0, line, "bold", 14, 226, 66.2 + 12 * n, 6, justify=True)
    text("fanFr", 1, "Fran\u00e7ais", "bold", 14, 51, 132, 7.2, slant=.2)
    text("fanFr", 1, "v1.9.1", "bold", 14, 38.5, 142, 6, slant=.2)
    text("fanFr", 0, "L'\u00e9quipe de traduction", "bold", 109, 226, 132, 7.5, slant=.2)
    text("fanFr", 0, "MOTHER3VF.FREE.FR", "plain", 120, 226, 142, 6)
    rule("fanFr", 14, 168, 54.1)
    rule("fanFr", 14, 228, 119.1)

    text("fanEs", 0, "MOTHER 3", "plain", 31, 139.4, 37, 16, narrow=.94)
    text("fanEs", 0, "EN CASTELLANO", "bold", 32, 114.4, 48.4, 7.2)
    text("fanEs", 0, "v1.2", "bold", 119.6, 139, 48.4, 6.6, slant=.2)
    for n, (line, right) in enumerate((("ESTA ES UNA TRADUCCI\u00d3N GRATUITA Y", 198), ("NO OFICIAL CREADA POR FANS DE LA", 187), ("SAGA MOTHER/EARTHBOUND. APOYA LA", 205),
                                       ("FRANQUICIA ORIGINAL COMPRANDO", 187), ("MERCHANDISING OFICIAL, INCLUYENDO", 200.4), ("LA TRADUCCI\u00d3N OFICIAL SI ALGUNA VEZ", 202), ("LLEGASE A SALIR.", 103))):
        text("fanEs", 0, line, "bold", 31, right, 62 + 10.8 * n, 6)
    rule("fanEs", 30.6, 199, 52.2)

    text("fanDe", 0, "DIES IST EINE KOSTENLOSE UND INOFFIZIELLE \u00dcBERSETZUNG", "bold", 7.4, 232.6, 106.8, 5.8)
    text("fanDe", 0, "DIE VON EINEM MOTHER/EARTHBOUND FAN ERSTELLT WURDE", "bold", 7.4, 232.6, 115.9, 5.8)
    text("fanDe", 0, "Deutsch", "bold", 8, 40.6, 133.6, 7, slant=.2)
    text("fanDe", 0, "v1.2", "plain", 9.4, 25.6, 142.8, 6.2)
    text("fanDe", 0, "Fan-\u00dcbersetzung von", "bold", 142.6, 233, 133.6, 7, slant=.2)
    text("fanDe", 0, "Madokami / Youmu", "plain", 154, 233, 142.8, 6.8)
    rule("fanDe", 7, 233, 94.9)
    rule("fanDe", 7, 233, 120.9)

    for n, (line, right) in enumerate((("Questa traduzione \u00e8 un prodotto non ufficiale,", 211), ("e pertanto non destinato alla vendita.", 173), ("Supporta Nintendo acquistando le release e", 198),
                                       ("il merchandise ufficiale di MOTHER/EarthBound!", 216))):
        text("fanIt", 0, line, "plain", 9, right, 33 + 14 * n, 7.4)
    text("fanIt", 0, "-snifit", "plain", 139, 165.6, 125, 7.4)


    # The chapters: small capitals and a name below, as in English.
    for tongue, word, names in (
            ("Es", "CAP\xcdTULO", ("La noche del funeral", "La aventura del ladr\xf3n", "El buhonero misterioso", "El Club Titib\xfa", "La Torre del Trueno", "Campo de girasoles", "Las siete Agujas", "Todas las cosas...")),
            ("Pt", "CAP\xcdTULO", ("A Noite do Funeral", "A Aventura de um Ladr\xe3o", "O Misterioso Mascate", "Clube Titiboo", "Torre do Trov\xe3o", "Campos de Girass\xf3is", "As Sete Agulhas", "Todas as Coisas")),
            ("De", "KAPITEL", ("Die Beisetzungsnacht", "Diebisches Abenteuer", "Der suspekte Kr\xe4mer", "Club Titiboo", "Der Donnerturm", "Die Sonnenblumenfelder", "Die sieben Nadeln", "Alle Dinge...")),
            ("It", "CAPITOLO", ("Notte del Funerale", "Storia di un Ladro", "L'Imbroglione", "Club Titiboo", "Torre Fulminante", "Campo di Girasoli", "I Sette Aghi", "Finale")),
            ("Fr", "CHAPITRE", ("La nuit des fun\u00e9railles", "Une aventure de voleur", "Le colporteur suspect", "Le club Titiboo", "La tour du Tonnerre", "Des champs de tournesols", "Les sept Aiguilles", "Toutes les choses..."))):
        for n, name in enumerate(names, 1):
            page = f"chapter{n}{tongue}"
            first, rest, number = reach(word[0], "bold", 13.6), reach(word[1:], "bold", 10.7), reach(str(n), "bold", 13.6)
            x = 120 - (first + rest + number + 6) / 2
            text(page, 0, word[0], "bold", 0, 0, 66.9, 13.6, center=x + first / 2)
            text(page, 0, word[1:], "bold", x + first + .8, x + first + .8 + rest, 66.9, 10.7)
            text(page, 0, str(n), "bold", 0, 0, 66.9, 13.6, center=x + first + rest + 6 + number / 2)
            text(page, 0, name, "plain", 0, 0, 88, 9.5, slant=.2, center=120)
    for n, name in enumerate(("\u041d\u043e\u0447\u044c \u043f\u043e\u0445\u043e\u0440\u043e\u043d", "\u041f\u0440\u0438\u043a\u043b\u044e\u0447\u0435\u043d\u0438\u0435 \u0432\u043e\u0440\u0430", "\u0421\u0442\u0440\u0430\u043d\u043d\u044b\u0439 \u0442\u043e\u0440\u0433\u043e\u0432\u0435\u0446", "\u041a\u043b\u0443\u0431 \u0422\u0438\u0442\u0438\u0431\u0443", "\u0411\u0430\u0448\u043d\u044f \u0433\u0440\u043e\u0437\u044b", "\u041f\u043e\u0434\u0441\u043e\u043b\u043d\u0435\u0447\u043d\u044b\u0435 \u043f\u043e\u043b\u044f", "\u0421\u0435\u043c\u044c \u0438\u0433\u043b", "\u0412\u0441\u0435 \u0432\u0435\u0449\u0438..."), 1):
        page = f"chapter{n}Ru"
        x = cyrillic(page, 0, "\u0413", 86, 66.9, 13.6, heavy=True)
        x = cyrillic(page, 0, "\u041b\u0410\u0412\u0410", x + .6, 66.9, 10.7, heavy=True)
        cyrillic(page, 0, str(n), x + 5, 66.9, 13.6, heavy=True)
        cyrillic(page, 0, name, 0, 88, 9.5, slant=.2, center=120)
    for n, name in enumerate(("\u3068\u3080\u3089\u3044\u306e\u591c", "\u6ce5\u68d2\u30a2\u30c9\u30d9\u30f3\u30c1\u30e3\u30fc", "\u3042\u3084\u3057\u3044\u884c\u5546\u4eba", "\u30c1\u30c1\u30d6\u30fc\u306e\u5287\u5834", "\u30a4\u30ab\u30c5\u30c1\u306e\u5854", "\u3072\u307e\u308f\u308a\u306e\u9ad8\u539f", "\uff17\u3064\u306e\u91dd", "\u306a\u306b\u3082\u304b\u3082\u3000\u306a\u306b\u3082\u304b\u3082"), 1):
        page = f"chapter{n}Ja"
        kana(page, 0, "\u7b2c" + chr(0xFF10 + n) + "\u7ae0", 98.5, 141.5, 56)
        kana(page, 0, name, 120 - 7.2 * len(name), 120 + 7.2 * len(name), 81)



def lay(shape, text):
    """Every page: shapes and lines of text, each with the number of its ink."""
    # The warning goes over the whole width of the screen: 0 black, 1 link, 2 sign.
    sign(shape, "health")
    text("health", 0, "WARNING - HEALTH AND SAFETY", "bold", 0, 0, 17.6, 10.4, center=132)
    for n, line in enumerate(("BEFORE PLAYING, READ THE HEALTH", "AND SAFETY PRECAUTIONS BOOKLET", "FOR IMPORTANT INFORMATION", "ABOUT YOUR HEALTH AND SAFETY.")):
        text("health", 0, line, "plain", 0, 0, 39.4 + 15 * n, 8.6, center=120)
    text("health", 0, "TO GET AN EXTRA COPY FOR YOUR REGION, GO ONLINE AT", "plain", 0, 0, 108, 6.6, center=120)
    text("health", 1, "www.nintendo.com/healthsafety/", "plain", 28, 215, 122.4, 8.6)
    text("health", 0, "Press any button to continue.", "bold", 22, 217, 148, 11)

    for path in GBP:
        shape("player", 0, path)
    for path in NIN:
        shape("maker", 0, path)

    text("writer", 0, "SHIGESATO ITOI", "plain", 73, 168, 84.9, 9.5)

    for stroke in brownie():
        shape("brownie", 0, poly(*(round(v, 2) for xy in outline(stroke) for v in xy)))

    # 0 frame and name, 1 line, 2 fur, 3 egg
    shape("studio", 0, HFRAME[0])
    for path in HBODY + HTAIL:
        shape("studio", 2, path)
    shape("studio", 1, poly(108.8, 66, 128, 66, 128, 72, 108.8, 72))
    for path in HEGG:
        shape("studio", 3, path)
    for path in HDARK:
        shape("studio", 1, path)
    text("studio", 0, "HAL LABORATORY, INC.", "bold", 79, 161, 111.8, 6.2, narrow=.84)

    for path in HLINES:
        shape("dog", 0, path)

    for path in M3L:
        shape("logo", 0, path)
    shape("logo", 1, ell(65.3, 50.2, 21.2, 21.2))
    shape("logo", 2, ell(189, 34, 4.1, 4.1) + " " + ell(189, 34, 3.3, 3.3))
    shape("logo", 2, REG)

    text("newGame", 0, "NEW GAME", "bold", 0, 0, 0, 6.4, center=0)
    text("load", 0, "LOAD", "bold", 0, 0, 0, 6.4, center=0)
    text("soundPlayer", 0, "SOUND PLAYER", "bold", 0, 0, 0, 6.4, center=0)
    for page, words in (("newGameEs", "NUEVA PARTIDA"), ("loadEs", "CARGAR"), ("soundPlayerEs", "REPRODUCTOR"),
                        ("newGamePt", "NOVO JOGO"), ("loadPt", "ABRIR"), ("soundPlayerPt", "PLAYER DE \u00c1UDIO"),
                        ("newGameDe", "NEUES SPIEL"), ("loadDe", "LADEN"), ("soundPlayerDe", "MUSIK"),
                        ("newGameIt", "NUOVO GIOCO"), ("loadIt", "CARICA"),
                        ("newGameFr", "NOUVELLE PARTIE"), ("loadFr", "CHARGER"), ("soundPlayerFr", "LECTEUR AUDIO")):
        text(page, 0, words, "bold", 0, 0, 0, 6.4, center=0)
    text("scenarioEs", 0, "Guion: \u00a9 SHIGESATO ITOI", "bold", 0, 0, 143.9, 6.2, center=120)
    text("soundEs", 0, "Sonido: \u00a9 HAL Laboratory, Inc.", "bold", 0, 0, 152.9, 6.2, center=120)
    text("scenarioFr", 0, "Sc\u00e9nario : \u00a9 SHIGESATO ITOI", "bold", 0, 0, 143.9, 6.2, center=120)
    text("soundFr", 0, "Son : \u00a9 HAL Laboratory, Inc.", "bold", 0, 0, 152.9, 6.2, center=120)
    text("bonus", 0, "BONUS FEATURES", "bold", 0, 0, 0, 6.4, center=0)  # this version's own
    for page, words in (("bonusEs", "FUNCIONES EXTRA"), ("bonusPt", "RECURSOS EXTRAS"), ("bonusDe", "BONUS-FEATURES"), ("bonusIt", "CONTENUTI EXTRA"), ("bonusFr", "FONCTIONS BONUS")):
        text(page, 0, words, "bold", 0, 0, 0, 6.4, center=0)
    text("copyright", 0, "\u00a9 2006 Nintendo", "bold", 0, 0, 134.9, 6.2, center=120)
    text("scenario", 0, "Scenario: \u00a9 SHIGESATO ITOI", "bold", 0, 0, 143.9, 6.2, center=120)
    text("sound", 0, "Sound: \u00a9 HAL Laboratory, Inc.", "bold", 0, 0, 152.9, 6.2, center=120)
    # What the original has not: this version's name below the logo, and who made it.
    text("remastered", 0, "REMASTERED", "bold", 87.6, 186.0, 73.0, 6.4)
    text("remaster", 0, "Remaster: 2026 JosiahG2502-Glitch", "bold", 0, 0, 161.9, 6.2, center=120)

    # The chapters' titles: small capitals, and the name below them.
    names = (("Night of the Funeral", 66, 175), ("Thief Adventure", 77, 162), ("The Suspicious Peddler", 60, 180), ("Club Titiboo", 88, 152),
             ("Tower of Thunder", 72, 167), ("Sunflower Fields", 76, 164), ("The Seven Needles", 71, 168), ("All Things...", 90, 151))
    for n, (name, left, right) in enumerate(names, 1):
        page = f"chapter{n}"
        text(page, 0, "C", "bold", 77.3, 0, 66.9, 13.6)
        text(page, 0, "HAPTER", "bold", 88.6, 147.4, 66.9, 10.7)
        text(page, 0, str(n), "bold", 0, 0, 66.9, 13.6, center=157.4)
        text(page, 0, name, "plain", left - .6, right, 88, 9.5, slant=.2)
