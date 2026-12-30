#!/usr/bin/env python3
"""Usage: plt32-to-pc32.py MODULE.ko

Newer assemblers mark calls in x86-64 modules as R_X86_64_PLT32. Kernels before
4.16 refuse to load that ("Unknown rela relocation: 4"). Inside the kernel it
means the same as R_X86_64_PC32, see Linux commit b21ebf2fb4cd ("x86: Treat
R_X86_64_PLT32 as R_X86_64_PC32"), so the type is changed in the file.
"""
import struct
import sys

# from /usr/include/elf.h
SHT_RELA, EM_X86_64, R_X86_64_PC32, R_X86_64_PLT32 = 4, 62, 2, 4

with open(sys.argv[1], 'r+b') as f:
    data = bytearray(f.read())
    if data[:6] != b'\x7fELF\x02\x01' or struct.unpack_from('<H', data, 18)[0] != EM_X86_64:
        sys.exit(f'{sys.argv[1]}: not an x86-64 module')
    table, = struct.unpack_from('<Q', data, 40)
    size, count = struct.unpack_from('<HH', data, 58)
    for i in range(count):
        section = table + i * size
        if struct.unpack_from('<I', data, section + 4)[0] != SHT_RELA:
            continue
        start, length = struct.unpack_from('<QQ', data, section + 24)
        # An entry is offset (8), type (4), symbol (4), addend (8).
        for entry in range(start, start + length, 24):
            if struct.unpack_from('<I', data, entry + 8)[0] == R_X86_64_PLT32:
                struct.pack_into('<I', data, entry + 8, R_X86_64_PC32)
    f.seek(0)
    f.write(data)
