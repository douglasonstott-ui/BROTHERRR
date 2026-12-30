"""Cuts the lion painting into the moving parts that the plugin animates. Usage: prep_lion.py lion.jpg outdir"""
import cv2, numpy as np, sys
src, out = sys.argv[1], sys.argv[2]
O = cv2.imread(src).astype(np.float32); H, W = O.shape[:2]
Y, X = np.mgrid[0:H, 0:W].astype(np.float32)
SS = 4
def poly(pts, feather=0.0):
    m = np.zeros((H*SS, W*SS), np.uint8)
    cv2.fillPoly(m, [np.round((np.array(pts, np.float32)+.5)*SS).astype(np.int32)], 255)
    m = cv2.resize(m, (W, H), interpolation=cv2.INTER_AREA).astype(np.float32)/255
    return cv2.GaussianBlur(m, (0, 0), feather) if feather else m
def c(pts): return [(480+x/3, 420+y/3) for x, y in pts]          # coordinates read off the 3x mouth crop
def sm(a, b, v): t = np.clip((v-a)/(b-a), 0, 1); return t*t*(3-2*t)

lip = c([(236,150),(262,150),(300,147),(345,143),(400,128),(440,117),(500,112),(560,112),(620,112),(700,118),(770,120),(840,122),(880,132),(893,140)])
canL = c([(326,142),(414,138),(410,200),(400,270),(393,322),(387,330),(372,308),(350,258),(334,205)])
canR = c([(720,126),(799,122),(799,180),(786,250),(765,312),(752,330),(745,310),(740,250),(728,185)])
hole = c([(290,100),(322,175),(345,255),(352,320),(376,372),(384,396),(400,420),(432,455),(462,488),(472,512),(474,535),
          (484,524),(494,511),(506,520),(516,532),(530,519),(546,532),(560,528),(574,532),(588,524),(602,530),(614,514),(630,530),(640,522),(655,504),(668,520),(674,536),
          (686,520),(706,480),(724,440),(741,398),(750,372),(752,336),(790,300),(806,240),(812,170),(830,100)])
jawO = c([(228,140),(205,215),(205,290),(222,350),(246,420),(262,480),(285,560),(292,610),(262,690),(236,716),(236,734),(300,735),(330,745),
          (300,835),(320,858),(380,815),(410,850),(455,925),(500,900),(560,900),(625,945),(700,935),(735,930),(800,870),(850,790),(890,725),(900,700),(925,660),(905,640),(888,560),(872,470),(885,400),(912,330),(915,220),(900,140)])

# muzzle that sits in front of the jaw
U = poly([(520,300)]+[(520,470)]+lip+[(815,467),(815,300)])
U = np.where(Y > 330, U, 0) * sm(330, 350, Y) * sm(535, 556, X) * (1-sm(784, 805, X))
# jaw: lip, lower teeth, chin fur and the stretched cheek skin either side
J = poly(jawO, 2.2) * (1-poly(hole, .5))
lum = cv2.GaussianBlur(O, (0,0), .8).mean(2)
furry = sm(650, 668, Y)                                          # beard tips: cut out by brightness, not by outline
J *= 1-furry*(1-np.clip(sm(26, 62, lum)+.0, 0, 1))*sm(676, 700, Y+.12*np.abs(X-668))
flank = sm(70, 92, np.abs(X-672))*sm(622, 642, Y)               # no dark halo beside the chin: keep only the hairs
J *= 1-flank*(1-sm(34, 74, lum))
J *= sm(462, 470, Y)
T = np.maximum(poly(canL, .45), poly(canR, .45))
# inside of the mouth, with the big upper fangs painted out so they can move
I = cv2.inpaint(O.astype(np.uint8), (cv2.dilate(T, np.ones((5,5)))>.05).astype(np.uint8)*255, 4, cv2.INPAINT_TELEA).astype(np.float32)
I = np.where((T>.02)[...,None], np.minimum(I, 22), I)
Ia = poly(jawO)*0+poly([(560,440),(590,470),(598,612),(745,612),(762,470),(785,440)], 1.0)

# mane behind the chin, rebuilt by folding in the mane from each side
fill = poly(c([(236,150),(200,215),(170,330),(190,470),(215,640),(200,760),(270,880),(400,950),(640,1008),(760,1008),(860,900),(930,760),(945,640),(925,470),(950,330),(930,215),(893,140)]), 5)
fill = np.maximum(fill, sm(700, 735, Y)*sm(545, 575, X)*(1-sm(765, 795, X)))*sm(466, 474, Y)
cx = 668.
lx = 528 - (X-540)*.82 + 7*np.sin(Y/19); rx = 806 + (796-X)*.82 + 7*np.sin(Y/23)
yy = np.clip(Y+10*np.sin(X/21), 0, H-1)
L = cv2.remap(O, lx.astype(np.float32), yy.astype(np.float32), cv2.INTER_CUBIC, borderMode=cv2.BORDER_REFLECT)
R = cv2.remap(O, rx.astype(np.float32), yy.astype(np.float32), cv2.INTER_CUBIC, borderMode=cv2.BORDER_REFLECT)
k = sm(cx-26, cx+26, X + 16*np.sin(Y/13))[...,None]
M = L*(1-k)+R*k
shade = .34 + .5*np.clip((np.abs(X-cx)/125)**1.4, 0, 1)*1 + .12*sm(640, 750, Y)
M *= shade[...,None]
B = O*(1-fill[...,None]) + M*fill[...,None]

