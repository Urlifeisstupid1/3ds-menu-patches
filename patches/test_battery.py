#!/usr/bin/env python3
"""Runs src/getbatterylevel.s and src/statusbatteryicon.s in a CPU emulator with fake system calls.
Needs armips on PATH and unicorn (pip)."""
import os, struct, subprocess, sys, tempfile
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_INTR
from unicorn.arm_const import *

HERE = os.path.dirname(os.path.abspath(__file__))
CODE, STACK, TLS, SRV, CACHE, STOP = 0x100000, 0x200000, 0x300000, 0x301000, 0x302000, 0x400000
CMD = TLS + 0x80
FAIL = 0xD0406401

with tempfile.TemporaryDirectory() as d:
    open(os.path.join(d, "t.s"), "w").write(f""".arm.little
.create "t.bin", 0
.macro load, reg, func
    ldr reg, [pc, #func-.-8]
.endmacro
.macro _svc, num
    .word 0xEF000000 + num
.endmacro
.include "{os.path.join(HERE, 'src', 'getbatterylevel.s')}"
.close
""")
    if subprocess.call(["armips", "t.s"], cwd=d) != 0:
        sys.exit(1)
    body = bytearray(open(os.path.join(d, "t.bin"), "rb").read())
    # it includes "src/getbatterylevel.s" relative to patches/, and writes its .bin there
    if subprocess.call(["armips", "src/statusbatteryicon.s", "-root", HERE], cwd=d) != 0:
        sys.exit(1)
    icon = bytearray(open(os.path.join(HERE, "statusbatteryicon.bin"), "rb").read())
    os.remove(os.path.join(HERE, "statusbatteryicon.bin"))
for b in (body, icon):
    for k in range(0, len(b), 4):
        w = struct.unpack_from("<I", b, k)[0]
        if w in (0xdead0000, 0xdead0001):
            struct.pack_into("<I", b, k, SRV if w == 0xdead0000 else CACHE)


def run(word, calls, srv_ok=True, level=26, level_ok=True, code=body, r5=0):
    """Calls getBatteryLevel(r0 = calls, r7 -> cache word), or with code=icon the icon tweak (r5 = forced);
    returns (r0, new cache word, svcs made)."""
    mu = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    for base in (CODE, STACK - 0x10000, TLS, STOP):
        mu.mem_map(base, 0x10000)
    mu.mem_write(CODE, bytes(code))
    mu.mem_write(SRV, struct.pack("<I", 0x1111))
    mu.mem_write(CACHE, struct.pack("<I", word))
    svcs = []

    def svc(mu, intno, _):
        num = struct.unpack("<I", mu.mem_read(mu.reg_read(UC_ARM_REG_PC) - 4, 4))[0] & 0xFFFFFF
        h = mu.reg_read(UC_ARM_REG_R0)
        svcs.append((num, h))
        r0 = 0
        if num == 0x32 and h == 0x1111:
            mu.mem_write(CMD + 4, struct.pack("<II", 0 if srv_ok else FAIL, 0) + struct.pack("<I", 0x2222))
        elif num == 0x32 and h == 0x2222:
            mu.mem_write(CMD + 4, struct.pack("<IB", 0 if level_ok else FAIL, level))
        elif num != 0x23:
            raise AssertionError(f"unexpected svc {num:#x} on handle {h:#x}")
        mu.reg_write(UC_ARM_REG_R0, r0)
        for r in (UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3):
            mu.reg_write(r, 0xBAD0BAD0)  # the kernel may overwrite these

    mu.hook_add(UC_HOOK_INTR, svc)
    mu.reg_write(UC_ARM_REG_C13_C0_3, TLS)
    mu.reg_write(UC_ARM_REG_SP, STACK)
    mu.reg_write(UC_ARM_REG_R0, calls)
    mu.reg_write(UC_ARM_REG_R7, CACHE)
    mu.reg_write(UC_ARM_REG_R5, r5)
    mu.reg_write(UC_ARM_REG_LR, STOP)
    mu.emu_start(CODE, STOP, count=10000)
    out = struct.unpack("<I", mu.mem_read(CACHE, 4))[0]
    return mu.reg_read(UC_ARM_REG_R0), out, [n for n, _ in svcs]


def cached(word):
    return word >> 16


# forced read stores the level and resets the counter
r, w, s = run(0, 0)
assert (r, w) == (26, 26 << 16) and s == [0x32, 0x32, 0x23], (r, hex(w), s)
# normal calls count up and answer from the cache without system calls
r, w, s = run(26 << 16, 10, level=50)
assert (r, w, s) == (26, (26 << 16) | 1, []), (r, hex(w), s)
# the 10th call reads again
r, w, s = run((26 << 16) | 9, 10, level=50)
assert (r, w) == (50, 50 << 16), (r, hex(w))
# forced read refused (another program holds mcu::HWC): keep 26, and the cache must not turn into 0xFFFF ("100%")
r, w, s = run(26 << 16, 0, srv_ok=False)
assert r == 26 and cached(w) == 26 and s == [0x32], (r, hex(w), s)
# the next normal call retries straight away
r, w, s = run(w, 10, level=27)
assert (r, w) == (27, 27 << 16), (r, hex(w))
# GetBatteryLevel fails: handle closed, cache kept
r, w, s = run(26 << 16, 0, level_ok=False)
assert r == 26 and cached(w) == 26 and s == [0x32, 0x32, 0x23], (r, hex(w), s)
# nothing cached yet and the read fails: 0, never junk
r, w, s = run(0, 0, srv_ok=False)
assert r == 0 and cached(w) == 0, (r, hex(w))
# charger.s expires the cache with a counter of 0xFFFF: the next call reads again (stale 7% after unplugging)
r, w, s = run((7 << 16) | 0xFFFF, 10, level=50)
assert (r, w) == (50, 50 << 16), (r, hex(w))
# "25% per bar": the level for each percentage at the limits (0 bars at 1%, 1 bar to 5%, then one per 25%)
for pct, lvl in ((1, 0), (2, 1), (5, 1), (6, 2), (25, 2), (26, 3), (50, 3), (51, 4), (75, 4), (76, 5), (100, 5)):
    r, _, _ = run(0, 0, level=pct, code=icon, r5=1)
    assert r == lvl, (pct, r, lvl)
print("battery ok")
