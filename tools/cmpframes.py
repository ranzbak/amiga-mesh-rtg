"""cmpframes.py A.ppms B.ppms: per frame the share of lit pixels that differ by more than 48 levels
between two frame streams; fails when the median or the worst frame is over its limit.
cmpframes.py --noaa A.pgms B.pgms: raw frames (host with MESH_RAW): per frame the share of lit pixels
(level 4 or more) of either stream with no pixel of the other (any level) within 1 px; for a copy without
anti-aliasing against one with. Limits --noaa: median 1 %, worst 4 % (or as --limits MED WORST, in %)."""
import sys
import numpy as np


def frames(p):
    d = open(p, 'rb').read()
    i = 0
    while i < len(d):
        h = d[i:i + 40].split(maxsplit=4)
        w, hh, n = int(h[1]), int(h[2]), 3 if h[0] == b'P6' else 1
        s = d.index(b'255', i) + 4
        yield np.frombuffer(d, np.uint8, w * hh * n, s)[::n].astype(int).reshape(hh, w)
        i = s + w * hh * n


def near(m):                                    # lit, or a lit pixel within 1 px
    p = np.pad(m, 1)
    return np.logical_or.reduce([p[1 + dy:p.shape[0] - 1 + dy, 1 + dx:p.shape[1] - 1 + dx]
                                 for dy in (-1, 0, 1) for dx in (-1, 0, 1)])


args = sys.argv[1:]
noaa = '--noaa' in args
lim = None
if '--limits' in args:
    k = args.index('--limits'); lim = float(args[k + 1]) / 100, float(args[k + 2]) / 100; del args[k:k + 3]
args = [a for a in args if a != '--noaa']
if noaa:
    MEDIAN, WORST = lim or (.01, .04)
    share = []
    for n, (a, b) in enumerate(zip(frames(args[0]), frames(args[1]))):
        la, lb = (a & 15) >= 4, (b & 15) >= 4    # a counterpart may be dimmer: anti-aliasing shares a level out
        s = max((la & ~near((b & 15) > 0)).sum() / max(1, la.sum()), (lb & ~near((a & 15) > 0)).sum() / max(1, lb.sum()))
        share.append((s, n))
    what = 'lit pixels with no counterpart within 1 px'
else:
    MEDIAN, WORST = lim or (.005, .03)          # today: 0.1 % and 1 %
    share = [((np.abs(a - b) > 48).sum() / max(1, (a > 48).sum()), n)
             for n, (a, b) in enumerate(zip(frames(args[0]), frames(args[1])))]
    what = 'differing lit pixels'
share.sort()
med, (worst, wn) = share[len(share) // 2][0], share[-1]
ok = med <= MEDIAN and worst <= WORST
print(f'{len(share)} frames: {what} median {med:.2%}, worst {worst:.2%} (frame {wn})',
      '' if ok else f'  <-- FAILED (limits {MEDIAN:.1%}, {WORST:.1%})')
sys.exit(0 if ok else 1)
