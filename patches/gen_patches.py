#!/usr/bin/env python3
"""Builds everything the Menu Tweaks app installs, into ../romfs/ (bundled into the app):

  code/<tweak>.ips      IPS records for one code tweak (no PATCH/EOF), at a fixed address, so the
                        app can join any selection into one code.ips
  exheader.bin          one exheader for every selection (mcu::HWC added, .text covers all slots)
  hud.dif               diff from the console's status bar layout (hud_LZ.bin, uncompressed) to ours;
                        the app applies it, then the option patches, and writes hud_LZ.bin
  hud/<option><n>.pat   byte patches for the layout, one per option choice: repeated
                        [u32 offset][u32 length][bytes]; choices of different options never overlap
  font.dif              diff from the console's status bar font to ours: R-YaTian's (with %), plus "p"
  msbt/<lang>/d<date>z<zero>a<ampm>.dif
                        diffs from the console's status bar texts, per language and option

The app reads the originals from the console's own HOME Menu, so it ships none of Nintendo's files
except the exheader. Diffs are in ctrfmt.py's format; patches/fork/ holds R-YaTian's changes as diffs.

Usage: gen_patches.py <HOME Menu romfs dir>   (from a dump of your own console)
armips must be on PATH. Patch helpers come from nowrep's createips.py and its forks.
"""
import os, re, shutil, struct, subprocess, sys
from ctrfmt import diff_make, diff_apply, lz11_decompress, darc_files, msbt_read, msbt_write

HERE = os.path.dirname(os.path.abspath(__file__))
os.chdir(HERE)  # the .s files include "src/..." relative to here
OUT = os.path.join(HERE, "../romfs")
AMPM_WIDTH = 20  # width of "pm" in the status bar font (p 8 + m 12), checked in build_font
FREE_START, FREE_END = 0x20560C, 0x206000  # free space at the end of .text in the EU HOME Menu
BSS_END = 0x3827F0  # .data at 0x32A000 + 0x170D4, then 0x4171C of .bss (checked against the exheader below)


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
    # 0xdead0001: a word for each tweak's cached battery reading, in 8 bytes added to the end of .bss (see
    # build_code), which nothing in the HOME Menu knows of. Words inside its own .bss (0x3412D9, then 0x341380)
    # were overwritten by the HOME Menu: "Error", then "100%" while an app was suspended.
    ("percent", "src/statusbattery.s", {0xdead0000: 0x33C14C, 0xdead0001: BSS_END}, [0x0EF3A8]),
    ("icon", "src/statusbatteryicon.s", {0xdead0000: 0x33C14C, 0xdead0001: BSS_END + 4}, [0x0EF584]),
    # The formatter's %H ("%2d") and %I ("%02d") both print the 0-23 hour; send both through hour12.
    ("hour12", "src/hour12.s", {}, [0x13B41C, 0x13B45C]),
    # Battery levels 0-1: frame 7 of the battery animation (red) instead of 0 (orange). See red_battery_frame.
    ("lowbat", "src/lowbat.s", {}, [0x0EF5E8]),
]

# Plain instruction swaps added to a tweak's .ips: (offset, new word).
SWAPS = {
    # The clock checks the time once a second but only redraws the minutes text when the minute changes.
    # "b 0xEF4D4" -> "b 0xEF36C": redraw it every second, so the % catches up within a second.
    "percent": [(0x0EF3EC, 0xEAFFFFDE)],
    # The colon is hidden on odd seconds by clearing its visible bit: "and r1, r1, #0xFE" -> "orr r1, r1, #1".
    # Only the colon's flags pass through here; the same odd/even test still drives the battery animation.
    "colon": [(0x17CC84, 0xE3811001)],
}


def build_code():
    os.makedirs(f"{OUT}/code")
    slot = FREE_START
    for name, src, subs, hooks in CODE:
        body = assemble(src, subs)
        records = b"".join(ips_record(h, branch_link(slot - h)) for h in hooks) + ips_record(slot, body)
        open(f"{OUT}/code/{name}.ips", "wb").write(records)
        slot += len(body)
    assert slot <= FREE_END, "code tweaks don't fit"
    for name, swaps in SWAPS.items():
        open(f"{OUT}/code/{name}.ips", "ab").write(b"".join(ips_record(o, struct.pack("<I", w)) for o, w in swaps))
    exh = bytearray(open("extheader_E.bin", "rb").read())
    for start in (0x250, 0x650):  # service lists in the exheader and its access descriptor
        for i in range(start, start + 0x100, 8):
            if exh[i:i+8] == bytes(8):
                exh[i:i+8] = b"mcu::HWC"  # battery level comes from the MCU
                break
    struct.pack_into("<I", exh, 0x18, slot)  # .text size covers every slot
    data, size, bss = struct.unpack_from("<I", exh, 0x30)[0], struct.unpack_from("<I", exh, 0x38)[0], struct.unpack_from("<I", exh, 0x3C)[0]
    assert data + size + bss == BSS_END, hex(data + size + bss)
    struct.pack_into("<I", exh, 0x3C, bss + 8)  # the two cached battery readings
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


