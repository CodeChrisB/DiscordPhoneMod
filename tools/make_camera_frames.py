"""make_camera_frames.py: the phone around the camera view (scripts/<mod>/camera_tall.png, camera_wide.png; _rec = while filming), 1920x1080,
and the filters' names (camera_filters.png).
The hole = cam_source() in plugin/camera.h, 3 px bigger on every side so the frame never gets into a photo."""
import sys
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont
S = 2
F = lambda n: ImageFont.truetype("C:/Windows/Fonts/segoeuib.ttf", n * S)
SYM = ImageFont.truetype("C:/Windows/Fonts/seguisym.ttf", 18 * S)
FILTERS = ["Normal", "Vivid", "Warm", "Cold", "Vintage", "Sepia", "Black & white", "Noir"]  # same order in the script
KEYS = [("Photo", "A", "Left click"), ("Video", "Y", "V"), ("Turn", "X", "R"), ("Zoom", "LT RT", "Wheel"), ("Filter", "◀ ▶", "← →"), ("Back", "B", "Right click")]


REC = [("Stop", "Y", "V"), ("Sprint", "X", "Shift"), KEYS[3], KEYS[4]]  # while filming


def phone(x, y, w, h, top, bottom, side):
    """The game's own phone from the front, upright, around the screen x, y, w, h: white (it takes the colour of the light around it), a metal edge, slot + lens on top, home slot below."""
    size = (1920 * S, 1920 * S); im = Image.new("RGBA", size, (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    x0, y0, x1, y1 = [v * S for v in (x - side, y - top, x + w + side, y + h + bottom)]
    r = w * .125 * S; length = y1 - y0
    for a, b in ((.165, .235), (.255, .335), (.35, .43)):  # buttons on the right edge
        d.rounded_rectangle((x1 - 8 * S, y0 + a * length, x1 + 4 * S, y0 + b * length), 3 * S, (150, 146, 142, 255), (70, 68, 66, 255), S)
    def fill(inset, a, b):  # rounded plate, colour a (upper left) to b (lower right)
        m = Image.new("L", size, 0); ImageDraw.Draw(m).rounded_rectangle((x0 + inset * S, y0 + inset * S, x1 - inset * S, y1 - inset * S), r - inset * S, 255)
        g = Image.linear_gradient("L"); g = ImageChops.add(g.resize(size), g.rotate(90).resize(size), 2)
        im.paste(Image.composite(Image.new("RGBA", size, b), Image.new("RGBA", size, a), g), (0, 0), m); return m
    fill(0, (84, 82, 80, 255), (84, 82, 80, 255)); fill(1, (150, 146, 142, 255), (112, 108, 104, 255)); fill(4, (120, 117, 114, 255), (100, 97, 94, 255))
    m = fill(6, (212, 206, 200, 255), (182, 175, 169, 255))
    shine = Image.new("L", size, 0); ImageDraw.Draw(shine).rounded_rectangle((x0 + 8 * S, y0 + 8 * S, x1 - 8 * S, y1 - 8 * S), r - 8 * S, 255)
    shine = ImageChops.subtract(m, shine.filter(ImageFilter.GaussianBlur(3 * S))).point(lambda v: v // 4)  # soft light along the rim
    im.paste((255, 255, 255, 255), (0, 0), shine)
    cx = (x + w / 2) * S; u = w * S / 547; slot = (24, 18, 26, 255); low = (236, 232, 228, 255)
    ty, by = y0 + 23 * S if top < 60 else y0 + top * S * .5, y1 - (13 * S if bottom < 60 else bottom * S * .5)
    for px, py, half, t in ((cx, ty, 46 * u, 6 * u), (cx, by, 27 * u, 5 * u)):
        d.rounded_rectangle((px - half - S, py - t, px + half + S, py + t + 1.5 * S), t, low); d.rounded_rectangle((px - half, py - t, px + half, py + t), t, slot)
    lx, lr = cx + 72 * u, 7.5 * u
    d.ellipse((lx - lr - S, ty - lr, lx + lr + S, ty + lr + 1.5 * S), low); d.ellipse((lx - lr, ty - lr, lx + lr, ty + lr), slot)
    d.ellipse((lx - lr * .45, ty - lr * .5, lx + lr * .1, ty + lr * .05), (84, 88, 122, 255))
    return im


def frame(k, shape, body, hints, keys):
    h = 1080 * k; w = h * shape; x, y = (1920 - w) / 2, (1080 - h) / 2
    im = Image.new("RGBA", (1920 * S, 1080 * S), (0, 0, 0, 150)); d = ImageDraw.Draw(im)
    box = lambda a, b, c, e: [v * S for v in (a, b, c, e)]
    if shape < 1: p = phone(x, y, w, h, *body).crop((0, 0, 1920 * S, 1080 * S))
    else: p = phone(y, x, h, w, *body).transpose(Image.ROTATE_90).crop((0, 840 * S, 1920 * S, 1920 * S))  # turned to the left: its top is on the left
    im.alpha_composite(p)
    d.rectangle(box(x - 6, y - 6, x + w + 6, y + h + 6), (20, 15, 22, 255)); d.rectangle(box(x - 3, y - 3, x + w + 3, y + h + 3), (0, 0, 0, 0))
    for (name, pad, key), (hx, hy) in zip(keys, hints):
        d.text((hx * S, hy * S), name, (255, 255, 255, 255), F(26), "lm")
        cx = hx + 92
        pw = 40 if len(pad) == 1 else 80
        d.rounded_rectangle(box(cx, hy - 20, cx + pw, hy + 20), 20 * S, (255, 255, 255, 255))
        d.text(((cx + pw / 2) * S, hy * S), pad, (20, 22, 26, 255), F(24) if pw == 40 else SYM if pad[0] == "◀" else F(20), "mm")
        cx += pw - 40
        kw = d.textlength(key, F(20)) / S + 24
        d.rounded_rectangle(box(cx + 52, hy - 19, cx + 52 + kw, hy + 19), 8 * S, (255, 255, 255, 255)); d.text(((cx + 64) * S, hy * S), key, (20, 22, 26, 255), F(20), "lm")
    return im.resize((1920, 1080), Image.LANCZOS)


out = Path(sys.argv[1])
for end, keys in (("", KEYS), ("_rec", REC)):
    frame(.90, 9 / 16, (52, 52, 26), [(1330, 388 + i * 62) for i in range(6)], keys).save(out / f"camera_tall{end}.png", optimize=True)
    frame(.70, 16 / 9, (106, 150, 34), [(430 + i % 3 * 390, 984 + i // 3 * 54) for i in range(6)], keys).save(out / f"camera_wide{end}.png", optimize=True)
im = Image.new("RGBA", (300 * S, 26 * S * len(FILTERS)), (255, 255, 255, 0)); d = ImageDraw.Draw(im)
for i, n in enumerate(FILTERS):
    y = (i * 26 + 12) * S
    d.text((150 * S, y), n, (40, 38, 38, 255), F(19), "mm")
    for x, a in ((40, "◀"), (260, "▶")): d.text((x * S, y), a, (112, 108, 106, 255), SYM, "mm")
im.save(out / "camera_filters.png", optimize=True)
