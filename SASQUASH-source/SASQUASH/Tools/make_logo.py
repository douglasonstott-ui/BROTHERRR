"""Lifts the SASQUASH lettering off its metal badge and recolours it with ROAR's own logo gradient, outline and glow.
Usage: make_logo.py badge.jpg out.png"""
import sys, cv2, numpy as np
im = cv2.imread(sys.argv[1]).astype(np.float32); im = im[100:440, 215:1515]; S = 2
im = cv2.resize(im, None, fx=S, fy=S, interpolation=cv2.INTER_CUBIC); H, W = im.shape[:2]
b, g, r = cv2.split(im); warm = r-b; lum = im.mean(2)
body = np.clip((np.maximum(lum-70, 0)+np.maximum(warm-26, 0)*1.5)/70, 0, 1)                      # cream faces, brown engraving, orange side
hard = (body > .5).astype(np.uint8); hard = cv2.morphologyEx(hard, cv2.MORPH_CLOSE, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (7, 7)))
n, lab, st, _ = cv2.connectedComponentsWithStats(hard); keep = np.isin(lab, [i for i in range(1, n) if st[i, 4] > 9000])          # drop the sparks
inv, k = cv2.connectedComponents((~keep).astype(np.uint8))[1], 0
n2, lab2, st2, _ = cv2.connectedComponentsWithStats((~keep).astype(np.uint8)); keep |= np.isin(lab2, [i for i in range(1, n2) if st2[i, 4] < 260])   # close pinholes, keep real counters
m = cv2.GaussianBlur(keep.astype(np.float32), (0, 0), 1.1)
face = np.clip((lum-118)/40, 0, 1)*keep; face = cv2.morphologyEx(face, cv2.MORPH_CLOSE, np.ones((15, 15), np.uint8)); face = cv2.GaussianBlur(face, (0, 0), 1.2)   # front of the letters, against their side
tex = np.clip((lum-60)/170, 0, 1)**1.25
Y = np.mgrid[0:H, 0:W][0].astype(np.float32); ys = np.where(keep.any(1))[0]; u = np.clip((Y-ys[0])/(ys[-1]-ys[0]), 0, 1)
stops = np.array([[214, 246, 196], [206, 150, 196], [150, 62, 178], [66, 20, 96]], np.float32)     # ROAR: mint, lilac, magenta, plum (BGR)
q = np.clip((u-.06)/.90, 0, 1)*3; i = np.minimum(q.astype(int), 2); f = (q-i)[..., None]; grad = stops[i]*(1-f)+stops[i+1]*f
front = grad*(.30+1.0*tex[..., None])+np.array([222, 255, 214])*np.clip(tex-.90, 0, 1)[..., None]*1.5
side = (np.array([92, 30, 70])*(1-u[..., None])+np.array([44, 12, 40])*u[..., None])*(.65+.9*tex[..., None])
fill = front*face[..., None]+side*(1-face[..., None])
out = np.clip(cv2.GaussianBlur(keep.astype(np.float32), (0, 0), 5)*2.6, 0, 1); glow = cv2.GaussianBlur(m, (0, 0), 22)*.55
a = np.clip(np.maximum(m, np.maximum(out*.96, glow)), 0, 1); bg = np.array([14, 6, 16])*out[..., None]+np.array([140, 190, 70])*(1-out[..., None])
rgb = fill*m[..., None]+bg*(1-m[..., None]); res = np.dstack([rgb, a*255]).clip(0, 255).astype(np.uint8)
yy, xx = np.where(a > .03); res = res[yy.min():yy.max()+1, xx.min():xx.max()+1]; w = 900
cv2.imwrite(sys.argv[2], cv2.resize(res, (w, round(res.shape[0]*w/res.shape[1])), interpolation=cv2.INTER_AREA))
