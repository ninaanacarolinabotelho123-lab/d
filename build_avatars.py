# Gera avatars.h: 24 fotos de perfil redondas (64x64, coloridas), em uma grade de 12 colunas x 2 linhas.
# Todos os personagens sao ORIGINAIS: inspirados em estilos de anime e de jogos, sem copiar ninguem.
from PIL import Image, ImageDraw, ImageChops
import math

S = 512
NAMES = ["Tubarão", "Gatinho", "Lagarto", "Guerreiro", "Descolado", "Soldado", "Piloto", "Robô",
         "Ninja", "Maga Estelar", "Herói Espetado", "Samurai", "Gamer", "Mago", "Cavaleira", "Pirata",
         "Elfo Explorador", "Dragãozinho", "Fantasma", "Gelatina", "Monstrinho Raio", "Astronauta", "Raposa", "Panda"]
SKIN = (255, 220, 190)

def canvas(top, bottom):
    g = Image.new('RGBA', (S, S))
    px = g.load()
    for y in range(S):
        t = y / (S - 1)
        c = tuple(int(top[i] + (bottom[i] - top[i]) * t) for i in range(3)) + (255,)
        for x in range(S): px[x, y] = c
    return g, ImageDraw.Draw(g)

def finish(img):
    mask = Image.new('L', (S, S), 0)
    ImageDraw.Draw(mask).ellipse((0, 0, S - 1, S - 1), fill=255)
    out = Image.new('RGBA', (S, S), (0, 0, 0, 0)); out.paste(img, (0, 0), mask)
    return out

def tri(d, pts, c): d.polygon(pts, fill=c)

# ---------- pecas reutilizaveis para rostos estilo anime ----------
def head(d, skin=SKIN, cx=256, cy=300, rx=112, ry=122):
    d.ellipse((cx - rx, cy - ry, cx + rx, cy + ry), fill=skin)

def neck_body(d, col, top=410):
    d.polygon([(150, 520), (190, top), (322, top), (362, 520)], fill=col)

def eye(d, cx, cy, w, h, iris, pupil=(24, 20, 44)):
    d.ellipse((cx - w, cy - h, cx + w, cy + h), fill='white')
    d.ellipse((cx - w * .78, cy - h * .86, cx + w * .78, cy + h * .98), fill=iris)
    d.ellipse((cx - w * .42, cy - h * .5, cx + w * .42, cy + h * .62), fill=pupil)
    d.ellipse((cx - w * .55, cy - h * .72, cx - w * .1, cy - h * .28), fill='white')
    d.ellipse((cx + w * .1, cy + h * .12, cx + w * .38, cy + h * .4), fill=(255, 255, 255, 190))
    d.arc((cx - w, cy - h - 4, cx + w, cy + h * .6), 195, 345, fill=(40, 28, 40), width=7)

def eyes(d, y, gap, iris, w=34, h=44, **k):
    eye(d, 256 - gap, y, w, h, iris, **k); eye(d, 256 + gap, y, w, h, iris, **k)

def brows(d, y, gap, col=(60, 40, 40), tilt=0, w=9):
    d.line((256 - gap - 30, y + tilt, 256 - gap + 26, y - tilt), fill=col, width=w)
    d.line((256 + gap - 26, y - tilt, 256 + gap + 30, y + tilt), fill=col, width=w)

def smile(d, cx=256, y=372, w=34, col=(150, 60, 70)):
    d.arc((cx - w, y - w * .5, cx + w, y + w * .7), 20, 160, fill=col, width=7)

def blush(d, y=350, gap=78):
    for sx in (-1, 1):
        d.ellipse((256 + sx * gap - 24, y - 11, 256 + sx * gap + 24, y + 11), fill=(255, 140, 150, 150))

def star(d, cx, cy, r, c):
    pts = []
    for i in range(10):
        a = -math.pi / 2 + i * math.pi / 5; rr = r if i % 2 == 0 else r * .45
        pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
    d.polygon(pts, fill=c)

def spikes(d, pts_list, c):
    for pts in pts_list: d.polygon(pts, fill=c)

