#!/usr/bin/env python3
"""Builds everything the Menu Tweaks app installs, into ../romfs/ (bundled into the app):

  code/<tweak>.ips      IPS records for one code tweak (no PATCH/EOF), at a fixed address, so the
                        app can join any selection into one code.ips
  exheader.bin          one exheader for every selection (mcu::HWC added, .text covers all slots)
  hud.bin               status bar layout archive, uncompressed (the app applies option patches and
                        writes it as hud_LZ.bin)
  hud/<option><n>.pat   byte patches for hud.bin, one per option choice: repeated
                        [u32 offset][u32 length][bytes]; choices of different options never overlap
  font.bcfnt            status bar font with % added, and "p" (for am/pm)
  msbt/<lang>/d<date>z<zero>a<ampm>.bin
                        status bar texts per language and option, LZ11-compressed

Usage: gen_patches.py [HOME Menu romfs dir]
The romfs dir (from your own console) is needed to (re)build the msbt files; without it they are kept.
armips must be on PATH. Patch helpers come from nowrep's createips.py and its forks.
"""
import os, re, shutil, struct, subprocess, sys
from ctrfmt import (lz11_compress, lz11_decompress, darc_files, msbt_read, msbt_write, bclim_pixels,
                    bcfnt_glyphs)

HERE = os.path.dirname(os.path.abspath(__file__))
os.chdir(HERE)  # the .s files include "src/..." relative to here
OUT = os.path.join(HERE, "../romfs")
AMPM_WIDTH = 20  # width of "pm" in the status bar font (p 8 + m 12), checked in build_font
FREE_START, FREE_END = 0x20560C, 0x206000  # free space at the end of .text in the EU HOME Menu


def branch_link(diff):
    return struct.pack("<I", 0xEB000000 | (((diff >> 2) - 2) & 0xFFFFFF))


def ips_record(offset, data):
    return struct.pack(">I", offset)[1:] + struct.pack(">H", len(data)) + data


def assemble(source, substitutions={}):
    binary = os.path.splitext(os.path.basename(source))[0] + ".bin"
    if subprocess.call(["armips", source]) != 0:
        sys.exit(1)
    body = bytearray(open(binary, "rb").read())
    os.remove(binary)
    for i in range(0, len(body), 4):
        word = struct.unpack_from("<I", body, i)[0]
        if word in substitutions:
            struct.pack_into("<I", body, i, substitutions[word])
    return bytes(body)


# --- code tweaks: (name, source, substitutions, hooks). Each gets its own slot in the free space. ---
CODE = [
    ("percent", "src/statusbattery.s", {0xdead0000: 0x33C14C, 0xdead0001: 0x3412D9}, [0x0EF3A8]),
    ("icon", "src/statusbatteryicon.s", {0xdead0000: 0x33C14C, 0xdead0001: 0x3412E9}, [0x0EF584]),
    # The formatter's %H ("%2d") and %I ("%02d") both print the 0-23 hour; send both through hour12.
    ("hour12", "src/hour12.s", {}, [0x13B41C, 0x13B45C]),
]


def build_code():
    os.makedirs(f"{OUT}/code")
    slot = FREE_START
    for name, src, subs, hooks in CODE:
        body = assemble(src, subs)
        records = b"".join(ips_record(h, branch_link(slot - h)) for h in hooks) + ips_record(slot, body)
        open(f"{OUT}/code/{name}.ips", "wb").write(records)
        slot += len(body)
    assert slot <= FREE_END, "code tweaks don't fit"
    exh = bytearray(open("extheader_E.bin", "rb").read())
    for start in (0x250, 0x650):  # service lists in the exheader and its access descriptor
        for i in range(start, start + 0x100, 8):
            if exh[i:i+8] == bytes(8):
                exh[i:i+8] = b"mcu::HWC"  # battery level comes from the MCU
                break
    struct.pack_into("<I", exh, 0x18, slot)  # .text size covers every slot
    open(f"{OUT}/exheader.bin", "wb").write(exh)


# --- status bar layout ---------------------------------------------------------------------------

