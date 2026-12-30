#!/usr/bin/env python3
"""Collect the SHA-256 checksums that distributions publish for their ISO files.

build/iso-hashes.py [NAME...]    all distributions of build/iso-sources.tsv, or only these

Writes INSTALL/ventoy/iso_known.txt, which "Check ISOs" and the boot menu use
without internet. Entries that are already there stay, because many mirrors
delete old versions. It never downloads an ISO. A checksum only counts as
signed if gpgv accepts its signature with the keys in build/iso-keys/NAME.gpg.

Written by Claude. SPDX-License-Identifier: GPL-3.0-or-later
"""
import concurrent.futures, html, json, os, re, subprocess, sys, tempfile, threading, time, urllib.parse, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', 'INSTALL', 'ventoy', 'iso_known.txt')
MAX_FILE = 16 << 20
SUMS = re.compile(r'(sha-?256|checksum|digests|signed-hashes)', re.I)
SIGNATURE = ('.gpg', '.sign', '.asc', '.sig')
OTHER = re.compile(r'(\.(torrent|zsync|jigdo|template|list|manifest|log|iso|img|xz|zst|gz|bz2|zip|rpm|packages|json|txt\.mirrorlist|mirrorlist|metalink|meta4)$)|sha512|sha1|md5|b2sum', re.I)
# LibreVentoy starts nothing on these, so their files would only make the list longer.
ARCH = re.compile(r'(^|[^a-z0-9])(alpha|arm|armel|armhf|armv[567]\w*|hppa|ia64|mips|mipsel|powerpc|ppc|ppc64|ppc64el|ppc64le|s390|s390x|sparc|sparc64|m68k|riscv64|powerpcspe|source|src)([^a-z0-9]|$)', re.I)
# Only the first disc of a set starts.
LATER_DISC = re.compile(r'-(CD|DVD|BD|DLBD|BDDL)-?([2-9]|[1-9]\d+)\.iso$', re.I)
limits = {}
lock = threading.Lock()


def get(url):
    """The content of url, or None. At most 4 requests to one server at a time."""
    with lock:
        limit = limits.setdefault(urllib.parse.urlsplit(url).netloc, threading.Semaphore(4))
    for wait in (2, 10, 0):
        try:
            with limit, urllib.request.urlopen(urllib.request.Request(url, headers={'User-Agent': 'iso-hashes/1.0'}), timeout=40) as r:
                data = r.read(MAX_FILE + 1)
                return data if len(data) <= MAX_FILE else None
        except urllib.error.HTTPError as e:
            if e.code < 500 and e.code != 429:
                return None
        except Exception:
            pass
        time.sleep(wait)
    print('  failed:', url, file=sys.stderr)
    return None


def links(url):
    """Names of the files and folders (with "/") in a folder of a web server."""
    data = get(url)
    out = set()
    for link in re.findall(r'''href=["']?([^"'\s>?#]+)''', (data or b'').decode('utf-8', 'replace'), re.I):
        full = urllib.parse.urljoin(url, html.unescape(link))
        if full.startswith(url) and re.fullmatch(r'[^/]+/?', full[len(url):]):
            out.add(full[len(url):])
    return out


def page(url):
    """The checksum files that a web page has links to, on any server."""
    text = html.unescape((get(url) or b'').decode('utf-8', 'replace'))
    found = {urllib.parse.urljoin(url, u) for u in re.findall(r'''href=["']?([^"'\s>]+)|(https?://[^"'\s<>()\\]+)''', text) for u in u if u}
    return {u for u in found if u.startswith('http') and SUMS.search(u.rsplit('/', 1)[-1]) and '.iso' in u and
            not u.endswith(SIGNATURE) and not OTHER.search(re.sub(r'\.iso(?=[.-])', '', u.rsplit('/', 1)[-1]))}


