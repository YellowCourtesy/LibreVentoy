#!/usr/bin/env python3
"""Tell the second Secure Boot loader which EFI files belong to LibreVentoy.

shim-hashes.py list LIST GRUBX64_REAL.EFI [EFI_FILE...]
    Write the hashes of the files to LIST. This is what has to be signed.
shim-hashes.py signed LIST PROOF FBX64.LST
    Check the proof that LibreVentoy's build made LIST, and write both to
    FBX64.LST. PROOF comes from build/sign-list.py. It can also be an older
    FBX64.LST, because the proof is at its end.
shim-hashes.py unsigned FBX64.EFI LIST
    Write the hashes into FBX64.EFI itself, for a package that is not signed.
shim-hashes.py same FBX64.EFI SHA256_FILE
    Stop if the hash of FBX64.EFI is not the one in SHA256_FILE.

The formats are in VtoyList.h, VtoyCert.h and VtoyShim.c. The check of the
proof is written a second time here, and not taken from VtoyCert.c, so that a
mistake in one of them is noticed.
"""
import hashlib
import os
import re
import sys

TABLE = b"LibreVentoy SHA-256 hash table:\0"
LIST = b"LibreVentoy boot file list 1".ljust(32, b"\0")
ENTRIES = 16
HEADER = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "EDK2", "edk2_mod", "edk2-edk2-stable201911",
                      "MdeModulePkg", "Application", "VtoyShim", "VtoyCert.h")


def read(name):
    with open(name, "rb") as f:
        return f.read()


def write(name, data):
    with open(name, "wb") as f:
        f.write(data)


def read_list(name):
    data = read(name)
    if len(data) != 32 + 32 * ENTRIES or not data.startswith(LIST):
        sys.exit(f"{name} is not a list of boot files")
    return data


def fill(name, mark, content, size):
    """Write content after the mark in a program, where size bytes are zero."""
    data = read(name)
    if data.count(mark) != 1:
        sys.exit(f"{name}: expected one {mark[:-1].decode()} found {data.count(mark)}")
    start = data.index(mark) + len(mark)
    if any(data[start:start + size]) or len(content) != size:
        sys.exit(f"{name}: the place after {mark[:-1].decode()} is not empty")
    write(name, data[:start] + content + data[start + size:])


class Curve:
    """A curve with a = -3 and ECDSA on it (FIPS 186-4). The numbers are from SEC 2, version 2."""

    def __init__(self, oid, digest, p, b, g, n):
        self.oid, self.digest, self.p, self.b, self.g, self.n = bytes.fromhex(oid), digest, p, b, g, n

    def add(self, P, Q):
        p = self.p
        if P is None or Q is None:
            return P or Q
        if P[0] == Q[0]:
            if (P[1] + Q[1]) % p == 0:
                return None
            m = (3 * P[0] * P[0] - 3) * pow(2 * P[1], p - 2, p) % p
        else:
            m = (Q[1] - P[1]) * pow(Q[0] - P[0], p - 2, p) % p
        x = (m * m - P[0] - Q[0]) % p
        return x, (m * (P[0] - x) - P[1]) % p

    def mul(self, k, P):
        Q = None
        while k:
            if k & 1:
                Q = self.add(Q, P)
            P, k = self.add(P, P), k >> 1
        return Q

    def verify(self, key, message, signature):
        size = (self.p.bit_length() + 7) // 8
        x, y = int.from_bytes(key[1:1 + size], "big"), int.from_bytes(key[1 + size:], "big")
        if len(key) != 1 + 2 * size or key[0] != 4 or max(x, y) >= self.p or (y * y - x**3 + 3 * x - self.b) % self.p:
            return False
        body, rest = der(signature, 0x30)
        r, body = der(body, 2)
        s, body = der(body, 2)
        r, s = int.from_bytes(r, "big", signed=True), int.from_bytes(s, "big", signed=True)
        if rest or body or not 0 < r < self.n or not 0 < s < self.n:
            return False
        w = pow(s, self.n - 2, self.n)
        h = int.from_bytes(self.digest(message).digest(), "big")
        P = self.add(self.mul(h * w % self.n, self.g), self.mul(r * w % self.n, (x, y)))
        return P is not None and P[0] % self.n == r


P256 = Curve(
    "06072a8648ce3d020106082a8648ce3d030107", hashlib.sha256,
    0xffffffff00000001000000000000000000000000ffffffffffffffffffffffff,
    0x5ac635d8aa3a93e7b3ebbd55769886bc651d06b0cc53b0f63bce3c3e27d2604b,
    (0x6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296,
     0x4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5),
    0xffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551)
P384 = Curve(
    "06072a8648ce3d020106052b81040022", hashlib.sha384,
    2**384 - 2**128 - 2**96 + 2**32 - 1,
    0xb3312fa7e23ee7e4988e056be3f82d19181d9c6efe8141120314088f5013875ac656398d8a2ed19d2a85c8edd3ec2aef,
    (0xaa87ca22be8b05378eb1c71ef320ad746e1d3b628ba79b9859f741e082542a385502f25dbf55296c3a545e3872760ab7,
     0x3617de4a96262c6f5d9e98bf9292dc29f8f41dbd289a147ce9da3113b5f0b8c00a60b1ce1d7e819d7a431d7c90ea0e5f),
    0xffffffffffffffffffffffffffffffffffffffffffffffffc7634d81f4372ddf581a0db248b0a77aecec196accc52973)