# ---------- os 8 primeiros (ja existentes) ----------
def shark():
    im, d = canvas((96, 170, 240), (46, 104, 190))
    DARK, MID, BELLY = (92, 122, 182), (126, 160, 214), (240, 247, 255)
    tri(d, [(110, 290), (30, 190), (74, 290), (30, 392), (116, 318)], DARK)
    tri(d, [(214, 214), (300, 80), (338, 220)], DARK)
    d.ellipse((70, 196, 462, 396), fill=MID); d.chord((70, 196, 462, 396), 8, 172, fill=BELLY)
    tri(d, [(250, 372), (322, 372), (226, 446)], DARK)
    for x in (262, 284, 306): d.arc((x - 26, 262, x + 26, 344), 280, 80, fill=DARK, width=8)
    d.ellipse((330, 244, 388, 302), fill=(18, 24, 52)); d.ellipse((352, 254, 372, 274), fill='white')
    d.ellipse((318, 306, 354, 332), fill=(255, 150, 176))
    d.arc((330, 292, 448, 372), 18, 150, fill=(70, 24, 48), width=11)
    for x in (360, 388, 416): tri(d, [(x - 9, 337), (x + 9, 337), (x, 356)], 'white')
    return finish(im)

def cat():
    im, d = canvas((88, 190, 186), (48, 140, 148))
    FUR, DK, PINK = (252, 160, 62), (206, 104, 30), (255, 150, 170)
    tri(d, [(120, 230), (138, 70), (250, 160)], FUR); tri(d, [(392, 230), (374, 70), (262, 160)], FUR)
    tri(d, [(150, 190), (156, 112), (212, 168)], PINK); tri(d, [(362, 190), (356, 112), (300, 168)], PINK)
    d.ellipse((96, 140, 416, 460), fill=FUR)
    for x in (232, 256, 280): d.rounded_rectangle((x - 7, 150, x + 7, 206), radius=7, fill=DK)
    d.ellipse((172, 300, 340, 410), fill=(255, 214, 140))
    for cx in (200, 312):
        d.ellipse((cx - 28, 250, cx + 28, 328), fill=(20, 24, 54)); d.ellipse((cx - 4, 258, cx + 14, 276), fill='white')
    tri(d, [(236, 322), (276, 322), (256, 346)], (255, 120, 150))
    d.arc((216, 332, 258, 372), 10, 170, fill=(60, 30, 40), width=7); d.arc((254, 332, 296, 372), 10, 170, fill=(60, 30, 40), width=7)
    for dy in (-12, 10):
        d.line((176, 340 + dy, 96, 330 + dy * 2), fill=(255, 245, 230), width=6)
        d.line((336, 340 + dy, 416, 330 + dy * 2), fill=(255, 245, 230), width=6)
    return finish(im)

def lizard():
    im, d = canvas((255, 222, 110), (240, 176, 72))
    G, GL, GD = (92, 184, 96), (132, 214, 112), (58, 140, 74)
    d.ellipse((92, 190, 420, 450), fill=G)
    for cx in (170, 342):
        d.ellipse((cx - 70, 108, cx + 70, 248), fill=GL); d.ellipse((cx - 46, 132, cx + 46, 224), fill=(255, 255, 240))
        d.ellipse((cx - 11, 140, cx + 11, 216), fill=(24, 30, 40))
    for (x, y, r) in [(150, 300, 16), (362, 300, 16), (256, 214, 14), (205, 250, 10), (307, 250, 10)]:
        d.ellipse((x - r, y - r, x + r, y + r), fill=GD)
    d.ellipse((222, 316, 238, 332), fill=GD); d.ellipse((274, 316, 290, 332), fill=GD)
    d.arc((160, 320, 352, 420), 12, 168, fill=(30, 80, 46), width=11)
    d.ellipse((160, 350, 196, 376), fill=(255, 150, 120)); d.ellipse((316, 350, 352, 376), fill=(255, 150, 120))
    for x in (226, 256, 286): d.polygon([(x - 14, 196), (x, 150), (x + 14, 196)], fill=(224, 96, 72))
    d.rounded_rectangle((244, 384, 268, 452), radius=12, fill=(232, 72, 92)); d.polygon([(244, 440), (256, 468), (268, 440)], fill=(232, 72, 92))
    return finish(im)

