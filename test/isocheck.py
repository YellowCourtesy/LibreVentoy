#!/usr/bin/env python3
"""Test "vtoycli isocheck" with good, changed and damaged ISO files.

Usage: test/isocheck.py VTOYCLI [NUMBER_OF_RANDOM_TESTS]

Makes small ISO files in memory (/dev/shm). Needs xorriso, mksquashfs and gpg,
and no root.
"""
import hashlib, importlib.util, os, random, shutil, subprocess, sys, tempfile

sys.dont_write_bytecode = True      # it loads build/iso-keys.py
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
    r = subprocess.run([vtoycli, 'isocheck', mode, stick], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60, cwd=work.name)
    return r.returncode, r.stdout + r.stderr


def fill(files):
    shutil.rmtree(stick, ignore_errors=True)
    os.mkdir(stick)
    for path, data in files.items():
        os.makedirs(os.path.dirname(f'{stick}/{path}'), exist_ok=True)
        open(f'{stick}/{path}', 'wb').write(data.encode() if isinstance(data, str) else data)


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

# The checksums that distributions publish, which the installers read from the folder they start in
os.mkdir(work.name + '/ventoy')
def known(*lines):
    open(work.name + '/ventoy/iso_known.txt', 'w').write('# comment\n# Updated: 2026-12-30\n' + ''.join(x + '\n' for x in lines))
other = '0' * 64
known('= Example Linux', f'{sha(live)} S live.iso', f'{sha(debian)} U Debian.iso', f'{other} S fedora.iso', '= Second', f'{other} s moving.iso')
ORIGINAL, PUBLISHED = 'The signed list of checksums from Example Linux has it.', 'the one that Example Linux publishes'
UNKNOWN, OTHER = 'not in the list of known ISO files', 'NOT THE ORIGINAL: '
expect('original, signed', {'live.iso': live}, 0, FINE, ORIGINAL, without=[PUBLISHED, UNKNOWN])
expect('original with another name', {'x/my copy.iso': live}, 0, FINE, ORIGINAL)
expect('original, not signed', {'debian.iso': debian}, 0, FINE, PUBLISHED, without=[ORIGINAL])
expect('not the original', {'x/FEDORA.iso': fedora}, 1, 'That other checksum is signed', OTHER + 'x/FEDORA.iso', 'The file that Example Linux publishes', without=['ORIGIN UNKNOWN'])
expect('not the original, second time', None, 1, OTHER)
expect('not the original, quick', None, 0, FINE, mode='quick', without=[OTHER])
known('= A', f'{other} U fedora.iso', '= B', f'{other[1:]}1 S fedora.iso')
expect('two in the list, the signed one counts', {'fedora.iso': fedora}, 1, OTHER, 'that B publishes', 'That other checksum is signed')
DEVELOPER, OTHER_DEVELOPER = 'the one that Example Linux publishes. A developer signed that checksum', 'A developer signed that other checksum'
known('= Example Linux', f'{sha(live)} D live.iso', f'{sha(debian)} d debian.iso', f'{other} D fedora.iso')
expect('signed by a developer', {'live.iso': live}, 0, FINE, DEVELOPER, without=[ORIGINAL, 'No signature'])
expect('signed by a developer, small letter', {'other.iso': debian}, 0, FINE, DEVELOPER)
expect('not the original, signed by a developer', {'fedora.iso': fedora}, 1, OTHER, OTHER_DEVELOPER, without=['No signature', 'other checksum is signed'])
for flags, text in ('UD', DEVELOPER), ('DU', DEVELOPER), ('DS', ORIGINAL), ('SD', ORIGINAL):
    known('= Example Linux', *(f'{sha(live)} {f} live.iso' for f in flags))
    expect('the signature that says more, ' + flags, {'live.iso': live}, 0, text)
for flags, text in ('UD', OTHER_DEVELOPER), ('DU', OTHER_DEVELOPER), ('DS', 'That other checksum is signed'), ('SD', 'That other checksum is signed'):
    known('= Example Linux', *(f'{i}{other[1:]} {f} live.iso' for i, f in enumerate(flags)))
    expect('another file, the signature that says more, ' + flags, {'live.iso': live}, 1, OTHER, text)