def blyt_panes(hud):
    """{pane name: offset of its section in hud} for HudMenu_00.bclyt."""
    o, _ = darc_files(hud)["./blyt/HudMenu_00.bclyt"]
    header, = struct.unpack_from("<H", hud, o + 6)
    count, = struct.unpack_from("<I", hud, o + 0x10)
    pos, panes = o + header, {}
    for _ in range(count):
        magic = hud[pos:pos+4]; size, = struct.unpack_from("<I", hud, pos + 4)
        if magic in (b"pan1", b"pic1", b"txt1"):
            panes[hud[pos+0xC:pos+0x1C].split(b"\0")[0].decode()] = pos
        pos += size
    return panes


def anim_keys(hud, anim, pane, tag):
    """Offsets in hud of the hermite keys (frame, value, slope floats) of one animation track,
    plus the offsets of the animation's two frame-count fields (pat1 end frame, pai1 frame size)."""
    o, size = darc_files(hud)[f"./anim/{anim}"]
    header, = struct.unpack_from("<H", hud, o + 6)
    count, = struct.unpack_from("<I", hud, o + 0x10)
    pos, keys, lengths = o + header, [], []
    for _ in range(count):
        magic = hud[pos:pos+4]; sec_size, = struct.unpack_from("<I", hud, pos + 4)
        if magic == b"pat1":
            lengths.append(pos + 0x16)                     # end frame
        if magic == b"pai1":
            lengths.append(pos + 8)                        # frame size
            entries, = struct.unpack_from("<H", hud, pos + 0xE)
            table, = struct.unpack_from("<I", hud, pos + 0x10)
            for e in range(entries):
                eo, = struct.unpack_from("<I", hud, pos + table + 4 * e); E = pos + eo
                if hud[E:E+20].split(b"\0")[0].decode() != pane:
                    continue
                for t in range(hud[E + 20]):
                    to, = struct.unpack_from("<I", hud, E + 0x18 + 4 * t); T = E + to
                    if hud[T:T+4] != tag:
                        continue
                    for g in range(hud[T + 4]):
                        go, = struct.unpack_from("<I", hud, T + 8 + 4 * g); G = T + go
                        assert hud[G + 2] == 2, "expected hermite keys"
                        n, = struct.unpack_from("<H", hud, G + 4); ko, = struct.unpack_from("<I", hud, G + 8)
                        keys += [G + ko + 12 * k for k in range(n)]
        pos += sec_size
    assert keys and len(lengths) == 2
    return keys, lengths


def write_pat(name, base, changed):
    """Store the bytes where changed differs from base as a patch list."""
    out, i = bytearray(), 0
    while i < len(base):
        if base[i] != changed[i]:
            j = i
            while j < len(base) and base[j] != changed[j]:
                j += 1
            out += struct.pack("<II", i, j - i) + changed[i:j]
            i = j
        else:
            i += 1
    open(f"{OUT}/hud/{name}.pat", "wb").write(out)
    return out


def build_hud_options(hud):
    os.makedirs(f"{OUT}/hud")
    walk, lengths = anim_keys(hud, "HudMenu_00_WalkCoin.bclan", "P_Walk_00", b"CLVC")
    coin, _ = anim_keys(hud, "HudMenu_00_WalkCoin.bclan", "P_Coin_00", b"CLVC")
    # Steps/coins: the WalkCoin animation fades P_Walk_00 (steps) and P_Coin_00 (coins) in and out.
    for mode, (w, c) in enumerate([(None, None), (255.0, 0.0), (0.0, 255.0), (0.0, 0.0)]):  # alternate, steps, coins, hidden
        h = bytearray(hud)
        for keys, alpha in ((walk, w), (coin, c)):
            if alpha is not None:
                for k in keys:
                    struct.pack_into("<ff", h, k + 4, alpha, 0.0)  # slope too, or the curve still dips
        write_pat(f"walkcoin{mode}", hud, h)
    # Speed: stretch the steps/coins keys and the loop. Only slower: the same animation also plays
    # short antenna and battery effects in its first 220 frames, which are left as they are.
    for speed, factor in enumerate([1, 2, 4]):                                              # 6 s, 12 s, 24 s
        h = bytearray(hud)
        for k in walk + coin:
            f, = struct.unpack_from("<f", hud, k)
            struct.pack_into("<f", h, k, f * factor)
        for l in lengths:
            n, = struct.unpack_from("<H", hud, l)
            struct.pack_into("<H", h, l, n * factor)
        write_pat(f"speed{speed}", hud, h)
    # am/pm: "29pm 100%" is wider than "29 100%", so the clock and date move left by the width of "pm"
    # and the minutes box grows by the same amount.
    panes = blyt_panes(hud)
    for ampm, dx in enumerate([0, -AMPM_WIDTH]):
        h = bytearray(hud)
        for name in ("T_TimeL_00", "T_TimeC_00", "T_TimeR_00", "T_Date_00"):
            x, = struct.unpack_from("<f", hud, panes[name] + 0x24)
            struct.pack_into("<f", h, panes[name] + 0x24, x + dx)
        w, = struct.unpack_from("<f", hud, panes["T_TimeR_00"] + 0x44)  # wider, or the text wraps
        struct.pack_into("<f", h, panes["T_TimeR_00"] + 0x44, w - dx)
        write_pat(f"ampm{ampm}", hud, h)


