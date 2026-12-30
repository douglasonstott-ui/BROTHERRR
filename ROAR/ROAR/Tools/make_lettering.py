"""Hand-built lettering for ROAR: every stroke is a tusk or claw, drawn here from curves (no font). 
Usage: make_lettering.py lion.jpg outdir [pride]   -> logo.png, word_roar.png (word_pride.png only when asked: that one is approved)"""
import sys, cv2, numpy as np
rng = np.random.default_rng(11)

def curve(pts, n=160):                                              # smooth path through the points
    p = np.array(pts, float); p = np.vstack([2*p[0]-p[1], p, 2*p[-1]-p[-2]]); out = []
    for i in range(1, len(p)-2):
        t = np.linspace(0, 1, n//(len(p)-3), endpoint=False)[:, None]
        out.append(.5*((2*p[i])+(-p[i-1]+p[i+1])*t+(2*p[i-1]-5*p[i]+4*p[i+1]-p[i+2])*t**2+(-p[i-1]+3*p[i]-3*p[i+1]+p[i+2])*t**3))
    return np.vstack(out+[p[-2:-1]])
def tusk(m, pts, widths, tf, val=1.0):
    c = curve(pts); w = np.interp(np.linspace(0, 1, len(c)), np.linspace(0, 1, len(widths)), widths)
    w = np.convolve(np.pad(w, 9, 'edge'), np.ones(19)/19, 'valid')*np.minimum(1, np.minimum(np.arange(len(w))/6+(widths[0] > 3), np.arange(len(w))[::-1]/6+(widths[-1] > 3)))
    d = np.gradient(c, axis=0); d /= np.linalg.norm(d, axis=1, keepdims=True)+1e-9; nn = np.stack([-d[:, 1], d[:, 0]], 1)
    a, b = tf(c+nn*w[:, None]/2), tf(c-nn*w[:, None]/2)
    for i in range(len(c)-1): cv2.fillConvexPoly(m, np.round(np.array([a[i], a[i+1], b[i+1], b[i]])*16).astype(np.int32), val, cv2.LINE_AA, 4)
    for q, r in ((c[0], w[0]), (c[-1], w[-1])):
        if r > 5: cv2.circle(m, tuple(np.round(tf(q[None])[0]).astype(int)), int(r*.48*tf.s), val, -1, cv2.LINE_AA)

STEM = ([(24, 0), (15, 48), (17, 100), (30, 153)], [25, 26, 23, 1]); HORN = ([(40, 8), (12, 7), (-13, -9)], [15, 17, 1])
G = dict(
 R=[STEM, HORN, ([(17, 17), (62, 1), (93, 34), (66, 70), (25, 80)], [7, 21, 28, 17, 1]), ([(34, 66), (66, 92), (82, 128), (113, 152)], [5, 25, 20, 1])],
 T=[STEM, HORN, ([(17, 17), (62, 1), (93, 34), (66, 70), (25, 80)], [7, 21, 28, 17, 1]), ([(34, 66), (66, 92), (86, 132), (128, 150), (172, 132), (180, 92), (163, 74)], [5, 26, 19, 9, 6.5, 6, 5])],
 O=[([(74, -9), (18, 12), (3, 74), (28, 134), (66, 146)], [1, 22, 29, 20, 1]), ([(36, 157), (92, 140), (110, 78), (92, 18), (52, 8)], [1, 21, 29, 20, 1])],
 A=[([(66, -14), (46, 40), (26, 96), (-6, 154)], [6, 24, 25, 1]), ([(44, -8), (68, 34), (84, 92), (116, 154)], [1, 25, 28, 1]), ([(24, 88), (54, 95), (88, 84)], [8, 12, 8]),
    ([(40, 92), (41, 104), (38, 117)], [10, 9, 1]), ([(56, 92), (57, 110), (55, 127)], [12, 10, 1]), ([(73, 90), (74, 102), (76, 114)], [10, 9, 1])],
 P=[STEM, HORN, ([(17, 17), (62, 1), (95, 38), (70, 80), (22, 92)], [7, 21, 28, 18, 1])],
 I=[([(26, 0), (17, 50), (19, 100), (30, 153)], [25, 26, 23, 1]), ([(46, 2), (18, 9), (-10, -7)], [1, 17, 1]), ([(22, 70), (36, 66), (46, 54)], [14, 9, 1])],
 D=[STEM, HORN, ([(12, 14), (72, 6), (104, 68), (74, 126), (10, 152)], [6, 23, 30, 21, 1])],
 E=[STEM, ([(6, 6), (50, 10), (92, -10)], [16, 21, 1]), ([(16, 72), (48, 74), (76, 58)], [14, 17, 1]), ([(20, 128), (58, 138), (100, 118)], [6, 22, 1])])
ADV = dict(R=104, O=120, A=112, P=100, I=50, D=112, E=98, T=190)

def wreck(m, at, u):                                                 # broken, splintered, dirty
    H, W = m.shape; Y, X = np.mgrid[0:H, 0:W].astype(np.float32)
    def shard(cell, a):                                              # straight-edged noise: corners instead of curves
        n = rng.uniform(-1, 1, (int(H/cell)+3, int(W/cell)+3)).astype(np.float32); return cv2.remap(n, X/cell, Y/cell, cv2.INTER_LINEAR)*a
    m = cv2.remap(m, X+shard(17*u, 8*u)+shard(7*u, 2.6*u), Y+shard(17*u, 6*u)+shard(7*u, 2.6*u), cv2.INTER_LINEAR)
    solid = m.copy(); hard = (m > .5).astype(np.uint8); cs = [c[:, 0, :].astype(float) for c in cv2.findContours(hard, cv2.RETR_CCOMP, cv2.CHAIN_APPROX_NONE)[0] if len(c) > 60*u]
    soft = cv2.GaussianBlur(m, (0, 0), 4*u); gx, gy = cv2.Sobel(soft, cv2.CV_32F, 1, 0), cv2.Sobel(soft, cv2.CV_32F, 0, 1)
    def tri(img, p, d, L, w, v): q = np.array([-d[1], d[0]]); cv2.fillPoly(img, [np.round(np.array([p+q*w/2, p+d*L, p-q*w/2])*16).astype(np.int32)], v, cv2.LINE_AA, 4)
    out, cut = np.zeros_like(m), np.zeros_like(m)
    for c in cs:
        i = rng.uniform(0, 12*u)
        while i < len(c):
            p = c[int(i)]; g = np.array([gx[int(p[1]), int(p[0])], gy[int(p[1]), int(p[0])]]); g /= np.linalg.norm(g)+1e-6
            lean = np.array([rng.normal(0, .35), .75+rng.normal(0, .3)]); k = rng.random()
            if k < .52: d = -g+lean*.7; d /= np.linalg.norm(d)+1e-6; tri(out, p+g*3*u, d, rng.uniform(9, 19)*u*(1.7 if rng.random() < .2 else 1), rng.uniform(7, 13)*u, 1)      # splinters, mostly torn downward
            elif k < .86: d = g-lean*.4; d /= np.linalg.norm(d)+1e-6; tri(cut, p-g*2*u, d, rng.uniform(10, 24)*u, rng.uniform(4, 9)*u, 1)                                    # bites
            i += rng.uniform(15, 36)*u
    m = np.maximum(m, out)*(1-cut)
    for tf in at:                                                    # long claw rips straight through the letter
        x, a = rng.uniform(20, 75), rng.uniform(-.5, -.25)
        for j in range(3):
            c = np.array([x+j*11, rng.uniform(40, 105)]); L = rng.uniform(26, 48); s = np.zeros_like(m); d = np.array([a, 1.]); tusk(s, [c-d*L, c+[rng.uniform(-1.5, 1.5), 0], c+d*L], [.4, rng.uniform(2.6, 4.4), .4], tf); m *= 1-s
    def grain(s): n = cv2.GaussianBlur(rng.standard_normal((H, W)).astype(np.float32), (0, 0), s); return n/n.std()
    edge = np.exp(-cv2.distanceTransform((m > .5).astype(np.uint8), cv2.DIST_L2, 5)/(9*u)); patch = np.clip(grain(20*u)*.5+.45, 0, 1)
    streak = cv2.warpAffine(cv2.GaussianBlur(rng.standard_normal((2*H, 2*W)).astype(np.float32), (0, 0), sigmaX=1.1*u, sigmaY=11*u), np.float32([[1, .42, -W*.4], [0, 1, -H*.4]]), (W, H)); streak /= streak.std()
    worn = streak*.85+grain(1.3*u)*.35+edge*.5+patch*1.0; m *= 1-np.clip((worn-2.25)*4, 0, 1)                                         # dry-brush scrapes, not dots
    for _ in range(int(70*W/1500)):                                  # grit thrown off the letters
        y, x = np.where(out > .5); 
        if not len(x): break
        k = rng.integers(len(x)); q = np.array([x[k], y[k]])+rng.normal(0, 9*u, 2)+[0, 5*u]; z = rng.uniform(.6, 2.6)*u; cv2.fillPoly(m, [np.round((q+rng.normal(0, z, (4, 2)))*16).astype(np.int32)], 1, cv2.LINE_AA, 4)
    return m

def word(text, scale, W, H, x0, y0, savage=False):
    m = np.zeros((H, W), np.float32); eye = m.copy(); x = x0; at = []
    for i, ch in enumerate(text):
        rot = np.deg2rad([-2.5, 1.5, -1, 2][i % 4]); dy = [2, -3, 3, -1][i % 4]
        def tf(p, x=x, rot=rot, dy=dy): q = p-np.array([50, 75]); return np.stack([(q[:, 0]*np.cos(rot)-q[:, 1]*np.sin(rot)+50)*scale+x, (q[:, 0]*np.sin(rot)+q[:, 1]*np.cos(rot)+75+dy)*scale+y0], 1)
        tf.s = scale; at.append(tf)
        for k, (pts, wd) in enumerate(G[ch]):
            if k and ch in 'OA' and k == 1:                          # where two claws cross, one is carved in front of the other
                g = np.zeros_like(m); tusk(g, pts, [v+(9 if v > 3 else 3) for v in wd], tf); m *= 1-g*.0 if ch == 'A' else 1-g
            tusk(m, pts, wd, tf)
        if ch == 'O': tusk(eye, [(55, 34), (59, 72), (55, 114)], [1, 17, 1], tf)
        if ch == 'T': tusk(m, [(167, 86), (150, 62), (166, 28)], [5, 27, 1], tf); tusk(m, [(165, 84), (172, 56), (190, 40)], [5, 18, 1], tf)   # the tail
        x += ADV[ch]*scale
    # knapped edges: big slow wobble plus chips, like flint and split bone
    def noise(s, a): n = cv2.GaussianBlur(rng.standard_normal((H, W)).astype(np.float32), (0, 0), s); return n/n.std()*a
    Y, X = np.mgrid[0:H, 0:W].astype(np.float32); u = scale/2.6
    dx, dy = noise(9*u, 2.0*u)+noise(2.6*u, .55*u), noise(9*u, 2.0*u)+noise(2.6*u, .55*u)
    m = cv2.remap(m, X+dx, Y+dy, cv2.INTER_LINEAR); eye = cv2.remap(eye, X+dx*.4, Y+dy*.4, cv2.INTER_LINEAR)
    for tf in at:                                                    # hunting scars
        for _ in range(5):
            a = np.array([rng.uniform(0, 100), rng.uniform(0, 140)]); L = rng.uniform(12, 30); th = rng.uniform(.9, 1.4)
            s = np.zeros_like(m); tusk(s, [a, a+[L*.5*np.cos(th)+2, L*.5*np.sin(th)], a+[L*np.cos(th), L*np.sin(th)]], [.5, 3.0, .5], tf); m *= 1-s
    if savage: m = wreck(m, at, u)
    return np.clip(m, 0, 1), eye, at

def logo(path):
    W, H = 1520, 560; S = 2.62; m, eye, at = word('ROAT', S, W, H, 62, 74, True); Y, X = np.mgrid[0:H, 0:W].astype(np.float32)
    art = cv2.imread(sys.argv[1]).astype(np.float32); t = cv2.resize(art[330:700, 170:560], (W, W*370//390), interpolation=cv2.INTER_CUBIC)[420:420+H]
    t = np.clip((t-t.min())/(np.percentile(t, 99.3)-t.min()), 0, 1); lum = (t**.8).mean(2, keepdims=True)*1.35+.16
    stops = np.array([[214, 246, 196], [206, 150, 196], [150, 62, 178], [66, 20, 96]], np.float32)       # mint, lilac, magenta, plum (BGR)
    u = np.clip((Y/H-.14)/.70, 0, 1)*3; k = np.minimum(u.astype(int), 2); fr = (u-k)[..., None]
    fill = (stops[k]*(1-fr)+stops[k+1]*fr)*np.clip(lum, 0, 1.25)*1.12
    hard = cv2.morphologyEx((m > .5).astype(np.uint8), cv2.MORPH_CLOSE, np.ones((9, 9), np.uint8)); din = cv2.distanceTransform(hard, cv2.DIST_L2, 5); hgt = cv2.GaussianBlur(np.minimum(din, 24), (0, 0), 2.2)
    gx, gy = cv2.Sobel(hgt, cv2.CV_32F, 1, 0), cv2.Sobel(hgt, cv2.CV_32F, 0, 1); lit = np.clip((gx*.45+gy*.9)/8, -1, 1)[..., None]                    # carved round
    fill = fill*(1+.55*np.minimum(lit, 0))+np.array([222, 255, 214])*np.clip(lit-.35, 0, 1)*.95
    fill = fill*(1-eye[..., None])+np.array([200, 255, 170])*eye[..., None]
    both = np.maximum(m, eye); out = np.clip(cv2.GaussianBlur((both > .5).astype(np.float32), (0, 0), 6)*2.8, 0, 1); glow = np.maximum(cv2.GaussianBlur(m, (0, 0), 24)*.5, np.clip(cv2.GaussianBlur(eye, (0, 0), 15)*1.3, 0, .8))
    a = np.clip(np.maximum(both, np.maximum(out*.96, glow)), 0, 1); bg = np.array([14, 6, 16])*out[..., None]+np.array([140, 190, 70])*(1-out[..., None]); eg = np.clip(cv2.GaussianBlur(eye, (0, 0), 9)*1.1, 0, .75)[..., None]
    bg = bg*(1-eg)+np.array([170, 235, 90])*eg; rgb = fill*both[..., None]+bg*(1-both[..., None])
    im = np.dstack([rgb, a*255]).clip(0, 255).astype(np.uint8); ys, xs = np.where(a > .03); im = im[max(0, ys.min()-4):ys.max()+5, max(0, xs.min()-4):xs.max()+5]
    cv2.imwrite(path, cv2.resize(im, (im.shape[1]//2, im.shape[0]//2), interpolation=cv2.INTER_AREA))

def plain(text, path, savage=False):                                               # white, tinted by the plugin
    S = 1.7; W = int(sum(ADV[c] for c in text)*S+70); H = 330; m, eye, _ = word(text, S, W, H, 34, 34, savage); m = np.maximum(m, eye); m = cv2.GaussianBlur(m, (0, 0), .6)
    ys, xs = np.where(m > .03); m = m[ys.min()-2:ys.max()+3, xs.min()-2:xs.max()+3]; cv2.imwrite(path, cv2.resize(np.dstack([np.full(m.shape+(3,), 255.), m*255]).astype(np.uint8), None, fx=.6, fy=.6, interpolation=cv2.INTER_AREA))
o = sys.argv[2]; logo(f'{o}/logo.png'); plain('ROAR', f'{o}/word_roar.png', True)
if 'pride' in sys.argv[3:]: plain('PRIDE', f'{o}/word_pride.png')