COPY = 'in the Dump, which a third party copied'
known('= Dump', f'{sha(live)} t windows.iso', f'{other} t fedora.iso')
expect('a copy of a third party', {'live.iso': live}, 0, FINE, COPY, "MATCHES A THIRD-PARTY COPY OF MICROSOFT'S CATALOG: live.iso", without=[PUBLISHED, UNKNOWN, ORIGINAL])
expect('the names in the copy are not compared', {'fedora.iso': fedora}, 0, FINE, UNKNOWN, without=[OTHER])
for flag, text in ('U', PUBLISHED), ('D', DEVELOPER), ('S', ORIGINAL):
    for order in 1, -1:
        lists = [('= Dump', f'{sha(live)} t live.iso'), ('= Example Linux', f'{sha(live)} {flag} live.iso')][::order]
        known(*lists[0], *lists[1])
        expect('more than the copy, %s %d' % (flag, order), {'live.iso': live}, 0, text, without=[COPY])
sha1 = lambda d: hashlib.sha1(d).hexdigest()
microsoft = make_iso('microsoft.iso', {'x': noise.randbytes(70001)}, '-publisher', 'MICROSOFT CORPORATION')
known('= Dump', *(f'{sha1(x)} t x.iso' for x in (microsoft, live)))
expect('SHA-1 of an ISO from Microsoft', {'a.iso': microsoft}, 0, FINE, COPY, 'It matches by SHA-1 (' + sha1(microsoft))
expect('SHA-1, Windows in the name', {'en_WinXP.iso': live}, 0, FINE, COPY, sha1(live))
expect('no SHA-1 for others', {'live.iso': live}, 0, FINE, UNKNOWN, without=[COPY])
known('= Dump', f'{sha1(microsoft)} t x.iso', f'{sha(microsoft)} t x.iso', '= Example Linux', f'{sha(microsoft)} U x.iso')
expect('SHA-256 says more than SHA-1', {'a.iso': microsoft}, 0, PUBLISHED, without=[COPY, 'It matches by SHA-1'])
expect('changed ISO from Microsoft', {'a.iso': flip(microsoft, len(microsoft) - 400000)}, 0, UNKNOWN, without=[COPY])
known('= Example Linux', f'{other} D live.iso', f'{sha(live)} U live.iso')
expect('another file and then this one', {'live.iso': live}, 0, PUBLISHED, without=[OTHER])
known('= Example Linux', f'{other} s moving.iso', f'{other} S fedora.iso')
expect('name of several files', {'moving.iso': fedora}, 0, FINE, UNKNOWN, without=[OTHER])
expect('longer name', {'afedora.iso': fedora, 'fedora.iso.iso': fedora}, 0, FINE, UNKNOWN, without=[OTHER])
plain = fedora[:32768 + 883] + b' ' * 512 + fedora[32768 + 883 + 512:]
fill({'a.iso': flip(plain, in_fedora + 12345)})
known('= Example Linux')
check()
stat = os.stat(stick + '/a.iso')
open(stick + '/a.iso', 'wb').write(plain)
os.utime(stick + '/a.iso', ns=(stat.st_atime_ns, stat.st_mtime_ns))
known('= Example Linux', f'{sha(plain)} S a.iso')
expect('replaced by the original, same time', None, 0, FINE, ORIGINAL, without=['CHANGED'])
for broken in (b'', b'= ', f'= X\n{sha(fedora)}'.encode(), b'= X\n' + noise.randbytes(5000), f'{sha(fedora)} S live.iso'.encode()):
    open(work.name + '/ventoy/iso_known.txt', 'wb').write(broken)
    expect('broken list', {'live.iso': fedora}, 0, FINE)