def build_hud():
    hud = bytearray(lz11_decompress(open("fork/hud_LZ.bin", "rb").read()))  # R-YaTian's layout for battery %
    panes = blyt_panes(hud)
    # Gap fix: the fork moved the date so its box ends exactly where the hours start ("(Sun)23:29").
    # The clock can only move 2 px right: "29  90%" / "29 100%" then end at x=164 / 168, where the battery
    # icon starts. The date moves 3 px left, leaving a 5 px gap.
    for name, dx in (("T_TimeL_00", 2), ("T_TimeC_00", 2), ("T_TimeR_00", 2), ("T_Date_00", -3)):
        x, = struct.unpack_from("<f", hud, panes[name] + 0x24)
        struct.pack_into("<f", hud, panes[name] + 0x24, x + dx)
    open(f"{OUT}/hud.bin", "wb").write(hud)
    build_hud_options(bytes(hud))
    font = build_font()
    open(f"{OUT}/font.bcfnt", "wb").write(font)
    build_preview(bytes(hud), font)


def build_font():
    """R-YaTian's font (with %), plus "p" for am/pm: the font has no Latin p, but the Cyrillic р (U+0440)
    looks the same, so p is mapped to that glyph. p falls in the first CMAP block (a glyph table for
    % to x, with 0xFFFF for missing), and the 3DS stops there, so the entry is set in that table."""
    f = bytearray(open("fork/font/Hud_JP.bcfnt", "rb").read())
    table = f.find(b"CMAP")
    _, lo, hi, method = struct.unpack_from("<IHHH", f, table + 4)
    assert method == 1 and lo <= ord("p") <= hi
    entry = table + 20 + 2 * (ord("p") - lo)
    assert struct.unpack_from("<H", f, entry)[0] == 0xFFFF
    scan = f.rfind(b"CMAP")
    n, = struct.unpack_from("<H", f, scan + 20)
    cyr = dict(struct.unpack_from("<HH", f, scan + 22 + 4 * k) for k in range(n))[0x440]
    cwdh = f.find(b"CWDH")
    advance = lambda g: f[cwdh + 16 + 3 * g + 2]  # glyphs start at 0
    m, = struct.unpack_from("<H", f, table + 20 + 2 * (ord("m") - lo))
    assert advance(cyr) + advance(m) == AMPM_WIDTH
    struct.pack_into("<H", f, entry, cyr)
    return bytes(f)


# --- status bar preview for the app ---------------------------------------------------------------

