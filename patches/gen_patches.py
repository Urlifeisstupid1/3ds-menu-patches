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
from ctrfmt import lz11_compress, lz11_decompress, darc_files, msbt_read, msbt_write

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
    shine, _ = anim_keys(hud, "HudMenu_00_WalkCoin.bclan", "P_Coin_00", b"CLTS")  # texture slides across
    # Steps/coins: the WalkCoin animation fades P_Walk_00 (steps) and P_Coin_00 (coins) in and out.
    for mode, (w, c) in enumerate([(None, None), (255.0, 0.0), (0.0, 255.0), (0.0, 0.0)]):  # alternate, steps, coins, hidden
        h = bytearray(hud)
        for keys, alpha in ((walk, w), (coin, c)):
            if alpha is not None:
                for k in keys:
                    struct.pack_into("<f", h, k + 4, alpha)
        if mode == 2:  # coins only: the shine (frames 170-190) would flash every loop, so hold its start
            start, = struct.unpack_from("<f", hud, shine[0] + 4)
            for k in shine:
                struct.pack_into("<ff", h, k + 4, start, 0.0)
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
    open(f"{OUT}/font.bcfnt", "wb").write(build_font())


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
