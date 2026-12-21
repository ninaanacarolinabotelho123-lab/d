# Gera assets.h: atlas (so canal alpha) com fonte Inter suavizada, circulos e icones.
from PIL import Image, ImageDraw, ImageFont
import math

FD = '/usr/share/fonts/opentype/inter/'
FACES = [  # nome, arquivo, tamanho em px
    ('SM',   'Inter-Regular.otf', 13),
    ('BODY', 'Inter-Regular.otf', 15),
    ('SEMI', 'Inter-SemiBold.otf', 15),
    ('H18',  'Inter-Bold.otf', 18),
    ('H24',  'Inter-Bold.otf', 24),
]
CHARS = [chr(c) for c in range(32, 127)]
CHARS += list("áàâãäéèêëíìîïóòôõöúùûüçñÁÀÂÃÄÉÈÊËÍÌÎÏÓÒÔÕÖÚÙÛÜÇÑ¿¡º°ª·…•←→↑↓–—")
CHARS = sorted(set(CHARS), key=ord)
RADII = [4, 6, 8, 10, 12, 14, 15, 16, 18, 20, 22, 26]
ICON = 20
SS = 8

W = 512
PAD = 1
items = []     # (key, Image 'L')
meta = {}

for fname, fn, px in FACES:
    f = ImageFont.truetype(FD + fn, px)
    asc, desc = f.getmetrics()
    meta[('face', fname)] = (asc, asc + desc)
    for ch in CHARS:
        adv = f.getlength(ch)
        l, t, r, b = f.getbbox(ch, anchor='ls')
        w, h = r - l, b - t
        im = None
        if w > 0 and h > 0:
            im = Image.new('L', (w, h), 0)
            ImageDraw.Draw(im).text((-l, -t), ch, font=f, fill=255, anchor='ls')
        items.append((('g', fname, ord(ch)), im, dict(bx=l, by=t + asc, adv=adv)))

for r in RADII:
    d = 2 * r
    big = Image.new('L', (d * SS, d * SS), 0)
    ImageDraw.Draw(big).ellipse((0, 0, d * SS - 1, d * SS - 1), fill=255)
    items.append((('c', r), big.resize((d, d), Image.LANCZOS), {}))

def icon(draw_fn):
    k = SS
    im = Image.new('L', (ICON * k, ICON * k), 0)
    draw_fn(ImageDraw.Draw(im), k)
    return im.resize((ICON, ICON), Image.LANCZOS)

def ic_home(d, k):
    pts = [(10,2.5),(18.5,10),(16,10),(16,17),(12,17),(12,12),(8,12),(8,17),(4,17),(4,10),(1.5,10)]
    d.polygon([(x*k, y*k) for x, y in pts], fill=255)
def ic_friends(d, k):
    d.ellipse((4*k, 3*k, 10.6*k, 9.6*k), fill=255)
    d.ellipse((1.2*k, 11*k, 13.4*k, 22*k), fill=255)
    d.ellipse((12*k, 5*k, 17.4*k, 10.4*k), fill=255)
    d.ellipse((11*k, 12*k, 19.4*k, 21*k), fill=255)
def ic_msg(d, k):
    d.rounded_rectangle((2*k, 3*k, 18*k, 14.5*k), radius=3.2*k, fill=255)
    d.polygon([(5*k, 13*k), (5*k, 18.5*k), (10*k, 13*k)], fill=255)
def ic_servers(d, k):
    for (x, y) in [(2,2),(11,2),(2,11),(11,11)]:
        d.rounded_rectangle((x*k, y*k, (x+7)*k, (y+7)*k), radius=1.9*k, fill=255)
def ic_gear(d, k):
    d.ellipse((4*k, 4*k, 16*k, 16*k), fill=255)
    for a in range(0, 360, 45):
        c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
        def pt(rr, ww): return ((10 + c*rr - s*ww)*k, (10 + s*rr + c*ww)*k)
        d.polygon([pt(5, -1.7), pt(9.2, -1.7), pt(9.2, 1.7), pt(5, 1.7)], fill=255)
    d.ellipse((7.2*k, 7.2*k, 12.8*k, 12.8*k), fill=0)
def ic_check(d, k):
    d.line([(4*k, 10.5*k), (8.2*k, 14.5*k), (16*k, 5.5*k)], fill=255, width=int(2.6*k), joint='curve')
def ic_games(d, k):
    d.rounded_rectangle((1.5*k, 5*k, 18.5*k, 15.5*k), radius=5*k, fill=255)
    d.rectangle((5.2*k, 7.6*k, 6.8*k, 12.8*k), fill=0); d.rectangle((3.6*k, 9.4*k, 8.4*k, 11*k), fill=0)
    d.ellipse((12.2*k, 7.6*k, 14.2*k, 9.6*k), fill=0); d.ellipse((14.8*k, 10.2*k, 16.8*k, 12.2*k), fill=0)
