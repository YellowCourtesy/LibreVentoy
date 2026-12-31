#!/usr/bin/env python3
"""Write the checksums that a third party copied (mark t) in a short form, for the boot menu.

Usage: iso-copy.py iso_known.txt OUTPUT      build/pack.sh uses it

The output has the name of the source in 64 bytes, filled with zeros, and then the
first 16 bytes of each SHA-256. That is still far too many to find another file
that fits. ventoy_isocheck.c in GRUB2/MOD_SRC reads it. The files that only have
a SHA-1 are left out, because the menu does not calculate one.

build/pack.sh runs it with Python 3.7 (Debian 10, see Dockerfile.pack).

Written by Claude. SPDX-License-Identifier: GPL-3.0-or-later
"""
import re, sys

title, sums = '', {}
for line in open(sys.argv[1], encoding='ascii'):
    if line.startswith('= '):
        title = line[2:].strip()
    elif re.match('[0-9a-f]{64} t ', line):
        sums.setdefault(title, set()).add(bytes.fromhex(line[:32]))
if len(sums) > 1:
    sys.exit('more than one source, the menu can only name one: ' + ', '.join(sums))
with open(sys.argv[2], 'wb') as f:
    for title in sums:
        f.write(title.encode('ascii')[:63].ljust(64, b'\0') + b''.join(sorted(sums[title])))
print('%d checksums from a third party for the boot menu' % sum(map(len, sums.values())))