def find(pool, tops, skip, depth):
    """Yield (address of a checksum file, names next to it) below the folders."""
    todo = {pool.submit(links, u): (u, 0) for u in tops}
    while todo:
        for f in concurrent.futures.wait(todo, return_when=concurrent.futures.FIRST_COMPLETED)[0]:
            url, level = todo.pop(f)
            names = f.result()
            for n in names:
                if n.endswith('/'):
                    if level < depth and not ARCH.search(n) and not (skip and re.search(skip, urllib.parse.unquote(url + n))):
                        todo[pool.submit(links, url + n)] = (url + n, level + 1)
                elif SUMS.search(n) and not n.lower().endswith(SIGNATURE) and not OTHER.search(re.sub(r'\.iso(?=[.-])', '', n)):
                    yield url + n, names


def verify(data, signature, key):
    """The signed content if gpgv accepts it, else None. signature is None if it is inside data."""
    if not os.path.exists(key):
        return None
    with tempfile.TemporaryDirectory() as d:
        paths = [os.path.join(d, 'data')]
        open(paths[0], 'wb').write(data)
        if signature is not None:
            paths.insert(0, os.path.join(d, 'sig'))
            open(paths[0], 'wb').write(signature)
        r = subprocess.run(['gpgv', '--homedir', d, '--keyring', os.path.abspath(key)] +
                           (['--output', os.path.join(d, 'out')] if signature is None else []) + paths, capture_output=True)
        if r.returncode:
            return None
        return data if signature is not None else open(os.path.join(d, 'out'), 'rb').read()


def from_json(node):
    """Lines like those of a checksum file, for each object that has a SHA-256 and the address of an ISO file."""
    values = list(node.values()) if isinstance(node, dict) else node if isinstance(node, list) else []
    texts = [v for v in values if isinstance(v, str)]
    sha = [v for v in texts if re.fullmatch('[0-9a-fA-F]{64}', v)]
    iso = [v for v in texts if v.endswith('.iso')]
    if isinstance(node, dict) and len(sha) == 1 and iso:
        yield sha[0] + '  ' + iso[0]
    for v in values:
        yield from from_json(v)


def parse(text, source):
    """Yield (SHA-256, name of the ISO)."""
    if text.lstrip().startswith('{'):
        text = '\n'.join(from_json(json.loads(text)))
    alone = re.sub(r'([.-](sha256(sums?)?(\.txt)?|checksum))+$', '', urllib.parse.unquote(source.rsplit('/', 1)[1]), flags=re.I)
    for line in text.splitlines():
        line = re.sub(r'<[^>]+>', ' ', line).strip()
        m = (re.fullmatch(r'([0-9a-fA-F]{64})\s+[* ]?(.+)', line) or
             re.fullmatch(r'SHA256\s*\((?P<n>.+)\)\s*=\s*(?P<h>[0-9a-fA-F]{64})', line))
        if m:
            sha, name = (m['h'], m['n']) if 'h' in m.groupdict() else m.groups()
        elif re.fullmatch(r'[0-9a-fA-F]{64}', line):
            sha, name = line, alone
        else:
            continue
        name = name.strip().replace('\\', '/').rsplit('/', 1)[-1]
        if name.lower().endswith('.iso') and not ARCH.search(name) and not LATER_DISC.search(name) and re.fullmatch(r'[ -~]{5,200}', name):
            yield sha.lower(), name


def one(url, names, key):
    data = get(url)
    if data is None:
        return []
    name = url.rsplit('/', 1)[1]
    good = None
    if b'-----BEGIN PGP SIGNED MESSAGE-----' in data:
        good = verify(data, None, key)
    else:
        for end in SIGNATURE:
            for sig in (name + end, os.path.splitext(name)[0] + end):
                if good is None and sig in names and sig != name:
                    content = get(url[:-len(name)] + sig) or b''
                    # CentOS signs a copy of the list.
                    good = verify(content, None, key) if b'PGP SIGNED MESSAGE' in content else verify(data, content, key)
    return [(sha, iso, good is not None) for sha, iso in parse((data if good is None else good).decode('utf-8', 'replace'), url)]


def moving(name):
    """True if the name does not say which version it is, so that a new file gets the same one."""
    if re.search(r'(?i)latest|current|snapshot|testing|daily|weekly|-Media\.iso|^(Rocky|AlmaLinux)-\d+-(?!.*\d{6})', name):
        return True
    rest = re.sub(r'(?i)x86[_-]64|amd64|i[3-6]86|arm64|aarch64|x64|x86|64-?bit|32-?bit|loong(arch)?64|sha256', '', name)
    return not re.search(r'\d', rest)