# Distributions without SHA-256
sha512, md5 = (lambda d: hashlib.sha512(d).hexdigest()), (lambda d: hashlib.md5(d).hexdigest())
known('= Example Linux', f'{sha512(live)} U live.iso', f'{md5(debian)} U debian.iso', f'{sha512(live)} U fedora.iso', f'{md5(live)} U other.iso')
expect('SHA-512', {'live.iso': live}, 0, FINE, PUBLISHED, sha(live))
expect('MD5', {'debian.iso': debian}, 0, FINE, PUBLISHED)
expect('another SHA-512', {'fedora.iso': fedora}, 1, 'No signature confirms that other checksum', OTHER + 'fedora.iso')
expect('another MD5', {'other.iso': fedora}, 1, OTHER + 'other.iso')

# Newer files, from build/iso-newer.py
NEWER, NEWEST, SUPPORT, EOL = 'There are newer files of this kind: ', 'No newer file of this kind was in the list on 30/12/2026', 'Updates for this version end on ', 'END OF LIFE: no more updates for this version since '
def newer(text):
    open(work.name + '/ventoy/iso_newer.txt', 'w').write(text)
known('= Example Linux', f'{sha(live)} S alias.iso', f'{sha(live)} S live.iso', f'{sha(debian)} U debian.iso', f'{sha(fedora)} U other.iso')
newer('# comment\n> live-1.1.iso, live-2.iso\n! 2999-06-30\nlive.iso\n> live-2.iso\nmoving.iso\n> \ndebian.iso\n')
expect('newer files, found by checksum', {'my copy.iso': live}, 0, FINE, ORIGINAL, NEWER + 'live-1.1.iso, live-2.iso', SUPPORT + '30/06/2999', without=[NEWEST, EOL])
expect('newer files, quick', None, 0, FINE, mode='quick', without=[NEWER])
expect('the newest file', {'debian.iso': debian}, 0, FINE, NEWEST, without=[NEWER, SUPPORT])
expect('no version in the name', {'other.iso': fedora}, 0, FINE, without=[NEWER, NEWEST, SUPPORT])
for broken in ('', '>', '> ', '!', '! \nlive.iso', '> ' + 'x' * 9000 + '\n! 2027\nlive.iso', 'live.iso', noise.randbytes(3000).decode('latin1')):
    newer(broken)
    expect('broken list of newer files', {'live.iso': live}, 0, FINE, ORIGINAL)
# The level of verification: words, colors, order and numbers
newer('> live-2.iso\n! 2026-12-29\nlive.iso\n! 2026-12-30\ndebian.iso\n')
copy = make_iso('copy.iso', {'x': b'copy'})
known('= Example Linux', f'{sha(live)} S live.iso', f'{sha(debian)} D debian.iso', f'{sha(fedora)} U fedora.iso', f'{other} S wrong.iso', '= Dump', f'{sha(copy)} t copy.iso')
expect('end of life', {'live.iso': live}, 0, FINE, '\nORIGINAL: live.iso', EOL + '29/12/2026', without=[SUPPORT])
fill({'0.iso': copy, '1.iso': live, '2.iso': debian, '3.iso': fedora, '4.iso': noise.randbytes(100000), '5.iso': make_iso('new.iso', {'x': b'new'}), 'wrong.iso': make_iso('new2.iso', {'x': b'new2'})})
LEVELS = [(31, 'NOT THE ORIGINAL: wrong.iso', 'Damaged, changed, not the original or unreadable: 1'), (90, 'Not a kind of ISO that can be checked: 4.iso', 'Origin unknown: 2'),
          ('38;5;202', "MATCHES A THIRD-PARTY COPY OF MICROSOFT'S CATALOG: 0.iso", "Matches a third-party copy of Microsoft's catalog: 1"),
          ('38;5;208', 'MATCHES PUBLISHED HASH, NOT SIGNED: 3.iso', 'Matches published hash, not signed: 1'), (33, 'SIGNED BY A DEVELOPER: 2.iso', 'Signed by a developer: 1'), (32, 'ORIGINAL: 1.iso', 'Original: 1')]
