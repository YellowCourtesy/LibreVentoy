#!/usr/bin/env python3
"""Check that a signed PE file is the unsigned one plus a signature.

Usage: same-except-signature.py SIGNED UNSIGNED

A signature changes three things in a 64-bit PE file: the checksum, the entry
of the certificate table in the header, and the table at the end of the file.
Before the table, up to seven zero bytes bring the size to a multiple of eight.
From Microsoft's "PE Format", sections "Optional Header" and "The Attribute
Certificate Table".
"""
import struct
import sys


def split(path):
    with open(path, "rb") as f:
        data = bytearray(f.read())
    optional = struct.unpack_from("<I", data, 0x3C)[0] + 24
    if struct.unpack_from("<H", data, optional)[0] != 0x20B:
        sys.exit(f"{path}: not a 64-bit PE file")
    entry = optional + 112 + 4 * 8
    offset, size = struct.unpack_from("<II", data, entry)
    if size and offset + size != len(data):
        sys.exit(f"{path}: the certificate table is not at the end")
    data[optional + 64:optional + 68] = bytes(4)
    data[entry:entry + 8] = bytes(8)
    return bytes(data[:offset] if size else data), size


signed, size = split(sys.argv[1])
unsigned, no_size = split(sys.argv[2])
if not size or no_size:
    sys.exit("expected a signed and an unsigned file")
if signed != unsigned + bytes(-len(unsigned) % 8):
    sys.exit(f"{sys.argv[1]} is not {sys.argv[2]} with a signature")
print(f"{sys.argv[1]}: same as the build from source, plus {size} bytes of signatures")
