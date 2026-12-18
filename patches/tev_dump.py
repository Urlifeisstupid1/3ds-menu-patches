# Prints a BCLYT layout's materials with their TEV stages (layout as in Every File Explorer's mat1.cs).
# python3 patches/tev_dump.py <romfs>/hud_LZ.bin [material ...]
import sys, struct
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ctrfmt import lz11_decompress, darc_files
arc = lz11_decompress(open(sys.argv[1], 'rb').read())
o, n = darc_files(arc)['./blyt/HudMenu_00.bclyt']
L = arc[o:o + n]; want = sys.argv[2:]
SRC = ['Tex0','Tex1','Tex2','Tex3','Const','Primary','Prev','Register']
COP = ['rgb','1-rgb','a','1-a','rrr','1-rrr','ggg','1-ggg','bbb','1-bbb']
AOP = ['a','1-a','r','1-r','g','1-g','b','1-b']
MODE = ['Replace','Modulate','Add','AddSigned','Interpolate','Subtract','AddMult','MultAdd','Overlay','Indirect','BlendInd','EachInd']
hs, = struct.unpack_from('<H', L, 6); pos = hs; txl = []
while pos < len(L):
    mg = L[pos:pos+4]; sz, = struct.unpack_from('<I', L, pos+4)
    if mg == b'txl1':
        cnt, = struct.unpack_from('<I', L, pos+8); base = pos + 12
        for i in range(cnt):
            o, = struct.unpack_from('<I', L, base+4*i); txl.append(L[base+o:].split(b'\0')[0].decode())
    if mg == b'mat1':
        cnt, = struct.unpack_from('<I', L, pos+8)
        for o in struct.unpack_from('<%dI' % cnt, L, pos+12):
            m = pos + o; name = L[m:m+20].split(b'\0')[0].decode()
            if want and name not in want: continue
            cols = [L[m+20+4*i:m+24+4*i].hex() for i in range(7)]
            fl, = struct.unpack_from('<I', L, m+0x30); p = m + 0x34
            print(name, 'flags', hex(fl), 'buffer', cols[0], 'konst', cols[1:])
            for i in range(fl & 3):
                t, a, b = struct.unpack_from('<HBB', L, p); p += 4
                print('  texmap', i, txl[t], 'wrap/filter', hex(a), hex(b))
            for i in range((fl >> 2) & 3):
                print('  texmtx', i, [round(v, 3) for v in struct.unpack_from('<5f', L, p)]); p += 20
            for i in range((fl >> 4) & 3):
                print('  texgen', i, L[p:p+4].hex()); p += 4
            for i in range((fl >> 6) & 7):
                c, a, k = struct.unpack_from('<III', L, p); p += 12
                cs = [SRC[(c >> 4*j) & 15] for j in range(3)]; co = [COP[(c >> 12+4*j) & 15] for j in range(3)]
                as_ = [SRC[(a >> 4*j) & 15] for j in range(3)]; ao = [AOP[(a >> 12+4*j) & 15] for j in range(3)]
                print('  tev', i, 'C:', MODE[(c >> 24) & 15], 'x%d' % (1 << ((c >> 28) & 3)), list(zip(cs, co)),
                      '| A:', MODE[(a >> 24) & 15], 'x%d' % (1 << ((a >> 28) & 3)), list(zip(as_, ao)), '| konst', hex(k))
            if fl >> 9 & 1: print('  alphatest', L[p:p+8].hex()); p += 8
            if fl >> 10 & 1: print('  blend', L[p:p+4].hex()); p += 4
            if fl >> 12 & 1: print('  alphablend', L[p:p+4].hex()); p += 4
    if sz == 0: break
    pos += sz
