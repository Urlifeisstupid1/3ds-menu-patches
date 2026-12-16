"""Small readers/writers for the HOME Menu file formats Menu Tweaks edits:
LZ11 compression (*_LZ.bin), DARC archives, and MSBT message files."""
import struct


# --- LZ11 -------------------------------------------------------------------------------------

def lz11_decompress(d):
    assert d[0] == 0x11, "not LZ11"
    size = int.from_bytes(d[1:4], "little"); i = 4
    if size == 0:
        size = int.from_bytes(d[4:8], "little"); i = 8
    out = bytearray()
    while len(out) < size:
        flags = d[i]; i += 1
        for b in range(8):
            if len(out) >= size:
                break
            if not flags & (0x80 >> b):
                out.append(d[i]); i += 1
                continue
            t = d[i] >> 4
            if t == 0:
                n = (((d[i] & 0xF) << 4) | (d[i+1] >> 4)) + 0x11
                disp = (((d[i+1] & 0xF) << 8) | d[i+2]) + 1; i += 3
            elif t == 1:
                n = (((d[i] & 0xF) << 12) | (d[i+1] << 4) | (d[i+2] >> 4)) + 0x111
                disp = (((d[i+2] & 0xF) << 8) | d[i+3]) + 1; i += 4
            else:
                n = t + 1
                disp = (((d[i] & 0xF) << 8) | d[i+1]) + 1; i += 2
            for _ in range(n):
                out.append(out[-disp])
    return bytes(out)


def lz11_compress(d):
    """Greedy LZ11 with a hash of 3-byte prefixes. Small files only, so speed is fine."""
    n = len(d)
    out = bytearray([0x11]) + (n.to_bytes(3, "little") if n < 1 << 24 else bytes(3) + n.to_bytes(4, "little"))
    heads = {}
    i = 0
    while i < n:
        flag_pos = len(out); out.append(0); flags = 0
        for b in range(8):
            if i >= n:
                break
            best_len = best_disp = 0
            key = d[i:i+3]
            for j in reversed(heads.get(key, [])[-64:]):
                disp = i - j
                if disp > 0x1000:
                    break
                l = 0
                while l < 0x10110 and i + l < n and d[j + l] == d[i + l]:
                    l += 1
                if l > best_len:
                    best_len, best_disp = l, disp
            if best_len >= 3:
                flags |= 0x80 >> b
                disp = best_disp - 1
                if best_len <= 0x10:
                    out += bytes([((best_len - 1) << 4) | (disp >> 8), disp & 0xFF])
                elif best_len <= 0x110:
                    l = best_len - 0x11
                    out += bytes([l >> 4, ((l & 0xF) << 4) | (disp >> 8), disp & 0xFF])
                else:
                    l = best_len - 0x111
                    out += bytes([0x10 | (l >> 12), (l >> 4) & 0xFF, ((l & 0xF) << 4) | (disp >> 8), disp & 0xFF])
                step = best_len
            else:
                out.append(d[i]); step = 1
            for k in range(i, i + step):
                heads.setdefault(d[k:k+3], []).append(k)
            i += step
        out[flag_pos] = flags
    return bytes(out)


# --- DARC ---------------------------------------------------------------------------------------

def darc_files(d):
    """Return {path: (offset, size)} of the files in a DARC archive."""
    assert d[:4] == b"darc"
    table_off, = struct.unpack_from("<I", d, 0x10)
    total_nodes = struct.unpack_from("<I", d, table_off + 8)[0]
    names_off = table_off + total_nodes * 12
    def name(off):
        end = off
        while d[names_off + end:names_off + end + 2] != b"\0\0":
            end += 2
        return d[names_off + off:names_off + end].decode("utf-16-le")
    files, stack = {}, []
    for k in range(total_nodes):
        name_word, a, b = struct.unpack_from("<III", d, table_off + k * 12)
        is_dir = name_word >> 24
        nm = name(name_word & 0xFFFFFF)
        while stack and stack[-1][1] <= k:
            stack.pop()
        path = "/".join([s[0] for s in stack if s[0]] + [nm])
        if is_dir:
            stack.append((nm, b))
        else:
            files[path] = (a, b)
    return files


# --- MSBT ---------------------------------------------------------------------------------------

def msbt_read(d):
    """Return (labels {name: index}, texts [bytes UTF-16LE including tags]) and the section layout."""
    assert d[:8] == b"MsgStdBn"
    nsec, = struct.unpack_from("<H", d, 0x0E)
    pos = 0x20; sections = []
    for _ in range(nsec):
        magic = d[pos:pos+4]; size, = struct.unpack_from("<I", d, pos + 4)
        sections.append((magic, d[pos + 16:pos + 16 + size]))
        pos += 16 + size; pos = (pos + 15) & ~15
    labels = {}; texts = []
    for magic, body in sections:
        if magic == b"LBL1":
            nb, = struct.unpack_from("<I", body, 0)
            for k in range(nb):
                cnt, off = struct.unpack_from("<II", body, 4 + 8 * k)
                for _ in range(cnt):
                    ln = body[off]; nm = body[off+1:off+1+ln].decode(); idx, = struct.unpack_from("<I", body, off + 1 + ln)
                    labels[nm] = idx; off += 1 + ln + 4
        if magic == b"TXT2":
            cnt, = struct.unpack_from("<I", body, 0)
            offs = list(struct.unpack_from(f"<{cnt}I", body, 4)) + [len(body)]
            texts = [body[offs[k]:offs[k+1]] for k in range(cnt)]
    return labels, texts, sections


