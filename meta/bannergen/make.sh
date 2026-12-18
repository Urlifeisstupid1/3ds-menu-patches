#!/bin/sh
# Rebuilds meta/banner.cgfx (the HOME Menu banner's 3D model) from meta/banner.png and meta/banner3d.py.
# Needs bannertool, Python 3, the .NET 8 SDK and SPICA (see README.md here; SPICA_DIR if not in ./spica).
set -e
cd "$(dirname "$0")/.."
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
bannertool makebanner -i banner.png -a banner.wav -o "$T/flat.bnr" >/dev/null
python3 -c "
import struct, sys
sys.path.insert(0, '../patches')
from ctrfmt import lz11_decompress
b = open(sys.argv[1], 'rb').read()
assert b[:4] == b'CBMD'
o, = struct.unpack_from('<I', b, 8)
open(sys.argv[2], 'wb').write(lz11_decompress(b[o:]))" "$T/flat.bnr" "$T/flat.cgfx"
python3 banner3d.py "$T/layout.txt"
dotnet run --project bannergen -c Release ${SPICA_DIR:+-p:SpicaDir="$SPICA_DIR"} -- "$T/flat.cgfx" "$T/layout.txt" banner.cgfx
echo "wrote meta/banner.cgfx"