def warrior():
    im, d = canvas((196, 84, 80), (126, 40, 48))
    SK, HELM, HORN, BEARD = (240, 192, 152), (152, 158, 172), (250, 236, 200), (206, 110, 48)
    tri(d, [(160, 200), (92, 170), (64, 70), (112, 118), (176, 150)], HORN); tri(d, [(352, 200), (420, 170), (448, 70), (400, 118), (336, 150)], HORN)
    d.ellipse((148, 196, 364, 410), fill=SK)
    d.ellipse((140, 108, 372, 330), fill=HELM); d.rectangle((132, 214, 380, 246), fill=(112, 118, 134)); d.rectangle((140, 246, 372, 330), fill=SK)
    d.polygon([(156, 320), (356, 320), (344, 420), (256, 480), (168, 420)], fill=BEARD)
    d.ellipse((190, 268, 232, 296), fill=(30, 26, 40)); d.ellipse((280, 268, 322, 296), fill=(30, 26, 40))
    d.line((180, 252, 236, 272), fill=(80, 48, 30), width=12); d.line((332, 252, 276, 272), fill=(80, 48, 30), width=12)
    d.ellipse((236, 290, 276, 330), fill=(226, 168, 128)); d.ellipse((200, 322, 312, 368), fill=(226, 130, 60))
    d.rounded_rectangle((242, 410, 270, 476), radius=12, fill=(176, 90, 36))
    return finish(im)

def cool():
    im, d = canvas((255, 164, 80), (238, 108, 70))
    SK, CAP, CAPD = (136, 88, 60), (50, 96, 206), (34, 66, 160)
    d.ellipse((90, 410, 422, 640), fill=(245, 245, 250)); d.arc((170, 380, 342, 480), 20, 160, fill=(244, 196, 60), width=13)
    d.ellipse((136, 196, 376, 446), fill=SK); d.chord((132, 100, 380, 330), 180, 360, fill=CAP)
    d.rounded_rectangle((118, 214, 394, 246), radius=16, fill=CAPD)
    d.rounded_rectangle((164, 286, 246, 346), radius=18, fill=(20, 22, 34)); d.rounded_rectangle((266, 286, 348, 346), radius=18, fill=(20, 22, 34))
    d.rectangle((244, 304, 268, 316), fill=(20, 22, 34))
    d.line((180, 300, 214, 300), fill=(120, 140, 200), width=6); d.line((282, 300, 316, 300), fill=(120, 140, 200), width=6)
    d.arc((198, 346, 314, 420), 15, 165, fill=(50, 24, 24), width=11)
    for x in (226, 256, 286): d.rectangle((x - 9, 386, x + 9, 396), fill='white')
    return finish(im)

def soldier():
    im, d = canvas((124, 148, 98), (72, 94, 62))
    SK, HELM, CAMO = (232, 186, 150), (74, 98, 62), (52, 72, 44)
    d.polygon([(70, 500), (120, 420), (392, 420), (442, 500)], fill=(86, 108, 72)); d.ellipse((150, 190, 362, 430), fill=SK)
    d.chord((122, 70, 390, 320), 180, 360, fill=HELM)
    for (x, y, r) in [(200, 150, 30), (300, 130, 26), (262, 190, 24), (170, 200, 18), (340, 192, 20)]: d.ellipse((x - r, y - r, x + r, y + r), fill=CAMO)
    d.rectangle((122, 190, 390, 214), fill=(60, 80, 52)); d.rounded_rectangle((176, 212, 336, 262), radius=22, fill=(40, 44, 40))
    d.ellipse((190, 218, 246, 258), fill=(248, 206, 64)); d.ellipse((266, 218, 322, 258), fill=(248, 206, 64))
    d.ellipse((204, 224, 222, 240), fill=(255, 244, 190)); d.ellipse((280, 224, 298, 240), fill=(255, 244, 190))
    d.ellipse((196, 286, 232, 308), fill=(30, 26, 36)); d.ellipse((280, 286, 316, 308), fill=(30, 26, 36))
    d.arc((204, 346, 308, 400), 15, 165, fill=(90, 40, 40), width=10)
    d.line((150, 300, 160, 400), fill=(50, 66, 42), width=9); d.line((362, 300, 352, 400), fill=(50, 66, 42), width=9)
    return finish(im)