ECDSA_SHA384 = bytes.fromhex("06082a8648ce3d040303")
BASIC_CONSTRAINTS = bytes.fromhex("551d13")
FULCIO = bytes.fromhex("2b0601040183bf3001")


def der(data, tag, whole=False):
    """Take the first DER element. Returns its content and what follows."""
    if len(data) < 2 or data[0] != tag:
        raise ValueError("unexpected DER element")
    size, head = data[1], 2
    if size >= 0x80:
        head += size & 0x7f
        size = int.from_bytes(data[2:head], "big")
        if head not in (3, 4) or size < (0x80 if head == 3 else 0x100):
            raise ValueError("bad DER length")
    if head + size > len(data):
        raise ValueError("DER element is too long")
    return data[0 if whole else head:head + size], data[head + size:]


def certificate(cert, issuer_key, curve):
    """Check who signed a certificate. Returns its key and its extensions."""
    cert, rest = der(cert, 0x30)
    signed, body = der(cert, 0x30, whole=True)
    algorithm, body = der(body, 0x30)
    signature, body = der(body, 3)
    if rest or body or algorithm != ECDSA_SHA384 or signature[:1] != b"\0":
        raise ValueError("unknown kind of certificate")
    if not P384.verify(issuer_key, signed, signature[1:]):
        raise ValueError("a certificate has a wrong signature")
    body = der(signed, 0x30)[0]
    for tag in 0xa0, 2, 0x30, 0x30, 0x30, 0x30:
        body = der(body, tag)[1]
    info, body = der(body, 0x30)
    algorithm, info = der(info, 0x30)
    key, info = der(info, 3)
    if algorithm != curve.oid or key[:1] != b"\0" or info:
        raise ValueError("a certificate has an unknown kind of key")
    items, body = der(der(body, 0xa3)[0], 0x30)
    extensions = {}
    while items:
        one, items = der(items, 0x30)
        oid, one = der(one, 6)
        if one[:1] == b"\1":
            one = der(one, 1)[1]
        if oid in extensions:
            raise ValueError("a certificate has an extension twice")
        extensions[oid] = der(one, 4)[0]
    return key[1:], extensions


def check_proof(message, proof):
    """The same check as VtoyCertCheck() in VtoyCert.c."""
    header = read(HEADER).decode()
    value = dict(re.findall(r'#define VTOY_CERT_(\w+) +"(.*)"', header))
    root = bytes(int(x, 16) for x in re.findall(r"0x(..),", header[header.index("VTOY_CERT_ROOT_KEY"):]))
    pieces = []
    while proof:
        size = int.from_bytes(proof[:2], "big")
        if len(proof) < 2 + size:
            raise ValueError("the proof is too short")
        pieces.append(proof[2:2 + size])
        proof = proof[2 + size:]
    if len(pieces) != 3:
        raise ValueError("the proof does not have three parts")
    signature, leaf, middle = pieces
    key, extensions = certificate(middle, root, P384)
    if not der(extensions[BASIC_CONSTRAINTS], 0x30)[0].startswith(b"\1\1\xff"):
        raise ValueError("the second certificate may not sign others")
    key, extensions = certificate(leaf, key, P256)
    for number, name in (8, "ISSUER"), (9, "WORKFLOW"), (11, "RUNNER"), (15, "REPOSITORY"), (23, "ENVIRONMENT"):
        found = der(extensions.get(FULCIO + bytes([number]), b"\x0c\0"), 0x0c)[0].decode()
        if found != value[name] and not (name == "WORKFLOW" and found.startswith(value[name])):
            raise ValueError(f"{name.lower()} is {found!r} instead of {value[name]!r}")
    if not P256.verify(key, message, signature):
        raise ValueError("the signature does not fit the list")


command, args = sys.argv[1], sys.argv[2:]
if command == "list":
    if not 2 <= len(args) <= ENTRIES + 1:
        sys.exit(f"the list has room for {ENTRIES} files")
    hashes = b"".join(hashlib.sha256(read(name)).digest() for name in args[1:])
    write(args[0], LIST + hashes.ljust(32 * ENTRIES, b"\0"))
elif command == "signed":
    data, proof = read_list(args[0]), read(args[1])
    if proof.startswith(LIST):
        proof = proof[len(data):]
    try:
        check_proof(data, proof)
    except (ValueError, KeyError) as error:
        sys.exit(f"{args[1]} does not prove that LibreVentoy's build made this list: {error}")
    write(args[2], data + proof)
elif command == "unsigned":
    fill(args[0], TABLE, read_list(args[1])[32:], 32 * ENTRIES)
elif command == "same":
    found, expected = hashlib.sha256(read(args[0])).hexdigest(), read(args[1]).decode().split()[0]
    if found != expected:
        sys.exit(f"The hash of {args[0]} is {found}, and the one in {args[1]} is {expected}.\n"
                 "If you put in the new one, everybody has to accept this file again. See SecureBoot.md.")
else:
    sys.exit(__doc__)
