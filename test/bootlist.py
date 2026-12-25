#!/usr/bin/env python3
"""Test the check of the signed list of boot files, see SecureBoot.md.

Usage: bootlist.py BEARSSL_TAR_GZ [N]

Makes certificates like Sigstore's with an own main key, good ones and wrong
ones, and gives them to the code of the Secure Boot loader and to
build/shim-hashes.py. Both must accept and refuse the same. Also changes N
random bytes of a good list, one at a time, and every one must be refused.
Needs gcc and openssl 3.
"""
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

archive, rounds = os.path.abspath(sys.argv[1]), int(sys.argv[2]) if len(sys.argv) > 2 else 200
repo = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
module = "EDK2/edk2_mod/edk2-edk2-stable201911/MdeModulePkg/Application/VtoyShim"
temp = tempfile.TemporaryDirectory()
work = temp.name
P256 = bytes.fromhex("06072a8648ce3d020106082a8648ce3d030107")
P384 = bytes.fromhex("06072a8648ce3d020106052b81040022")
SHA384 = bytes.fromhex("06082a8648ce3d040303")
SHA256 = bytes.fromhex("06082a8648ce3d040302")


def run(*args, data=None):
    return subprocess.run(args, input=data, stdout=subprocess.PIPE, check=True).stdout


def el(tag, *content):
    body = b"".join(content)
    size = len(body)
    head = bytes([size]) if size < 128 else bytes([129, size]) if size < 256 else b"\x82" + size.to_bytes(2, "big")
    return bytes([tag]) + head + body


class Key:
    count = 0

    def __init__(self, curve):
        Key.count += 1
        self.file, self.curve = f"{work}/key{Key.count}", {"P-256": P256, "P-384": P384}[curve]
        run("openssl", "genpkey", "-algorithm", "EC", "-pkeyopt", f"ec_paramgen_curve:{curve}", "-out", self.file)
        der = run("openssl", "pkey", "-in", self.file, "-pubout", "-outform", "der")
        self.point = der[-(97 if curve == "P-384" else 65):]

    def sign(self, data, digest):
        return run("openssl", "dgst", "-" + digest, "-sign", self.file, data=data)


def ext(oid, value, critical=False):
    return el(0x30, el(6, bytes.fromhex(oid)), el(1, b"\xff") if critical else b"", el(4, value))


def text(number, value):
    return ext("2b0601040183bf3001%02x" % number, el(0x0c, value.encode()))


def cert(key, issuer, extensions, algorithm=SHA384, digest="sha384"):
    name = el(0x30, el(0x31, el(0x30, el(6, b"\x55\x04\x03"), el(0x0c, b"test"))))
    dates = el(0x30, el(0x17, b"261225000000Z"), el(0x17, b"261225001000Z"))
    tbs = el(0x30, el(0xa0, el(2, b"\2")), el(2, b"\1"), el(0x30, algorithm), name, dates, name,
             el(0x30, el(0x30, key.curve), el(3, b"\0", key.point)), el(0xa3, el(0x30, *extensions)))
    return el(0x30, tbs, el(0x30, algorithm), el(3, b"\0", issuer.sign(tbs, digest)))


def proof(*parts):
    return b"".join(len(p).to_bytes(2, "big") + p for p in parts)


# The code with the main key of this test instead of Sigstore's.
root, middle_key, leaf_key, other, other384 = Key("P-384"), Key("P-384"), Key("P-256"), Key("P-256"), Key("P-384")
os.makedirs(f"{work}/{module}")
os.makedirs(f"{work}/build")
shutil.copy(f"{repo}/build/shim-hashes.py", f"{work}/build")
for name in "VtoyCert.c", "VtoyCert.h":
    shutil.copy(f"{repo}/{module}/{name}", f"{work}/{module}")
with open(f"{work}/{module}/VtoyCert.h") as f:
    header = f.read()
value = dict(re.findall(r'#define VTOY_CERT_(\w+) +"(.*)"', header))
array = ", ".join("0x%02x" % b for b in root.point) + ","
header, changes = re.subn(r"(#define VTOY_CERT_ROOT_KEY \{).*?\n\}", lambda m: m[1] + array + "}", header, flags=re.S)
assert changes == 1
with open(f"{work}/{module}/VtoyCert.h", "w") as f:
    f.write(header)
os.mkdir(f"{work}/bearssl")
run("tar", "xzf", archive, "-C", f"{work}/bearssl", "--strip-components=1")
with open(f"{repo}/{module}/VtoyShim.inf") as f:
    names = re.findall(r"^ +([a-z0-9_]+\.c)\s*$", f.read(), re.M)
sources = []
for name in names:
    for folder in "ec", "hash", "int", "codec":
        if os.path.exists(f"{work}/bearssl/src/{folder}/{name}"):
            sources.append(f"{work}/bearssl/src/{folder}/{name}")
run("gcc", "-O2", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-Wall", "-Wextra",
    f"-I{work}/{module}", f"-I{work}/bearssl/src", f"-I{work}/bearssl/inc", "-o", f"{work}/bootlist",
    f"{repo}/test/bootlist.c", f"{work}/{module}/VtoyCert.c", *sources)