def racer():
    im, d = canvas((92, 104, 156), (44, 52, 96))
    d.ellipse((96, 100, 416, 430), fill=(220, 50, 56))
    st = Image.new('L', (S, S), 0); ImageDraw.Draw(st).rectangle((226, 90, 286, 440), fill=255)
    hm = Image.new('L', (S, S), 0); ImageDraw.Draw(hm).ellipse((96, 100, 416, 430), fill=255)
    im.paste((250, 250, 252, 255), (0, 0), ImageChops.multiply(st, hm)); d = ImageDraw.Draw(im)
    d.rounded_rectangle((120, 226, 392, 346), radius=54, fill=(26, 32, 58))
    d.arc((140, 236, 372, 336), 200, 250, fill=(140, 190, 255), width=10); d.arc((150, 246, 362, 330), 285, 330, fill=(90, 130, 210), width=7)
    d.rounded_rectangle((226, 380, 286, 412), radius=10, fill=(150, 20, 28)); d.rectangle((226, 346, 286, 380), fill=(220, 50, 56))
    return finish(im)

def robot():
    im, d = canvas((168, 124, 236), (108, 76, 196))
    METAL, METALD, FACE = (190, 198, 214), (140, 150, 172), (44, 50, 78)
    d.line((256, 180, 256, 100), fill=METALD, width=14)
    d.ellipse((232, 64, 280, 112), fill=(255, 90, 100)); d.ellipse((244, 74, 258, 88), fill=(255, 200, 200))
    d.rounded_rectangle((84, 250, 128, 340), radius=14, fill=METALD); d.rounded_rectangle((384, 250, 428, 340), radius=14, fill=METALD)
    d.rounded_rectangle((116, 170, 396, 440), radius=60, fill=METAL); d.rounded_rectangle((146, 214, 366, 340), radius=34, fill=FACE)
    for cx in (206, 306):
        d.ellipse((cx - 38, 244, cx + 38, 320), fill=(40, 90, 120)); d.ellipse((cx - 26, 254, cx + 26, 306), fill=(90, 232, 255)); d.ellipse((cx - 10, 262, cx + 6, 278), fill='white')
    d.rounded_rectangle((190, 366, 322, 416), radius=14, fill=FACE)
    for x in range(204, 312, 22): d.line((x, 374, x, 408), fill=(90, 232, 255), width=7)
    for (x, y) in [(142, 196), (370, 196), (142, 414), (370, 414)]: d.ellipse((x - 7, y - 7, x + 7, y + 7), fill=METALD)
    return finish(im)

# ---------- 16 novos: anime e jogos (todos originais) ----------
def ninja():
    im, d = canvas((52, 62, 112), (22, 28, 64)); HAIR = (26, 28, 44)
    spikes(d, [[(130, 250), (110, 120), (200, 190)], [(190, 190), (190, 70), (256, 170)], [(256, 170), (300, 60), (330, 180)], [(330, 190), (400, 100), (386, 250)]], HAIR)
    neck_body(d, (40, 52, 96)); head(d)
    d.chord((144, 150, 368, 330), 180, 360, fill=HAIR)
    d.rounded_rectangle((126, 214, 386, 262), radius=14, fill=(56, 92, 190))
    d.rounded_rectangle((200, 206, 312, 270), radius=10, fill=(186, 196, 214)); star(d, 256, 238, 26, (70, 80, 110))
    eyes(d, 318, 62, (60, 90, 170), 30, 34); brows(d, 280, 62, (26, 28, 44), tilt=-8)
    d.arc((222, 368, 290, 410), 20, 160, fill=(150, 70, 70), width=6)
    return finish(im)

def maga():
    im, d = canvas((255, 170, 220), (146, 96, 214)); HAIR = (255, 120, 180)
    for sx in (-1, 1):
        d.ellipse((256 + sx * 170 - 62, 200, 256 + sx * 170 + 62, 470), fill=HAIR)
        d.polygon([(256 + sx * 120, 150), (256 + sx * 190, 190), (256 + sx * 130, 230)], fill=HAIR)
    neck_body(d, (255, 255, 255)); head(d)
    d.chord((140, 150, 372, 340), 180, 360, fill=HAIR)
    for x in range(176, 340, 40): d.polygon([(x, 215), (x + 34, 215), (x + 14, 270)], fill=HAIR)
    star(d, 150, 200, 24, (255, 224, 70)); star(d, 362, 200, 24, (255, 224, 70))
    eyes(d, 318, 62, (150, 70, 220), 36, 48); blush(d, 372, 84); smile(d, 256, 386, 30)
    d.ellipse((236, 130, 276, 170), fill=(255, 224, 70))
    return finish(im)

