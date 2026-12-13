#!/usr/bin/env python3
# Builds the EU Home Menu (11.17) patch for every combination of Menu Tweaks switches,
# into ../romfs/patches/<mask>/ (bit 1 = battery %, 2 = 25% battery bars, 4 = 12-hour clock).
# armips must be on PATH. Patch helpers come from nowrep's createips.py and its forks.
import os, shutil, struct, subprocess, sys

os.chdir(os.path.dirname(os.path.abspath(__file__)))  # the .s files include "src/..." relative to here

TITLE_ID = "0004003000009802"
TEXT_END, TEXT_PADDING_END = 0x20560C, 0x206000  # free space at the end of .text in the EU Home Menu
PERCENT, ICON, HOUR12 = 1, 2, 4
OUT = "../romfs/patches"


def branch_link(diff):
    return struct.pack("<I", 0xEB000000 | (((diff >> 2) - 2) & 0xFFFFFF))


class Patch:
    def __init__(self):
        self.ips = bytearray(b"PATCH")
        self.text_end = TEXT_END

    def record(self, offset, data):
        self.ips += struct.pack(">I", offset)[1:] + struct.pack(">H", len(data)) + data

    def add_function_call(self, addr, source, substitutions={}):
        """Assemble source into the free space and replace the instruction at addr with a BL to it."""
        binary = os.path.splitext(os.path.basename(source))[0] + ".bin"
        if subprocess.call(["armips", source]) != 0:
            sys.exit(1)
        body = bytearray(open(binary, "rb").read())
        os.remove(binary)
        if self.text_end + len(body) > TEXT_PADDING_END:
            sys.exit(f"Not enough free space for {source}")
        for i in range(0, len(body), 4):
            word = struct.unpack_from("<I", body, i)[0]
            if word in substitutions:
                struct.pack_into("<I", body, i, substitutions[word])
        self.record(addr, branch_link(self.text_end - addr))
        self.record(self.text_end, bytes(body))
        self.text_end += len(body)


def exheader_add_service(exh, service):
    for start in (0x250, 0x650):  # service access lists in the exheader and its access descriptor
        for i in range(start, start + 0x100, 8):
            if exh[i:i+8] == bytes(8):
                exh[i:i+8] = service.encode("ascii")
                break


shutil.rmtree(OUT, ignore_errors=True)
for mask in range(1, 8):
    p = Patch()
    # Order matters: the icon code in the combined patch calls into the percent code at -288.
    if mask & PERCENT:
        p.add_function_call(0x000EF3A8, "src/statusbattery.s",
                            {0xdead0000: 0x33C14C, 0xdead0001: 0x3412D9})
    if mask & ICON and mask & PERCENT:
        p.add_function_call(0x000EF584, "src/statusbatteryiconalt.s",
                            {0xdead0001: 0x3412E9,
                             0xe1a00000: struct.unpack("<I", branch_link(-288))[0]})
    elif mask & ICON:
        p.add_function_call(0x000EF584, "src/statusbatteryicon.s",
                            {0xdead0000: 0x33C14C, 0xdead0001: 0x3412E9})
    if mask & HOUR12:
        # The formatter's %H ("%2d") and %I ("%02d") both print the 0-23 hour; send both through hour12.
        start = p.text_end
        p.add_function_call(0x0013B41C, "src/hour12.s")
        p.record(0x0013B45C, branch_link(start - 0x0013B45C))
    p.ips += b"EOF"

    d = f"{OUT}/{mask}"
    os.makedirs(d)
    open(f"{d}/code.ips", "wb").write(p.ips)
    exh = bytearray(open("extheader_E.bin", "rb").read())
    if mask & (PERCENT | ICON):
        exheader_add_service(exh, "mcu::HWC")  # battery level comes from the MCU
    struct.pack_into("<I", exh, 0x18, p.text_end)  # .text size now includes the added code
    open(f"{d}/exheader.bin", "wb").write(exh)

shutil.copytree("romfs", f"{OUT}/romfs")  # font with % and HUD layout, installed with battery %
print("patches written to", os.path.abspath(OUT))
