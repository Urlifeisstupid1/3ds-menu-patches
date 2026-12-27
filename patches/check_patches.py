#!/usr/bin/env python3
"""Self-check against your own HOME Menu .code dump: every code tweak hooks the instruction it expects,
its new code lands in empty space, and no two tweaks overlap, so any selection can be combined.

Usage: check_patches.py <decrypted HOME Menu .code> [us]   (us: a US dump, checks romfs/code_us)"""
import os, sys

EXPECT = {0x0EF3A8: "0730a0e1",   # mov r3, r7          (battery %: after the minutes text is built)
          0x0EF3EC: "380000ea",   # b 0xEF4D4          (clock: skip the minutes text when the minute is unchanged)
          0x0EF584: None,         # bl GetBatteryLevel  (battery icon; checked as any BL)
          0x0EF5AC: "00f020e3",   # nop                   (battery: on the charger)
          0x0EF614: "880094e5",   # ldr r0, [r4, #0x88]  (battery: before its frame is set, unplugged)
          0x17CC84: "fe1001e2",   # and r1, r1, #0xfe   (clock colon: hide on odd seconds)
          0x13B41C: "d730d6e1",   # ldrsb r3, [r6, #7]  (%H hour)
          0x13B45C: "d730d6e1"}   # ldrsb r3, [r6, #7]  (%I hour)

US = sys.argv[2:] == ["us"]
if US:  # the same instructions at the US addresses
    EXPECT = {0x0EF0BC: "0730a0e1", 0x0EF100: "380000ea", 0x0EF298: None, 0x0EF2C0: "00f020e3",
              0x0EF328: "880094e5", 0x17CC68: "fe1001e2", 0x13B3E8: "d730d6e1", 0x13B428: "d730d6e1"}

dump = open(sys.argv[1], "rb").read()
code = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../romfs/code_us" if US else "../romfs/code")
spans = []
for name in sorted(os.listdir(code)):
    d = open(os.path.join(code, name), "rb").read(); i = 0; hooks = []
    while i < len(d):
        off = int.from_bytes(d[i:i+3], "big"); n = int.from_bytes(d[i+3:i+5], "big")
        if n == 4 and off in EXPECT:
            orig = dump[off:off+4]
            assert orig[3] == 0xEB if EXPECT[off] is None else orig.hex() == EXPECT[off], (name, hex(off), orig.hex())
            hooks.append(off)
        else:
            assert set(dump[off:off+n]) == {0}, (name, hex(off), "not empty")
        spans.append((off, off + n, name))
        i += 5 + n
    assert i == len(d), name
    print(name, "ok, hooks", [hex(h) for h in hooks])
spans.sort()
for a, b in zip(spans, spans[1:]):
    assert a[1] <= b[0], f"{a[2]} overlaps {b[2]}"
print("no overlaps: any combination is safe")
