#!/usr/bin/env python3
# Draws the HOME Menu icon (48x48), banner (256x128) and banner sound for the CIA. Needs Pillow.
# Everything is drawn here (no console files): a shaded, extruded look, drawn at 4x and scaled down.
import math, os, struct, wave
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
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


def battery(d, x, y, w, h, level, s):
    """A shaded battery: white shell, blue fill, highlight band."""
    r = h * 0.28
    d.rounded_rectangle([x, y, x + w, y + h], r, fill=BLUE_DARK + (255,))
    d.rounded_rectangle([x + s, y + s, x + w - s, y + h - s], r - s, fill=WHITE + (255,))
    nub = h * 0.3
    d.rounded_rectangle([x + w + s * 0.5, y + nub, x + w + s * 2.2, y + h - nub], s * 0.6, fill=BLUE_DARK + (255,))
    i = s * 2.2
    fx = x + i + (w - 2 * i) * level
    d.rounded_rectangle([x + i, y + i, fx, y + h - i], r * 0.5, fill=GREEN + (255,))
    d.rounded_rectangle([x + i, y + i, fx, y + i + (h - 2 * i) * 0.38], r * 0.4, fill=(170, 240, 170, 255))


# --- Icon: a glossy battery on a cream tile -------------------------------------------------------
N = 48 * SS
icon = Image.new("RGBA", (N, N))
tile = shape((N, N), lambda d: d.rounded_rectangle([0, 0, N - 1, N - 1], 10 * SS, fill=255))
paint(icon, tile, vgrad(N, N, CREAM_TOP, CREAM_BOTTOM))
gloss = shape((N, N), lambda d: d.ellipse([-N * 0.3, -N * 0.75, N * 1.3, N * 0.42], fill=70))
paint(icon, Image.composite(gloss, Image.new("L", (N, N)), tile), WHITE)
body = Image.new("RGBA", (N, N))
battery(ImageDraw.Draw(body), 7 * SS, 11 * SS, 30 * SS, 17 * SS, 1, 2 * SS)
body = body.getchannel("A")
shadow(icon, body, (SS, 3 * SS), 2 * SS, 110)
b = ImageDraw.Draw(icon)
battery(b, 7 * SS, 11 * SS, 30 * SS, 17 * SS, 0.72, 2 * SS)
pct = ImageFont.truetype(BOLD, 17 * SS)
ptext = shape((N, N), lambda d: d.text((24 * SS, 38 * SS), "%", font=pct, anchor="mm", fill=255))
shadow(icon, ptext, (0, SS), SS, 90)
extrude(icon, ptext, 2 * SS, BLUE, BLUE_DARK, vgrad(N, N, BLUE_LIGHT, BLUE))
icon.resize((48, 48), Image.LANCZOS).save(os.path.join(HERE, "icon.png"))

# --- Banner: a tilted status bar slab over an extruded title ---------------------------------------
W, H = 256 * SS, 128 * SS
banner = vgrad(W, H, CREAM_TOP, CREAM_BOTTOM)
glow = shape((W, H), lambda d: d.ellipse([W * 0.1, -H * 0.4, W * 0.9, H * 0.7], fill=110))
paint(banner, glow.filter(ImageFilter.GaussianBlur(20 * SS)), WHITE)
dots = ImageDraw.Draw(banner)
for x in range(14, 244, 8):
    dots.ellipse([(x - 1.2) * SS, 73.8 * SS, (x + 1.2) * SS, 76.2 * SS], fill=(196, 184, 120, 255))

# The status bar's face, flat, then leaned back in perspective.
FW, FH = 212 * SS, 30 * SS
face = Image.new("RGBA", (FW, FH))
fd = ImageDraw.Draw(face)
fd.rounded_rectangle([0, 0, FW - 1, FH - 1], 9 * SS, fill=WHITE + (255,))
for k, hgt in enumerate((7, 11, 15)):  # signal bars
    fd.rounded_rectangle([(12 + k * 6) * SS, (22 - hgt) * SS, (16 + k * 6) * SS, 22 * SS], SS, fill=BLUE + (255,))
fd.rounded_rectangle([34 * SS, 7 * SS, 82 * SS, 23 * SS], 8 * SS, fill=BLUE + (255,))
fd.rounded_rectangle([34 * SS, 7 * SS, 82 * SS, 14 * SS], 6 * SS, fill=BLUE_LIGHT + (255,))
small = ImageFont.truetype(BOLD, 11 * SS)
fd.text((58 * SS, 15.5 * SS), "12h", font=small, anchor="mm", fill=WHITE)
fd.text((120 * SS, 15.5 * SS), "11:29pm", font=small, anchor="mm", fill=INK)
fd.text((166 * SS, 15.5 * SS), "90%", font=small, anchor="mm", fill=BLUE_DARK)
battery(fd, 180 * SS, 8 * SS, 19 * SS, 14 * SS, 0.9, 1.5 * SS)
X0, Y0, Y1, LEAN = 22 * SS, 12 * SS, 46 * SS, 10 * SS  # where it goes; top edge narrower by LEAN each side
quad = [X0 + LEAN, Y0, X0, Y1, X0 + FW, Y1, X0 + FW - LEAN, Y0]  # top-left, bottom-left, bottom-right, top-right


def perspective(src, quad, size):
    """Maps src onto the quad (the inverse map Pillow wants, solved for the 8 coefficients)."""
    w, h = src.size
    dst = [(quad[i], quad[i + 1]) for i in range(0, 8, 2)]
    srcp = [(0, 0), (0, h), (w, h), (w, 0)]
    rows, rhs = [], []
    for (x, y), (u, v) in zip(dst, srcp):
        rows.append([x, y, 1, 0, 0, 0, -u * x, -u * y]); rhs.append(u)
        rows.append([0, 0, 0, x, y, 1, -v * x, -v * y]); rhs.append(v)
    n = 8  # Gaussian elimination
    m = [r + [b] for r, b in zip(rows, rhs)]
    for c in range(n):
        p = max(range(c, n), key=lambda r: abs(m[r][c]))
        m[c], m[p] = m[p], m[c]
        for r in range(n):
            if r != c:
                f = m[r][c] / m[c][c]
                m[r] = [a - f * b for a, b in zip(m[r], m[c])]
    coeffs = [m[i][n] / m[i][i] for i in range(n)]
    return src.transform(size, Image.PERSPECTIVE, coeffs, Image.BICUBIC)


tilted = perspective(face, quad, (W, H))
slab = tilted.getchannel("A")
shadow(banner, slab, (0, 7 * SS), 4 * SS, 100)
extrude(banner, slab, 5 * SS, (150, 200, 225), (70, 130, 170), None)  # sides; the face goes on next
banner.alpha_composite(tilted)

title = ImageFont.truetype(BOLD, 29 * SS)
text = shape((W, H), lambda d: d.text((W // 2, 98 * SS), "Menu Tweaks", font=title, anchor="mm", fill=255))
shadow(banner, text, (0, 6 * SS), 3 * SS, 110)
extrude(banner, text, 4 * SS, BLUE, BLUE_DARK, vgrad(W, H, BLUE_LIGHT, BLUE))
banner.resize((256, 128), Image.LANCZOS).save(os.path.join(HERE, "banner.png"))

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