ICONS = [('home', ic_home), ('friends', ic_friends), ('msg', ic_msg), ('servers', ic_servers), ('games', ic_games), ('gear', ic_gear)]
for name, fn in ICONS:
    items.append((('i', name), icon(fn), {}))


def status_icon(kind, n):
    k = SS; m = n * k
    im = Image.new('L', (m, m), 0); d = ImageDraw.Draw(im)
    d.ellipse((0, 0, m - 1, m - 1), fill=255)
    if kind == 'moon':
        d.ellipse((m*0.30, -m*0.06, m*1.02, m*0.66), fill=0)
    elif kind == 'minus':
        d.rounded_rectangle((m*0.22, m*0.41, m*0.78, m*0.59), radius=m*0.04, fill=0)
    elif kind == 'ring':
        d.ellipse((m*0.27, m*0.27, m*0.73, m*0.73), fill=0)
    return im.resize((n, n), Image.LANCZOS)
STATUS_SIZES = [12, 16]
STATUS_KINDS = ['dot', 'moon', 'minus', 'ring']
for n in STATUS_SIZES:
    for kd in STATUS_KINDS:
        items.append((('s', kd, n), status_icon(kd, n), {}))

# empacota (prateleiras), maiores primeiro
order = sorted([i for i in items if i[1] is not None], key=lambda it: -it[1].size[1])
x = y = PAD; rowh = 0
pos = {}
for key, im, info in order:
    w, h = im.size
    if x + w + PAD > W:
        x = PAD; y += rowh + PAD; rowh = 0
    pos[key] = (x, y)
    x += w + PAD; rowh = max(rowh, h)
H = y + rowh + PAD
atlas = Image.new('L', (W, H), 0)
for key, im, info in order:
    atlas.paste(im, pos[key])
atlas.save('atlas_preview.png')

al = atlas.load()
data = bytearray()
for yy in range(H):
    for xx in range(W):
        data.append(int(round(al[xx, yy] * 128 / 255)))   # alpha do PS2: 0..128

out = []
out.append('/* gerado por build_assets.py - nao editar */')
out.append('#define ATLAS_W %d\n#define ATLAS_H %d' % (W, H))
out.append('static const unsigned char atlas_a[ATLAS_W*ATLAS_H] = {')
for i in range(0, len(data), 32):
    out.append(','.join(str(v) for v in data[i:i+32]) + ',')
out.append('};')
out.append('typedef struct { unsigned short cp, u, v; unsigned char w, h; signed char bx, by; unsigned short adv16; } Glyph;')
for fname, fn, px in FACES:
    rows = []
    for ch in CHARS:
        key = ('g', fname, ord(ch))
        it = next(i for i in items if i[0] == key)
        im, info = it[1], it[2]
        u, v = pos[key] if im is not None else (0, 0)
        w, h = im.size if im is not None else (0, 0)
        rows.append('{%d,%d,%d,%d,%d,%d,%d,%d}' % (ord(ch), u, v, w, h, info['bx'], info['by'], int(round(info['adv'] * 16))))
    out.append('static const Glyph glyphs_%s[] = {%s};' % (fname, ','.join(rows)))
out.append('typedef struct { const Glyph *g; int n, ascent, height; } Face;')
out.append('enum { F_SM, F_BODY, F_SEMI, F_H18, F_H24, N_FACES };')
out.append('static const Face faces[N_FACES] = {')
for fname, fn, px in FACES:
    asc, hh = meta[('face', fname)]
    out.append(' {glyphs_%s, %d, %d, %d},' % (fname, len(CHARS), asc, hh))
out.append('};')
out.append('typedef struct { unsigned short r, u, v; } Circ;')
out.append('static const Circ circs[] = {%s};' % ','.join('{%d,%d,%d}' % (r, *pos[('c', r)]) for r in RADII))
out.append('#define N_CIRCS %d' % len(RADII))
out.append('typedef struct { unsigned short u, v; } IconPos;')
out.append('enum { ICO_HOME, ICO_FRIENDS, ICO_MSG, ICO_SERVERS, ICO_GAMES, ICO_GEAR };')
out.append('#define ICON_SIZE %d' % ICON)
out.append('static const IconPos icon_pos[] = {%s};' % ','.join('{%d,%d}' % pos[('i', n)] for n, _ in ICONS))
out.append('static const IconPos st_pos[2][4] = {%s};' % ','.join('{' + ','.join('{%d,%d}' % pos[('s', kd, n)] for kd in STATUS_KINDS) + '}' for n in STATUS_SIZES))
out.append('enum { ST_ONLINE, ST_AWAY, ST_DND, ST_INVIS };')
open('assets.h', 'w').write('\n'.join(out) + '\n')
print('atlas', W, H, 'glyphs/face', len(CHARS))
