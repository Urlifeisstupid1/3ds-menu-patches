#!/usr/bin/env python3
# The 3D banner's layout: a title over a background, and icon cards on a tilted ring that spins around
# it (the cards always face the viewer). make_art.py draws the parts into one 256x128 picture
# (meta/banner.png) at the TITLE, CARDS and BG places; meta/bannergen (C#, SPICA) builds meta/banner.cgfx from it.
#   banner3d.py <layout.txt>   writes the layout for bannergen
# Units: the banner is 26 units wide (256 picture pixels); y up; z towards the viewer.
import sys

UNIT = 26 / 256
CARD = 40  # card size in the picture, pixels
SHOWN = 24  # card size on the banner (at the ring's middle depth), pixels
TITLE, BG = (0, 0, 256, 44), (0, 88, 128, 128)
CARDS = [(2 + 42 * k, 46, 2 + 42 * k + CARD, 46 + CARD) for k in range(6)]  # battery, signal, pill, %, clock, steps
RADIUS = 95 * UNIT         # how far the cards orbit from the middle
TILT = 0.35                # radians: the ring leans so front cards pass below the title, back ones above
TITLE_SCALE = 0.6          # the title is shrunk to fit inside the ring: front cards never cover it
FRAMES = 300               # one turn (5 s at 60 fps), looping


def rect_quad(bone, atlas, x0, y0, x1, y1, z=0.0):
    """A flat picture part in a bone's space: corners in units (x0, y0) bottom-left, (x1, y1) top-right."""
    return ("quad", bone, *atlas, x0, y0, x1, y1, z)


def banner_px(x0, y0, x1, y1):
    """Banner picture pixels (y down) to the root bone's units (the template's: y from 5.5 at the top)."""
    return (x0 - 128) * UNIT, 5.5 - y1 * UNIT, (x1 - 128) * UNIT, 5.5 - y0 * UNIT


def layout():
    import math
    h = SHOWN * UNIT / 2
    bones = [
        ("bone", "tilt", "banner", 0, -1.0, 0, TILT, 0, 0, "Off"),  # the ring's centre: the banner's middle
        ("bone", "ring", "tilt", 0, 0, 0, 0, 0, 0, "Off"),
    ] + [("bone", f"card{k}", "ring", RADIUS * math.sin(a), 0, RADIUS * math.cos(a), 0, 0, 0, "ScreenViewpoint")
         for k, a in ((k, 2 * math.pi * k / len(CARDS)) for k in range(len(CARDS)))]
    # Drawn in this order: background, cards, then the title, so back cards end up behind the title
    # and front cards (nearer, drawn first) stay in front of it.
    # The background is far back (behind the whole ring) and so made larger: at depth -30 it is seen at
    # about 4/7 of its size, for a camera about 40 units away.
    quads = [rect_quad("banner", BG, *banner_px(-112, -60, 368, 188), z=-30.0)]
    quads += [rect_quad(f"card{k}", CARDS[k], -h, -h, h, h) for k in range(len(CARDS))]
    k = TITLE_SCALE
    quads += [rect_quad("banner", TITLE, *banner_px(128 - 128 * k, 64 - 22 * k, 128 + 128 * k, 64 + 22 * k))]
    return bones + quads + [("spin", "ring", FRAMES)]


if __name__ == "__main__":
    with open(sys.argv[1], "w") as f:
        for item in layout():
            f.write(" ".join(str(round(v, 5)) if isinstance(v, float) else str(v) for v in item) + "\n")
