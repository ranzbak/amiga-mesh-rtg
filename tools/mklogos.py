#!/usr/bin/env python3
"""Trace the logos in art/ into pen strokes: src/logos.h (and a picture to check, build/logos.png)."""
import os, subprocess, io
import numpy as np
from PIL import Image, ImageDraw
from contourpy import contour_generator
from scipy import ndimage

def png(f): return np.array(Image.open(f'art/{f}').convert('RGBA')).astype(int)
def svg(f, w):
    d = subprocess.run(['rsvg-convert', '-w', str(w), f'art/{f}'], capture_output=True, check=True).stdout
    return np.array(Image.open(io.BytesIO(d)).convert('RGBA')).astype(int)
def is_(a, *cols): return np.any([np.abs(a[..., :3]-c).sum(-1) < 40 for c in cols], axis=0)

def simplify(p, tol):                           # Douglas-Peucker
    if len(p) < 3: return p
    a, b = p[0], p[-1]; d = b-a; n = np.hypot(*d)
    e = np.abs(d[0]*(p[:, 1]-a[1])-d[1]*(p[:, 0]-a[0]))/n if n > 1e-9 else np.hypot(*(p-a).T)
    i = int(e.argmax())
    if e[i] <= tol: return np.array([a, b])
    return np.vstack([simplify(p[:i+1], tol)[:-1], simplify(p[i:], tol)])
def outline(m, tol, least=6):
    """the edges of a mask"""
    m = np.pad(m.astype(float), 2); o = []
    for l in contour_generator(z=m).lines(.5):
        if np.ptp(l, 0).max() < least: continue
        h = len(l)//2                           # a loop: simplify its halves apart
        o.append(np.vstack([simplify(l[:h+1], tol)[:-1], simplify(l[h:], tol)])-2)
    return o
def thin(m):                                    # Zhang-Suen
    m = np.pad(m, 1).astype(np.uint8)
    while True:
        n0 = m.sum()
        for k in (0, 1):
            p = [np.roll(m, s, (0, 1)) for s in ((1,0),(1,-1),(0,-1),(-1,-1),(-1,0),(-1,1),(0,1),(1,1))]
            b = sum(p); a = sum((p[i] == 0) & (p[(i+1) % 8] == 1) for i in range(8))
            c = (p[0]*p[2]*p[4] == 0) & (p[2]*p[4]*p[6] == 0) if k == 0 else (p[0]*p[2]*p[6] == 0) & (p[0]*p[4]*p[6] == 0)
            m = np.where((m == 1) & (b >= 2) & (b <= 6) & (a == 1) & c, 0, m).astype(np.uint8)
        if m.sum() == n0: return m[1:-1, 1:-1]
def strokes(m, tol, least=4):
    """the middle of thin lines"""
    left = {(x, y) for y, x in zip(*np.nonzero(thin(m)))}
    N8 = [(1,0),(-1,0),(0,1),(0,-1),(1,1),(1,-1),(-1,1),(-1,-1)]
    near = lambda p: [(p[0]+a, p[1]+b) for a, b in N8 if (p[0]+a, p[1]+b) in left]
    o = []
    while left:
        ends = [p for p in left if len(near(p)) == 1]
        p = min(ends or left); l = [p]; left.discard(p)
        while (q := near(p)):
            d = (p[0]-l[-4][0], p[1]-l[-4][1]) if len(l) > 3 else (0, 0)    # straight on
            p = max(q, key=lambda r: (r[0]-p[0])*d[0]+(r[1]-p[1])*d[1]); l.append(p); left.discard(p)
        if len(l) >= least: o.append(simplify(np.array(l, float), tol))
    return o
def moved(ls, dx, dy, k=1): return [l*k+(dx, dy) for l in ls]
def circle(x, y, r, n=10): return [np.array([(x+r*np.cos(a), y+r*np.sin(a)) for a in np.linspace(0, 2*np.pi, n+1)])]
def pen(*ps): return [np.array(p, float) for p in ps]

