"""cmpframes.py A.ppms B.ppms: per frame the share of lit pixels that differ by more than 48 levels
between two frame streams; fails when the median or the worst frame is over its limit."""
import sys
import numpy as np


def frames(p):
    d = open(p, 'rb').read()
    i = 0
    while i < len(d):
        h = d[i:i + 40].split(maxsplit=4)
        w, hh = int(h[1]), int(h[2])
        s = d.index(b'255', i) + 4
        yield np.frombuffer(d, np.uint8, w * hh * 3, s)[::3].astype(int)
        i = s + w * hh * 3


MEDIAN, WORST = .005, .03                       # today: 0.1 % and 1 %
share = sorted(((np.abs(a - b) > 48).sum() / max(1, (a > 48).sum()), n)
               for n, (a, b) in enumerate(zip(frames(sys.argv[1]), frames(sys.argv[2]))))
med, (worst, wn) = share[len(share) // 2][0], share[-1]
ok = med <= MEDIAN and worst <= WORST
print(f'{len(share)} frames: differing lit pixels median {med:.2%}, worst {worst:.2%} (frame {wn})',
      '' if ok else f'  <-- FAILED (limits {MEDIAN:.1%}, {WORST:.1%})')
sys.exit(0 if ok else 1)
