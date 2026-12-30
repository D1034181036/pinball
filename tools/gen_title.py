"""Draws the title screen. Output: src/title.c (240 x 160, 8 bit, own palette)."""
import math
import os
import random

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = 4                           # supersampling
W, H, ART = 240, 160, 116       # below ART: flat colour for the text drawn at run time
PANEL = (5, 6, 12)
GOLD, TEXT, DIM = (255, 204, 77), (207, 214, 255), (106, 110, 134)
PINK, BLUE, GREEN, WALL = (255, 93, 143), (77, 201, 255), (77, 255, 195), (127, 147, 255)


def mix(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * max(0, min(1, t))) for i in range(3))


def vgrad(stops, y0, y1):
    im = Image.new('RGB', (1, H * S))
    for y in range(H * S):
        t = (y / S - y0) / (y1 - y0) * (len(stops) - 1)
        t = max(0, min(len(stops) - 1.001, t))
        im.putpixel((0, y), mix(stops[int(t)], stops[int(t) + 1], t - int(t)))
    return im.resize((W * S, H * S))


def mask(paint):
    m = Image.new('L', (W * S, H * S), 0)
    paint(ImageDraw.Draw(m))
    return m


def disc(d, x, y, r, fill=255):
    d.ellipse([(x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S], fill=fill)


def glow(im, m, color, blur, power=1.0):
    g = m.filter(ImageFilter.GaussianBlur(blur * S)).point(lambda v: int(v * power))
    return ImageChops.screen(im, Image.composite(Image.new('RGB', im.size, color), Image.new('RGB', im.size), g))


im = vgrad([(9, 9, 30), (32, 18, 74), (92, 26, 104)], 0, ART)
random.seed(7)
d = ImageDraw.Draw(im)
for _ in range(70):
    x, y = random.uniform(0, W), random.uniform(0, ART)
    disc(d, x, y, random.choice((0.4, 0.5, 0.8)), mix((60, 60, 120), (230, 230, 255), random.random()))

# Neon table outline behind the logo
arc = mask(lambda d: d.arc([20 * S, 6 * S, 220 * S, 206 * S], 180, 360, fill=255, width=2 * S))
im = glow(im, arc, WALL, 4, 1.4)
im.paste(WALL, mask=arc)

for x, y, r, c in ((30, 27, 13, PINK), (211, 25, 12, GREEN), (207, 92, 11, BLUE), (34, 93, 10, GOLD)):
    ring = mask(lambda d: (disc(d, x, y, r), disc(d, x, y, r * 0.45, 0)))
    im = glow(im, ring, c, 5, 1.2)
    shade = Image.radial_gradient('L').resize((int(r * 3.4 * S),) * 2)
    lit = Image.new('L', im.size, 255)
    lit.paste(shade, (int((x - r * 2.1) * S), int((y - r * 2.1) * S)))
    im.paste(Image.composite(Image.new('RGB', im.size, mix(c, (0, 0, 0), 0.55)), Image.new('RGB', im.size, mix(c, (255, 255, 255), 0.35)), lit), mask=ring)
    im.paste((20, 14, 44), mask=mask(lambda d: disc(d, x, y, r * 0.45)))


def capsule(d, x1, y1, r1, x2, y2, r2):
    n = math.hypot(x2 - x1, y2 - y1)
    nx, ny = -(y2 - y1) / n, (x2 - x1) / n
    d.polygon([((x + nx * r) * S, (y + ny * r) * S) for x, y, r in ((x1, y1, r1), (x2, y2, r2))] +
              [((x - nx * r) * S, (y - ny * r) * S) for x, y, r in ((x2, y2, r2), (x1, y1, r1))], fill=255)
    disc(d, x1, y1, r1)
    disc(d, x2, y2, r2)


flips = mask(lambda d: (capsule(d, 80, 96, 5, 110, 107, 3), capsule(d, 160, 96, 5, 130, 107, 3)))
im = glow(im, flips, GOLD, 4, 0.8)
im.paste(vgrad([(255, 240, 180), GOLD, (214, 120, 40)], 92, 110), mask=flips)
im.paste((90, 50, 20), mask=mask(lambda d: (disc(d, 80, 96, 1.8), disc(d, 160, 96, 1.8))))

# Logo
path = next(p for p in ('C:/Windows/Fonts/impact.ttf', 'C:/Windows/Fonts/ariblk.ttf', 'C:/Windows/Fonts/arialbd.ttf') if os.path.exists(p))
font = ImageFont.truetype(path, 58 * S)
raw = Image.new('L', (W * S * 2, H * S), 0)
ld, x = ImageDraw.Draw(raw), 40 * S
for ch in 'PINBALL':
    ld.text((x, 0), ch, font=font, fill=255)
    x += ld.textlength(ch, font=font) + 2.5 * S
box = raw.getbbox()
raw = raw.crop(box).resize((184 * S, 46 * S), Image.LANCZOS)
logo = Image.new('L', im.size, 0)
logo.paste(raw, (34 * S, 32 * S))
k = 0.2                         # slant
logo = logo.transform(logo.size, Image.AFFINE, (1, k, -k * 60 * S, 0, 1, 0), Image.BICUBIC)


def grow(m, px):
    m = m.filter(ImageFilter.GaussianBlur(px * S / 2))
    return m.point(lambda v: max(0, min(255, (v - 12) * 12)))


im = glow(im, grow(logo, 4), PINK, 5, 0.9)
im.paste((74, 208, 255), mask=grow(logo, 4.2))
im.paste((22, 10, 46), mask=grow(logo, 2.6))
im.paste(ImageChops.offset(Image.new('RGB', im.size, (120, 20, 70)), 0, 0), mask=ImageChops.offset(logo, 0, 2 * S))
im.paste(vgrad([(255, 255, 235), (255, 226, 110), (255, 176, 50), (255, 84, 110), (214, 40, 140)], 33, 78), mask=logo)

# Ball in flight over the flippers
for i in range(7):
    t = mask(lambda d: disc(d, 108 + i * 2.2, 99 - i * 1.7, 1.5 + i * 0.6, 26 + i * 12))
    im.paste((190, 210, 255), mask=t)
bx, by, r = 125, 87, 7.5
im.paste((40, 44, 70), mask=mask(lambda d: disc(d, bx, by, r + 0.8)))
for i in range(30):
    t = i / 29
    im.paste(mix((92, 98, 128), (255, 255, 255), t), mask=mask(lambda d: disc(d, bx - 2.4 * t, by - 2.6 * t, r * (1 - 0.86 * t))))

ImageDraw.Draw(im).rectangle([0, ART * S, W * S, H * S], fill=PANEL)
ImageDraw.Draw(im).rectangle([0, (ART - 1) * S, W * S, ART * S - 1], fill=WALL)
im = im.resize((W, H), Image.LANCZOS)

# Entries 0 to 6 are the ones the text code uses; 6 blinks.
art = im.crop((0, 0, W, ART)).quantize(230, dither=Image.FLOYDSTEINBERG)
ap = art.getpalette()[:230 * 3]
rgb15 = lambda c: sum(min(31, round(v * 31 / 255)) << 5 * i for i, v in enumerate(c))
pal = [rgb15(c) for c in (PANEL, PANEL, TEXT, DIM, GOLD, WALL, GOLD)] + [0] * 9
pal += [rgb15(ap[i:i + 3]) for i in range(0, len(ap), 3)]
pal += [0] * (256 - len(pal))
px = [v + 16 for v in art.getdata()] + [0] * (W * (H - ART))
words = [px[i] | px[i + 1] << 8 for i in range(0, len(px), 2)]
arr = lambda v: '\n'.join('  ' + ', '.join(map(str, v[i:i + 16])) + ',' for i in range(0, len(v), 16))
with open(os.path.join(ROOT, 'src', 'title.c'), 'w', newline='\n') as f:
    f.write('// Generated by tools/gen_title.py, do not edit.\n#include "assets.h"\n\n'
            f'const u16 title_bitmap[19200] = {{\n{arr(words)}\n}};\nconst u16 title_palette[256] = {{\n{arr(pal)}\n}};\n')
im.resize((960, 640), Image.NEAREST).save(os.path.join(ROOT, 'build', 'title_preview.png'))
print('title ok')