# quiet the edges where the controls sit
edge = 1-.62*np.maximum(1-sm(60, 235, X), sm(W-235, W-60, X)) - .0
edge *= 1-.60*sm(655, 750, Y); edge *= 1-.35*(1-sm(0, 110, Y))*np.maximum(1-sm(200, 420, X), sm(W-420, W-200, X))
B *= edge[...,None]
Jshade = edge

# eyes at rest: jade iris, slit-round pupil
E = O.copy()
def eye(cxe, cye, rx, ry, rot):
    a = np.deg2rad(rot); dx, dy = X-cxe, Y-cye
    u, v = (dx*np.cos(a)+dy*np.sin(a))/rx, (-dx*np.sin(a)+dy*np.cos(a))/ry
    r = np.sqrt(u*u+v*v); ang = np.arctan2(v, u)
    iris = np.stack([58+26*np.sin(ang*17), 98+34*np.sin(ang*13+1), 74+24*np.sin(ang*13+1)], -1)*(1.12-.62*r[...,None])
    iris *= (.62+.5*sm(-.9, .9, v))[...,None]
    pr = np.sqrt((dx/4.4)**2+(dy/5.6)**2); iris *= sm(.8, 1.15, pr)[...,None]
    hl = np.exp(-(((dx+4.5)/2.4)**2+((dy+4.2)/1.9)**2)); iris += hl[...,None]*np.array([215,235,220])
    m = 1-sm(.86, 1.06, r)
    halo = np.exp(-np.maximum(r-1, 0)*2.2)*(1-m)
    g = E.mean(2, keepdims=True)
    greenish = np.clip((O[...,1:2]-O[...,2:3]*1.05)/30, 0, 1)
    E[:] = E*(1-halo[...,None]*greenish*.75)
    E[:] = E*(1-m[...,None]) + iris*m[...,None]
eye(567.5, 273.5, 18.5, 12.5, 14); eye(766.8, 271.5, 18.5, 12.5, -20)
near = np.exp(-(((X-567)/34)**2+((Y-280)/24)**2)**2)+np.exp(-(((X-768)/34)**2+((Y-280)/24)**2)**2)
E *= (1-.25*near[...,None])
eb = (520, 236, 300, 80)                                          # x y w h, both eyes

# paint that catches the eye light (stored as its own channel): the mint and violet edges
b, g, r = O[...,0], O[...,1], O[...,2]
rim = np.clip((g-r*.86-6)/46, 0, 1)*np.clip((g-50)/110, 0, 1)
rim = cv2.GaussianBlur(np.maximum(rim, .55*np.clip((b-r-8)/50,0,1)*np.clip((b-60)/120,0,1)), (0,0), .9)
rim *= 1-near.clip(0,1)

# mane weight: 0 on the face, 1 where hair is free to blow, fading into the smoke
fx, fy = 667., 330.
inner = np.sqrt(((X-fx)/212)**2 + ((Y-fy-10)/262)**2)
outer = np.sqrt(((X-fx)/640)**2 + ((Y-fy)/520)**2)
mane = sm(.96, 1.75, inner)*(1-sm(.93, 1.12, outer))
mane = cv2.GaussianBlur(mane.astype(np.float32), (0,0), 7)

box = (500, 320, 336, 436)
x, y, w, h = box; s = np.s_[y:y+h, x:x+w]
def rgba(img, a):
    a = np.clip(a, 0, 1); a = np.where(a < .006, 0, a)
    return np.dstack([np.where(a[...,None] > 0, img, 0), a*255]).clip(0,255).astype(np.uint8)
jq = [cv2.IMWRITE_JPEG_QUALITY, 95]
cv2.imwrite(f'{out}/lion_base.jpg', B.clip(0,255).astype(np.uint8), jq)
cv2.imwrite(f'{out}/lion_jaw.png', rgba(O*Jshade[...,None], J)[s]); cv2.imwrite(f'{out}/lion_mouth.png', rgba(I, Ia)[s])
cv2.imwrite(f'{out}/lion_fangs.png', rgba(O, T)[s]); cv2.imwrite(f'{out}/lion_muzzle.png', rgba(O, U)[s])
x2,y2,w2,h2 = eb; cv2.imwrite(f'{out}/lion_eyes.png', E[y2:y2+h2, x2:x2+w2].clip(0,255).astype(np.uint8))
cv2.imwrite(f'{out}/lion_rim.png', (rim*255).clip(0,255).astype(np.uint8))
cv2.imwrite(f'{out}/lion_mane.png', cv2.resize((mane*255).clip(0,255), (W//8+1, H//8+1), interpolation=cv2.INTER_AREA).astype(np.uint8))