L = {}
a = png('defeest.png'); blue = (a[..., 2] > a[..., 0]) & (a[..., 3] > 128)
lab, n = ndimage.label(blue); body = lab == np.argmax(np.bincount(lab.flat)[1:])+1
L['DEFEEST'] = outline(a[..., 3] > 128, .6) + outline(body, .7)
L['POOBRAIN'] = pen(                            # their brain: the outline and the main folds, by hand
    [(218,29),(248,33),(270,42),(288,61),(302,66),(334,95),(347,98),(359,107),(366,138),(379,150),(388,184),(392,228),(386,243),(365,246),(356,256),(354,264),(358,275),(352,283),(325,284),(313,278),(302,284),(277,286),(274,339),(271,344),(247,342),(227,302),(194,303),(176,300),(164,306),(149,297),(125,299),(119,292),(116,272),(104,259),(61,276),(53,274),(35,260),(16,234),(7,190),(16,170),(21,140),(27,133),(43,126),(50,105),(69,93),(86,89),(104,69),(123,62),(131,52),(146,50),(155,39),(165,40),(184,53),(197,53),(218,29)],
    [(112,212),(135,196),(165,190),(192,170),(225,166),(262,178),(300,172),(335,180),(368,165)],
    [(215,170),(204,196),(212,222),(200,246)], [(236,292),(262,280),(300,284),(332,262),(352,240)],
    [(60,110),(84,122),(104,112),(116,132),(108,160),(126,182)], [(100,75),(122,92),(118,116),(140,136),(136,160),(152,176)],
    [(150,52),(158,80),(182,96),(176,124),(196,142),(194,160)], [(236,48),(222,76),(236,100),(226,124),(248,144)],
    [(284,58),(272,88),(290,108),(282,136),(302,154)], [(330,92),(314,112),(330,134),(326,160)],
    [(28,192),(52,180),(74,192),(98,186)], [(36,232),(62,222),(84,236),(108,226)], [(126,256),(150,240),(176,252),(186,276)],
    [(238,204),(262,212),(290,202),(318,214),(312,238)], [(228,246),(254,240),(276,254)], [(346,192),(362,206),(356,226)],
    [(248,318),(276,304),(306,306),(334,286)], [(262,334),(290,322),(318,318)])
w = png('wiseguy.png')[33:84, 36:348]; i = png('industries.png')[158:198, 58:338]
L['WGI'] = strokes(is_(w, (122,191,199), (124,112,218)), 1.2, 6) + moved(strokes(i[..., :3].sum(-1) > 60, 1.2, 6), 16, 54)
d = png('desire.png')[63:174, 44:340]; L['DESIRE'] = strokes(d[..., :3].sum(-1) > 60, 1.1, 5)
n = png('limpninja.png'); k = 6                 # white stripes, the name under them in magenta
m = Image.fromarray((n[132:, :, 0]-n[132:, :, 1]).clip(0, 255).astype(np.uint8)); m = np.array(m.resize((m.width*k, m.height*k), Image.BICUBIC))
name = moved(strokes(m > 110, 1.6, 7), 0, 132, 1/k)
L['LIMPNINJA'] = outline(n[:131, :, 1] > 128, 1.0, 5) + name
b = svg('badge.svg', 900); L['BADGETEAM'] = outline(b[..., 3] > 128, 2.2, 14)
s = svg('slay.svg', 900); L['SLAY'] = outline(s[..., 3] > 128, 1.6, 10)
M = [(5,32),(14,7),(24,24),(34,7),(43,32)]      # MeshCore Nederland: five nodes, an M
def link(p, q):
    p, q = np.array(p, float), np.array(q, float); u = (q-p)/np.hypot(*(q-p))*3.3; return [np.array([p+u, q-u])]
L['MESHCORENL'] = sum((link(M[p], M[q]) for p, q in ((0,1),(1,2),(2,3),(3,4),(0,2),(2,4),(1,3))), []) + sum((circle(*p, 3.3) for p in M), [])

H = ['/* made by tools/mklogos.py: strokes as a point count, then x, y; 0 ends.',
     '   1000 = half the width of the logo; the middle is 0, 0; y goes down.',
     '   A count below 0: this stroke is magenta. */',
     'enum { ' + ', '.join('L_'+k for k in L) + ' };']
names, pic = [], Image.new('RGB', (1280, 1120)); dr = ImageDraw.Draw(pic)
for q, (k, ls) in enumerate(L.items()):
    pink = len(ls)-len(name) if k == 'LIMPNINJA' else len(ls)
    p = np.vstack(ls); lo, hi = p.min(0), p.max(0); mid, r = (lo+hi)/2, (hi[0]-lo[0])/2
    ls = [np.round((l-mid)/r*1000).astype(int) for l in ls]
    H.append(f'static const short logo_{k}[] = {{')
    for n, l in enumerate(ls): H.append(f'\t{-len(l) if n >= pink else len(l)}, ' + ', '.join(f'{x},{y}' for x, y in l) + ',')
    H.append('\t0 };'); names.append(f'{{ logo_{k}, {round((hi[1]-lo[1])/2/r*1000)} }}')
    print(f'{k:11s} {len(ls):3d} strokes {sum(len(l)-1 for l in ls):4d} lines, half height {round((hi[1]-lo[1])/2/r*1000)}')
    for l in ls: dr.line([(320+q % 2*640+x*.29, 140+q//2*280+y*.29) for x, y in l], fill=(120, 255, 200))
H.append('static const struct { const short *p; short h; } logos[] = {\n\t' + ',\n\t'.join(names) + ' };')
open('src/logos.h', 'w').write('\n'.join(H)+'\n')
os.makedirs('build', exist_ok=True); pic.save('build/logos.png')
