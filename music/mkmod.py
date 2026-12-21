#!/usr/bin/env python3
"""Synthesise every sample and write mesh.mod (4 channels, 125 BPM, speed 6)."""
import struct, sys
import numpy as np
from numpy import pi, sin, tanh, exp

R = 3546895 / 214                      # sample rate of note C-3 on a PAL Amiga
rng = np.random.default_rng(868)       # EU868, the LoRa band
PER = [856,808,762,720,678,640,604,570,538,508,480,453,
       428,404,381,360,339,320,302,285,269,254,240,226,
       214,202,190,180,170,160,151,143,135,127,120,113]
NAMES = ['C-','C#','D-','D#','E-','F-','F#','G-','G#','A-','A#','B-']
def per(n): return PER[NAMES.index(n[:2]) + 12*(int(n[2])-1)]

# ---------------------------------------------------------------- samples
def t(sec, rate=R): return np.arange(int(sec*rate))/rate
def filt(x, lo=None, hi=None, order=4):
    """circular band filter in the frequency domain: loops stay seamless"""
    f = np.fft.rfftfreq(len(x), 1/R); X = np.fft.rfft(x)
    if hi: X = X/np.sqrt(1+(f/hi)**(2*order))
    if lo: X = X*np.sqrt(1-1/(1+(f/lo)**(2*order)))
    return np.fft.irfft(X, len(x))
def noise(n): return rng.uniform(-1, 1, n)
def pad0(x, sec): return np.concatenate([x, np.zeros(int(sec*R))])
def norm(x, peak=1.0): return x*peak/np.max(np.abs(x))
def fade(x, sec=0.01):
    n = int(sec*R); x = x.copy(); x[-n:] *= np.linspace(1, 0, n); return x

def kick(dirt, sec=.34):
    a = t(sec); f = 46 + 150*exp(-a*38) + 260*exp(-a*190)
    x = sin(2*pi*np.cumsum(f)/R)*exp(-a*7.5)
    x[:60] += noise(60)*.5*np.linspace(1, 0, 60)*dirt
    return fade(tanh(x*(1+3.2*dirt)))
def snare():
    a = t(.30); n = filt(noise(len(a)), lo=900)
    x = n*(exp(-a*22)+.38*(a < .19)) + .8*sin(2*pi*(170+90*exp(-a*60))*a)*exp(-a*24)
    return fade(tanh(3*x))
def hat(sec, dec):
    a = t(sec)
    x = sum(np.sign(sin(2*pi*f*a)) for f in (2010, 2693, 3307, 3911, 5219, 6173))
    return fade(filt(pad0(x/6+.7*noise(len(a)), .01), lo=4200)[:len(a)]*exp(-a*dec), .004)
def anvil():
    a = t(.62); x = 0
    for r, g, d in ((1,1,6),(2.32,.9,8),(3.87,.8,11),(5.43,.7,14),(7.11,.5,20),(9.7,.4,30)):
        x = x + g*sin(2*pi*311*r*a + 1.4*sin(2*pi*173*r*a)*exp(-a*18))*exp(-a*d)
    x[:300] += 2*noise(300)*np.linspace(1, 0, 300)
    return fade(tanh(1.6*x), .05)
def saw(ph): return 2*(ph % 1)-1
# up=1: tuned a whole tone higher, because B-3 is ProTracker's highest note
def bass(up=0):
    """saw + square an octave down, closing filter; the tail loops"""
    N = 114 if up else 128; m = 2*N; n = m*36; i = np.arange(n); out = np.zeros(n)
    raw = .8*saw(i/N) + .75*np.sign(sin(2*pi*i/m)) + .45*saw(2*i/N+.3)
    for c in range(36):
        cut = 650 + 4200*exp(-c/8)
        out[c*m:c*m+m] = filt(raw[c*m:c*m+m], hi=cut, order=2)
    x = tanh(3.2*out); return np.round(norm(x)*24)/24, m*32, m*4
def softbass():
    i = np.arange(256*8); x = sin(2*pi*i/128)+.35*sin(2*pi*i/64)+.15*sin(2*pi*i/256)
    env = np.minimum(1, i/300); return x*env, 256*4, 256*4
