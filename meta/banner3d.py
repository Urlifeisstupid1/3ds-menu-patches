#!/usr/bin/env python3
# Makes the HOME Menu banner a real 3D model: pieces at different depths (they stand out with the 3D
# slider), each showing part of meta/banner.png (a 256x128 atlas drawn by make_art.py).
#   banner3d.py <flat.bnr> <out.cgfx>   flat.bnr: bannertool makebanner -i meta/banner.png (its model is
#                                       one flat card with the atlas on it; this swaps the card for PIECES)
#   banner3d.py --check <flat.bnr>      rebuilds the flat card and checks it comes out byte for byte
# Python standard library only (it runs in the build).
import os, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "patches"))
from ctrfmt import lz11_decompress

# Atlas parts (x0, y0, x1, y1 in banner.png pixels).
TITLE, FACE, DOTS, BG, SIDE = (0, 0, 256, 44), (0, 46, 212, 76), (0, 78, 232, 82), (0, 84, 128, 128), (132, 84, 164, 100)
# Back to front (drawn in this order): atlas part, where (x0, y0, x1, y1 in banner pixels: the flat
# banner spans 0..256 x 0..128, y down), depth of the top and bottom edge (model units, towards the viewer;
# the banner is 26 units wide). The background is larger because further away it looks smaller.
PIECES = [
    (BG, (-10, -8, 266, 136), -2.0, -2.0),
    (DOTS, (12, 73, 244, 77), -1.0, -1.0),
    (TITLE, (0, 76, 256, 120), 0.0, 0.0),
    (SIDE, (27, 44, 229, 49), 2.0, 2.0),   # the status bar slab's front edge, inside the rounded corners
    (FACE, (22, 14, 234, 44), 0.6, 2.0),   # the slab's face, leaning back
]

# Offsets in bannertool's model (its CGFX template; 3dbrew "CGFX" and bannertool's data.h).
FILE_SIZE, BOX_CENTER, BOX_SIZE, INDEX_BYTES, INDEX_PTR, VERTEX_BYTES, VERTEX_PTR = 0x0C, 0xD98, 0xDC8, 0xE10, 0xE14, 0xE48, 0xE4C
DEPTH_TEST, TEXTURE_PTR, IMAG, INDICES, TEMPLATE_END = 0x9D4, 0x1054, 0x14F8, 0x1500, 0x1580
UNIT = 26 / 256  # model units per banner pixel


def flat_cgfx(bnr):
    """The model bannertool put in the CBMD banner (the first of its LZ11 models)."""
    assert bnr[:4] == b"CBMD", "not a banner"
    off, = struct.unpack_from("<I", bnr, 8)
    return lz11_decompress(bnr[off:])


def vertex(x, y, z, u, v):
    return struct.pack("<5f", (x - 128) * UNIT, 5.5 - y * UNIT, z, u, v)


def piece(atlas, rect, ztop, zbottom):
    """A quad's 4 vertices (bottom-left, bottom-right, top-left, top-right, as the template's)."""
    ax0, ay0, ax1, ay1 = atlas
    u0, u1 = (ax0 + 0.5) / 256, (ax1 - 0.5) / 256  # half a pixel in, so neighbours don't bleed in
    vt, vb = 1 - (ay0 + 0.5) / 128, 1 - (ay1 - 0.5) / 128  # the top row is v = 1
    x0, y0, x1, y1 = rect
    return (vertex(x0, y1, zbottom, u0, vb) + vertex(x1, y1, zbottom, u1, vb) +
            vertex(x0, y0, ztop, u0, vt) + vertex(x1, y0, ztop, u1, vt))


def build(cgfx, vertices, nquads, depth_test=True):
    out = bytearray(cgfx[:INDICES])
    assert out[:4] == b"CGFX" and out[IMAG:IMAG + 4] == b"IMAG" and len(cgfx) == TEMPLATE_END + 256 * 128 * 2, "not bannertool's model"
    assert nquads * 4 <= 256  # u8 indices
    out += bytes(i for q in range(nquads) for i in (4 * q, 4 * q + 1, 4 * q + 2, 4 * q + 1, 4 * q + 3, 4 * q + 2))
    out += bytes(-len(out) % 8)
    vstart = len(out)
    out += vertices
    out += bytes(-len(out) % 0x80)
    tstart = len(out)
    out += cgfx[TEMPLATE_END:]
    struct.pack_into("<I", out, FILE_SIZE, len(out))
    struct.pack_into("<I", out, IMAG + 4, len(out) - IMAG)
    struct.pack_into("<I", out, INDEX_BYTES, 6 * nquads)
    struct.pack_into("<I", out, VERTEX_BYTES, len(vertices))
    struct.pack_into("<I", out, VERTEX_PTR, vstart - VERTEX_PTR)
    struct.pack_into("<I", out, TEXTURE_PTR, tstart - TEXTURE_PTR)
    if not depth_test:  # the pieces are drawn back to front; the order alone layers them
        assert out[DEPTH_TEST] == 0x41
        out[DEPTH_TEST] = 0x40
    return bytes(out)


def bounds(cgfx, vertices):
    """Grows the model's bounding box (centre, size) to hold every vertex."""
    vs = [struct.unpack_from("<3f", vertices, i) for i in range(0, len(vertices), 20)]
    lo = [min(v[k] for v in vs) for k in range(3)]
    hi = [max(v[k] for v in vs) for k in range(3)]
    out = bytearray(cgfx)
    struct.pack_into("<3f", out, BOX_CENTER, *((a + b) / 2 for a, b in zip(lo, hi)))
    struct.pack_into("<3f", out, BOX_SIZE, *(b - a for a, b in zip(lo, hi)))
    return bytes(out)


def main():
    if sys.argv[1] == "--check":
        cgfx = flat_cgfx(open(sys.argv[2], "rb").read())
        card = cgfx[INDICES + 8:INDICES + 8 + 80]  # the template's own card
        assert bounds(build(cgfx, card, 1), card) == cgfx, "rebuilding the flat card changed it"
        print("ok")
        return
    cgfx = flat_cgfx(open(sys.argv[1], "rb").read())
    vertices = b"".join(piece(*p) for p in PIECES)
    out = bounds(build(cgfx, vertices, len(PIECES), depth_test=False), vertices)
    open(sys.argv[2], "wb").write(out)


if __name__ == "__main__":
    main()