def clan_read(b):
    """A BCLAN's pai1 as [entry header bytes, [[tag magic, [[info header bytes, [key bytes]]]]]], plus what
    comes before its entry table (CLAN header, pat1, pai1 header and texture names)."""
    p = b.find(b"pai1")
    entries, table = struct.unpack_from("<HI", b, p + 0xE)
    out = []
    for e in range(entries):
        E = p + struct.unpack_from("<I", b, p + table + 4 * e)[0]
        tags = []
        for t in range(b[E + 20]):
            T = E + struct.unpack_from("<I", b, E + 0x18 + 4 * t)[0]
            infos = []
            for g in range(b[T + 4]):
                G = T + struct.unpack_from("<I", b, T + 8 + 4 * g)[0]
                n, = struct.unpack_from("<H", b, G + 4); ko, = struct.unpack_from("<I", b, G + 8)
                size = 8 if b[G + 2] == 1 else 12
                infos.append([bytearray(b[G:G + 8]), [b[G + ko + size * k:G + ko + size * (k + 1)] for k in range(n)]])
            tags.append([b[T:T + 4], infos])
        out.append([b[E:E + 0x14], b[E + 0x15], tags])
    return b[:p + table], p, out


def clan_write(head, p, entries):
    """Inverse of clan_read: entries, their tags, infos and keys in order, each after its offset table."""
    out = bytearray(head) + bytes(4 * len(entries))
    table = len(head)
    for e, (name, material, tags) in enumerate(entries):
        E = len(out)
        struct.pack_into("<I", out, table + 4 * e, E - p)
        out += name + bytes([len(tags), material, 0, 0]) + bytes(4 * len(tags))
        for t, (magic, infos) in enumerate(tags):
            T = len(out)
            struct.pack_into("<I", out, E + 0x18 + 4 * t, T - E)
            out += magic + bytes([len(infos), 0, 0, 0]) + bytes(4 * len(infos))
            for g, (header, keys) in enumerate(infos):
                G = len(out)
                struct.pack_into("<I", out, T + 8 + 4 * g, G - T)
                struct.pack_into("<H", header, 4, len(keys))
                out += header + struct.pack("<I", 12) + b"".join(keys)
    struct.pack_into("<HI", out, p + 0xE, len(entries), table - p)
    struct.pack_into("<I", out, p + 4, len(out) - p)  # pai1 size
    struct.pack_into("<I", out, 0xC, len(out))        # file size
    return bytes(out)