parent, child = os.openpty()
p = subprocess.Popen([vtoycli, 'isocheck', 'full', stick], stdin=subprocess.DEVNULL, stdout=child, stderr=subprocess.DEVNULL, cwd=work.name)
os.close(child)
out = b''
while True:
    try:
        out += os.read(parent, 65536)
    except OSError:
        break
p.wait()
out = out.decode().replace('\r', '')
order = ['\x1b[1;%sm%s\x1b[0m\n' % (c, count) for c, _, count in LEVELS] + ['\x1b[1;%sm%s\x1b[0m\n' % (c, title) for c, title, _ in LEVELS]
places = [out.find(x) for x in order]
if -1 in places or places != sorted(places) or p.returncode != 1 or '38;5;208m- END OF LIFE' not in out:
    failed += 1
    print('FAILED colors and order', places, out)
else:
    print('ok     colors and order')
os.remove(work.name + '/ventoy/iso_newer.txt')

# Checksum files next to the ISO
known('= Example Linux')
home = work.name + '/gpg'
os.mkdir(home, 0o700)
gpg = lambda *a: run('gpg', '--homedir', home, '--batch', '--yes', '--pinentry-mode', 'loopback', '--passphrase', '', *a)
spec = importlib.util.spec_from_file_location('iso_keys', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'build', 'iso-keys.py'))
iso_keys = importlib.util.module_from_spec(spec)
spec.loader.exec_module(iso_keys)
keys = '# comment\n'
for user, kind in ('alpha', 'rsa2048'), ('beta', 'rsa3072'), ('gamma', 'rsa4096'), ('delta', 'ed25519'), ('stranger', 'rsa2048'):
    gpg('--quick-gen-key', user, kind, 'sign', 'never')
    gpg('--output', f'{home}/{user}.key', '--export', user)
    if user != 'stranger':
        keys += f'= {user.title()} Linux\n' + ''.join(k + '\n' for k in iso_keys.keys(f'{home}/{user}.key'))
open(work.name + '/ventoy/iso_keys.txt', 'w').write(keys)


def sign(data, user, how, *options):
    """how: --detach-sign or --clear-sign"""
    open(home + '/data', 'wb').write(data.encode() if isinstance(data, str) else data)
    gpg('--local-user', user, *options, '--output', home + '/out', how, home + '/data')
    return open(home + '/out', 'rb').read()


SIGNED, FITS, NOT_FIT, FORGED = 'The checksum file next to it has it, signed by ', 'It fits the checksum file next to it, ', 'DOES NOT FIT THE CHECKSUM FILE NEXT TO IT: ', 'DO NOT TRUST: '
ALL = (SIGNED, FITS, NOT_FIT, FORGED, OTHER)
def near(name, files, code, *texts):
    expect(name, files, code, *texts, without=[t for t in ALL if not any(t in x for x in texts)])

sums = f'{other}  other.iso\n{sha(live)}  live.iso\n'
wrong = f'{other}  live.iso\n'
for user, name in ('alpha', 'Alpha Linux'), ('beta', 'Beta Linux'), ('gamma', 'Gamma Linux'), ('delta', 'Delta Linux'):
    for digest in 'SHA256', 'SHA512':
        for options in ([], ['--armor'], ['--textmode']):
            near(f'signed by {name}, {digest} {options}', {'x/live.iso': live, 'x/SHA256SUMS': sums,
                 'x/SHA256SUMS.gpg': sign(sums, user, '--detach-sign', '--digest-algo', digest, *options)}, 0, FINE, SIGNED + name)
        near(f'signed inside, {name}, {digest}', {'live.iso': live, 'live-CHECKSUM': sign(sums, user, '--clear-sign', '--digest-algo', digest)}, 0, FINE, SIGNED + name)
