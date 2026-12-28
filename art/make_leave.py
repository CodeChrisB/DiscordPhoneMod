"""Button hint "LEAVE & KEEP DISCORD  HOLD [Y]" in the style of the game's own hints -> scripts/phone_discord/leave.png (2x size)."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

H, KEY = 80, 52
def font(size):
    f = ImageFont.truetype('C:/Windows/Fonts/bahnschrift.ttf', size); f.set_variation_by_name('Bold Condensed'); return f
big, small, letter = font(50), font(34), font(44)
im = Image.new('RGBA', (900, H)); d = ImageDraw.Draw(im); x = 4
for text, f in (('LEAVE & KEEP DISCORD', big), ('HOLD', small)):
    d.text((x, H / 2), text, font=f, fill='white', stroke_width=3, stroke_fill='black', anchor='lm'); x += d.textlength(text, font=f) + 18
x = int(x); y = (H - KEY) // 2
d.rounded_rectangle((x - 3, y - 3, x + KEY + 3, y + KEY + 3), 14, fill='black'); d.rounded_rectangle((x, y, x + KEY, y + KEY), 11, fill='white')
d.text((x + KEY / 2, H / 2), 'Y', font=letter, fill='black', anchor='mm')
im = im.crop((0, 0, x + KEY + 4, H)); print(im.size)
im.save(Path(__file__).parent.parent / 'scripts/phone_discord/leave.png')
