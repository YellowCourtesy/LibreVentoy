#!/usr/bin/env python3
"""Write the SHA-256 of Ventoy's own EFI files into the second Secure Boot loader.

Usage: shim-hashes.py FBX64.EFI GRUBX64_REAL.EFI [EFI_FILE...]

The table is gVtoyHashTable in VtoyShim.c. In the package fbx64.efi is the only
file a user has to accept in the firmware, so it has to know all the others.
"""
import hashlib
import sys

MARK = b"LibreVentoy SHA-256 hash table:\0"
ENTRIES = 16

target, files = sys.argv[1], sys.argv[2:]
if not 1 <= len(files) <= ENTRIES:
    sys.exit(f"the table has room for {ENTRIES} files")
with open(target, "rb") as f:
    data = f.read()
if data.count(MARK) != 1:
    sys.exit(f"{target}: expected one hash table, found {data.count(MARK)}")
start = data.index(MARK) + len(MARK)
if any(data[start:start + 32 * ENTRIES]):
    sys.exit(f"{target}: the hash table is not empty")
table = b""
for name in files:
    with open(name, "rb") as f:
        table += hashlib.sha256(f.read()).digest()
with open(target, "wb") as f:
    f.write(data[:start] + table + data[start + len(table):])