def heroi():
    im, d = canvas((255, 150, 70), (214, 70, 60)); HAIR = (70, 150, 255)
    spikes(d, [[(120, 260), (70, 110), (190, 190)], [(170, 200), (150, 40), (250, 160)], [(240, 150), (270, 20), (320, 150)],
               [(310, 170), (400, 50), (380, 210)], [(370, 230), (450, 130), (400, 290)]], HAIR)
    d.polygon([(150, 440), (362, 440), (420, 520), (92, 520)], fill=(200, 40, 48)); neck_body(d, (40, 52, 96), 430); head(d)
    d.chord((144, 168, 368, 340), 180, 360, fill=HAIR)
    for x in (190, 240, 290): d.polygon([(x - 24, 220), (x + 30, 220), (x + 8, 290)], fill=HAIR)
    eyes(d, 316, 62, (40, 80, 150), 28, 36); brows(d, 280, 62, (30, 50, 100), tilt=-10)
    d.arc((214, 360, 298, 414), 15, 165, fill=(150, 60, 70), width=7)
    return finish(im)

def samurai():
    im, d = canvas((190, 60, 70), (96, 30, 50)); HAIR = (30, 26, 36)
    d.ellipse((216, 80, 296, 160), fill=HAIR); d.rectangle((244, 140, 268, 190), fill=HAIR)
    d.polygon([(110, 520), (180, 410), (332, 410), (402, 520)], fill=(36, 44, 96)); d.polygon([(256, 410), (212, 520), (300, 520)], fill=(240, 240, 245))
    head(d); d.chord((142, 150, 370, 330), 180, 360, fill=HAIR)
    d.polygon([(150, 250), (180, 200), (200, 290)], fill=HAIR); d.polygon([(362, 250), (332, 200), (312, 290)], fill=HAIR)
    eyes(d, 318, 62, (50, 36, 40), 26, 26); brows(d, 280, 62, (30, 26, 36), tilt=-12, w=12)
    d.line((300, 270, 330, 372), fill=(200, 90, 90), width=7)
    d.line((226, 390, 286, 390), fill=(110, 50, 50), width=7)
    return finish(im)

def gamer():
    im, d = canvas((70, 190, 200), (120, 70, 200)); HAIR = (170, 140, 255)
    d.ellipse((120, 180, 392, 470), fill=HAIR)
    neck_body(d, (40, 44, 80)); head(d); d.chord((140, 160, 372, 340), 180, 360, fill=HAIR)
    for x in range(168, 350, 36): d.polygon([(x, 220), (x + 40, 220), (x + 12, 285)], fill=HAIR)
    d.arc((110, 120, 402, 400), 200, 340, fill=(30, 36, 60), width=26)
    tri(d, [(130, 190), (150, 110), (200, 160)], (30, 36, 60)); tri(d, [(382, 190), (362, 110), (312, 160)], (30, 36, 60))
    d.rounded_rectangle((96, 250, 150, 350), radius=22, fill=(40, 220, 210)); d.rounded_rectangle((362, 250, 416, 350), radius=22, fill=(40, 220, 210))
    d.ellipse((110, 280, 136, 320), fill=(20, 30, 50)); d.ellipse((376, 280, 402, 320), fill=(20, 30, 50))
    eyes(d, 322, 62, (40, 190, 210), 32, 40); blush(d, 372, 80); smile(d, 256, 386, 26)
    return finish(im)

def mago():
    im, d = canvas((40, 40, 110), (96, 60, 170))
    for (x, y) in [(70, 80), (430, 110), (90, 400), (440, 380), (380, 60)]: star(d, x, y, 14, (255, 236, 150))
    d.polygon([(110, 520), (160, 420), (352, 420), (402, 520)], fill=(70, 50, 140))
    head(d, (244, 204, 170), 256, 320, 100, 108)
    d.polygon([(150, 380), (362, 380), (330, 500), (256, 540), (182, 500)], fill=(246, 246, 250))
    d.polygon([(256, 70), (130, 250), (382, 250)], fill=(110, 70, 200)); d.ellipse((98, 230, 414, 290), fill=(86, 52, 170)); star(d, 256, 190, 26, (255, 224, 70))
    for cx in (216, 296):
        d.ellipse((cx - 34, 296, cx + 34, 362), outline=(60, 50, 70), width=7); eye(d, cx, 330, 18, 22, (90, 70, 40))
    d.line((250, 330, 262, 330), fill=(60, 50, 70), width=6)
    d.ellipse((232, 360, 280, 396), fill=(226, 160, 130))
    return finish(im)