def red_battery_frame(hud):
    """Frame 7 of the battery animation: frame 0 (one bar, blinking) in red instead of orange; the
    lowbat tweak sets it for levels 0-1. The new animation goes at the end of the archive."""
    o, n = darc_files(hud)["./anim/HudMenu_00_Bat.bclan"]
    b = hud[o:o + n]
    head, p, entries = clan_read(b)
    assert clan_write(head, p, entries) == b, "BCLAN writer doesn't round-trip"
    head = bytearray(head)
    frames, = struct.unpack_from("<H", head, p + 8)
    assert frames == 7
    struct.pack_into("<H", head, p + 8, 8)
    end, = struct.unpack_from("<H", head, b.find(b"pat1") + 0x16)
    struct.pack_into("<H", head, b.find(b"pat1") + 0x16, end + 1)
    # Frame 7 = frame 0, for every track: hold the last value flat (slope 0) up to frame 6, then reach the
    # value at frame 0 at frame 7. No two keys share a frame: which one a player picks there is not certain
    # (a red track keyed (7, orange), (7, red) stayed orange on a console).
    hermite = lambda f, v: struct.pack("<fff", f, v, 0.0)
    for _, _, tags in entries:
        for _, infos in tags:
            for header, keys in infos:
                if struct.unpack_from("<f", keys[-1])[0] >= 7:
                    continue  # not the battery's (which end by frame 6): the antenna's, NetAtn
                if header[2] == 1:  # steps: (frame, u16 value)
                    k0 = [k for k in keys if struct.unpack_from("<f", k)[0] <= 0] or keys[:1]
                    if k0[-1][4:6] != keys[-1][4:6]:
                        keys.append(struct.pack("<f", 7.0) + k0[-1][4:])
                else:               # hermite: (frame, value, slope)
                    f, last = struct.unpack_from("<ff", keys[-1])
                    k0 = [k for k in keys if struct.unpack_from("<f", k)[0] <= 0] or keys[:1]
                    first, = struct.unpack_from("<f", k0[-1], 4)
                    if first != last:
                        # a flat copy of the last key first, so its own slope can't bend the frames after it
                        keys += [hermite(f, last)] + ([hermite(6.0, last)] if f < 6 else []) + [hermite(7.0, first)]
    # New: P_BatF_00's konst 5 (the low colour, orange) turns red at frame 7. e8463c, not a purer red: the bar
    # is 2 x colour x a light texture, and a channel that clips everywhere loses the texture's stripes.
    clmc = [t for e in entries if e[0][:10] == b"P_BatF_00\0" for t in e[2] if t[0] == b"CLMC"][0][1]
    alpha = [i for i in clmc if i[0][1] == 27][0]
    for target, orange, red in ((24, 0xF5, 0xE8), (25, 0x7D, 0x46), (26, 0x41, 0x3C)):
        header = bytearray(alpha[0]); header[1] = target
        clmc.append([header, [hermite(0.0, orange), hermite(6.0, orange), hermite(7.0, red)]])
    new = clan_write(bytes(head), p, entries)
    grow = (len(new) - n + 0x7F) & ~0x7F  # files after it move down, keeping their alignment
    out = bytearray(hud[:o]) + new + bytes(n + grow - len(new)) + hud[o + n:]
    struct.pack_into("<I", out, 0xC, len(out))       # DARC file size
    table, = struct.unpack_from("<I", out, 0x10)
    for k in range(struct.unpack_from("<I", out, table + 8)[0]):
        word, at, size = struct.unpack_from("<III", out, table + 12 * k)
        if word >> 24:
            continue  # a folder
        if at == o:
            struct.pack_into("<I", out, table + 12 * k + 8, len(new))
        elif at > o:
            struct.pack_into("<I", out, table + 12 * k + 4, at + grow)
    files, old = darc_files(out), darc_files(hud)
    assert files["./anim/HudMenu_00_Bat.bclan"] == (o, len(new))
    assert all(out[a:a + m] == hud[old[f][0]:old[f][0] + m] for f, (a, m) in files.items() if not f.endswith("_Bat.bclan"))
    return bytes(out)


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


def build_hud(romfs):
    original = lz11_decompress(open(os.path.join(romfs, "hud_LZ.bin"), "rb").read())
    hud = bytearray(diff_apply(original, open("fork/hud.dif", "rb").read()))  # R-YaTian's layout for battery %
    panes = blyt_panes(hud)
    # Gap fix: the fork moved the date so its box ends exactly where the hours start ("(Sun)23:29").
    # The clock can only move 2 px right: "29  90%" / "29 100%" then end at x=164 / 168, where the battery
    # icon starts. The date moves 3 px left, leaving a 5 px gap.
    for name, dx in (("T_TimeL_00", 2), ("T_TimeC_00", 2), ("T_TimeR_00", 2), ("T_Date_00", -3)):
        x, = struct.unpack_from("<f", hud, panes[name] + 0x24)
        struct.pack_into("<f", hud, panes[name] + 0x24, x + dx)
    hud = bytearray(red_battery_frame(bytes(hud)))  # only shown with the lowbat tweak
    open(f"{OUT}/hud.dif", "wb").write(diff_make(original, hud))
    build_hud_options(bytes(hud))
    original = open(os.path.join(romfs, "font", "Hud_JP.bcfnt"), "rb").read()
    font = build_font(diff_apply(original, open("fork/font.dif", "rb").read()))
    open(f"{OUT}/font.dif", "wb").write(diff_make(original, font))


def build_font(fork):
    """R-YaTian's font (with %), plus "p" for am/pm: the font has no Latin p, but the Cyrillic р (U+0440)
    looks the same, so p is mapped to that glyph. p falls in the first CMAP block (a glyph table for
    % to x, with 0xFFFF for missing), and the 3DS stops there, so the entry is set in that table."""
    f = bytearray(fork)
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
                    open(f"{OUT}/msbt/{lang}/d{date}z{zero}a{ampm}.dif", "wb").write(diff_make(d, out))


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    for item in ("code", "exheader.bin", "hud.bin", "hud.dif", "hud", "font.bcfnt", "font.dif", "msbt", "patches"):
        p = f"{OUT}/{item}"
        shutil.rmtree(p) if os.path.isdir(p) else os.path.exists(p) and os.remove(p)
    os.makedirs(OUT, exist_ok=True)
    build_code()
    build_hud(sys.argv[1])
    build_msbt(sys.argv[1])
    print("written to", os.path.abspath(OUT))
