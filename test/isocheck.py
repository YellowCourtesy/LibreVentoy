#!/usr/bin/env python3
"""Test "vtoycli isocheck" with good, changed and damaged ISO files.

Usage: test/isocheck.py VTOYCLI [NUMBER_OF_RANDOM_TESTS]

Makes small ISO files in memory (/dev/shm). Needs xorriso and mksquashfs, and
no root.
"""
import hashlib, os, random, shutil, subprocess, sys, tempfile

vtoycli = os.path.abspath(sys.argv[1])
rounds = int(sys.argv[2]) if len(sys.argv) > 2 else 200
work = tempfile.TemporaryDirectory(dir='/dev/shm')
stick = work.name + '/stick'
SUMS = stick + '/ventoy/iso_checksums.sha256'
failed = 0


def run(*command):
    subprocess.run(command, check=True, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def make_iso(name, files, *options):
    """files: path in the ISO -> content"""
    tree = f'{work.name}/tree'
    shutil.rmtree(tree, ignore_errors=True)
    for path, data in files.items():
        os.makedirs(os.path.dirname(f'{tree}/{path}'), exist_ok=True)
        open(f'{tree}/{path}', 'wb').write(data)
    run('xorriso', '-as', 'mkisofs', '-o', f'{work.name}/{name}', *options, tree)
    return bytearray(open(f'{work.name}/{name}', 'rb').read())


def make_squashfs(compressor):
    tree, out = f'{work.name}/root', f'{work.name}/squashfs.img'
    shutil.rmtree(tree, ignore_errors=True)
    rng = random.Random(1)
    for i in range(400):
        os.makedirs(f'{tree}/folder{i % 20}', exist_ok=True)
        open(f'{tree}/folder{i % 20}/file{i}', 'wb').write(rng.randbytes(rng.randrange(20000)))
    run('mksquashfs', tree, out, '-noappend', '-comp', compressor)
    return open(out, 'rb').read()


def implant(d):
    """The checksum that implantisomd5 of isomd5sum writes, which Fedora's ISO files have."""
    skip = 15
    d[32768 + 883:32768 + 883 + 512] = b' ' * 512
    text = f'ISO MD5SUM = {hashlib.md5(d[:-skip * 2048]).hexdigest()};SKIPSECTORS = {skip};'.encode()
    d[32768 + 883:32768 + 883 + len(text)] = text
    return d


def check(mode='full'):
    r = subprocess.run([vtoycli, 'isocheck', mode, stick], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout + r.stderr


def fill(files):
    shutil.rmtree(stick, ignore_errors=True)
    os.mkdir(stick)
    for path, data in files.items():
        os.makedirs(os.path.dirname(f'{stick}/{path}'), exist_ok=True)
        open(f'{stick}/{path}', 'wb').write(data)


def expect(name, files, code, *texts, mode='full', without=()):
    """files: what is on the stick, or None to leave it as it is."""
    global failed
    if files is not None:
        fill(files)
    rc, out = check(mode)
    ok = rc == code and all(t in out for t in texts) and not any(t in out for t in without)
    print('ok    ' if ok else 'FAILED', f'{name} ({mode})')
    if not ok:
        failed += 1
        print(f'exit code {rc}, expected {code} with {texts} and without {without}\n{out}')


def flip(d, at):
    d = bytearray(d)
    d[at] ^= 0x55
    return d


sha = lambda d: hashlib.sha256(d).hexdigest()
noise = random.Random(2)
big = noise.randbytes(3 << 20)
squash = make_squashfs('xz')
live = make_iso('live.iso', {'LiveOS/squashfs.img': squash, 'boot/kernel': noise.randbytes(50000)}, '-iso-level', '3', '-R')
debian = make_iso('debian.iso', {
    'install/big.deb': big,
    'install/small': b'small',
    'md5sum.txt': f'{hashlib.md5(big).hexdigest()}  ./install/big.deb\n{hashlib.md5(b"small").hexdigest()}  ./install/small\n'.encode()}, '-R')
fedora = implant(make_iso('fedora.iso', {'data': big}, '-R'))
in_live, in_debian, in_fedora = live.index(squash), debian.index(big), fedora.index(big)
end = in_live + len(squash)

# Good ones
good = {'live.iso': live, 'folder/debian.iso': debian, 'folder/deep er/FEDORA.ISO': fedora}
FINE = 'No damage was found in your ISO files.'
expect('three good ISO files', good, 0, FINE, 'live.iso', 'folder/debian.iso', 'folder/deep er/FEDORA.ISO', mode='quick', without=['SHA-256: '])
if os.path.exists(SUMS):
    failed += 1
    print('FAILED the quick check wrote to the stick')
expect('three good ISO files', None, 0, FINE, sha(live), sha(debian), sha(fedora), 'The checksums inside the ISO fit.',
       without=['the same as at the last'])
expect('the same again', None, 0, FINE, 'It is the same as at the last full check.')
if subprocess.run(['sha256sum', '-c', '--quiet', 'ventoy/iso_checksums.sha256'], cwd=stick).returncode:
    failed += 1
    print('FAILED sha256sum does not accept the saved checksums')

# Hashes at the borders of their blocks
for extra in (0, 1, 55, 56, 63, 64, 65, 2047, 2048, 4095, (1 << 20) - 1):
    d = live + noise.randbytes(extra)
    expect(f'{extra} more bytes at the end', {'a.iso': d}, 0, FINE, sha(d))

# Changed since the last full check, with the same size and time
path = stick + '/a.iso'
fill({'a.iso': fedora[:32768 + 883] + b' ' * 512 + fedora[32768 + 883 + 512:]})
check()
stat, saved = os.stat(path), open(SUMS).read()
d = flip(open(path, 'rb').read(), in_fedora + 12345)
open(path, 'wb').write(d)
os.utime(path, ns=(stat.st_atime_ns, stat.st_mtime_ns))
expect('changed file with the same time', None, 1, 'CHANGED since', sha(d))
expect('changed file, second time', None, 1, 'CHANGED since')
if open(SUMS).read() != saved:
    failed += 1
    print('FAILED the checksum of a changed file replaced the good one')
os.utime(path, (stat.st_atime, stat.st_mtime + 100000))
expect('replaced file with another time', None, 0, FINE, without=['the same as at the last'])

# Damaged
for mode in ('quick', 'full'):
    BAD = 'Some of your ISO files are damaged'
    expect('cut off', {'a.iso': live[:-(400 << 10)]}, 1, BAD, 'DAMAGED: a.iso', 'shorter', mode=mode)
    expect('almost empty', {'a.iso': live[:5000]}, 1, BAD, 'shorter', mode=mode)
    expect('empty', {'a.iso': b''}, 1, BAD, 'shorter', mode=mode)
    d = bytearray(live)
    d[end - 8192:end] = bytes(8192)     # the last 4 KB can be padding
    expect('end of the squashfs is empty', {'a.iso': d}, 1, BAD, 'system image inside it is damaged: LiveOS/squashfs.img', mode=mode)
    d = bytearray(live)
    d[in_live:in_live + 4096] = bytes(4096)
    expect('start of the squashfs is empty', {'a.iso': d}, 1, BAD, 'LiveOS/squashfs.img', mode=mode)
    expect('one bad, one good', {'a.iso': d, 'b.iso': debian}, 1, BAD, 'DAMAGED: a.iso', 'No damage found: b.iso', mode=mode)
expect('one byte, implanted MD5', {'a.iso': flip(fedora, in_fedora + 999)}, 1, 'A checksum inside the ISO does not fit')
expect('one byte, md5sum.txt', {'a.iso': flip(debian, in_debian + 999)}, 1, 'does not fit: install/big.deb')

if os.geteuid() != 0:       # root can read it anyway
    fill({'a.iso': live, 'b.iso': debian})
    os.chmod(stick + '/a.iso', 0)
    expect('unreadable', None, 1, 'UNABLE TO READ: a.iso', 'No damage found: b.iso', without=['DAMAGED'])

# Other things
expect('no ISO files', {'a.txt': b'x'}, 2, 'There are no ISO files')
expect('not an ISO', {'a.iso': big}, 0, 'Not a kind of ISO that can be checked: a.iso')
expect('letters from other languages', {'\u00fc\u4e2d "<b>&.iso': live}, 0, FINE, '?? ??b??.iso')
fill({'a.iso': live})
os.mkdir(work.name + '/outside')
os.symlink(work.name + '/outside', stick + '/ventoy')
expect('the folder is a link', None, 0, 'could not be saved')
if os.listdir(work.name + '/outside'):
    failed += 1
    print('FAILED it wrote through a link')
open(work.name + '/outside/b.iso', 'wb').write(b'x')
os.symlink(work.name + '/outside/b.iso', stick + '/b.iso')
expect('an ISO file that is a link', None, 0, FINE, without=['b.iso'])

# Random damage where the structure is. It may not crash or hang, whatever it finds.
crashed = 0
for i in range(rounds):
    rng = random.Random(i)
    d = bytearray(rng.choice((live, debian, fedora)))
    places = [(32768, 40960), (32768, 80000)] + ([(end - 8192, end), (in_live, in_live + 96)] if d == live else [])
    for _ in range(rng.choice((1, 3, 20))):
        a, b = rng.choice(places)
        d[rng.randrange(a, b)] = rng.choice((0, 1, 0x7f, 0x80, 0xff, rng.randrange(256)))
    fill({'a.iso': d})
    rc, out = check(rng.choice(('quick', 'full')))
    if rc not in (0, 1, 2) or 'ISO files' not in out:
        crashed += 1
        print(f'FAILED random test {i}: exit code {rc}\n{out}')
print(f'{rounds - crashed} of {rounds} random tests ok')
sys.exit(1 if failed or crashed else 0)