def build_preview(hud, font):
    """Sprites for the app's status bar preview, made from the same files it installs: every
    character of the status bar font, and the icons as the layout puts them together (mirrored
    halves, the layout's colours). Writes ../gfx/statusbar.t3s (+ PNGs) and ../source/statusbar.h."""
    from PIL import Image, ImageFilter
    gfx = os.path.join(HERE, "../gfx/statusbar")
    shutil.rmtree(gfx, ignore_errors=True)
    os.makedirs(gfx)
    files = darc_files(hud)

    def la(name):  # a texture as an RGBA image: L to grey, A to alpha
        rows = bclim_pixels(hud[slice(*(lambda o, n: (o, o + n))(*files[f"./timg/{name}.bclim"]))])
        im = Image.new("RGBA", (len(rows[0]), len(rows)))
        im.putdata([(l, l, l, a) for row in rows for l, a in row])
        return im

    def mask(name):
        return la(name).getchannel("A")

    def mirror_x(im):  # the texture holds the left half; the pane mirrors it
        out = Image.new(im.mode, (im.width * 2, im.height))
        out.paste(im, (0, 0)); out.paste(im.transpose(Image.FLIP_LEFT_RIGHT), (im.width, 0))
        return out

    def mirror_y(im):
        out = Image.new(im.mode, (im.width, im.height * 2))
        out.paste(im, (0, 0)); out.paste(im.transpose(Image.FLIP_TOP_BOTTOM), (0, im.height))
        return out

    def tint(m, color, edge=None):  # one colour through a mask, with a 1 px edge around it
        out = Image.new("RGBA", m.size)
        if edge:
            out.paste(Image.new("RGBA", m.size, edge), (0, 0), m.filter(ImageFilter.MaxFilter(3)))
        out.paste(Image.new("RGBA", m.size, color), (0, 0), m)
        return out

    sprites = []
    def add(name, im):
        im.save(f"{gfx}/{name}.png"); sprites.append(name)

    # Signal: symbol (6x16, the middle of an 8 px texture) and 0 to 3 bars, blue with a white edge.
    bars = mask("HudNetAtnR_10")
    cols = [x for x in range(bars.width) if any(bars.getpixel((x, y)) for y in range(bars.height))]
    ends = [x + 1 for x in cols if x + 1 not in cols]                  # right edge of each bar
    assert len(ends) == 3, ends
    for n in range(4):
        m = Image.new("L", (25, 18))
        m.paste(mask("HudNetAtnL_10").crop((1, 0, 7, 16)), (1, 1))
        m.paste(bars.crop((0, 0, ends[n - 1] if n else 0, 16)), (7, 1))
        add(f"signal{n}", tint(m, (0x28, 0xB4, 0xF0, 255), (255, 255, 255, 255)))  # drawn at (0, 1)
    # Mode pill: white rim, then the blue pill shaded like its texture, top to bottom.
    from PIL import ImageDraw
    pill = Image.new("RGBA", (95, 18))
    d = ImageDraw.Draw(pill)
    d.rounded_rectangle((0, 0, 94, 17), 8, fill=(255, 255, 255, 200))
    shade = [l for l, a in (r[0] for r in bclim_pixels(hud[files["./timg/HudNetModeL_00.bclim"][0]:]))]
    body = Image.new("L", (93, 16)); ImageDraw.Draw(body).rounded_rectangle((0, 0, 92, 15), 7, fill=255)
    grad = Image.new("RGBA", (93, 16))
    grad.putdata([tuple(int(c * (0.75 + 0.25 * shade[y] / 255)) for c in (0x51, 0xBB, 0xED)) + (255,)
                  for y in range(16) for _ in range(93)])
    pill.paste(grad, (1, 1), body)
    add("pill", pill)                                                              # drawn at (24, 1)
    # Steps and Play Coins: 20x20 from the middle of the mirrored 32x32 texture.
    add("walk", mirror_x(la("HudWalk_W_00")).crop((6, 6, 26, 26)))
    coin = mirror_x(la("HudCoin_W_00")).crop((6, 6, 26, 26))
    gold = [(255, 255, 255), (240, 160, 80)]  # the pane's vertex colours, top to bottom
    px = coin.load()
    for y in range(20):
        for x in range(20):
            l, _, _, a = px[x, y]
            base = [k + (255 - k) * l / 255 for k in (0xB4, 0xB4, 0x00)]  # material: dark -> yellow
            px[x, y] = (*(int(c * (g0 + (g1 - g0) * y / 19) / 255) for c, g0, g1 in zip(base, *gold)), a)
    add("coin", coin)
    # Battery: the top half, mirrored down; 0 to 4 bars lit over a dark well (the last bar orange).
    shell = mirror_y(la("HudBatBase_01")).crop((0, 6, 32, 26))
    cells = mask("HudBat_02")
    tiled = Image.new("L", (19, 8)); tiled.paste(cells, (0, 0)); tiled.paste(cells.crop((0, 0, 3, 8)), (16, 0))
    tiled = tiled.resize((19, 10), Image.NEAREST)
    for n in range(5):
        bat = shell.copy()
        bat.paste(Image.new("RGBA", (19, 10), (0x32, 0x32, 0x32, 255)), (8, 5))
        lit = tiled.crop((0, 0, round(19 * n / 4), 10))
        if n:
            color = (0xF5, 0x7D, 0x41, 255) if n == 1 else (0x23, 0xAA, 0xE6, 255)
            bat.paste(Image.new("RGBA", lit.size, color), (8, 5), lit)
        add(f"battery{n}", bat)                                                    # drawn at (368, 0)
    icons = len(sprites)

    # Characters (ASCII only): the cell image; drawn at pen + left, then the pen moves by advance.
    glyphs = bcfnt_glyphs(font)
    table = []
    for code in sorted(c for c in glyphs if 32 <= c < 128):
        rows, left, width, advance = glyphs[code]
        im = Image.new("RGBA", (len(rows[0]), len(rows)))
        im.putdata([(l, l, l, a) for row in rows for l, a in row])
        table.append((code, len(sprites), left, advance))
        add(f"g{code:02x}", im)

    with open(os.path.join(HERE, "../gfx/statusbar.t3s"), "w") as t:
        t.write("--atlas -f rgba8 -z auto\n" + "".join(f"statusbar/{n}.png\n" for n in sprites))
    with open(os.path.join(HERE, "../source/statusbar.h"), "w") as h:
        h.write("// Generated by patches/gen_patches.py: sprites in gfx/statusbar.t3s.\n#pragma once\n\n")
        h.write("enum { " + ", ".join(f"SB_{n.upper()}" for n in sprites[:icons]) + " };\n\n")
        h.write("typedef struct { char code; unsigned char sprite; signed char left; unsigned char advance; } "
                "HudGlyph;\n\nstatic const HudGlyph hudGlyphs[] = {\n")
        for code, sprite, left, advance in table:
            h.write(f"    {{ {repr(chr(code)) if chr(code) not in chr(39) + chr(92) else chr(39) + chr(92) + chr(code) + chr(39)}, {sprite}, {left}, {advance} }},\n")
        h.write("};\n")


