#!/usr/bin/env python3
# Builds the EU Home Menu patch for every combination of Menu Tweaks switches,
# into menu-tweaks/romfs/patches/<mask>/ (bit 1 = battery %, 2 = 25% battery bars, 4 = 12-hour clock).
# Reuses the helpers from this repo's createips.py; armips must be on PATH.
import os, shutil, sys
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
src = open("createips.py").read()
exec(src[:src.index("#\n# statusbatpercent")])  # helpers only, not the fork's build calls

PERCENT, ICON, HOUR12 = 1, 2, 4
OUT = "menu-tweaks/romfs/patches"
shutil.rmtree(OUT, ignore_errors=True)

for mask in range(1, 8):
    begin_patch("0004003000009802", 0x20560C, 0x206000)
    # Same calls and order as the fork's EU functions, so its code layout (and -288 link) holds.
    if mask & PERCENT:
        add_function_call(0x000EF3A8, "src/statusbattery.s", "statusbattery.bin",
                          {0xdead0000: 0x33C14C, 0xdead0001: 0x3412D9})
    if mask & ICON and mask & PERCENT:
        add_function_call(0x000EF584, "src/statusbatteryiconalt.s", "statusbatteryiconalt.bin",
                          {0xdead0001: 0x3412E9,
                           0xe1a00000: struct.unpack("<I", make_branch_link_diff(-288))[0]})
    elif mask & ICON:
        add_function_call(0x000EF584, "src/statusbatteryicon.s", "statusbatteryicon.bin",
                          {0xdead0000: 0x33C14C, 0xdead0001: 0x3412E9})
    if mask & HOUR12:
        add_function_call(0x0013B41C, "src/hour12.s", "hour12.bin")
    patch += b"EOF"

    d = f"{OUT}/{mask}"
    os.makedirs(d)
    open(f"{d}/code.ips", "wb").write(patch)
    exh = bytearray(open("extheader_E.bin", "rb").read())
    if mask & (PERCENT | ICON):
        exh = exheader_add_service(exh, "mcu::HWC")
    open(f"{d}/exheader.bin", "wb").write(exheader_fix_code_size(exh, text_end))

shutil.copytree("romfs", f"{OUT}/romfs")  # font with % and HUD layout, only installed with battery %
for f in ("statusbattery.bin", "statusbatteryicon.bin", "statusbatteryiconalt.bin", "hour12.bin"):
    if os.path.exists(f): os.remove(f)
print("patches written to", os.path.abspath(OUT))
