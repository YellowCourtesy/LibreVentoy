#!/usr/bin/env python3
"""Write the RSA and Ed25519 keys of build/iso-keys as text, for "Check ISOs" in the installers.

Usage: iso-keys.py OUTPUT

The installers check the signature of a checksum file next to an ISO, or of the
ISO file itself, with them, see StickCheck/pgpcheck.c. The keys in iso-files are
those that only sign ISO files, so that iso-hashes.py does not try them. "= DISTRIBUTION" is in front of its keys, and each
one is "KEYID EXPONENT MODULUS" in hex. Ed25519 keys have the exponent 0. Keys
that were revoked, that cannot sign, or RSA keys with less than 2048 or more than
4096 bits are left out. Expired ones
stay, because old ISO files were signed with them.

Written by Claude. SPDX-License-Identifier: GPL-3.0-or-later
"""
import hashlib, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))


def packets(data):
    """The (tag, content) of an OpenPGP file, RFC 4880 chapter 4.2."""
    at = 0
    while at < len(data):
        head = data[at]
        at += 1
        if not head & 0x80:
            sys.exit('not an OpenPGP file')
        if head & 0x40:
            tag, first = head & 0x3f, data[at]
            at += 1
            if first < 192:
                size = first
            elif first < 224:
                size = ((first - 192) << 8) + data[at] + 192
                at += 1
            elif first == 255:
                size = int.from_bytes(data[at:at + 4], 'big')
                at += 4
            else:
                sys.exit('a packet in parts is not supported')
        else:
            tag, kind = head >> 2 & 15, head & 3
            if kind == 3:
                sys.exit('a packet without a length is not supported')
            size = int.from_bytes(data[at:at + (1 << kind)], 'big')
            at += 1 << kind
        yield tag, data[at:at + size]
        at += size


def number(data, at):
    size = (int.from_bytes(data[at:at + 2], 'big') + 7) // 8
    return int.from_bytes(data[at + 2:at + 2 + size], 'big'), at + 2 + size


def flags(data):
    """The key flags (subpacket 27) in the hashed part of a version 4 signature, or 0. RFC 4880 chapter 5.2.3."""
    at, end = 6, 6 + int.from_bytes(data[4:6], 'big')
    while at < end:
        size, at = data[at], at + 1
        if size == 255:
            size, at = int.from_bytes(data[at:at + 4], 'big'), at + 4
        elif size >= 192:
            size, at = ((size - 192) << 8) + data[at] + 192, at + 1
        if data[at] & 0x7f == 27:
            return data[at + 1]
        at += size
    return 0


def keys(path):
    """The files in iso-keys were checked by hand, so the signatures between their keys are not verified again."""
    found, main, key, sub = {}, False, None, False
    for tag, data in packets(open(path, 'rb').read()):
        if tag in (6, 14):
            key, sub = None, tag == 14
            main = main if sub else True        # False once the main key is revoked
            # version 4, algorithm 1 or 3 (RSA), or 22 with the curve Ed25519 (RFC 9580 chapter 9.2)
            if data[0] != 4 or data[5] not in (1, 3, 22):
                continue
            if data[5] == 22:
                if data[6:16] != bytes.fromhex('092b06010401da470f01'):
                    continue
                n, at = number(data, 16)
                if n >> 256 != 0x40:
                    continue
                line = '00000000 %064x' % (n & (1 << 256) - 1)
            else:
                n, at = number(data, 6)
                e, at = number(data, at)
                line = '%08x %x' % (e, n) if 2048 <= n.bit_length() <= 4096 and n.bit_length() % 32 == 0 and e < 1 << 32 else None
            # The ID is the end of the SHA-1 of the packet, RFC 4880 chapter 12.2.
            key = hashlib.sha1(b'\x99' + len(data).to_bytes(2, 'big') + data).hexdigest()[-16:].upper()
            if main and not sub and line:
                found[key] = key + ' ' + line
        elif tag == 2 and data[0] == 4:
            kind = data[1]
            if kind == 0x20:                    # the main key is revoked, and so is all below it
                found.pop(key, None)
                main = False
            elif 0x10 <= kind <= 0x13 and not sub and flags(data) and not flags(data) & 2:
                found.pop(key, None)            # it only signs other keys
            elif kind == 0x28:                  # this subkey is revoked
                found.pop(key, None)
                key = None
            elif kind == 0x18 and main and sub and key and flags(data) & 2 and line:
                found[key] = key + ' ' + line
    return list(found.values())


def main():
    names = {}
    for line in open(os.path.join(HERE, 'iso-sources.tsv'), encoding='utf-8'):
        if line.strip() and not line.startswith('#'):
            name, key = line.split('\t')[:2]
            names.setdefault(key, name)
    out = ['# Keys with which distributions sign the checksums of their ISO files. Made by build/iso-keys.py.\n']
    for f in sorted(os.listdir(os.path.join(HERE, 'iso-keys'))) + sorted(os.path.join('iso-files', f) for f in os.listdir(os.path.join(HERE, 'iso-keys', 'iso-files'))):
        found = sorted(set(keys(os.path.join(HERE, 'iso-keys', f)))) if f.endswith('.gpg') else []
        print('%-26s %2d keys' % (f, len(found)))
        if found:
            out += ['= %s\n' % names.get(os.path.basename(f)[:-4], os.path.basename(f)[:-4])] + [k + '\n' for k in found]
    if len(out) < 10:
        sys.exit('almost no keys found')
    open(sys.argv[1], 'w', encoding='ascii', newline='\n').writelines(out)


if __name__ == '__main__':
    main()
