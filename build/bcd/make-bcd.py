#!/usr/bin/env python3
"""Turn a readable boot configuration into the registry file Windows reads.

Usage: make-bcd.py TEXT_FILE OUTPUT_FILE

A BCD store is a registry hive. The layout written here follows
https://github.com/msuhanov/regf/blob/master/Windows%20registry%20file%20format%20specification.md
and was compared with the store that upstream Ventoy shipped. All dates are
fixed, so the same text always gives the same file.
"""
import struct
import sys
import uuid

NONE = 0xFFFFFFFF
STAMP = 0  # no date
REG_SZ, REG_BINARY, REG_DWORD, REG_MULTI_SZ = 1, 3, 4, 7


def text(s):
    return (s + '\0').encode('utf-16-le')


# Device elements. Every number was read from the store upstream shipped.
BOOT = struct.pack('<4I', 5, 0, 0x48, 0) + bytes(0x48 - 16)


def device(words):
    if words == ['boot']:
        return bytes(16) + BOOT
    kind, path, options = words
    if kind != 'ramdisk':
        raise ValueError(kind)
    # The file, on the device that was started from.
    source = struct.pack('<3I', 1, 12 + len(BOOT) + len(text(path)), 5) + BOOT + text(path)
    source = struct.pack('<6I', 3, 0, 0, 20 + len(source), 0, 0) + source
    return uuid.UUID(options).bytes_le + struct.pack('<4I', 0, 1, 16 + len(source), 0) + source


def value(kind, rest):
    words = rest.split()
    if kind == 'string':
        return REG_SZ, text(rest)
    if kind == 'list':
        return REG_MULTI_SZ, b''.join(map(text, words)) + b'\0\0'
    if kind == 'integer':
        return REG_BINARY, struct.pack('<Q', int(rest))
    if kind == 'short':
        size, number = map(int, rest.split(':'))
        return REG_BINARY, number.to_bytes(size, 'little')
    if kind == 'boolean':
        return REG_BINARY, {'true': b'\1', 'false': b'\0'}[rest]
    if kind == 'device':
        return REG_BINARY, device(words)
    raise ValueError(kind)


def read(path):
    """Return the tree of keys: name -> (values, subkeys)."""
    objects = {}
    with open(path, encoding='utf-8') as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            first, kind, rest = (line.split(None, 2) + [''])[:3]
            if first == 'object':
                elements = {}
                objects[str(uuid.UUID(kind)).join('{}')] = ({}, {
                    'Description': ({'Type': (REG_DWORD, struct.pack('<I', int(rest, 16)))}, {}),
                    'Elements': ({}, elements)})
            else:
                if len(first) != 8 or first in elements:
                    raise ValueError(line)
                elements[first] = ({'Element': value(kind, rest)}, {})
    return ({}, {
        'Description': ({'KeyName': (REG_SZ, text('BCD00000001'))}, {}),
        'Objects': ({}, objects)})


class Hive:
    def __init__(self):
        self.data = bytearray(32)  # room for the block header

    def cell(self, content):
        """Add a cell and return its position."""
        at = len(self.data)
        size = (4 + len(content) + 7) & ~7
        self.data += (struct.pack('<i', -size) + content).ljust(size, b'\0')
        return at

    def patch(self, at, offset, number):
        struct.pack_into('<I', self.data, at + 4 + offset, number)

    def security(self):
        # Full access for administrators and the system account, owned by
        # administrators.
        sid = lambda *n: struct.pack('<BB6s%dI' % len(n), 1, len(n), b'\0\0\0\0\0\5', *n)
        admins, system = sid(32, 544), sid(18)
        aces = b''.join(struct.pack('<BBHI', 0, 2, 8 + len(s), 0xF003F) + s for s in (admins, system))
        acl = struct.pack('<BBHHH', 2, 0, 8 + len(aces), 2, 0) + aces
        sd = struct.pack('<BBHIIII', 1, 0, 0x8004, 20 + len(acl), 20 + len(acl) + len(admins), 0, 20)
        sd += acl + admins + system
        self.sk = self.cell(b'sk\0\0' + struct.pack('<4I', 0, 0, 0, len(sd)) + sd)
        self.patch(self.sk, 4, self.sk)
        self.patch(self.sk, 8, self.sk)
        self.keys = 0

    def key(self, name, tree, parent):
        values, subkeys = tree
        self.keys += 1
        flags = 0x20 | (0x0C if parent == NONE else 0)  # ASCII name, root key
        # A child key's position is not known before the parent is written.
        at = self.cell(struct.pack(
            '<2sHQIIIIIIIIIIIIIIIHH', b'nk', flags, STAMP, 0, parent if parent != NONE else 0,
            len(subkeys), 0, NONE, NONE, len(values), NONE, self.sk, NONE,
            max([2 * len(n) for n in subkeys], default=0), 0,
            max([2 * len(n) for n in values], default=0),
            max([len(d) for _, d in values.values()], default=0),
            0, len(name), 0) + name.encode('ascii'))
        if values:
            cells = []
            for n, (kind, d) in values.items():
                if len(d) <= 4:  # stored in place of its position
                    size, where = len(d) | 0x80000000, int.from_bytes(d, 'little')
                else:
                    size, where = len(d), self.cell(d)
                cells.append(self.cell(struct.pack(
                    '<2sHIIIHH', b'vk', len(n), size, where, kind, 1, 0) + n.encode('ascii')))
            self.patch(at, 40, self.cell(struct.pack('<%dI' % len(cells), *cells)))
        if subkeys:
            names = sorted(subkeys, key=str.upper)
            cells = [self.key(n, subkeys[n], at) for n in names]
            self.patch(at, 28, self.cell(struct.pack('<2sH', b'lf', len(cells)) + b''.join(
                struct.pack('<I4s', c, n[:4].encode('ascii')) for c, n in zip(cells, names))))
        return at

    def write(self, tree):
        self.security()
        root = self.key('System', tree, NONE)
        self.patch(self.sk, 12, self.keys)  # number of keys that use it
        used = len(self.data)
        size = (used + 8 + 4095) & ~4095
        self.data += struct.pack('<i', size - used).ljust(size - used, b'\0')
        self.data[:32] = struct.pack('<4sIIQQI', b'hbin', 0, size, 0, STAMP, 0)
        head = struct.pack('<4sIIQ7I', b'regf', 1, 1, STAMP, 1, 3, 0, 1, root, size, 1).ljust(508, b'\0')
        check = 0
        for (n,) in struct.iter_unpack('<I', head):
            check ^= n
        head += struct.pack('<I', {0: 1, NONE: NONE - 1}.get(check, check))
        return head.ljust(4096, b'\0') + bytes(self.data)


if __name__ == '__main__':
    result = Hive().write(read(sys.argv[1]))
    with open(sys.argv[2], 'wb') as out:
        out.write(result)