def cavaleira():
    im, d = canvas((110, 130, 170), (60, 74, 110)); HAIR = (255, 210, 90)
    d.ellipse((330, 250, 450, 470), fill=HAIR)
    d.polygon([(70, 520), (120, 430), (392, 430), (442, 520)], fill=(150, 160, 180)); neck_body(d, (150, 160, 180), 430)
    head(d)
    d.chord((126, 90, 386, 330), 180, 360, fill=(186, 194, 212)); d.rectangle((126, 210, 386, 240), fill=(150, 158, 178))
    d.polygon([(256, 100), (300, 30), (340, 120)], fill=(220, 50, 60)); d.rectangle((246, 230, 266, 330), fill=(186, 194, 212))
    eyes(d, 322, 62, (60, 140, 200), 28, 34); brows(d, 286, 62, (110, 80, 40), tilt=-8); smile(d, 256, 386, 24)
    return finish(im)

def pirata():
    im, d = canvas((70, 170, 190), (30, 90, 130))
    d.polygon([(100, 520), (160, 420), (352, 420), (412, 520)], fill=(246, 240, 226)); d.polygon([(256, 420), (210, 520), (302, 520)], fill=(120, 60, 50))
    head(d, (226, 170, 130))
    d.chord((130, 120, 382, 330), 180, 360, fill=(210, 50, 56))
    for (x, y) in [(190, 190), (256, 160), (320, 190), (226, 230), (290, 230)]: d.ellipse((x - 9, y - 9, x + 9, y + 9), fill='white')
    d.polygon([(350, 230), (440, 260), (410, 320), (340, 290)], fill=(210, 50, 56))
    d.polygon([(150, 380), (362, 380), (330, 440), (256, 450), (182, 440)], fill=(60, 44, 40))
    eye(d, 300, 318, 28, 32, (60, 40, 30)); d.ellipse((218, 296, 282, 350), fill=(24, 22, 28)); d.line((150, 250, 280, 320), fill=(24, 22, 28), width=7)
    d.arc((206, 366, 306, 420), 15, 165, fill=(255, 240, 230), width=12); d.ellipse((310, 392, 326, 410), fill=(255, 210, 70))
    d.ellipse((132, 340, 158, 366), outline=(255, 210, 70), width=6)
    return finish(im)

def elfo():
    im, d = canvas((86, 170, 96), (36, 100, 66))
    d.polygon([(110, 520), (170, 430), (342, 430), (402, 520)], fill=(150, 98, 60))
    tri(d, [(130, 300), (40, 250), (140, 350)], SKIN); tri(d, [(382, 300), (472, 250), (372, 350)], SKIN)
    head(d); d.chord((126, 100, 386, 340), 180, 360, fill=(120, 190, 110))
    d.polygon([(256, 40), (340, 130), (172, 130)], fill=(120, 190, 110)); d.polygon([(256, 40), (320, 120), (300, 150)], fill=(98, 164, 92))
    for x in range(176, 350, 34): d.polygon([(x, 215), (x + 36, 215), (x + 14, 270)], fill=(150, 98, 60))
    eyes(d, 322, 62, (50, 150, 90), 30, 40); blush(d, 372, 82); smile(d, 256, 388, 26)
    d.ellipse((240, 190, 272, 222), fill=(240, 220, 120))
    return finish(im)

def dragao():
    im, d = canvas((150, 70, 170), (90, 40, 120)); RED, RED2 = (226, 70, 60), (255, 130, 90)
    tri(d, [(130, 230), (90, 90), (210, 170)], (250, 220, 150)); tri(d, [(382, 230), (422, 90), (302, 170)], (250, 220, 150))
    for x in (226, 256, 286): d.polygon([(x - 18, 160), (x, 90), (x + 18, 160)], fill=(250, 200, 90))
    d.ellipse((100, 150, 412, 440), fill=RED); d.ellipse((160, 300, 352, 440), fill=RED2)
    for cx in (190, 322):
        d.ellipse((cx - 38, 220, cx + 38, 300), fill=(255, 235, 120)); d.ellipse((cx - 10, 226, cx + 10, 296), fill=(30, 24, 36)); d.ellipse((cx - 22, 234, cx - 6, 252), fill='white')
    d.ellipse((222, 336, 244, 358), fill=(120, 40, 50)); d.ellipse((268, 336, 290, 358), fill=(120, 40, 50))
    d.arc((190, 350, 322, 430), 20, 160, fill=(90, 30, 40), width=9); tri(d, [(214, 396), (232, 396), (222, 418)], 'white')
    return finish(im)

