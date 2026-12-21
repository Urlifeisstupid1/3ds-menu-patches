#!/usr/bin/env python3
"""Write the title version into a CIA's ticket and TMD: setver.py file.cia major minor micro.

makerom's -ver/-minor lose the minor number (its own VER_MINOR macro, 19, is used as the array index), so
FBI showed 0.0.0. Both signatures are fake in a homebrew CIA, and neither hash covers these fields.
"""
import struct
import sys

path, major, minor, micro = sys.argv[1], *map(int, sys.argv[2:5])
assert major < 64 and minor < 64 and micro < 16, "version out of range"
version = struct.pack(">H", major << 10 | minor << 4 | micro)
SIG_SIZE = {0x10003: 0x240, 0x10004: 0x140, 0x10005: 0x80}  # signature type -> signature block size
align = lambda n: (n + 63) & ~63

with open(path, "r+b") as f:
    header_size, _, _, cert_size, ticket_size = struct.unpack("<IHHII", f.read(16))
    ticket = align(header_size) + align(cert_size)
    for start, field in ((ticket, 0xA6), (ticket + align(ticket_size), 0x9C)):  # ticket, then TMD
        f.seek(start)
        f.seek(start + SIG_SIZE[struct.unpack(">I", f.read(4))[0]] + field)
        f.write(version)
