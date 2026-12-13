#!/usr/bin/env python3
# Self-check: apply every generated patch to a Home Menu .code dump and confirm each hook
# replaces the expected instruction, each new code block lands in empty space, and no blocks overlap.
import sys, os
dump = open(sys.argv[1], "rb").read()
EXPECT = {0xEF3A8: bytes.fromhex("0730a0e1"),   # mov r3, r7
          0xEF584: None,                        # bl GetBatteryLevel (checked as any BL)
          0x13B41C: bytes.fromhex("d730d6e1"),  # ldrsb r3, [r6, #7]  (%H)
          0x13B45C: bytes.fromhex("d730d6e1")}  # ldrsb r3, [r6, #7]  (%I)
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../romfs/patches")
for mask in range(1, 8):
    d = open(f"{root}/{mask}/code.ips", "rb").read()
    assert d[:5] == b"PATCH"; i = 5; spans = []; hooks = []
    while d[i:i+3] != b"EOF":
        off = int.from_bytes(d[i:i+3], "big"); n = int.from_bytes(d[i+3:i+5], "big")
        if n == 4:
            assert off in EXPECT, hex(off)
            orig = dump[off:off+4]
            assert orig[3] == 0xEB if EXPECT[off] is None else orig == EXPECT[off], (mask, hex(off), orig.hex())
            hooks.append(off)
        else:
            assert set(dump[off:off+n]) == {0}, (mask, hex(off))
            assert off + n <= 0x206000
            spans.append((off, off + n))
        i += 5 + n
    assert i + 3 == len(d), "data after EOF"
    spans.sort()
    assert all(a[1] <= b[0] for a, b in zip(spans, spans[1:])), "overlap"
    want = [h for bit, hs in ((1, [0xEF3A8]), (2, [0xEF584]), (4, [0x13B41C, 0x13B45C])) if mask & bit for h in hs]
    assert sorted(hooks) == sorted(want), (mask, hooks)
    print(mask, "ok", [hex(h) for h in hooks])