def fantasma():
    im, d = canvas((60, 60, 130), (24, 24, 70))
    pts = [(110, 480), (110, 230)]
    d.chord((110, 90, 402, 380), 180, 360, fill=(240, 244, 255)); d.rectangle((110, 235, 402, 460), fill=(240, 244, 255))
    for i in range(4): d.ellipse((110 + i * 73, 420, 110 + i * 73 + 73, 500), fill=(240, 244, 255))
    d.rectangle((110, 460, 402, 500), fill=(24, 24, 70)) if False else None
    for cx in (196, 316): d.ellipse((cx - 28, 220, cx + 28, 310), fill=(30, 30, 60)); d.ellipse((cx - 8, 232, cx + 10, 254), fill='white')
    blush(d, 330, 108); d.ellipse((236, 336, 276, 380), fill=(120, 60, 100))
    return finish(im)

def gelatina():
    im, d = canvas((190, 240, 110), (90, 180, 90))
    d.rounded_rectangle((100, 150, 412, 450), radius=70, fill=(70, 200, 220)); d.rounded_rectangle((120, 168, 392, 300), radius=50, fill=(120, 226, 240))
    d.rounded_rectangle((132, 176, 200, 210), radius=16, fill=(255, 255, 255, 200)); d.ellipse((220, 110, 300, 170), fill=(90, 190, 90)); d.polygon([(260, 120), (330, 80), (310, 150)], fill=(90, 190, 90))
    for cx in (196, 316): d.ellipse((cx - 26, 276, cx + 26, 350), fill=(20, 40, 70)); d.ellipse((cx - 8, 286, cx + 10, 306), fill='white')
    blush(d, 372, 96); smile(d, 256, 384, 30, (20, 70, 90))
    return finish(im)

def raio():
    im, d = canvas((40, 40, 110), (20, 24, 70)); BODY = (120, 190, 255)
    d.polygon([(256, 20), (210, 130), (260, 124), (232, 210), (320, 100), (268, 108), (300, 20)], fill=(255, 226, 70))
    tri(d, [(130, 250), (80, 90), (200, 180)], (60, 80, 150)); tri(d, [(382, 250), (432, 90), (312, 180)], (60, 80, 150))
    d.ellipse((100, 170, 412, 450), fill=BODY); d.ellipse((160, 300, 352, 440), fill=(230, 244, 255))
    for cx in (190, 322): d.ellipse((cx - 36, 240, cx + 36, 320), fill=(24, 30, 70)); d.ellipse((cx - 22, 252, cx - 2, 276), fill='white')
    for sx in (-1, 1): d.ellipse((256 + sx * 118 - 26, 330, 256 + sx * 118 + 26, 372), fill=(255, 226, 70)); d.polygon([(256 + sx * 140, 345), (256 + sx * 124, 360), (256 + sx * 138, 360)], fill=(255, 160, 40))
    d.polygon([(246, 340), (266, 340), (256, 356)], fill=(40, 40, 80)); smile(d, 256, 378, 26, (40, 40, 80))
    return finish(im)

def astronauta():
    im, d = canvas((20, 20, 60), (60, 40, 110))
    for (x, y, r) in [(80, 90, 10), (430, 70, 8), (60, 420, 8), (450, 400, 12), (400, 180, 6), (110, 220, 6)]: star(d, x, y, r + 6, (255, 244, 190))
    d.ellipse((60, 520, 452, 760), fill=(240, 244, 250)); d.rounded_rectangle((200, 430, 312, 480), radius=14, fill=(220, 90, 60))
    d.ellipse((90, 70, 422, 440), fill=(244, 246, 252)); d.ellipse((120, 130, 392, 400), fill=(40, 54, 100))
    d.ellipse((150, 160, 362, 380), fill=(250, 214, 184))
    d.chord((150, 150, 362, 330), 180, 360, fill=(120, 80, 60))
    eyes(d, 290, 52, (60, 120, 190), 26, 32); smile(d, 256, 340, 24); blush(d, 322, 70)
    d.arc((130, 140, 380, 390), 220, 280, fill=(160, 200, 255), width=12)
    d.ellipse((330, 90, 372, 130), fill=(220, 90, 60))
    return finish(im)