message = b"LibreVentoy boot file list 1".ljust(32, b"\0") + bytes(range(256)) * 2
ca = ext("551d13", el(0x30, el(1, b"\xff"), el(2, b"\0")), True)
good = {8: value["ISSUER"], 9: value["WORKFLOW"] + "Testing", 11: value["RUNNER"], 15: value["REPOSITORY"],
        23: value["ENVIRONMENT"], 24: "repo:x:environment:signing"}


def leaf(key=leaf_key, issuer=middle_key, extra=(), **options):
    claims = {**good, **options.pop("claims", {})}
    return cert(key, issuer, [text(n, v) for n, v in claims.items() if v is not None] + list(extra), **options)


middle = cert(middle_key, root, [ca])
signature = leaf_key.sign(message, "sha256")
normal = leaf()
wrong = {
    "issuer": {8: "https://gitlab.com"},
    "longer issuer": {8: value["ISSUER"] + ".example.com"},
    "other repository in the workflow": {9: value["WORKFLOW"].replace("LibreVentoy", "Other") + "Testing"},
    "other workflow": {9: value["WORKFLOW"].replace("ci.yml", "other.yml") + "Testing"},
    "a tag instead of a branch": {9: value["WORKFLOW"].replace("refs/heads/", "refs/tags/1")},
    "own computer": {11: "self-hosted"},
    "other repository": {15: "1"},
    "longer repository number": {15: value["REPOSITORY"] + "0"},
    "shorter repository number": {15: value["REPOSITORY"][:-1]},
    "no approval step": {23: None},
    "other approval step": {23: "test"},
    "empty approval step": {23: ""},
}
cases = [
    ("good", 0, message, proof(signature, normal, middle)),
    ("good, other branch", 0, message, proof(signature, leaf(claims={9: value["WORKFLOW"] + "master"}), middle)),
    ("other list", 11, message[:-1] + b"x", proof(signature, normal, middle)),
    ("signed with another key", 11, message, proof(other.sign(message, "sha256"), normal, middle)),
    ("signature zero", 11, message, proof(el(0x30, el(2, b"\0"), el(2, b"\0")), normal, middle)),
    ("certificate from somebody else", 4, message, proof(signature, leaf(issuer=other384), middle)),
    ("middle certificate from somebody else", 2, message, proof(signature, normal, cert(middle_key, other384, [ca]))),
    ("middle certificate may not sign", 3, message, proof(signature, normal, cert(middle_key, root, []))),
    ("middle certificate says it may not sign", 3, message,
     proof(signature, normal, cert(middle_key, root, [ext("551d13", el(0x30))]))),
    ("build certificate used to sign another", 2, message,
     proof(signature, leaf(issuer=other384), leaf(key=other384))),
    ("build certificate with another kind of key", 5, message, proof(signature, leaf(key=other384), middle)),
    ("extension twice", 9, message, proof(signature, leaf(extra=[text(15, value["REPOSITORY"])]), middle)),
    ("SHA-256 in the certificate", 4, message, proof(signature, leaf(algorithm=SHA256, digest="sha256"), middle)),
    ("nothing", 1, message, b""),
    ("only the signature", 1, message, proof(signature)),
    ("more at the end", 1, message, proof(signature, normal, middle) + b"\0"),
    ("a fourth part", 1, message, proof(signature, normal, middle, middle)),
    ("certificates in the wrong order", 2, message, proof(signature, middle, normal)),
]
numbers = {8: 6, 9: 7, 11: 8, 15: 9, 23: 10}
cases += [(name, numbers[next(iter(c))], message, proof(signature, leaf(claims=c), middle)) for name, c in wrong.items()]

seed = random.randrange(2**32)
random.seed(seed)
data = message + cases[0][3]
for _ in range(rounds):
    i = random.randrange(len(message), len(data))
    changed = data[:i] + bytes([data[i] ^ random.randrange(1, 256)]) + data[i + 1:]
    cases.append((f"byte {i} changed", None, message, changed[len(message):]))
for _ in range(rounds // 10):
    i = random.randrange(len(message), len(data))
    cases.append((f"only {i} bytes", None, message, data[len(message):i]))

files = []
for i, (name, code, m, p) in enumerate(cases):
    files.append(f"{work}/case{i}")
    with open(files[-1], "wb") as f:
        f.write(m + p)
loader = [int(line) for line in run(f"{work}/bootlist", *files).split()]
assert len(loader) == len(cases)


def pack_check(i):
    with open(f"{work}/list{i}", "wb") as f:
        f.write(cases[i][2])
    return subprocess.run([sys.executable, f"{work}/build/shim-hashes.py", "signed", f"{work}/list{i}", files[i],
                           f"{work}/fbx64.lst{i}"], capture_output=True, text=True)


with ThreadPoolExecutor(os.cpu_count()) as pool:
    results = list(pool.map(pack_check, range(len(cases))))
failed = 0
for i, ((name, code, m, p), r) in enumerate(zip(cases, results)):
    fine = (r.returncode == 0) == (loader[i] == 0) and "Traceback" not in r.stderr
    fine = fine and (loader[i] == code if code is not None else loader[i] != 0)
    failed += not fine
    if code is not None or not fine:
        print("ok    " if fine else "FAILED", name, "-", loader[i], r.stderr.strip().split(": ")[-1])
print(f"{rounds} changed bytes and {rounds // 10} shortened lists, seed {seed}")
print("all as expected" if not failed else f"{failed} FAILED")
sys.exit(failed != 0)
