#!/usr/bin/env python3
"""Write a .def file listing a PE DLL's exports, so an import library for
another processor can be made from it (x64 programs link against RibOS's
ARM64 DLLs this way):

    tools/pe_exports.py kernel32.dll kernel32.def"""
import struct
import sys

data = open(sys.argv[1], 'rb').read()
pe = struct.unpack_from('<I', data, 0x3C)[0]
nsect = struct.unpack_from('<H', data, pe + 6)[0]
optsize = struct.unpack_from('<H', data, pe + 20)[0]
opt = pe + 24
export_rva = struct.unpack_from('<I', data, opt + 112)[0]
sections = []
for i in range(nsect):
    s = opt + optsize + 40 * i
    vsize, va, rawsize, raw = struct.unpack_from('<IIII', data, s + 8)
    sections.append((va, max(vsize, rawsize), raw))


def off(rva):
    for va, size, raw in sections:
        if va <= rva < va + size:
            return raw + rva - va
    raise ValueError('rva %x' % rva)


names = []
if export_rva:
    e = off(export_rva)
    dll_name_rva, = struct.unpack_from('<I', data, e + 12)
    count, = struct.unpack_from('<I', data, e + 24)
    names_rva, = struct.unpack_from('<I', data, e + 32)
    for i in range(count):
        nrva, = struct.unpack_from('<I', data, off(names_rva) + 4 * i)
        o = off(nrva)
        names.append(data[o:data.index(b'\0', o)].decode())
lib = sys.argv[1].replace('\\', '/').split('/')[-1]
with open(sys.argv[2], 'w') as f:
    f.write('LIBRARY %s\nEXPORTS\n' % lib)
    for n in names:
        f.write('    %s\n' % n)
