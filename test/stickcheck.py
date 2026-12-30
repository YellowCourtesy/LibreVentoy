#!/usr/bin/env python3
"""Test "vtoycli check" with good, changed and broken sticks.

Usage: test/stickcheck.py PACKAGE_FOLDER VTOYCLI [NUMBER_OF_RANDOM_TESTS]

Makes disk images from the files of an unpacked Linux package, in memory
(/dev/shm). Needs mtools, xz and no root.
"""
import filecmp, lzma, os, random, shutil, struct, subprocess, sys, tempfile

package, vtoycli = sys.argv[1], os.path.abspath(sys.argv[2])
rounds = int(sys.argv[3]) if len(sys.argv) > 3 else 200
boot = open(f'{package}/boot/boot.img', 'rb').read()
core = lzma.open(f'{package}/boot/core.img.xz').read()
part = lzma.open(f'{package}/ventoy/ventoy.disk.img.xz').read()
START = 4096    # first sector of partition 2 in the test disks
work = tempfile.TemporaryDirectory(dir='/dev/shm')
image, files = work.name + '/disk.img', work.name + '/files'
open(files, 'wb').write(boot + core + part)
failed = 0


def disk(gpt=False):
    """A disk like the installers make it (INSTALL/tool/VentoyWorker.sh)."""
    d = bytearray(START * 512) + part
    d[0:440] = boot[:440]
    d[384:400] = os.urandom(16)
    d[440:444] = os.urandom(4)
    d[510:512] = b'\x55\xaa'
    if gpt:
        d[446:462] = struct.pack('<B3sB3sII', 0, b'', 0xEE, b'', 1, len(d) // 512 - 1)
        d[92] = 0x22
        d[512:520] = b'EFI PART'
        struct.pack_into('<Q', d, 512 + 72, 2)
        struct.pack_into('<II', d, 512 + 80, 128, 128)
        struct.pack_into('<QQ', d, 1024 + 32, 2048, START - 1)
        struct.pack_into('<QQ', d, 1024 + 128 + 32, START, START + 65535)
        d[34 * 512:34 * 512 + len(core)] = core
        d[17908] = 0x23
    else:
        d[446:462] = struct.pack('<B3sB3sII', 0x80, b'', 7, b'', 2048, START - 2048)
        d[462:478] = struct.pack('<B3sB3sII', 0, b'', 0xEF, b'', START, 65536)
        d[512:512 + len(core)] = core
    return d


def check(d):
    open(image, 'wb').write(d)
    r = subprocess.run([vtoycli, 'check', image], stdin=open(files, 'rb'), capture_output=True, text=True, timeout=60, cwd=work.name)
    return r.returncode, r.stdout + r.stderr


def expect(name, d, code, *texts):
    global failed
    rc, out = check(d)
    ok = rc == code and all(t.lower() in out.lower() for t in texts)
    print('ok    ' if ok else 'FAILED', name)
    if not ok:
        failed += 1
        print(f'exit code {rc}, expected {code}\n{out}')


def mtools(d, *command):
    open(image, 'wb').write(d)
    at = f'{image}@@{START * 512}'
    subprocess.run([command[0], '-i', at, *command[1:]], check=True, stdin=subprocess.DEVNULL, env={**os.environ, 'MTOOLS_SKIP_CHECK': '1'})
    return bytearray(open(image, 'rb').read())


def patch(d, at, data=None):
    d[at:at + 1] = bytes([d[at] ^ 1]) if data is None else data
    return d


other = work.name + '/other'
open(other, 'wb').write(b'something else')
P2 = START * 512
# The edition Ultraparanoia has no Secure Boot.
secure = 'Secure Boot support: ' + ('no' if '-Ultraparanoia' in part.decode('latin1') else 'yes')
expect('unchanged, MBR', disk(), 0, secure)
expect('unchanged, GPT', disk(True), 0)
expect('mounted before', patch(disk(), P2 + 37), 0)
expect('boot sector', patch(disk(), 100), 1, 'CHANGED: boot sector')
expect('BIOS boot loader', patch(disk(), 512 + len(core) - 1), 1, 'CHANGED: BIOS boot loader')
expect('BIOS boot loader, GPT', patch(disk(True), 34 * 512 + 5000), 1, 'CHANGED: BIOS boot loader')
expect('partition boot sector', patch(disk(), P2 + 70), 1, 'CHANGED: first sector')
expect('replaced file', mtools(disk(), 'mcopy', '-o', other, '::/EFI/BOOT/BOOTAA64.EFI'), 1, 'CHANGED: EFI/BOOT/BOOTAA64.EFI')
at = part.index(b'set VENTOY_VERSION="') - 1000
expect('one byte in grub.cfg', patch(disk(), P2 + at), 1, 'CHANGED: grub/grub.cfg')
expect('missing file', mtools(disk(), 'mdel', '::/EFI/BOOT/BOOTAA64.EFI'), 1, 'MISSING: EFI/BOOT/BOOTAA64.EFI')
expect('added file', mtools(disk(), 'mcopy', other, '::/grub/new file.cfg'), 1, 'ADDED: grub/new file.cfg')
d = mtools(disk(), 'mmd', '::/System Volume Information')
expect('Windows folder', mtools(d, 'mcopy', other, '::/System Volume Information/IndexerVolumeGuid'), 0, 'Made by an operating system and without effect: 2')
version = part.index(b'set VENTOY_VERSION="') + 20
expect('other version', patch(disk(), P2 + version, b'9'), 2, 'Nothing was compared')
# The mark at the end of a file's list of clusters: the content is the same, but not every program reads it.
last = max(i for i in range(2, 248 * 256) if part[512 + 2 * i:514 + 2 * i] == b'\xff\xff')
expect('damaged end of a file', patch(disk(), P2 + 512 + 2 * last, b'\xa7'), 1, 'CHANGED: ')
# The boot log changes with each start. Its two newest places here are 1 (start 17) and 2 (start 2).
log = part.index(b'\n' * 524288)
d = disk()
for place, line in (1, b'=== LibreVentoy start 17 === newer'), (2, b'=== LibreVentoy start 2 === older'):
    at = P2 + log + place * 32768
    d[at:at + len(line)] = line
saved = work.name + '/boot_log.txt'
expect('boot log', d, 0, 'Boot log of the stick saved as boot_log.txt')
text = open(saved).read() if os.path.exists(saved) else ''
if not (0 <= text.find('start 2 === older') < text.find('start 17 === newer')) or len(text) > 600:
    failed += 1
    print('FAILED boot log: not the expected text', repr(text[:300]))
# Serial numbers and network addresses, all made up. The first line of the kernel's part is cut.
private = [b'ZX81QL48', b'QQ12345678', b'02:00:5e:10:20:30', b'FXB9912345', b'FYZ8812345', b'5000c500a1b2c3d4', b'02-00-5E-10-20-30']
public = [b'New USB device strings: Mfr=1, Product=2, SerialNumber=3', b'serial: 8250/16550 driver, 4 ports',
          b'root=UUID=1234abcd-12ab-34cd-56ef-1234567890ab', b'0000:10:00.0', b'2026-12-30 19:18:24']
lines = b'\n'.join([b'=== LibreVentoy start 3 === 2026-12-30 19:18:24', b'BOOTIF=01-02-00-5E-10-20-30 androidboot.serialno=ZX81QL48',
                    b'--- Messages of the kernel', b'alNumber: CUT7777777', b'[ 1.0] usb 1-2: SerialNumber: QQ12345678',
                    b'[ 1.1] disk usb-Vendor_Stick_QQ12345678-0:0', b'[ 1.2] r8169 0000:10:00.0 eth0: 02:00:5e:10:20:30, XID 641',
                    b"[ 1.3] Steam Controller 'FXB9912345' connected",
                    b"[ 1.3] Steam Deck 'FYZ8812345' connected", b'[ 1.4] wwn-0x5000c500a1b2c3d4', *public]) + b'\n'
at = P2 + log + 3 * 32768
d[at:at + len(lines)] = lines
expect('serial numbers', d, 0, 'LibreVentoy censored')
text = open(saved, 'rb').read()
if any(x in text for x in private + [b'CUT7777777']) or not all(x in text for x in public) or \
        not text.startswith(b'*** CENSORED BY LIBREVENTOY') or b'Removed: 6 x serial number, 2 x MAC address' not in text:
    failed += 1
    print('FAILED serial numbers: not the expected text\n' + text.decode())
# An update keeps the log and the checksums, or the one of them that is there.
sums = part.find(b'\n' * 262144)
if sums == log:
    sums = part.index(b'\n' * 262144, log + 524288)
d[P2 + sums:P2 + sums + 5] = b'sums\n'
for name, old in ('both files', d), ('only the log', mtools(d, 'mdel', '::/iso_sums.txt')), ('only the checksums', mtools(d, 'mdel', '::/boot_log.txt')):
    want = bytearray(part)
    if name != 'only the checksums':
        want[log:log + 524288] = d[P2 + log:P2 + log + 524288]
    if name != 'only the log':
        want[sums:sums + 262144] = d[P2 + sums:P2 + sums + 262144]
    open(image, 'wb').write(old)
    r = subprocess.run([vtoycli, 'keepsums', image], input=part, capture_output=True, timeout=60)
    ok = r.returncode == 0 and r.stdout == want
    failed += not ok
    print('ok    ' if ok else 'FAILED', 'update keeps', name)
expect('empty disk', bytearray(40 << 20), 2, 'no LibreVentoy')
expect('no file system', disk()[:P2] + bytearray(32 << 20), 1, 'damaged')
d = disk()
# 127 + 255 * 32896 sectors end 512 bytes before 4 GB, so the main folder would go beyond 32 bits.
struct.pack_into('<HB', d, P2 + 14, 127, 255)
struct.pack_into('<H', d, P2 + 22, 32896)
expect('FATs above 4 GB', d, 1, 'damaged')
expect('disk too short', disk()[:-512], 2, 'cannot be read')



def unpack(name, d):
    """All files of partition 2, read by mtools. Later uses replace the folder."""
    folder = f'{work.name}/{name}'
    shutil.rmtree(folder, ignore_errors=True)
    os.mkdir(folder)
    open(image, 'wb').write(d)
    r = subprocess.run(['mcopy', '-s', '-n', '-i', f'{image}@@{P2}', '::/', folder], stdin=subprocess.DEVNULL,
                       capture_output=True, env={**os.environ, 'MTOOLS_SKIP_CHECK': '1'})
    return folder if r.returncode == 0 else None


def same_tree(a, b):
    c = filecmp.dircmp(a, b, ignore=['boot_log.txt', 'iso_sums.txt'])
    _, changed, errors = filecmp.cmpfiles(a, b, c.common_files, shallow=False)
    return not (c.left_only or c.right_only or changed or errors or c.common_funny) and \
        all(same_tree(f'{a}/{n}', f'{b}/{n}') for n in c.common_dirs)


# Random damage where the structure of the disk is. It may not crash or hang,
# and may not be called unchanged. Bytes that have no effect: the ID of the
# stick, the rest of the first MB, the second copy of the FAT, and times.
seed = int.from_bytes(os.urandom(4), 'little')
random.seed(seed)
root = 1 * 512 + 2 * 248 * 512
codes = {0: 0, 1: 0, 2: 0}
good = unpack('good', disk())
for i in range(rounds):
    d = disk(i % 2)
    for _ in range(random.choice((1, 4, 300))):
        area = random.choice(((0, 34 * 512), (P2, 64), (P2 + 512, 248 * 512), (P2 + root, 4096), (P2 + root + 16384, 300000)))
        d[area[0] + random.randrange(area[1])] = random.choice((0, 0xFF, random.randrange(256)))
    rc, out = check(d)
    if rc not in codes or 'runtime error' in out or 'Sanitizer' in out:
        failed += 1
        print(f'FAILED random test {i}, seed {seed}: exit code {rc}\n{out[-3000:]}')
        break
    codes[rc] += 1
    if rc == 0:
        tree = unpack('tree', d)
        if not tree or not same_tree(good, tree):
            failed += 1
            print(f'FAILED random test {i}, seed {seed}: called unchanged, but mtools finds a difference')
            break
print(f'random damage, seed {seed}: {codes[0]} without effect, {codes[1]} different, {codes[2]} not checkable')
sys.exit(1 if failed else 0)