# --- status bar texts ----------------------------------------------------------------------------

def date_format(default, choice):
    if choice == 0:
        return default                                    # as the language has it, e.g. "%d/%M (%w)"
    if choice == 1:                                       # no weekday
        return re.sub(r"\s*\(%w\)|%w,?\s*", "", default).strip()
    if choice == 2:
        return "%w"                                       # weekday only
    return ""                                             # hidden


def hours_format(default, choice):
    return [default, "%I", "%H"][choice]                  # language default, always 09, never 9


def build_msbt(romfs):
    shutil.rmtree(f"{OUT}/msbt", ignore_errors=True)
    base = os.path.join(romfs, "message_hud")
    for lang in sorted(os.listdir(base)):
        d = lz11_decompress(open(os.path.join(base, lang, "hud_msbt_LZ.bin"), "rb").read())
        labels, texts, _ = msbt_read(d)
        enc = lambda t: (t + "\0").encode("utf-16-le")
        text = lambda k: texts[labels[k]].decode("utf-16-le").rstrip("\0")
        os.makedirs(f"{OUT}/msbt/{lang}")
        for date in range(4):
            for zero in range(3):
                for ampm in range(2):
                    new_labels, new = dict(labels), list(texts)
                    new[labels["lau_date"]] = enc(date_format(text("lau_date"), date))
                    new[labels["lau_hours"]] = enc(hours_format(text("lau_hours"), zero))
                    if ampm:  # %t prints the "am" / "pm" message
                        new[labels["lau_minutes"]] = enc(text("lau_minutes") + "%t")
                        for word in ("am", "pm"):
                            new_labels[word] = len(new)
                            new.append(enc(word))
                    out = msbt_write(d, new_labels, new)
                    assert msbt_read(out)[:2] == (new_labels, new)
                    if (date, zero, ampm) == (0, 0, 0):
                        assert out == d  # all defaults: the original file
                    open(f"{OUT}/msbt/{lang}/d{date}z{zero}a{ampm}.bin", "wb").write(lz11_compress(out))


if __name__ == "__main__":
    for item in ("code", "exheader.bin", "hud.bin", "hud", "font.bcfnt", "patches"):
        p = f"{OUT}/{item}"
        shutil.rmtree(p) if os.path.isdir(p) else os.path.exists(p) and os.remove(p)
    os.makedirs(OUT, exist_ok=True)
    build_code()
    build_hud()
    if len(sys.argv) > 1:
        build_msbt(sys.argv[1])
    elif not os.path.isdir(f"{OUT}/msbt"):
        sys.exit("msbt files missing: pass your HOME Menu romfs dir")
    print("written to", os.path.abspath(OUT))