def msbt_label_hash(name, buckets):
    h = 0
    for c in name.encode():
        h = (h * 0x492 + c) & 0xFFFFFFFF
    return h % buckets


def msbt_write(d, labels, texts):
    """Rebuild an MSBT with new labels ({name: text index}) and texts. Messages may only be added at the
    end; ATR1 and TSY1 get entries for them (empty attributes, the last message's style)."""
    _, old_texts, sections = msbt_read(d)
    extra = len(texts) - len(old_texts)
    assert extra >= 0 and sorted(labels.values()) == list(range(len(texts)))
    out = bytearray(d[:0x20])
    for magic, body in sections:
        if magic == b"LBL1":
            buckets, = struct.unpack_from("<I", body, 0)
            slots = [[] for _ in range(buckets)]
            for name, idx in labels.items():
                slots[msbt_label_hash(name, buckets)].append((name, idx))
            table, entries = bytearray(struct.pack("<I", buckets)), bytearray()
            for slot in slots:
                table += struct.pack("<II", len(slot), 4 + 8 * buckets + len(entries))
                for name, idx in slot:
                    entries += bytes([len(name)]) + name.encode() + struct.pack("<I", idx)
            body = table + entries
        elif magic == b"ATR1":
            size, = struct.unpack_from("<I", body, 4)
            body = struct.pack("<II", len(texts), size) + body[8:] + bytes(size * extra)
        elif magic == b"TXT2":
            body = bytearray(struct.pack("<I", len(texts))); off = 4 + 4 * len(texts); offs = []
            for t in texts:
                offs.append(off); off += len(t)
            body += struct.pack(f"<{len(texts)}I", *offs) + b"".join(texts)
        elif magic == b"TSY1":
            body = body + body[-4:] * extra
        out += magic + struct.pack("<I", len(body)) + bytes(8) + body
        while len(out) % 16:
            out.append(0xAB)
    struct.pack_into("<I", out, 0x12, len(out))
    return bytes(out)


# --- textures --------------------------------------------------------------------------------------

def _morton(x, y):
    r = 0
    for b in range(3):
        r |= ((x >> b) & 1) << (2 * b) | ((y >> b) & 1) << (2 * b + 1)
    return r


def tiled_pixels(data, w, h, fmt):
    """Decode a PICA200 texture (8x8 tiles, Morton order inside) to rows of (L, A) pairs.
    Only the luminance/alpha formats the status bar uses: L8 0, A8 1, LA4 2, LA8 3, L4 12, A4 13
    (BCLIM numbering; BCFNT's LA4 is 9)."""
    bits = {0: 8, 1: 8, 2: 8, 3: 16, 9: 8, 12: 4, 13: 4}[fmt]
    rows = []
    for y in range(h):
        row = []
        for x in range(w):
            i = ((y // 8) * (w // 8) + x // 8) * 64 + _morton(x % 8, y % 8)
            if bits == 4:
                v = (data[i // 2] >> (4 * (i & 1))) & 15
                row.append((255, v * 17) if fmt == 13 else (v * 17, 255))
            elif bits == 8:
                v = data[i]
                if fmt in (2, 9):
                    row.append(((v >> 4) * 17, (v & 15) * 17))
                else:
                    row.append((255, v) if fmt == 1 else (v, 255))
            else:
                row.append((data[2 * i + 1], data[2 * i]))
        rows.append(row)
    return rows


def bclim_pixels(b):
    w, h, fmt = struct.unpack_from("<HHI", b, len(b) - 0x28 + 0x1C)
    return tiled_pixels(b, w, h, fmt)


def bcfnt_glyphs(f):
    """{code: (rows of (L, A), left, glyph width, advance)} for every character of a BCFNT."""
    tglp = f.find(b"TGLP")
    cw, ch = f[tglp + 8], f[tglp + 9]
    sheet_size, = struct.unpack_from("<I", f, tglp + 0xC)
    sheets, fmt, cols, rows_, sw, sh = struct.unpack_from("<HHHHHH", f, tglp + 0x10)
    data, = struct.unpack_from("<I", f, tglp + 0x1C)
    pages = [tiled_pixels(f[data + k * sheet_size:], sw, sh, fmt) for k in range(sheets)]
    cmap, pos = {}, f.find(b"CMAP")
    while pos != -1:
        lo, hi, method = struct.unpack_from("<HHH", f, pos + 8)
        body = pos + 20
        if method == 0:
            first, = struct.unpack_from("<H", f, body)
            entries = {c: first + c - lo for c in range(lo, hi + 1)}
        elif method == 1:
            entries = {c: struct.unpack_from("<H", f, body + 2 * (c - lo))[0] for c in range(lo, hi + 1)}
        else:
            n, = struct.unpack_from("<H", f, body)
            entries = dict(struct.unpack_from("<HH", f, body + 2 + 4 * k) for k in range(n))
        for c, g in entries.items():
            cmap.setdefault(c, g)   # the 3DS uses the first block that covers a character
        pos = f.find(b"CMAP", pos + 4)
    cwdh = f.find(b"CWDH")
    first, last = struct.unpack_from("<HH", f, cwdh + 8)
    out = {}
    for c, g in cmap.items():
        if g == 0xFFFF or not first <= g <= last:
            continue
        left, width, advance = struct.unpack_from("<bBB", f, cwdh + 16 + 3 * (g - first))
        page, cell = divmod(g, cols * rows_)
        x0, y0 = (cell % cols) * (cw + 1) + 1, (cell // cols) * (ch + 1) + 1  # 1 px between cells
        out[c] = ([r[x0:x0 + cw] for r in pages[page][y0:y0 + ch]], left, width, advance)
    return out
