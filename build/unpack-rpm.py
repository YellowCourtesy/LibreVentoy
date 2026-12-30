#!/usr/bin/env python3
"""Usage: unpack-rpm.py PACKAGE.src.rpm

Unpack the files of a source package into the current folder. The build
environment has neither rpm nor cpio.
"""
import gzip
import os
import struct
import sys

with open(sys.argv[1], 'rb') as f:
    package = f.read()


def end_of_header(start):
    # rpm.org, "Package format": magic, entry count, size of the data
    if package[start:start + 3] != b'\x8e\xad\xe8':
        sys.exit(f'{sys.argv[1]}: no header at {start}')
    entries, size = struct.unpack_from('>II', package, start + 8)
    return start + 16 + 16 * entries + size


# The 96-byte lead, the signature padded to 8 bytes, the header, the files.
signature_end = end_of_header(96)
archive = gzip.decompress(package[end_of_header((signature_end + 7) // 8 * 8):])

# man 5 cpio, "New ASCII Format": 13 numbers of 8 hexadecimal digits
position = 0
while True:
    if archive[position:position + 6] != b'070701':
        sys.exit(f'{sys.argv[1]}: no file at {position}')
    fields = [int(archive[position + 6 + i * 8:position + 14 + i * 8], 16) for i in range(13)]
    size, name_size = fields[6], fields[11]
    name = archive[position + 110:position + 110 + name_size - 1].decode()
    start = (position + 110 + name_size + 3) // 4 * 4
    if name == 'TRAILER!!!':
        break
    with open(os.path.basename(name), 'wb') as f:
        f.write(archive[start:start + size])
    position = (start + size + 3) // 4 * 4
