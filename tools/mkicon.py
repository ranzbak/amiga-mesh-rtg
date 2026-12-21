#!/usr/bin/env python3
"""Mesh.info: a Workbench tool icon in the four standard colours, with a second image for selected."""
import struct
from PIL import Image, ImageDraw
W, H = 64, 54
GREY, BLACK, WHITE, BLUE = range(4)

def picture(happy):
    im = Image.new('P', (W, H), GREY); d = ImageDraw.Draw(im)
    d.rounded_rectangle([0, 0, W-1, H-1], 5, fill=BLACK)
    up = 3 if happy else 0                                      # it hops
    ax, ay = 40, 11-up                                          # the tip of the antenna: links and waves start here
    for x, y in ((8, 24), (56, 26)):                            # two friends
        d.line([(ax, ay), ((ax+x)//2, min(ay, y)+1), (x, y-5)], fill=BLUE, width=2 if happy else 1)
        d.rectangle([x-4, y-4, x+4, y+5], outline=BLUE)
        d.point([(x-2, y-1), (x+2, y-1), (x-1, y+3), (x, y+3), (x+1, y+3)], fill=WHITE)
    d.line([(ax, ay), (ax, 20-up)], fill=WHITE, width=2)
    d.polygon([(ax-3, ay), (ax, ay-3), (ax+3, ay), (ax, ay+3)], fill=WHITE)
    d.rectangle([20, 20-up, 44, 45-up], fill=BLACK, outline=WHITE, width=2)
    for x in (27, 37):
        if happy: d.line([(x-3, 31-up), (x, 27-up), (x+3, 31-up)], fill=WHITE, width=2)
        else: d.polygon([(x-2, 29), (x, 26), (x+2, 29), (x, 32)], fill=WHITE)
    m = 40-up
    d.line([(26, m-3), (29, m), (35, m), (38, m-3)] if happy else [(27, m-1), (30, m), (34, m), (37, m-1)], fill=WHITE, width=2)
    for x, o in ((27, -3), (37, 3)): d.line([(x, 46-up), (x, 49-up), (x+o, 49-up)], fill=WHITE, width=2)
    return im

def image(im):
    px, o = im.load(), struct.pack('>5hLBBL', 0, 0, W, H, 2, 1, 3, 0, 0)
    for p in range(2):
        for y in range(H):
            row = [px[x, y] >> p & 1 if x < W else 0 for x in range((W+15)//16*16)]
            o += bytes(int(''.join(map(str, row[i:i+8])), 2) for i in range(0, len(row), 8))
    return o

a, b = picture(False), picture(True)
NOWHERE = 0x80000000                                            # Workbench picks the place
gadget = struct.pack('>L4h3H5LHL', 0, 0, 0, W, H+1, 6, 3, 1, 1, 1, 0, 0, 0, 0, 1)
def icon(name, kind, drawer=0, window=b'', end=b''):
    obj = struct.pack('>HH', 0xE310, 1)+gadget+struct.pack('>BB7L', kind, 0, 0, 0, NOWHERE, NOWHERE, drawer, 0, 16384)
    assert len(obj) == 78
    open(name, 'wb').write(obj+window+image(a)+image(b)+end)
icon('Mesh.info', 3)                                            # the tool
window = struct.pack('>4hBB7L4hH2L', 60, 40, 260, 130, 255, 255, 0, 0x0240027F, 0, 0, 0, 0, 0, 90, 40, -1, -1, 1, 0, 0)
assert len(window) == 56
icon('build/Drawer.info', 2, 1, window, bytes(6))               # its drawer in the archive
rgb = Image.new('RGB', (2*W+30, H+20), (149, 149, 149))
for i, im in enumerate((a, b)):
    im.putpalette([149, 149, 149, 0, 0, 0, 255, 255, 255, 59, 103, 162]); rgb.paste(im.convert('RGB'), (10+i*(W+10), 10))
rgb.resize((rgb.width*5, rgb.height*5), 0).save('build/icon.png')
