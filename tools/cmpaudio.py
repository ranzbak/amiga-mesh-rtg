"""Every pattern of the own player must sound like libopenmpt's: the same waveform."""
import sys
import numpy as np
a, b = (np.fromfile(f, '<i2').reshape(-1, 2).mean(1) for f in sys.argv[1:3])
n, bad = 384*960, 0                             # a pattern
k = np.ones(8)/8                                # libopenmpt interpolates: compare the lows
a, b = np.convolve(a, k, 'same'), np.convolve(b, k, 'same')
for p in range(len(a)//n):
    x, y = a[p*n:(p+1)*n], b[p*n:(p+1)*n]
    m = min(len(x), len(y)); x, y = x[:m], y[:m]
    f = np.fft.rfft(x, 2*m)*np.conj(np.fft.rfft(y, 2*m))
    c = np.fft.irfft(f); lag = np.r_[c[-2000:], c[:2000]]   # libopenmpt may be a bit later
    r = lag.max()/np.sqrt((x*x).sum()*(y*y).sum())
    bad += r < .95
    print(f'pattern {p:2d}: match {r:.3f} at {lag.argmax()-2000:+d}', '' if r >= .95 else '  <-- FAILED')
sys.exit(1 if bad else 0)
