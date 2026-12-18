#!/usr/bin/env python3
# Draws the HOME Menu icon (48x48), the banner's picture (256x128: its parts, see banner3d.py) and the
# banner sound for the CIA. Needs Pillow. Everything is drawn here, in the HOME Menu's style (no console files),
# at 4x and scaled down.
import math, os, struct, sys, wave
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
SS = 4  # supersampling
CREAM_TOP, CREAM_BOTTOM = (250, 245, 205), (238, 224, 150)  # the app's colours
BLUE, BLUE_DARK, BLUE_LIGHT = (28, 147, 194), (12, 84, 120), (120, 210, 245)
GREEN, WHITE, INK = (80, 200, 90), (255, 255, 255), (70, 62, 40)


def mix(a, b, t):
    return tuple(round(x + (y - x) * t) for x, y in zip(a, b))


def vgrad(w, h, top, bottom):
    img = Image.new("RGBA", (w, h))
    d = ImageDraw.Draw(img)
    for y in range(h):
        d.line((0, y, w, y), fill=mix(top, bottom, y / max(1, h - 1)) + (255,))
    return img


def shape(size, draw):
    m = Image.new("L", size, 0)
    draw(ImageDraw.Draw(m))
    return m


def paint(canvas, mask, fill, xy=(0, 0)):
    """Fills mask with a colour or a picture, at xy."""
    src = (fill if isinstance(fill, Image.Image) else Image.new("RGBA", mask.size, fill + (255,))).crop((0, 0) + mask.size)
    src.putalpha(ImageChops.multiply(src.getchannel("A"), mask))  # (pasting through a mask would mix in black)
    canvas.alpha_composite(src, xy)