def raposa():
    im, d = canvas((255, 200, 120), (230, 120, 70)); FUR, WHITE = (240, 130, 50), (255, 244, 230)
    tri(d, [(110, 270), (100, 60), (240, 170)], FUR); tri(d, [(402, 270), (412, 60), (272, 170)], FUR)
    tri(d, [(140, 220), (130, 110), (200, 170)], (60, 40, 40)); tri(d, [(372, 220), (382, 110), (312, 170)], (60, 40, 40))
    d.ellipse((90, 150, 422, 450), fill=FUR)
    d.polygon([(90, 330), (256, 280), (422, 330), (330, 450), (182, 450)], fill=WHITE)
    for cx in (190, 322):
        d.ellipse((cx - 30, 240, cx + 30, 300), fill=(40, 30, 40)); d.ellipse((cx - 8, 248, cx + 8, 264), fill='white')
        d.arc((cx - 40, 228, cx + 40, 290), 200, 340, fill=(60, 30, 20), width=8)
    d.ellipse((232, 340, 280, 378), fill=(40, 30, 40)); d.arc((210, 372, 256, 410), 10, 170, fill=(70, 40, 40), width=6); d.arc((256, 372, 302, 410), 10, 170, fill=(70, 40, 40), width=6)
    return finish(im)

def panda():
    im, d = canvas((150, 220, 130), (70, 150, 90)); BLK = (36, 36, 44)
    d.ellipse((96, 80, 216, 200), fill=BLK); d.ellipse((296, 80, 416, 200), fill=BLK)
    d.ellipse((90, 130, 422, 450), fill=(250, 250, 252))
    for sx in (-1, 1):
        d.ellipse((256 + sx * 76 - 46, 250, 256 + sx * 76 + 46, 350), fill=BLK)
        d.ellipse((256 + sx * 76 - 20, 280, 256 + sx * 76 + 20, 326), fill='white'); d.ellipse((256 + sx * 76 - 9, 292, 256 + sx * 76 + 9, 312), fill=BLK)
        d.ellipse((256 + sx * 76 - 22, 284, 256 + sx * 76 - 12, 294), fill='white')
    d.ellipse((226, 340, 286, 382), fill=BLK); d.arc((216, 372, 262, 420), 10, 170, fill=BLK, width=7); d.arc((250, 372, 296, 420), 10, 170, fill=BLK, width=7)
    blush(d, 392, 118)
    return finish(im)

FUNCS = [shark, cat, lizard, warrior, cool, soldier, racer, robot, ninja, maga, heroi, samurai, gamer, mago, cavaleira, pirata,
         elfo, dragao, fantasma, gelatina, raio, astronauta, raposa, panda]
assert len(FUNCS) == len(NAMES) == 24
COLS, ROWS, CELL = 12, 2, 64
strip = Image.new('RGBA', (CELL * COLS, CELL * ROWS), (0, 0, 0, 0))
big = Image.new('RGBA', (160 * 8, 160 * 3), (20, 24, 40, 255))
for i, fn in enumerate(FUNCS):
    img = fn()
    small = img.convert('RGBa').resize((CELL, CELL), Image.LANCZOS).convert('RGBA')
    strip.paste(small, ((i % COLS) * CELL, (i // COLS) * CELL))
    big.alpha_composite(img.resize((150, 150), Image.LANCZOS), ((i % 8) * 160 + 5, (i // 8) * 160 + 5))
big.save('avatars_preview.png')
px = strip.load(); data = []
for y in range(CELL * ROWS):
    for x in range(CELL * COLS):
        r, g, b, a = px[x, y]; data += [r, g, b, int(round(a * 128 / 255))]
out = ['/* gerado por build_avatars.py */', '#define AV_COUNT %d' % len(FUNCS), '#define AV_COLS %d' % COLS,
       '#define AV_W %d' % (CELL * COLS), '#define AV_H %d' % (CELL * ROWS),
       'static const unsigned char avatars_rgba[AV_W*AV_H*4] = {']
for i in range(0, len(data), 32): out.append(','.join(map(str, data[i:i + 32])) + ',')
out.append('};'); out.append('static const char *av_names[AV_COUNT] = {%s};' % ','.join('"%s"' % n for n in NAMES))
open('avatars.h', 'w').write('\n'.join(out) + '\n')
print('ok', len(FUNCS))