good_sig = sign(sums, 'alpha', '--detach-sign')
clear = sign('- dashes  \n\n' + sums + '\n\n', 'alpha', '--clear-sign')
near('signed inside, with dashes and spaces', {'live.iso': live, 'CHECKSUM': clear}, 0, SIGNED + 'Alpha Linux')
near('signed inside, lines from Windows', {'live.iso': live, 'CHECKSUM': clear.replace(b'\n', b'\r\n')}, 0, SIGNED + 'Alpha Linux')
near('signed copy of the list', {'live.iso': live, 'sha256sum.txt': sums, 'sha256sum.txt.asc': sign(sums, 'beta', '--clear-sign')}, 0, SIGNED + 'Beta Linux')
near('signature without .txt', {'live.iso': live, 'sha256sum.txt': sums, 'sha256sum.gpg': good_sig}, 0, SIGNED + 'Alpha Linux')
near('second signature', {'live.iso': live, 'SHA256SUMS': sums, 'SHA256SUMS.sign': sign(sums, 'stranger', '--detach-sign') + good_sig}, 0, SIGNED + 'Alpha Linux')
near('SHA-1 signature', {'live.iso': live, 'SHA256SUMS': sums, 'SHA256SUMS.sign': sign(sums, 'alpha', '--detach-sign', '--digest-algo', 'SHA1', '--allow-weak-digest-algos')}, 0, FITS + 'SHA256SUMS')
near('unknown key', {'live.iso': live, 'SHA256SUMS': sums, 'SHA256SUMS.sign': sign(sums, 'stranger', '--detach-sign')}, 0, FITS + 'SHA256SUMS')
near('no signature', {'live.iso': live, 'SHA256SUMS': sums}, 0, FITS + 'SHA256SUMS')
near('no key list', {'live.iso': live, 'SHA256SUMS': sums, 'SHA256SUMS.sign': b''}, 0, FITS + 'SHA256SUMS')
near('changed list', {'live.iso': live, 'SHA256SUMS': sums + ' ', 'SHA256SUMS.sign': good_sig}, 1, FORGED + 'live.iso')
near('changed list, signed inside', {'live.iso': live, 'CHECKSUM': clear.replace(b'dashes', b'Dashes')}, 1, FORGED + 'live.iso')
near('text in front of the signed one', {'live.iso': live, 'CHECKSUM': sums.encode() + sign('x\n', 'alpha', '--clear-sign')}, 0, UNKNOWN)
near('text after the signed one', {'live.iso': live, 'CHECKSUM': sign('x\n', 'alpha', '--clear-sign') + sums.encode()}, 0, UNKNOWN)
near('checksum in the header', {'live.iso': live, 'CHECKSUM': sign('x\n', 'alpha', '--clear-sign').replace(b'\n\n', b'\n' + sums.encode() + b'\n', 1)}, 0, UNKNOWN)
near('signed, but another file', {'live.iso': live, 'SHA256SUMS': wrong, 'SHA256SUMS.gpg': sign(wrong, 'gamma', '--detach-sign')}, 1, OTHER + 'live.iso', 'The file that Gamma Linux publishes', 'That other checksum is signed')
near('not signed, another file', {'live.iso': live, 'SHA256SUMS': wrong}, 1, NOT_FIT + 'live.iso')
near('the signed one counts', {'live.iso': live, 'SHA256SUMS': wrong, 'CHECKSUM': clear}, 0, SIGNED)
near('SHA-512 file', {'live.iso': live, 'live.iso.sha512': f'{sha512(live)} *live.iso\r\n'}, 0, FITS + 'live.iso.sha512')
near('MD5 file', {'live.iso': live, 'live.iso.md5': f'{md5(live)}  ./a/live.iso\n'}, 0, FITS)
near('the best checksum counts', {'live.iso': live, 'live.iso.DIGESTS': f'{md5(live)}  live.iso\n{sha512(debian)}  live.iso\n'}, 1, NOT_FIT)
near('BSD style', {'live.iso': live, 'CHECKSUM': f'# x\nSHA256 (live.iso) = {sha(live).upper()}\n'}, 0, FITS)
near('BSD style, other', {'live.iso': live, 'CHECKSUM': f'SHA256 (live.iso) = {other}'}, 1, NOT_FIT)
near('only a checksum', {'live.iso': live, 'live.iso.sha256': sha(live)}, 0, FITS)
near('only another checksum', {'live.iso': live, 'live.iso.sha256': other}, 1, NOT_FIT)
near('checksum file of another ISO', {'live.iso': live, 'other.iso.sha256': other, 'live2.iso.sha256': f'{other}  live.iso', 'y/SHA256SUMS': wrong}, 0, UNKNOWN)
near('another name', {'my copy.iso': live, 'SHA256SUMS': sums}, 0, FITS)
known('= Example Linux', f'{sha(live)} U live.iso', f'{other} S debian.iso')
near('the package counts more', {'live.iso': live, 'SHA256SUMS': wrong}, 0, PUBLISHED)
near('a newer file, signed', {'debian.iso': debian, 'SHA256SUMS': (d := f'{sha(debian)}  debian.iso\n'), 'SHA256SUMS.gpg': sign(d, 'alpha', '--detach-sign')}, 0, SIGNED)
near('a newer file, not signed', {'debian.iso': debian, 'SHA256SUMS': d}, 1, OTHER)
known('= Example Linux')
near('quick check', {'live.iso': live, 'SHA256SUMS': sums}, 0, FITS)
expect('quick check', None, 0, FINE, mode='quick', without=ALL)
expect('hundred checksum files', {'live.iso': live, 'SHA256SUMS': wrong, **{f'{i}-CHECKSUM': 'x' for i in range(100)}}, 0, FINE)

