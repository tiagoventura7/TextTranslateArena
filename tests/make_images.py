import sys, math, random
from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageEnhance
cases, out = sys.argv[1], sys.argv[2]
W, H = 1280, 720
import os
F = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'third_party', 'fonts') + os.sep
def font(sz, bold=True): return ImageFont.truetype(F + ('DejaVuSans-Bold.ttf' if bold else 'DejaVuSans.ttf'), sz)

def stage(seed, hue):
    random.seed(seed)
    # bright LED wall / haze lit by coloured lights
    img = Image.new('RGB', (W, H), (30, 20, 60))
    blobs = Image.new('RGB', (W, H), (40, 30, 80)); d = ImageDraw.Draw(blobs)
    cols = [hue, (255, 70, 170), (70, 150, 255), (255, 180, 60), (120, 255, 200)]
    for i in range(14):
        x = random.uniform(0, W); y = random.uniform(0, H); r = random.uniform(180, 380)
        d.ellipse([x - r, y - r, x + r, y + r], fill=cols[i % len(cols)])
    img = blobs.filter(ImageFilter.GaussianBlur(120))
    beams = Image.new('RGB', (W, H), (0, 0, 0)); d = ImageDraw.Draw(beams)
    for i in range(7):
        x = 80 + i * (W - 160) / 6 + random.uniform(-40, 40)
        ang = random.uniform(-0.45, 0.45); L = H * 1.3; w = random.uniform(60, 120)
        tx = x + math.sin(ang) * L
        d.polygon([(x - 6, 0), (x + 6, 0), (tx + w, L), (tx - w, L)], fill=(255, 255, 255))
    beams = beams.filter(ImageFilter.GaussianBlur(30))
    img = Image.blend(img, Image.composite(Image.new('RGB', (W, H), (255, 245, 230)), img, beams.convert('L').point(lambda v: v * 0.45)), 1.0)
    img = ImageEnhance.Color(ImageEnhance.Brightness(img).enhance(0.62)).enhance(1.35)
    d = ImageDraw.Draw(img)
    for i in range(7):
        x = 80 + i * (W - 160) / 6
        d.ellipse([x - 16, -16, x + 16, 16], fill=(255, 255, 245))
    # small crowd band at the very bottom
    for i in range(80):
        x = random.uniform(-20, W + 20); y = H * random.uniform(0.95, 1.02); r = random.uniform(12, 20)
        d.ellipse([x - r, y - r, x + r, y + r], fill=(10, 8, 18))
        d.rectangle([x - r * 1.4, min(H - 1, y + r * 0.6), x + r * 1.4, H], fill=(10, 8, 18))
    return img

def over(bg, i):
    fg = Image.open(f'{cases}/case_{i:02d}.png').convert('RGBA')
    b = bg.convert('RGBA'); b.alpha_composite(fg); return b.convert('RGB')

def label(img, text, sub=None, y=22):
    d = ImageDraw.Draw(img, 'RGBA')
    f = font(34); tw = d.textlength(text, font=f)
    d.rounded_rectangle([24, y, 24 + tw + 36, y + 58], 12, fill=(0, 0, 0, 170))
    d.text((42, y + 9), text, font=f, fill=(255, 255, 255))
    if sub:
        fs = font(22, False); d.text((44, y + 68), sub, font=fs, fill=(230, 230, 240), stroke_width=2, stroke_fill=(0, 0, 0))
    return img

names = ['Classic', 'TV box', 'Cinema yellow', 'Soft shadow', 'Neon glow', 'Karaoke highlight', 'Lower third', 'Minimal']
hues = [(140, 60, 255), (0, 200, 255), (255, 120, 0), (255, 40, 120), (40, 255, 200), (255, 200, 0), (90, 120, 255), (200, 80, 255)]

# hero
hero = over(stage(1, (120, 70, 255)), 1)
d = ImageDraw.Draw(hero, 'RGBA')
d.text((48, 40), 'TextTranslateArena', font=font(58), fill=(255, 255, 255), stroke_width=3, stroke_fill=(0, 0, 0))
d.text((52, 112), 'Legendas em tempo real para Resolume Arena  ·  Live subtitles', font=font(26, False), fill=(235, 235, 245), stroke_width=2, stroke_fill=(0, 0, 0))
hero.save(f'{out}/hero.jpg', quality=90)

# style grid 2 columns x 4 rows, each tile 640x360
grid = Image.new('RGB', (1280, 1440), (0, 0, 0))
for i in range(8):
    t = label(over(stage(10 + i, hues[i]), i), f'{i+1}. {names[i]}').resize((640, 360), Image.LANCZOS)
    grid.paste(t, ((i % 2) * 640, (i // 2) * 360))
    t.save(f'{out}/style-{i+1}.jpg', quality=88)
grid.save(f'{out}/styles.jpg', quality=88)

# layouts
lay = [(8, 'Top-left · Serif · 4 lines', 'Position X/Y, Width, Max lines, Align, Anchor'),
       (9, 'Big · Uppercase · Right', 'Text size, Uppercase, Font: Condensed Bold'),
       (10, 'Phrase mode · Mono · Box', 'Display mode: Phrase (pop-on), Font: Mono Bold')]
row = Image.new('RGB', (1920, 360), (0, 0, 0))
for k, (i, t, s) in enumerate(lay):
    im = label(over(stage(30 + k, hues[k * 2]), i), t, s, y=(H - 190 if i == 8 else 22)).resize((640, 360), Image.LANCZOS)
    row.paste(im, (k * 640, 0))
row.save(f'{out}/layouts.jpg', quality=88)
print('ok')