def load(path):
    known, current = {}, None
    if os.path.exists(path):
        for line in open(path, encoding='ascii'):
            line = line.rstrip('\n')
            if line.startswith('= '):
                current = known.setdefault(line[2:], {})
            elif re.match(r'[0-9a-f]{64} [SsUu] ', line):
                current[line[67:], line[:64]] = line[65] in 'Ss'
    return known


def save(path, known):
    count = {}
    for entries in known.values():
        for name, sha in entries:
            count.setdefault(name.lower(), set()).add(sha)
    # The installers and the menu show this date. It stays if there is nothing new.
    date = time.strftime('%Y-%m-%d', time.gmtime())
    if os.path.exists(path) and known == load(path):
        with open(path, encoding='ascii') as f:
            old = re.search(r'^# Updated: (\d{4}-\d\d-\d\d)$', f.read(1000), re.M)
        date = old[1] if old else date
    with open(path, 'w', encoding='ascii', newline='\n') as f:
        f.write('# SHA-256 checksums of ISO files, as their distributions publish them. Made by build/iso-hashes.py.\n'
                '# S: the signature of the checksum was verified. U: there was none that could be verified.\n'
                '# Small letter: other files have or will get the same name, so another checksum means nothing.\n'
                '# Updated: %s\n' % date)
        for distro in sorted(known, key=str.lower):
            f.write('= %s\n' % distro)
            for (name, sha), signed in sorted(known[distro].items()):
                flag = 'S' if signed else 'U'
                f.write('%s %s %s\n' % (sha, flag.lower() if moving(name) or len(count[name.lower()]) > 1 else flag, name))


def expand(address):
    """{4..6} in an address stands for 4, 5 and 6, for servers without a list of their files."""
    m = re.search(r'\{(\d+)\.\.(\d+)\}', address)
    if not m:
        return [address]
    return [a for i in range(int(m[1]), int(m[2]) + 1) for a in expand(address[:m.start()] + str(i) + address[m.end():])]


def collect(line, known):
    name, key, depth, skip, tops = line.rstrip('\n').split('\t')
    key = os.path.join(HERE, 'iso-keys', key + '.gpg')
    start, entries, files = time.time(), {}, {}
    with concurrent.futures.ThreadPoolExecutor(8) as walk, concurrent.futures.ThreadPoolExecutor(8) as read:
        tops = [t for top in tops.split() for t in expand(top)]
        for url, names in find(walk, [t for t in tops if t.endswith('/') and not t.startswith('page:')], '' if skip == '-' else skip, int(depth)):
            files[url] = read.submit(one, url, names, key)
        for url in tops:
            for u in page(url[5:]) if url.startswith('page:') else () if url.endswith('/') else (url,):
                files[u] = read.submit(one, u, {u.rsplit('/', 1)[1] + e for e in SIGNATURE}, key)
        for f in files.values():
            for sha, iso, signed in f.result():
                entries[iso, sha] = entries.get((iso, sha), False) or signed
    with lock:
        old = known.setdefault(name, {})
        new = len(set(entries) - set(old))
        for k, signed in entries.items():
            old[k] = old.get(k, False) or signed
        if not old:
            del known[name]
        save(OUT, known)
    print('%-16s %5d ISO files, %5d new, %5d signed, %4d checksum files, %3d s%s' %
          (name, len(old), new, sum(old.values()), len(files), time.time() - start, '' if entries else '   NOTHING FOUND'), flush=True)
    return bool(entries)


def main():
    known = load(OUT)
    lines = [x for x in open(os.path.join(HERE, 'iso-sources.tsv'), encoding='utf-8') if x.strip() and not x.startswith('#')]
    if len(sys.argv) > 1:
        lines = [x for x in lines if x.split('\t')[0] in sys.argv[1:]]
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        good = list(pool.map(lambda x: collect(x, known), lines))
    return 0 if good and all(good) else 1


if __name__ == '__main__':
    sys.exit(main())