# Signatures of the ISO file itself
WHOLE, UNFIT = ' signed the whole ISO file', 'CHANGED OR DAMAGED, THE SIGNATURE DOES NOT FIT: '
def whole(name, files, code, *texts):
    expect(name, files, code, *texts, without=[t for t in ALL + (WHOLE, UNFIT) if not any(t in x for x in texts)])

for user in 'alpha', 'beta', 'gamma', 'delta':
    for digest in 'SHA256', 'SHA512':
        for ending, options in ('sig', []), ('asc', ['--armor']):
            sig = sign(live, user, '--detach-sign', '--digest-algo', digest, *options)
            whole(f'ISO signed by {user}, {digest}, {ending}', {'x/live.iso': live, f'x/live.iso.{ending}': sig}, 0, FINE, user.title() + ' Linux' + WHOLE)
            whole(f'one bit, signed by {user}, {digest}, {ending}', {'fedora.iso': flip(live, 20 * 2048 + 1), f'fedora.iso.{ending}': sig}, 1, UNFIT + 'fedora.iso', f'fedora.iso.{ending}, is from a known key')
iso_sig = sign(live, 'delta', '--detach-sign')
strange = sign(live, 'stranger', '--detach-sign')
whole('ISO signed, and a checksum file', {'live.iso': live, 'live.iso.sig': iso_sig, 'live.iso.sha256': sha(live)}, 0, 'Delta Linux' + WHOLE)
whole('ISO signature of an unknown key', {'live.iso': live, 'live.iso.sig': strange}, 0, FINE, 'live.iso.sig, was not checked', UNKNOWN)
whole('ISO signature and one more', {'live.iso': live, 'live.iso.sig': strange + iso_sig}, 0, 'Delta Linux' + WHOLE)
whole('no ISO signature', {'live.iso': live, 'live.iso.sig': 'x', 'live.iso.asc': b''}, 0, FINE, 'was not checked')
whole('signature of the text', {'live.iso': live, 'live.iso.asc': sign(sums, 'alpha', '--detach-sign', '--textmode')}, 0, FINE, 'was not checked')
known('= Example Linux', f'{sha(live)} U live.iso', f'{sha(debian)} S debian.iso', f'{other} S fedora.iso')
whole('ISO signed, and in the list without a signature', {'live.iso': live, 'live.iso.sig': iso_sig}, 0, 'Delta Linux' + WHOLE)
whole('in the list, but the ISO signature is wrong', {'live.iso': live, 'live.iso.sig': sign(debian, 'delta', '--detach-sign')}, 1, UNFIT)
whole('signed in the list, and the ISO signature is of another file', {'debian.iso': debian, 'debian.iso.sig': iso_sig}, 0, FINE, ORIGINAL, 'debian.iso.sig, is for another file')
whole('another one is in the list, but this is signed', {'fedora.iso': live, 'fedora.iso.sig': iso_sig}, 0, 'Delta Linux' + WHOLE)
whole('another one is in the list, and an unknown key', {'fedora.iso': fedora, 'fedora.iso.sig': strange}, 1, OTHER)
known('= Example Linux')
bad = 0
for i in range(rounds):
    rng = random.Random(i)
    d = bytearray(iso_sig)
    for _ in range(rng.choice((1, 1, 4))):
        d[rng.randrange(len(d))] = rng.choice((0, 0xff, 0x80, rng.randrange(256)))
    file = live if rng.random() < 0.5 else flip(live, rng.randrange(20 * 2048, 30 * 2048))
    fill({'live.iso': file, 'live.iso.sig': d})
    rc, out = check()
    if rc not in (0, 1) or 'ISO files' not in out or WHOLE in out and file is not live:
        bad += 1
        print(f'FAILED random ISO signature {i}: exit code {rc}\n{out}')