def stab():
    a = t(.52); i = np.arange(len(a)); x = 0
    for r in (1, 1.004, 1.5, 1.507, 2, 2.996): x = x + saw(i*r/128+r*.37)
    x = tanh(1.7*filt(pad0(x, .05), lo=110, hi=3300)[:len(a)])
    return fade(x*np.minimum(1, exp(-(a-.28)*16)), .02)
def bell(sec=1.35, up=0):
    a = t(sec); f = R/32*(1.125 if up else 1)
    x = sin(2*pi*f*a + 2.2*sin(2*pi*f*3.5*a)*exp(-a*7))*exp(-a*3.4)
    x += .35*sin(2*pi*f*2.0*a)*exp(-a*5) + .12*sin(2*pi*f*5.4*a)*exp(-a*14)
    return fade(x, .1)
def lead(up=0):
    n = 64*128; i = np.arange(n); x = 0; b = 144 if up else 128     # whole cycles: b +- 1 per loop
    for c, g in ((b,1), (b+1,.8), (b-1,.8), (2*b,.35)): x = x + g*saw(i*c/n + c*.13)
    return tanh(1.5*filt(x, hi=4200, order=2)), 0, n
def padsnd():
    n = 16384; i = np.arange(n); x = 0
    for c in (128, 129, 192, 191, 256, 257, 384, 512, 513): x = x + saw(i*c/n + c*.77)/(c/128)**.4
    return filt(x, lo=90, hi=1500, order=2), 0, n
def sea():
    n = 16384; x = filt(noise(n), lo=250, hi=1500, order=2); return x, 0, n
def ping():
    a = t(1.5); f = R/16
    one = sin(2*pi*f*a)*exp(-a*9)*np.minimum(1, a*400); x = one.copy()
    for k in range(1, 5): d = int(k*.27*R); x[d:] += one[:-d]*.42**k
    return fade(x, .1)
def chirp():
    """LoRa: linear up-chirps, the last two down (the sync word)"""
    s = 420; o = []
    for k in range(10):
        u = (np.arange(s)/s + [0,0,0,0,.3,.7,.1,.5,0,0][k]) % 1
        if k > 7: u = 1-u
        o.append(300+3300*u)
    x = sin(2*pi*np.cumsum(np.concatenate(o))/R); return fade(np.sign(x)*.35+x*.65, .01)
def riser():
    a = t(1.9); u = a/a[-1]; n = noise(len(a)); out = np.zeros(len(a)); b = 512
    for k in range(0, len(a)-b, b):
        c = 300*22**(k/len(a)); out[k:k+b] = filt(n[k:k+b], lo=c*.5, hi=c)
    tone = saw(np.cumsum(60*12**u)/R)
    return fade((norm(out)*.8+tone*.35)*u**1.6, .01)
