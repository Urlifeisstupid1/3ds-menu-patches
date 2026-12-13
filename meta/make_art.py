#!/usr/bin/env python3
# Draws the HOME Menu icon (48x48) and banner (256x128) for the CIA. Needs Pillow.
import os
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
BG_TOP, BG_BOTTOM = (40, 170, 190), (20, 90, 130)
WHITE, DARK = (255, 255, 255), (25, 35, 45)


def gradient(w, h):
    img = Image.new("RGBA", (w, h))
    px = img.load()
    for y in range(h):
        t = y / (h - 1)
        c = tuple(round(a + (b - a) * t) for a, b in zip(BG_TOP, BG_BOTTOM)) + (255,)
        for x in range(w):
            px[x, y] = c
    return img


def battery(draw, x, y, w, h, level, line):
    draw.rounded_rectangle([x, y, x + w, y + h], radius=line, outline=WHITE, width=line)
    nub = h // 3
    draw.rectangle([x + w + 1, y + nub, x + w + line + 1, y + h - nub], fill=WHITE)
    inner = w - 4 * line
    draw.rectangle([x + 2 * line, y + 2 * line, x + 2 * line + round(inner * level), y + h - 2 * line], fill=WHITE)


# Icon: rounded tile with a battery and a percent sign
icon = gradient(48, 48)
mask = Image.new("L", (48, 48), 0)
ImageDraw.Draw(mask).rounded_rectangle([0, 0, 47, 47], radius=9, fill=255)
icon.putalpha(mask)
d = ImageDraw.Draw(icon)
battery(d, 8, 9, 29, 14, 0.75, 2)
d.text((24, 36), "%", font=ImageFont.truetype(BOLD, 18), fill=WHITE, anchor="mm")
icon.save(os.path.join(HERE, "icon.png"))

# Banner: title plus a mock status bar
banner = gradient(256, 128)
d = ImageDraw.Draw(banner)
d.rounded_rectangle([20, 18, 236, 50], radius=8, fill=DARK)
d.text((36, 34), "11:29", font=ImageFont.truetype(BOLD, 18), fill=WHITE, anchor="lm")
d.text((150, 34), "90%", font=ImageFont.truetype(BOLD, 18), fill=WHITE, anchor="rm")
battery(d, 172, 25, 36, 18, 0.9, 2)
d.text((128, 88), "Menu Tweaks", font=ImageFont.truetype(BOLD, 30), fill=WHITE, anchor="mm")
banner.save(os.path.join(HERE, "banner.png"))

# Banner sound: a short two-note chime (the HOME Menu plays it when the icon is selected)
import math, struct, wave
RATE = 22050
samples = []
for freq, dur in ((880, 0.12), (1320, 0.25)):
    n = int(RATE * dur)
    for i in range(n):
        env = min(1, i / 200) * (1 - i / n) ** 2
        samples.append(int(9000 * env * math.sin(2 * math.pi * freq * i / RATE)))
with wave.open(os.path.join(HERE, "banner.wav"), "wb") as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(RATE)
    w.writeframes(struct.pack(f"<{len(samples)}h", *samples))