print(f'{rounds - bad} of {rounds} random ISO signatures ok')
failed += bad

def signed_part(d):
    """The lines that a signature covers, without the spaces at their ends, which do not count."""
    part = bytes(d).split(b'-----BEGIN PGP SIGNATURE-----')[0].split(b'-----BEGIN PGP SIGNED MESSAGE-----')[-1].split(b'\n')
    first = next((i for i, x in enumerate(part) if i and not x.strip(b'\r')), 0)
    return [x.rstrip(b' \t\r') for x in part[first + 1:]]


# Damaged signatures. None may count as good unless the signed part is the same.
crashed = 0
for i in range(rounds):
    rng = random.Random(i)
    inside = rng.random() < 0.5
    d = bytearray(clear if inside else rng.choice((good_sig, sign(sums, 'alpha', '--detach-sign', '--armor') if i < 5 else good_sig)))
    for _ in range(rng.choice((1, 1, 5))):
        if rng.random() < 0.2:
            del d[rng.randrange(len(d)):]
            d += b' '
        else:
            d[rng.randrange(len(d))] = rng.choice((0, 0xff, 0x80, 10, rng.randrange(256)))
    text = sums if rng.random() < 0.5 else sums.replace('other.iso', 'Other.iso')
    fill({'live.iso': live, 'CHECKSUM': d} if inside else {'live.iso': live, 'SHA256SUMS': text, 'SHA256SUMS.gpg': d})
    rc, out = check()
    same = signed_part(d) == signed_part(clear) if inside else text == sums
    if rc not in (0, 1) or 'ISO files' not in out or (SIGNED in out and not same):
        crashed += 1
        print(f'FAILED random signature {i}: exit code {rc}\n{out}')
print(f'{rounds - crashed} of {rounds} random signatures ok')
failed += crashed
shutil.rmtree(work.name + '/ventoy')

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
    expect('one bad, one good', {'a.iso': d, 'b.iso': debian}, 1, BAD, 'DAMAGED: a.iso', 'No damage found: b.iso' if mode == 'quick' else 'ORIGIN UNKNOWN: b.iso', mode=mode)
expect('one byte, implanted MD5', {'a.iso': flip(fedora, in_fedora + 999)}, 1, 'A checksum inside the ISO does not fit')
expect('one byte, md5sum.txt', {'a.iso': flip(debian, in_debian + 999)}, 1, 'does not fit: install/big.deb')

if os.geteuid() != 0:       # root can read it anyway
    fill({'a.iso': live, 'b.iso': debian})
    os.chmod(stick + '/a.iso', 0)
    expect('unreadable', None, 1, 'UNABLE TO READ: a.iso', 'ORIGIN UNKNOWN: b.iso', without=['DAMAGED'])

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
