#!/usr/bin/env python3
"""Rough coastlines from Natural Earth (public domain, naturalearthdata.com) -> src/map.h.
The data is fetched once into build/."""
import json, os, urllib.request
import numpy as np
from PIL import Image, ImageDraw
URL = 'https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/geojson/'
def load(n):
    f = f'build/{n}.geojson'
    if not os.path.exists(f): urllib.request.urlretrieve(URL+n+'.geojson', f)
    return json.load(open(f))['features']
def rings(fs):
    for f in fs:
        g = f['geometry']
        for p in ([g['coordinates']] if g['type'] == 'Polygon' else g['coordinates']):
            for r in p: yield np.array(r, float)[:, :2]
def simplify(p, tol):
    if len(p) < 3: return p
    a, b = p[0], p[-1]; d = b-a; n = np.hypot(*d)
    e = np.abs(d[0]*(p[:, 1]-a[1])-d[1]*(p[:, 0]-a[0]))/n if n > 1e-9 else np.hypot(*(p-a).T)
    i = int(e.argmax())
    return np.array([a, b]) if e[i] <= tol else np.vstack([simplify(p[:i+1], tol)[:-1], simplify(p[i:], tol)])
def rough(r, tol):
    h = len(r)//2; return np.vstack([simplify(r[:h+1], tol)[:-1], simplify(r[h:], tol)])
def clip(r, x0, y0, x1, y1):                    # the runs of a line inside a box
    k = (r[:, 0] > x0) & (r[:, 0] < x1) & (r[:, 1] > y0) & (r[:, 1] < y1); o, c = [], []
    for p, i in zip(r, k):
        if i: c.append(p)
        elif c: o.append(np.array(c)); c = []
    if c: o.append(np.array(c))
    return [l for l in o if len(l) > 1]
def size(r): return np.ptp(r, 0).max()

land = load('ne_110m_land')
nz = lambda r: r[:, 0].min() > 166 and -48 < r[:, 1].mean() < -34          # small, but it has a kiwi
ice = lambda r: -26 < r[:, 0].min() < -20 and 62 < r[:, 1].mean() < 67      # and this one a volcano
world = [rough(r, .8 if nz(r) or ice(r) else 2.6) for r in rings(land) if (size(r) > 9 or nz(r)) and r[:, 1].mean() > -62]
for r in rings(land):                           # Antarctica: only the coast, without the seam to the pole
    if r[:, 1].mean() < -62 and size(r) > 90:
        p = r[r[:, 1] > -84.9]; k = int(np.abs(np.diff(np.append(p[:, 0], p[0, 0]))).argmax())
        world.append(simplify(np.roll(p, -k-1, 0), 2.6))
europe = [l for r in rings(load('ne_50m_land')) if size(r) > 1.4 for c in clip(r, -11, 35, 32, 66) if size(c) > 1.4 for l in [rough(c, .38)]]
nl = [f for f in load('ne_10m_admin_0_countries') if f['properties']['ADM0_A3'] == 'NLD']
nl = [rough(r, .035) for r in rings(nl) if size(r) > .16 and r[:, 1].min() > 50 and r[:, 0].min() > 2]
lake = [f for f in load('ne_10m_lakes') if (f['properties'].get('name') or '') in ('IJsselmeer', 'Markermeer', 'Ijsselmeer')]
nl += [rough(r, .035) for r in rings(lake) if size(r) > .1]

im = Image.new('1', (720, 360)); d = ImageDraw.Draw(im)         # little nodes, evenly over the land
for r in rings(land): d.polygon([((x+180)*2, (90-y)*2) for x, y in r], fill=1)
m, dots = np.array(im), []
for i in range(340):
    lat = np.degrees(np.arcsin(1-2*(i+.5)/340)); lon = (i*137.508) % 360-180
    if lat > -56 and lat < 72 and m[int((90-lat)*2), int((lon+180)*2) % 720]: dots.append((lon, lat))

o = ['/* made by tools/mkmap.py from Natural Earth: a point count, then lon, lat in 1/100 degree; 0 ends */']
def put(name, ls):
    ls = [l for l in ls if len(l) > 2]
    o.append(f'static const short map_{name}[] = {{')
    for l in ls: o.append(f'\t{len(l)}, ' + ', '.join(f'{round(x*100)},{round(y*100)}' for x, y in l) + ',')
    o.append('\t0 };\n#define %s_POINTS %d' % (name.upper(), sum(map(len, ls)))); print(name, len(ls), 'lines', sum(map(len, ls)), 'points')
put('nl', nl); put('europe', europe); put('world', world)
o.append('static const short map_dots[][2] = { ' + ', '.join('{ %d,%d }' % (round(x*100), round(y*100)) for x, y in dots) + ' };')
print('dots', len(dots)); open('src/map.h', 'w').write('\n'.join(o)+'\n')
pic = Image.new('RGB', (1500, 500)); d = ImageDraw.Draw(pic)
for ls, x0, y1, k, ox, asp in ((nl, 3.2, 53.7, 135, 0, .62), (europe, -12, 67, 15, 440, .65), (world, -180, 85, 2.0, 780, 1)):
    for l in ls: d.line([(ox+(x-x0)*k*asp, (y1-y)*k) for x, y in l], fill=(150, 255, 220))
for x, y in dots: d.point((780+(x+180)*2, (85-y)*2), fill=(255, 120, 80))
pic.save('build/map.png')