def static():
    n = 8192; x = filt(noise(n), lo=700)
    g = np.repeat(rng.random(n//128) > .45, 128)
    return np.sign(x)*np.abs(x)**.5*g, 0, n
def boom():
    a = t(1.3); x = sin(2*pi*np.cumsum(34+70*exp(-a*7))/R)*exp(-a*2.6)
    x += .5*filt(noise(len(a)), hi=700, order=1)*exp(-a*6); return fade(tanh(2.2*x), .2)

INS = []
def ins(name, s, vol):
    x, ls, ll = s if isinstance(s, tuple) else (s, 0, 0)
    x = np.asarray(x); x = x[:len(x)//2*2]
    b = np.clip(np.round(norm(x, 126)), -127, 127).astype(np.int8)
    if not ll: b[:2] = 0                    # the one-shot idle loop is silent
    INS.append((name, b, vol, ls, ll)); return len(INS)
KICK = ins('kick dirty', kick(1), 64);      KSOFT = ins('kick heart', kick(0, .26), 40)
SNARE = ins('snare gate', snare(), 54);     HAT = ins('hat', hat(.07, 55), 26)
OHAT = ins('hat open', hat(.24, 13), 24);   ANVIL = ins('anvil', anvil(), 44)
BASS = ins('bass pump', bass(), 58);        SBASS = ins('bass soft', softbass(), 44)
STAB = ins('stab', stab(), 54);             BELL = ins('bell', bell(), 44)
LEAD = ins('lead', lead(), 36);             PAD = ins('pad', padsnd(), 26)
SEA = ins('sea', sea(), 18);                PING = ins('ping hero', ping(), 50)
CHIRP = ins('lora chirp', chirp(), 30);     RISE = ins('riser', riser(), 40)
STAT = ins('static', static(), 26);         BOOM = ins('boom', boom(), 64)
# src/scene.c knows the numbers above; add new samples below
BASS2 = ins('bass pump +2', bass(1), 58);   BELL2 = ins('bell +2', bell(up=1), 44)
LEAD2 = ins('lead +2', lead(1), 36)

# --------------------------------------------------------------- patterns
class Pat:
    def __init__(s): s.c = [[(0, 0, 0, 0)]*64 for _ in range(4)]
    def n(s, ch, row, note, i, vol=None, fx=None):
        e, p = fx if fx else ((0xC, vol) if vol is not None else (0, 0))
        if 0 <= row < 64: s.c[ch][row] = (per(note), i, e, p)
    def fx(s, ch, row, e, p):
        a, i, oe, _ = s.c[ch][row]
        assert not oe, f'effect clash ch{ch} row{row}'
        s.c[ch][row] = (a, i, e, p)
    def free(s, ch, row): return s.c[ch][row] == (0, 0, 0, 0)

THEME = [(0,'E-3'),(4,'G-3'),(6,'B-3'),(10,'A-3'),(12,'G-3'),
         (16,'G-3'),(20,'E-3'),(24,'C-3'),(28,'E-3'),
         (32,'D-3'),(36,'G-3'),(38,'B-3'),(44,'A-3'),
         (48,'A-3'),(52,'F#3'),(56,'D-3'),(60,'F#3')]
# the second theme, for the open country: 3-3-2, brighter chords
THEME2 = [(0,'E-3'),(6,'A-3'),(12,'B-3'),(16,'G-3'),(22,'E-3'),(28,'G-3'),
          (32,'B-3'),(38,'A-3'),(44,'G-3'),(48,'A-3'),(54,'F#3'),(60,'D-3')]
ROOTS2 = ['A-1', 'C-2', 'G-1', 'D-2']
ARP2 = [['E-3','A-3','C-3'], ['E-3','G-3','C-3'], ['D-3','G-3','B-3'], ['D-3','F#3','A-3']]
ROOTS = ['E-2', 'C-2', 'G-2', 'D-2']
ARP = [['E-3','G-3','B-3'], ['E-3','G-3','C-3'], ['D-3','G-3','B-3'], ['D-3','F#3','A-3']]
PUMP = (10, 30, 58, 44)                   # the bass ducks under every kick
RIFF = ['E-2']*6+['G-2','E-2']+['E-2']*4+['D-2','D-2','F-2','F#2']
RIFF2 = ['E-2']*6+['A#2','A-2']+['E-2']*4+['G-2','G-2','F#2','F-2']
def pump(p, rows, notes, scale=1.0, i=BASS):
    for r in rows: p.n(1, r, notes[r % len(notes)], i, int(PUMP[r % 4]*scale))
def four(p, rows, i=KICK, vol=64):
    for r in rows:
        if r % 4 == 0: p.n(0, r, 'C-3', i, vol)
def backbeat(p, rows):
    for r in rows:
        if r % 8 == 4: p.n(2, r, 'C-3', SNARE, 54)
def hats(p, rows, vol=24):
    for r in rows:
        if not p.free(2, r): continue
        if r % 4 == 2: p.n(2, r, 'A-3', OHAT, vol)
        elif r % 2 == 1: p.n(2, r, 'A-3', HAT, vol-8)
def swell(p, ch, row, note, i, up=1, rows=8, down=0):
    p.n(ch, row, note, i, 0)
    for r in range(row+1, min(64, row+rows)): p.fx(ch, r, 0xA, up << 4)
    for r in range(row+rows, min(64, row+rows+down)): p.fx(ch, r, 0xA, 1)
P = []
def new(): P.append(Pat()); return P[-1]

# 0-1 opening: the sea, a ping, no answer
for k in range(2):
    p = new()
    swell(p, 2, 0, 'C-3', SEA, 1, 5, 8); swell(p, 2, 32, 'D-3', SEA, 1, 6, 8)
    if k == 0:
        p.n(0, 16, 'E-2', PING); p.n(0, 48, 'E-2', PING, 40)
        swell(p, 3, 32, 'E-2', PAD, 1, 6)
    else:
        for r, n in ((0,'E-3'),(12,'B-2'),(16,'G-3'),(28,'E-3'),(32,'D-3'),(48,'A-2'),(56,'F#2')):
            p.n(3, r, n, BELL, 34)
        p.n(0, 8, 'E-2', PING); p.n(0, 40, 'E-2', PING, 34)
        p.n(1, 0, 'E-2', PAD, 18); p.n(1, 32, 'C-2', PAD, 20); p.n(1, 48, 'D-2', PAD, 20)
# 2 early days: heartbeat; the answer comes at row 48
p = new()
for r in range(0, 64, 16): p.n(0, r, 'C-3', KSOFT, 34); p.n(0, r+3, 'C-3', KSOFT, 20)
for r, n in THEME[::2]: p.n(3, r, n, BELL, 34)
for b in range(4): p.n(1, b*16, ROOTS[b], PAD, 18)
p.n(2, 32, 'E-2', PING, 40); p.n(2, 48, 'B-2', PING, 56)
# 3 light pulse
p = new(); four(p, range(64), KSOFT, 36)
for r, n in THEME: p.n(3, r, n, BELL, 40)
for r in range(64):
    if r % 4 == 2: p.n(1, r, ROOTS[r//16], SBASS, 44)
    elif r % 4 == 0: p.n(1, r, ROOTS[r//16], SBASS, 14)
hats(p, range(16, 64), 16)
# 4 build up
p = new(); four(p, range(48), KSOFT, 44)
for r, n in THEME: p.n(3, r, n, BELL, 42) if r < 32 else None
for r in range(56): p.n(1, r, ROOTS[r//16], SBASS if r < 32 else BASS, int(PUMP[r % 4]*(.5+r/160)))
hats(p, range(32), 20); p.n(3, 34, 'C-3', RISE, 44)
for r in list(range(32, 48, 4))+list(range(48, 56, 2))+list(range(56, 62)):
    p.n(2, r, 'C-3', SNARE, 14+(r-32))
p.n(0, 60, 'C-3', KICK, 50); p.n(0, 62, 'E-3', KICK, 60)
# 5-7 growth: full industrial
for k in (0, 1, 3):
    p = new(); riff = RIFF2 if k % 2 else RIFF
    four(p, range(64)); pump(p, range(64), riff); backbeat(p, range(64))
    if k == 3:
        for r, v in ((58, 40), (60, 50), (61, 54), (62, 58), (63, 62)): p.n(2, r, 'C-3', SNARE, v)
    if k:
        for r in (11, 27, 43, 59): p.n(2, r, 'E-3' if r & 16 else 'C-3', ANVIL, 48)
    hats(p, range(64))
    if k in (0, 1):
        for b in range(4):
            for r in ((0, 3, 6) if b % 2 == 0 else (0, 3, 6, 10, 12)):
                p.n(3, b*16+r, 'E-2' if r < 10 else 'G-2' if r == 10 else 'F-2', STAB, 54)
            p.n(3, b*16+14, 'C-3', CHIRP, 26)
    else:
        for r, n in THEME: p.n(3, r, n, LEAD, 34)
    if k == 0: p.n(3, 0, 'C-3', BOOM)
def full(theme, roots, arp, bells, lead=LEAD, bell=BELL, bass=BASS):   # drums, bass, melody
    p = new(); four(p, range(64)); pump(p, range(64), [roots[r//16] for r in range(64)], i=bass)
    backbeat(p, range(64))
    for r in (11, 27, 43, 59): p.n(2, r, 'E-3', ANVIL, 32)
    hats(p, range(64), 26)
    for r, n in theme: p.n(3, r, n, lead, 38)
    for r in range(64):                                 # bells between the melody notes
        if bells and p.free(3, r) and r % 4 == 2: p.n(3, r, arp[r//16][r//4 % 3], bell, 38)
    return p
# 8-9 the whole country: the second theme
full(THEME2, ROOTS2, ARP2, 0)
full(THEME2, ROOTS2, ARP2, 1)
# 10-11 Europe: stabs in 3-3-2 and radio chatter, then the theme and a riser
p = full([], ROOTS2, ARP2, 0)
for b in range(4):
    for r in (0, 3, 6, 8, 11): p.n(3, b*16+r, ROOTS2[b][:2]+'2', STAB, 50)
    p.n(3, b*16+13, 'C-3', CHIRP, 28)
for r in (14, 30, 46, 62): p.n(2, r, 'E-3', PING, 30)
p = full(THEME2, ROOTS2, ARP2, 1)
for r in range(36, 64): p.c[2][r] = (0, 0, 0, 0)
p.n(2, 36, 'C-3', RISE, 48)
for r in (58, 60, 61, 62, 63): p.n(0, r, 'C-3', SNARE, r-6)
# 12 confusion: the beat breaks
p = new(); four(p, [0]); p.n(3, 0, 'E-2', LEAD, 34)
for r in range(1, 12): p.fx(3, r, 0x2, 6)
for r in (6, 10, 19, 22, 29, 35, 38): p.n(0, r, 'C-3' if r % 3 else 'A-2', KICK, 58)
for r, n in ((0,'E-2'),(5,'F-2'),(6,'E-2'),(13,'A#2'),(16,'E-2'),(17,'E-2'),(23,'F-2'),(26,'A#2'),(32,'D#2'),(37,'E-2')):
    p.n(1, r, n, BASS, 52)
for r in range(40, 64): p.fx(1, r, 0xA, 1)
for r in (4, 15, 25, 34, 43): p.n(2, r, 'C-3' if r & 1 else 'F-2', ANVIL, 44)
for r in (8, 20, 30, 38): p.n(2, r, 'C-3', STAT, 26)
for r in (11, 22, 32, 40): p.n(2, r, 'C-3', STAT, 0)
for r, n in ((14,'B-3'),(18,'A#3'),(24,'F-3'),(31,'E-3'),(36,'A#2')): p.n(3, r, n, BELL, 42)
for r in (42, 45, 49, 54): p.n(3, r, 'C-3' if r & 1 else 'G-2', CHIRP, 32)
p.n(2, 48, 'G-2', STAT, 22)
for r in range(49, 64): p.fx(2, r, 0xA, 1) if r % 3 == 0 else None
# 13 alone: the heart beats slower, and stops
p = new(); p.n(0, 0, 'C-2', BOOM, 54); p.n(1, 0, 'E-2', PAD, 14); p.n(1, 16, 'F-2', PAD, 14)
p.n(2, 0, 'C-2', STAT, 8); p.n(2, 14, 'C-2', STAT, 0); swell(p, 2, 16, 'C-3', SEA, 1, 4, 8)
swell(p, 2, 35, 'C-3', SEA, 1, 4, 10)
for r, v in ((16, 26), (19, 14), (32, 22), (36, 11), (52, 15)): p.n(0, r, 'C-3', KSOFT, v)
p.n(3, 8, 'A#2', BELL, 26); p.n(3, 24, 'F-2', BELL, 22); p.n(3, 40, 'E-2', BELL, 16)
for r in range(40, 54): p.fx(1, r, 0xA, 1)
# 14 three seconds of nothing; a tear (row 14) falls (28); a ping gets through (40); hello? (52)
p = new(); p.n(3, 14, 'E-3', BELL, 15); p.n(3, 28, 'B-3', BELL, 20)
p.n(1, 40, 'E-2', PAD, 16); p.n(3, 40, 'B-2', PING, 58); p.n(0, 52, 'E-2', PING, 36)
# 15 you are not alone: the answer (0), and the heart starts again
p = new(); p.n(0, 0, 'B-2', PING, 60); p.n(1, 0, 'C-2', PAD, 20); p.n(1, 16, 'G-2', PAD, 22)
for r, n in THEME[:13]: p.n(3, r, n, BELL, 28+r//4)
for r in range(16, 64, 8): p.n(0, r, 'C-3', KSOFT, 22+r//4); p.n(0, r+3, 'C-3', KSOFT, 12) if r < 32 else None
for r in range(32, 64):
    if r % 4 == 2: p.n(1, r, ROOTS[r//16], SBASS, 34+(r-32)//4)
hats(p, range(48, 64), 14)
p.n(2, 24, 'E-3', PING, 26); p.n(2, 56, 'B-2', PING, 50)
# 16 regaining joy: bells over soft bass
p = new(); four(p, range(64), KSOFT, 40)
for r, n in THEME: p.n(3, r, n, BELL, 44)
for r in range(64):
    if r % 2 == 0: p.n(1, r, ROOTS[r//16], SBASS, (14, 44)[r//2 % 2])
hats(p, range(32, 64), 18)
for r in (0, 16, 32, 48): p.n(2, r, ARP[r//16][0], PING, 30)
# 17 the pump returns
p = new(); four(p, range(56), KICK, 54)
for r in range(62): p.n(1, r, ROOTS[r//16], BASS, int(PUMP[r % 4]*(.55+r/140)))
for r in range(0, 34): p.n(3, r, ARP[r//16][r//2 % 3], BELL, 38) if r % 2 == 0 else None
p.n(3, 34, 'C-3', RISE, 46); hats(p, range(48), 20)
for r in range(48, 64): p.n(2, r, 'C-3', SNARE, 16+3*(r-48)) if r % 2 == 0 or r > 55 else None
# 18-20 the world: everything, a whole tone up; 21 the heart
UP = dict(lead=LEAD2, bell=BELL2, bass=BASS2)
full(THEME, ROOTS, ARP, 0, **UP).n(2, 0, 'C-3', BOOM)
full(THEME2, ROOTS2, ARP2, 1, **UP)
p = full(THEME, ROOTS, ARP, 1, **UP)
for r, v in ((58, 40), (60, 50), (61, 54), (62, 58), (63, 62)): p.n(2, r, 'C-3', SNARE, v)
p = full(THEME2[:6]+THEME[9:], ROOTS2[:2]+ROOTS[2:], ARP2, 1, **UP)
for r in range(48, 64):                                 # and it lets go: we fall home
    for ch in (0, 2): p.c[ch][r] = (0, 0, 0, 0)
    a, i, e, v = p.c[1][r]; p.c[1][r] = (a, i, e, v*(64-r)//18)
swell(p, 2, 50, 'C-3', SEA, 1, 14)
# 22-23 credits: the machine goes home; the shout outs get the lead back, softly
for k in range(2):
    p = new(); four(p, range(64), KSOFT, 46)
    for r, n in THEME: p.n(3, r, n, LEAD if k else BELL, 24 if k else 44)
    for r in range(64): p.n(1, r, ROOTS[r//16], SBASS, (12, 26, 46, 34)[r % 4]) if r % 2 == 0 else None
    for r in range(64):
        if k and p.free(3, r) and r % 4 == 2: p.n(3, r, ARP[r//16][r//4 % 3], BELL, 36)
        if k and r % 16 == 0: p.n(2, r, 'E-3', ANVIL, 22)       # a clang for every group
    hats(p, range(64), 20 if k else 16)
# 24 last theme, thinning out, one warm chord
p = new()
for r in (0, 8, 16, 24, 32): p.n(0, r, 'C-3', KSOFT, 40-r//2)
for r, n in THEME[:9]: p.n(3, r, n, BELL, 42)
for r, n in ((32,'D-3'),(36,'G-3'),(42,'B-3'),(50,'G-3')): p.n(3, r, n, BELL, 40)
for r, n in ((0,'E-2'),(16,'C-2'),(32,'G-2')): p.n(1, r, n, PAD, 24)
for r in range(52, 64): p.fx(1, r, 0xA, 1)
p.n(2, 36, 'G-2', PING, 36); p.n(2, 52, 'D-3', PING, 30); p.n(0, 52, 'G-2', BELL, 34)

# ------------------------------------------------------------------ write
P[0].fx(3, 0, 0xF, 6); P[0].fx(3, 1, 0xF, 125)
def write(path):
    o = bytearray(b'MESH: FRIENDS!'.ljust(20, b'\0'))
    for i in range(31):
        if i < len(INS):
            name, b, vol, ls, ll = INS[i]
            o += name.encode().ljust(22, b'\0') + struct.pack('>HBBHH', len(b)//2, 0, vol, ls//2, ll//2 if ll else 1)
        else: o += bytes(22) + struct.pack('>HBBHH', 0, 0, 0, 0, 1)
    o += bytes([len(P), 127]) + bytes(range(len(P))).ljust(128, b'\0') + b'M.K.'
    for p in P:
        for r in range(64):
            for ch in (0, 1, 2, 3):
                a, i, e, v = p.c[ch][r]
                assert 0 <= v < 256 and (e != 0xC or v <= 64)
                o += struct.pack('>HBB', (i & 0xF0) << 8 | a, (i & 15) << 4 | e, v)
    for _, b, *_ in INS: o += b.tobytes()
    open(path, 'wb').write(o); return len(o)
out = sys.argv[1] if len(sys.argv) > 1 else 'mesh.mod'
print(out, write(out), 'bytes,', len(P), 'patterns,', len(INS), 'samples')
