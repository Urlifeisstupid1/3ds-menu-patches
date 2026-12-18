#!/usr/bin/env python3
# The 3D banner's layout: a title, and icon cards each spinning around it on its own tilted orbit
# (the cards always face the viewer). make_art.py draws the parts into one 256x128 picture
# (meta/banner.png) at the TITLE and CARDS places; meta/bannergen (C#, SPICA) builds meta/banner.cgfx from it.
#   banner3d.py <layout.txt>   writes the layout for bannergen
# Units: the banner is 26 units wide (256 picture pixels); y up; z towards the viewer.
import math
import sys

UNIT = 26 / 256
CARD = 40  # card size in the picture, pixels
SHOWN = 36  # card size on the banner (at the ring's middle depth), pixels
TITLE = (0, 0, 256, 44)
CARDS = [(2 + 42 * k, 46, 2 + 42 * k + CARD, 46 + CARD) for k in range(6)]  # battery, signal, pill, %, clock, steps
# Each card's own orbit around the title: radius (units), tilt about x and roll about z (radians), turns per
# loop (negative: the other way) and starting angle. Picked at random, then kept only if the card stays on
# screen and never switches from behind the title to in front of it while over the text (check_orbits).
ORBITS = [(12.53, -0.19, -0.10, 2, 0.0), (12.94, 0.18, 0.32, -1, 1.0), (12.38, 0.24, 0.15, 1, 2.1),
          (12.69, -0.16, 0.36, -2, 3.3), (11.31, 0.21, -0.45, 2, 4.2), (11.12, 0.21, 0.46, -1, 5.3)]
FRAMES = 3000              # one loop (50 s at 60 fps): a turn takes 25 or 50 s
HIDDEN_SCALE = 0.001       # a hidden front copy's size (well under a pixel)
TITLE_SCALE = 0.8          # the title's size, so the orbits fit around it on screen


def rect_quad(bone, atlas, x0, y0, x1, y1, z=0.0):
    """A flat picture part in a bone's space: corners in units (x0, y0) bottom-left, (x1, y1) top-right."""
    return ("quad", bone, *atlas, x0, y0, x1, y1, z)


def banner_px(x0, y0, x1, y1):
    """Banner picture pixels (y down) to the root bone's units (the template's: y from 5.5 at the top)."""
    return (x0 - 128) * UNIT, 5.5 - y1 * UNIT, (x1 - 128) * UNIT, 5.5 - y0 * UNIT


def card_at(orbit, a):
    """Where a card is (x, y, z in units) at angle a of its orbit, as the bones place it: on the ring at
    (0, 0, R) turned by a about y, then the tilt about x, then the roll about z, around (0, -1, 0)."""
    R, tilt, roll = orbit[:3]
    x, y, z = R * math.sin(a), 0.0, R * math.cos(a)
    y, z = y * math.cos(tilt) - z * math.sin(tilt), y * math.sin(tilt) + z * math.cos(tilt)
    x, y = x * math.cos(roll) - y * math.sin(roll), x * math.sin(roll) + y * math.cos(roll)
    return x, y - 1, z


def check_orbits(camera=44.8):
    """The orbits stay on the 400x240 screen and cards switch sides only away from the text (camera distance
    from the HOME Menu's banner camera, which sits at z = 44.8)."""
    h, k = SHOWN * UNIT / 2, TITLE_SCALE
    tx0, tx1, ty0, ty1 = (10 - 128) * k * UNIT, (244 - 128) * k * UNIT, -1 - 22 * k * UNIT, -1 + 17 * k * UNIT
    for o in ORBITS:
        for i in range(360):
            x, y, z = card_at(o, 2 * math.pi * i / 360)
            s = camera / (camera - z)
            cx, cy, hs = x * s, (y + 1) * s - 1, h * s
            assert abs(cx) + hs <= 16 and abs(cy + 1) + hs <= 9, (o, i, "off screen")
            assert abs(z) >= 1 or not (cx + hs > tx0 - .3 and cx - hs < tx1 + .3 and cy + hs > ty0 - .3 and cy - hs < ty1 + .3), \
                (o, i, "through the text")


def layout():
    check_orbits()
    h, k = SHOWN * UNIT / 2, TITLE_SCALE
    bones, spins = [], []
    for n, (R, tilt, roll, turns, start) in enumerate(ORBITS):
        at = (R * math.sin(start), 0, R * math.cos(start), 0, 0, 0, "ScreenViewpoint")
        bones += [("bone", f"tilt{n}", "banner", 0, -1.0, 0, tilt, 0, roll, "Off"),  # orbit centre: the title's middle
                  ("bone", f"ring{n}", f"tilt{n}", 0, 0, 0, 0, 0, 0, "Off"),
                  ("bone", f"card{n}", f"ring{n}", *at), ("bone", f"front{n}", f"ring{n}", *at)]
        spins.append(("spin", f"ring{n}", FRAMES, turns))
        # The front copy is shown (scale 1) only while the card is on the near side: z > 0, i.e. cos(angle) > 0.
        # Hidden is HIDDEN_SCALE, not 0: a scale of 0 drew a screen-filling blob on the console.
        near = [math.cos(start + 2 * math.pi * turns * f / FRAMES) > 0 for f in range(FRAMES + 1)]
        size = lambda f: 1.0 if near[f] else HIDDEN_SCALE
        keys = [(0, size(0))] + [k for f in range(1, FRAMES + 1) if near[f] != near[f - 1] for k in ((f - 1, size(f - 1)), (f, size(f)))]
        spins.append(("show", f"front{n}", FRAMES, *[v for key in keys for v in key]))
    # No background: the HOME Menu's theme shows through. The HOME Menu draws the parts in order with no depth
    # test, so: every card, then the title, then the front copies of the cards that are nearer than the title.
    quads = [rect_quad(f"card{n}", CARDS[n], -h, -h, h, h) for n in range(len(CARDS))]
    quads += [rect_quad("banner", TITLE, *banner_px(128 - 128 * k, 64 - 22 * k, 128 + 128 * k, 64 + 22 * k))]
    quads += [rect_quad(f"front{n}", CARDS[n], -h, -h, h, h) for n in range(len(CARDS))]
    return bones + quads + spins


if __name__ == "__main__":
    with open(sys.argv[1], "w") as f:
        for item in layout():
            f.write(" ".join(str(round(v, 5)) if isinstance(v, float) else str(v) for v in item) + "\n")