def shadow(canvas, mask, xy, blur, alpha):
    s = Image.new("L", canvas.size, 0)
    s.paste(mask, xy)
    s = s.filter(ImageFilter.GaussianBlur(blur)).point(lambda v: v * alpha // 255)
    canvas.alpha_composite(Image.merge("RGBA", (s.point(lambda v: 0),) * 3 + (s,)))


def extrude(canvas, mask, depth, side_top, side_bottom, face):
    """A solid with the mask's outline: sides going down `depth` px, then the face on top."""
    for i in range(depth, 0, -1):
        paint(canvas, mask, mix(side_top, side_bottom, i / depth), (0, i))
    if face is not None:
        paint(canvas, mask, face)


def battery(d, x, y, w, h, lit, s):
    """A battery in the HOME Menu's style: dark rounded shell, nub, 4 blue bars with gaps."""
    d.rounded_rectangle([x, y, x + w, y + h], h * 0.22, fill=(50, 50, 50, 255))
    d.rounded_rectangle([x + w - s * 0.2, y + h * 0.3, x + w + s * 1.6, y + h * 0.7], s * 0.5, fill=(50, 50, 50, 255))
    d.rounded_rectangle([x + s, y + s, x + w - s, y + h - s], h * 0.15, fill=(235, 235, 235, 255))
    gap, i = s * 0.8, s * 1.8
    bw = (w - 2 * i - 3 * gap) / 4
    for k in range(4):
        bx = x + i + k * (bw + gap)
        on = k >= 4 - lit  # lit from the right, as the HOME Menu
        d.rectangle([bx, y + i, bx + bw, y + h - i], fill=((35, 170, 230) if on else (200, 200, 200)) + (255,))
        if on:
            d.rectangle([bx, y + i, bx + bw, y + i + (h - 2 * i) * 0.35], fill=(130, 210, 245, 255))


def antenna(d, x, y, s, bars):
    """The HOME Menu's signal icon shape: an "i" and up to 3 rising bars, blue."""
    c = (40, 180, 240, 255)
    d.ellipse([x, y, x + 4 * s, y + 4 * s], fill=c)
    d.rectangle([x + 1.2 * s, y + 5 * s, x + 2.8 * s, y + 15 * s], fill=c)
    for k in range(bars):
        h = (5 + 4 * k) * s
        d.rectangle([x + (6 + 5 * k) * s, y + 15 * s - h, x + (9 + 5 * k) * s, y + 15 * s], fill=c)


# --- Icon: a glossy battery on a cream tile -------------------------------------------------------
N = 48 * SS
icon = Image.new("RGBA", (N, N))
tile = shape((N, N), lambda d: d.rounded_rectangle([0, 0, N - 1, N - 1], 10 * SS, fill=255))
paint(icon, tile, vgrad(N, N, CREAM_TOP, CREAM_BOTTOM))
gloss = shape((N, N), lambda d: d.ellipse([-N * 0.3, -N * 0.75, N * 1.3, N * 0.42], fill=70))
paint(icon, Image.composite(gloss, Image.new("L", (N, N)), tile), WHITE)
body = Image.new("RGBA", (N, N))
battery(ImageDraw.Draw(body), 7 * SS, 11 * SS, 30 * SS, 17 * SS, 4, 2 * SS)
body = body.getchannel("A")
shadow(icon, body, (SS, 3 * SS), 2 * SS, 110)
b = ImageDraw.Draw(icon)
battery(b, 7 * SS, 11 * SS, 30 * SS, 17 * SS, 3, 2 * SS)
pct = ImageFont.truetype(BOLD, 17 * SS)
ptext = shape((N, N), lambda d: d.text((24 * SS, 38 * SS), "%", font=pct, anchor="mm", fill=255))
shadow(icon, ptext, (0, SS), SS, 90)
extrude(icon, ptext, 2 * SS, BLUE, BLUE_DARK, vgrad(N, N, BLUE_LIGHT, BLUE))
icon.resize((48, 48), Image.LANCZOS).save(os.path.join(HERE, "icon.png"))

# --- Banner: its parts in one 256x128 picture (meta/banner3d.py has the layout) --------------------
from banner3d import BG, CARD, CARDS, TITLE  # noqa: E402
atlas = Image.new("RGBA", (256 * SS, 128 * SS))


def put(part, img):
    x0, y0, x1, y1 = part
    atlas.alpha_composite(img.resize(((x1 - x0) * SS, (y1 - y0) * SS), Image.LANCZOS), (x0 * SS, y0 * SS))


# Background: deep blue with a soft light in the middle; it fills the top screen (the HOME Menu doesn't clear
# what is behind the banner).
W, H = 240 * SS, 160 * SS
bg = vgrad(W, H, (40, 130, 210), (10, 40, 100))
glow = shape((W, H), lambda d: d.ellipse([W * 0.25, H * 0.25, W * 0.75, H * 0.75], fill=90))
paint(bg, glow.filter(ImageFilter.GaussianBlur(14 * SS)), BLUE_LIGHT)
put(BG, bg)

# Icon cards: white rounded cards with the status bar's icons, in the HOME Menu's style.
small = ImageFont.truetype(BOLD, 9 * SS)


def card(draw):
    N = CARD * SS
    img = Image.new("RGBA", (N, N))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([0, 0, N - 1, N - 1], 9 * SS, fill=(205, 196, 150, 255))
    d.rounded_rectangle([SS, SS, N - 1 - SS, N - 1 - 2 * SS], 8 * SS, fill=WHITE + (255,))
    draw(d)
    return img


def card_pill(d):
    d.rounded_rectangle([5 * SS, 12 * SS, 35 * SS, 27 * SS], 7.5 * SS, fill=(81, 187, 237, 255))
    d.rounded_rectangle([6 * SS, 13 * SS, 34 * SS, 19 * SS], 5 * SS, fill=(130, 210, 245, 255))
    d.text((20 * SS, 19.5 * SS), "Net", font=small, anchor="mm", fill=WHITE)


def card_clock(d):
    ink = INK + (255,)
    d.ellipse([9 * SS, 7 * SS, 31 * SS, 29 * SS], outline=ink, width=2 * SS)
    d.line([20 * SS, 18 * SS, 20 * SS, 11 * SS], fill=ink, width=2 * SS)
    d.line([20 * SS, 18 * SS, 26 * SS, 18 * SS], fill=BLUE + (255,), width=2 * SS)
    d.text((20 * SS, 34 * SS), "pm", font=ImageFont.truetype(BOLD, 6 * SS), anchor="mm", fill=BLUE)


def card_steps(d):
    c = (60, 60, 60, 255)
    for fx, fy in ((12 * SS, 12 * SS), (21 * SS, 9 * SS)):
        d.ellipse([fx, fy, fx + 6 * SS, fy + 10 * SS], fill=c)
        d.ellipse([fx + SS, fy + 11 * SS, fx + 5 * SS, fy + 15 * SS], fill=c)


draws = [lambda d: battery(d, 7 * SS, 13 * SS, 23 * SS, 13 * SS, 4, 1.6 * SS),
         lambda d: antenna(d, 11 * SS, 10 * SS, 1.2 * SS, 3),
         card_pill,
         lambda d: d.text((20 * SS, 19 * SS), "%", font=ImageFont.truetype(BOLD, 22 * SS), anchor="mm", fill=BLUE),
         card_clock,
         card_steps]
for part, draw in zip(CARDS, draws):
    put(part, card(draw))

# The title, raised.
TW, TH = (TITLE[2] - TITLE[0]) * SS, (TITLE[3] - TITLE[1]) * SS
title = Image.new("RGBA", (TW, TH))
text = shape((TW, TH), lambda d: d.text((TW // 2, TH // 2 - 2 * SS), "Menu Tweaks",
                                        font=ImageFont.truetype(BOLD, 29 * SS), anchor="mm", fill=255))
shadow(title, text, (0, 5 * SS), 3 * SS, 110)
extrude(title, text, 4 * SS, BLUE, BLUE_DARK, vgrad(TW, TH, WHITE, (215, 240, 255)))
put(TITLE, title)
atlas.resize((256, 128), Image.LANCZOS).save(os.path.join(HERE, "banner.png"))

# Banner sound: a short two-note chime (the HOME Menu plays it when the icon is selected)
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
