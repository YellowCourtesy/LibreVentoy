#!/usr/bin/env python3
"""Collect the checksums that distributions publish for their ISO files.

build/iso-hashes.py [NAME...]    all distributions of build/iso-sources.tsv, or only these

Writes INSTALL/ventoy/iso_known.txt, which "Check ISOs" and the boot menu use
without internet. Entries that are already there stay, because many mirrors
delete old versions. It never downloads an ISO. A checksum only counts as
signed if its signature is right:
- build/iso-keys/NAME.gpg: gpgv accepts it with these keys.
- build/iso-keys/NAME.pub: a cosign key that signs the ISO file itself. Such a
  signature is made of the SHA-256, so the ISO is not needed to check it.
- build/iso-keys/NAME.sigstore: the first line is a pattern for the workflow on
  GitHub that signs. Its signature is next to the checksum file, or the second
  line is where GitHub has the attestation of a SHA-256. This needs cosign.
All are SHA-256, apart from the distributions that publish only SHA-512 or MD5,
and old files of Windows that only have a SHA-1.
Those have "other" in the last column of iso-sources.tsv.

Some distributions sign only a part of their checksums, but one of their
developers signs a copy in a git repository. build/iso-confirm.tsv has those.
Such a checksum gets a mark of its own, because the key belongs to one person.

Older Windows files are from a copy of Microsoft's catalog that a third party
publishes, the MVS dump. They have the mark t. Their names are never compared,
because some checksums in the catalog are said to be wrong.

build/iso-done.txt has the folders of old releases, which the next run skips:
everything in them was read, and nothing in them changed for a year. A folder
is read again if its server shows a newer date for it. All folders of a
distribution are read again if its line in iso-sources.tsv or its keys change.
After a change of this script that finds more files, delete iso-done.txt.

The two files in the repository come only from the workflow on GitHub, which
proves it, see build/iso-proof.sh. Do not commit the ones of a run elsewhere.

Written by Claude. SPDX-License-Identifier: GPL-3.0-or-later
"""
import base64, concurrent.futures, datetime, gzip, hashlib, html, io, json, os, re, shutil, sqlite3, subprocess, sys, tempfile, threading, time, traceback, urllib.parse, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', 'INSTALL', 'ventoy', 'iso_known.txt')
DONE = os.path.join(HERE, 'iso-done.txt')
OLD = (datetime.date.today() - datetime.timedelta(days=365)).isoformat()
MONTHS = 'JanFebMarAprMayJunJulAugSepOctNovDec'
MAX_FILE = 16 << 20
SUMS = re.compile(r'(sha-?256|checksum|digests|signed-hashes)', re.I)
SUMS_OTHER = re.compile(r'\.iso\.(sha512|md5)(sum)?$', re.I)
SIGNATURE = ('.gpg', '.sign', '.asc', '.sig')
OTHER = re.compile(r'(\.(torrent|zsync|jigdo|template|list|manifest|log|iso|img|xz|zst|gz|bz2|zip|rpm|packages|json|txt\.mirrorlist|mirrorlist|metalink|meta4)$)|sha512|sha1|md5|b2sum', re.I)
# LibreVentoy starts nothing on these, so their files would only make the list longer.
ARCH = re.compile(r'(^|[^a-z0-9])(alpha|arm|armel|armhf|armv[567]\w*|hppa|ia64|mips|mipsel|powerpc|ppc|ppc64|ppc64el|ppc64le|s390|s390x|sparc|sparc64|m68k|riscv64|powerpcspe|source|src)([^a-z0-9]|$)', re.I)
# Only the first disc of a set starts.
LATER_DISC = re.compile(r'-(CD|DVD|BD|DLBD|BDDL)-?([2-9]|[1-9]\d+)\.iso$', re.I)
# Its links to files end with "/download". Without that, it answers with a web page.
SOURCEFORGE = re.compile(r'https://sourceforge\.net/projects/[^/]+/files/')
COPY, UNSIGNED, DEVELOPER, SIGNED = 0, 1, 2, 3       # how a checksum was verified, the higher one counts
FLAGS = 'TUDS'
limits = {}
requests = {}       # for the messages about the progress
running = set()
not_sha256 = set()  # checksums that are only as long as one
lock = threading.Lock()
cosign_lock = threading.Lock()      # cosign saves the keys of Sigstore in the home folder, so one at a time


def get(url):
    """The content of url, or None. At most 4 requests to one server at a time."""
    server = urllib.parse.urlsplit(url).netloc
    with lock:
        limit = limits.setdefault(server, threading.Semaphore(4))
        requests[server] = requests.get(server, 0) + 1
    headers = {'User-Agent': 'iso-hashes/1.0'}
    if SOURCEFORGE.match(url) and not url.endswith(('/', '/download')):
        url += '/download'
    if server == 'api.github.com' and os.environ.get('GH_TOKEN'):       # without it, all runs of GitHub share a small limit
        headers['Authorization'] = 'Bearer ' + os.environ['GH_TOKEN']
    for wait in (2, 10, 30, 0):
        try:
            with limit, urllib.request.urlopen(urllib.request.Request(url, headers=headers), timeout=40) as r:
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


def day(text):
    """The first date in the text as 2026-12-30, or '' if there is none. Servers write 2026-12-30, 2026-Dec-30 or 30-Dec-2026."""
    m = re.search(r'\b(\d{4})-(\d\d|[A-Z][a-z]{2})-(\d\d)\b|\b(\d\d)-([A-Z][a-z]{2})-(\d{4})\b', text)
    if not m:
        return ''
    y, mon, d = (m[1], m[2], m[3]) if m[1] else (m[6], m[5], m[4])
    if not mon.isdigit():
        if MONTHS.find(mon) % 3:
            return ''
        mon = '%02d' % (MONTHS.index(mon) // 3 + 1)
    return '%s-%s-%s' % (y, mon, d)


def links(url):
    """Names of the files and folders (with "/") in a folder of a web server, each with its date. None if there is no answer."""
    data = get(url)
    if data is None:
        return None
    out = {}
    # Each part begins with an address and ends before the next one, so the date in it belongs to it.
    for part in re.split(r'(?<![:\w])href=', data.decode('utf-8', 'replace'), flags=re.I)[1:]:
        m = re.match(r'''["']?([^"'\s>?#]+)''', part)
        full = urllib.parse.urljoin(url, html.unescape(m[1])) if m else ''
        if SOURCEFORGE.match(url):
            full = '' if '{{' in full else full[:-len('/download')] if full.endswith('/download') else full     # {{ is in a template
        if full.startswith(url) and re.fullmatch(r'[^/]+/?', full[len(url):]):
            name = full[len(url):]
            # A name can have a date in it, which is not the one of the file.
            rest = re.sub(r'^.*?(</a>|$)', '', part[m.end():], count=1, flags=re.S | re.I)
            out[name] = max(out.get(name, ''), day(rest))
    return out


def page(url):
    """The checksum files that a web page has links to, on any server."""
    text = html.unescape((get(url) or b'').decode('utf-8', 'replace'))
    found = {urllib.parse.urljoin(url, u) for u in re.findall(r'''href=["']?([^"'\s>]+)|(https?://[^"'\s<>()\\]+)''', text) for u in u if u}
    return {u for u in found if u.startswith('http') and SUMS.search(u.rsplit('/', 1)[-1]) and '.iso' in u and
            not u.endswith(SIGNATURE) and not OTHER.search(re.sub(r'\.iso(?=[.-])', '', u.rsplit('/', 1)[-1]))}


def wanted(name, other):
    """True if this is a checksum file. other: also take SHA-512 and MD5."""
    return bool(other and SUMS_OTHER.search(name) or SUMS.search(name) and not name.lower().endswith(SIGNATURE) and
                not OTHER.search(re.sub(r'\.iso(?=[.-])', '', name)))


def find(pool, tops, skip, depth, done, seen, other=False):
    """Yield (address of a checksum file, names next to it) below the folders. seen gets all folders that were read."""
    todo = {pool.submit(links, u): (u, 0) for u in tops}
    while todo:
        for f in concurrent.futures.wait(todo, return_when=concurrent.futures.FIRST_COMPLETED)[0]:
            url, level = todo.pop(f)
            names = f.result()
            seen[url] = (level, names)
            for n in names or ():
                if n.endswith('/'):
                    if url + n in done and '' < names[n] < OLD:
                        continue
                    if level < depth and not ARCH.search(n) and not (skip and re.search(skip, urllib.parse.unquote(url + n))):
                        todo[pool.submit(links, url + n)] = (url + n, level + 1)
                elif wanted(n, other):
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


def cosign(command, bundle, workflow, *more, data=b''):
    """True if cosign accepts the signature of a workflow on GitHub."""
    if not shutil.which('cosign'):
        print('  cosign is missing, so this counts as not signed:', workflow, file=sys.stderr)
        return False
    with tempfile.TemporaryDirectory() as d:
        paths = [os.path.join(d, 'bundle'), os.path.join(d, 'data')]
        for path, content in zip(paths, (bundle, data)):
            with open(path, 'wb') as f:
                f.write(content)
        with cosign_lock:
            r = subprocess.run(['cosign', command, '--bundle', paths[0], '--certificate-identity-regexp', workflow, '--certificate-oidc-issuer',
                                'https://token.actions.githubusercontent.com', *more] + ([paths[1]] if data else []), capture_output=True, timeout=120)
        if r.returncode:
            print('  cosign:', r.stderr.decode('utf-8', 'replace').strip()[-300:], file=sys.stderr)
        return r.returncode == 0


def verify_iso(sha, url, key):
    """True if the distribution signed the ISO with this SHA-256, and url is the address of the ISO. See the start of this file."""
    if os.path.exists(key + '.pub'):
        try:
            signature = base64.b64decode(get(url + '.sig') or b'', validate=True)
        except ValueError:
            return False
        with tempfile.TemporaryDirectory() as d:
            paths = [os.path.join(d, 'sha'), os.path.join(d, 'sig')]
            for path, content in zip(paths, (bytes.fromhex(sha), signature)):
                with open(path, 'wb') as f:
                    f.write(content)
            return bool(signature) and subprocess.run(['openssl', 'pkeyutl', '-verify', '-pubin', '-inkey', key + '.pub', '-in', paths[0], '-sigfile', paths[1],
                                                       '-pkeyopt', 'digest:sha256'], capture_output=True).returncode == 0
    if os.path.exists(key + '.sigstore'):
        workflow, *address = open(key + '.sigstore', encoding='ascii').read().split()
        for a in json.loads(get(address[0] + sha) or b'{}').get('attestations', []) if address else ():
            if a.get('bundle') and cosign('verify-blob-attestation', json.dumps(a['bundle']).encode(), workflow, '--digest', sha, '--digestAlg', 'sha256', '--type', 'slsaprovenance1'):
                return True
    return False


def from_microsoft(text, url):
    """Lines like those of a checksum file, from a download page of Microsoft. Its table has only the languages, so the names are made here."""
    m = re.search(r'(Windows \d+) \d{4} Update\W+(?:l\W+)?Version (\d\dH\d)', text)
    rows = re.findall(r'<tr>\s*<td[^>]*>\s*([^<]+?)\s+(64|32)-bit\s*</td>\s*<td[^>]*>\s*([0-9A-Fa-f]{64})\s*</td>', text)
    if not m or not rows:
        print('  failed: no version or no checksums on', url, file=sys.stderr)
        return
    for language, bits, sha in rows:
        yield '%s  %s %s %s %s.iso' % (sha, m[1], m[2], html.unescape(language), 'Arm64' if url.endswith('arm64') else {'64': 'x64', '32': 'x86'}[bits])


def from_dump(data):
    """(checksum, name of the ISO) of Windows from the MVS dump, https://awuctl.github.io/mvs/. SHA-1 only for the files that have nothing else there."""
    with tempfile.TemporaryDirectory() as d:
        path = os.path.join(d, 'db')
        with gzip.open(io.BytesIO(data)) as f, open(path, 'wb') as out:
            out.write(f.read(MAX_FILE * 8))
        db = sqlite3.connect('file:%s?mode=ro' % path, uri=True)
        try:
            rows = db.execute("SELECT DISTINCT lower(files.sha2), lower(files.sha1), files.name FROM files JOIN products ON products.id = files.product "
                              "WHERE files.name LIKE '%.iso' AND (trim(products.name) LIKE 'Windows%' OR trim(products.name) LIKE 'Hyper-V Server%')").fetchall()
        finally:
            db.close()
    sums = [(sha2 if re.fullmatch('[0-9a-f]{64}', sha2 or '') else sha1, name) for sha2, sha1, name in rows]
    return [(sha, name) for sha, name in sums if re.fullmatch('[0-9a-f]{64}|[0-9a-f]{40}', sha or '') and re.fullmatch(r'[ -~]{5,200}', name)]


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


def parse(text, source, other=False):
    """Yield (checksum, name of the ISO)."""
    digits = '[0-9a-fA-F]{64}' + ('|[0-9a-fA-F]{128}|[0-9a-fA-F]{32}' if other else '')
    if text.lstrip().startswith('{'):
        text = '\n'.join(from_json(json.loads(text)))
    if source.startswith('https://www.microsoft.com/'):
        text = '\n'.join(from_microsoft(text, source))
    alone = re.sub(r'([.-](sha256(sums?)?(\.txt)?|checksum|sha512(sum)?|md5(sum)?))+$', '', urllib.parse.unquote(source.rsplit('/', 1)[1]), flags=re.I)
    kind = 'SHA256'
    for line in text.splitlines():
        line = re.sub(r'<[^>]+>', ' ', line).strip()
        # GParted and Clonezilla have all kinds in one file, and a B3SUM is as long as a SHA-256.
        head = re.match(r'#+ *(\w+?)SUMS?\b', line)
        kind = head[1].upper() if head else kind
        if kind.startswith('B'):
            not_sha256.update(re.findall(r'^[0-9a-f]{64}(?= )', line))
            continue
        m = (re.fullmatch(r'(' + digits + r')\s+[* ]?(.+)', line) or
             re.fullmatch(r'SHA256\s*\((?P<n>.+)\)\s*=\s*(?P<h>[0-9a-fA-F]{64})', line))
        if m:
            sha, name = (m['h'], m['n']) if 'h' in m.groupdict() else m.groups()
        elif re.fullmatch(digits, line):
            sha, name = line, alone
        else:
            continue
        name = name.strip().replace('\\', '/').rsplit('/', 1)[-1]
        if name.lower().endswith('.iso') and not ARCH.search(name) and not LATER_DISC.search(name) and re.fullmatch(r'[ -~]{5,200}', name):
            yield sha.lower(), name


def finished(seen, failed, done):
    """The folders to skip next time: all in them is old and was read. Only the highest ones."""
    good = {}
    for url in sorted(seen, key=len, reverse=True):     # what is inside comes first
        level, names = seen[url]
        # Kali makes the torrents again and again, also for old releases.
        good[url] = bool(level and names) and not any(f.startswith(url) for f in failed) and all(
            n.endswith('.torrent') or '' < date < OLD and good.get(url + n, True) for n, date in names.items())
    # Folders in it that were already done and skipped are not in seen.
    new = {u for u, ok in good.items() if ok} | (done - set(seen))
    return {u for u in new if not any(u != v and u.startswith(v) for v in new)}


def load_done():
    done, current = {}, None
    if os.path.exists(DONE):
        for line in open(DONE, encoding='ascii'):
            line = line.rstrip('\n')
            if line.startswith('= '):
                name, mark = line[2:].rsplit(' ', 1)
                current = done.setdefault(name, (mark, set()))[1]
            elif line.startswith('http'):
                current.add(line)
    return done


def save_done(done):
    with open(DONE + '.new', 'w', encoding='ascii', newline='\n') as f:
        f.write('# Folders of old releases that iso-hashes.py has read and skips. Made by build/iso-hashes.py.\n'
                '# After the name: a checksum of its line in iso-sources.tsv and its keys.\n')
        for name in sorted(done, key=str.lower):
            if done[name][1]:
                f.write('= %s %s\n' % (name, done[name][0]) + ''.join(u + '\n' for u in sorted(done[name][1])))
    os.replace(DONE + '.new', DONE)


def one(url, names, key, other=False):
    """A list of (checksum, name of the ISO, how it was verified), and if everything could be read."""
    data = get(url)
    if data is None:
        return [], False
    if url.endswith('.sqlite.gz'):
        return [(sha, iso, COPY) for sha, iso in from_dump(data)], True
    complete = True
    name = url.rsplit('/', 1)[1]
    good = None
    if b'-----BEGIN PGP SIGNED MESSAGE-----' in data:
        good = verify(data, None, key)
    elif os.path.exists(key):
        for end in SIGNATURE:
            for sig in (name + end, os.path.splitext(name)[0] + end):
                if good is None and sig in names and sig != name:
                    content = get(url[:-len(name)] + sig)
                    # names is a set if it is only a guess what is there, see collect
                    complete = complete and (content is not None or isinstance(names, set))
                    content = content or b''
                    # CentOS signs a copy of the list.
                    good = verify(content, None, key) if b'PGP SIGNED MESSAGE' in content else verify(data, content, key)
    stem = key[:-len('.gpg')]
    if good is None and os.path.exists(stem + '.sigstore'):
        bundle = get(url + '.sigstore.json') if '.sigstore' not in url else None
        if bundle and cosign('verify-blob', bundle, open(stem + '.sigstore', encoding='ascii').read().split()[0], data=data):
            good = data
    return [(sha, iso, SIGNED if good is not None or len(sha) == 64 and verify_iso(sha, url[:-len(name)] + iso, stem) else UNSIGNED)
            for sha, iso in parse((data if good is None else good).decode('utf-8', 'replace'), url, other)], complete


def confirm(name):
    """The SHA-256 checksums that a developer of the distribution signed, see iso-confirm.tsv."""
    sums = set()
    for line in open(os.path.join(HERE, 'iso-confirm.tsv'), encoding='utf-8'):
        if line.startswith('#') or line.split('\t')[0] != name:
            continue
        key, addresses = line.rstrip('\n').split('\t')[1:]
        with tempfile.TemporaryDirectory() as d:
            home, repo = os.path.join(d, 'gpg'), os.path.join(d, 'repo')
            os.mkdir(home, 0o700)
            # Without the settings of this computer, which could name other programs or keys.
            env = {**os.environ, 'GNUPGHOME': home, 'GIT_CONFIG_GLOBAL': os.devnull, 'GIT_CONFIG_NOSYSTEM': '1', 'GIT_TERMINAL_PROMPT': '0'}

            def run(*command, **more):
                return subprocess.run(command, env=env, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=300, **more)

            run('gpg', '--batch', '--import', os.path.join(HERE, 'iso-keys', 'developers', key + '.gpg'), check=True)
            for address in addresses.split():
                # --bare: no file of the repository is written as a file. git compares all content with the commits.
                try:
                    if run('git', 'clone', '-q', '--bare', address, repo).returncode == 0:
                        break
                except subprocess.TimeoutExpired:
                    pass
                shutil.rmtree(repo, ignore_errors=True)
            else:
                print('  failed:', addresses, file=sys.stderr)
                continue
            git = ('git', '-C', repo)
            read, commits, good = set(), 0, 0
            for commit in run(*git, 'log', '--format=%G? %H', check=True).stdout.decode().splitlines():
                state, commit = commit.split()
                commits += 1
                # git help log: G is a good signature, U a good one with unknown validity, as the key is not marked as trusted here.
                if state not in 'GU':
                    continue
                good += 1
                for entry in run(*git, 'ls-tree', '-r', '-z', commit, check=True).stdout.decode('utf-8', 'replace').split('\0'):
                    m = re.match(r'100\d{3} blob ([0-9a-f]+)\t(.*)', entry, re.S)
                    if m and SUMS.search(m[2]) and m[1] not in read:
                        read.add(m[1])
                        text = run(*git, 'cat-file', 'blob', m[1], check=True).stdout.decode('utf-8', 'replace')
                        sums |= {sha for sha, _ in parse(text, address + '/') if len(sha) == 64}
            print('  %s: %d of %d commits signed by a developer, %d checksums' % (address, good, commits, len(sums)), file=sys.stderr)
    return sums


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
            elif re.match(r'([0-9a-f]{64}|[0-9a-f]{128}|[0-9a-f]{40}|[0-9a-f]{32}) [SsDdUut] ', line):
                sha, flag, name = line.split(' ', 2)
                current[name, sha] = FLAGS.index(flag.upper())
    return known


def save(path, known):
    count = {}
    for entries in known.values():
        for name, sha in entries:
            count.setdefault((name.lower(), len(sha)), set()).add(sha)
    # The installers and the menu show this date. It stays if there is nothing new.
    date = time.strftime('%Y-%m-%d', time.gmtime())
    if os.path.exists(path) and known == load(path):
        with open(path, encoding='ascii') as f:
            old = re.search(r'^# Updated: (\d{4}-\d\d-\d\d)$', f.read(1000), re.M)
        date = old[1] if old else date
    # First next to it, so that a cancelled run never leaves half a file.
    with open(path + '.new', 'w', encoding='ascii', newline='\n') as f:
        f.write('# Checksums of ISO files, as their distributions publish them. SHA-256 if there is one. Made by build/iso-hashes.py.\n'
                '# S: the signature of the distribution was verified. U: there was none that could be verified.\n'
                '# D: only the signature of a developer of the distribution was verified, made with a personal key.\n'
                '# t: from a third party that copied the catalog of Microsoft. The names of these are not compared. Some only have a SHA-1.\n'
                '# Small letter: other files have or will get the same name, so another checksum means nothing.\n'
                '# Updated: %s\n' % date)
        for distro in sorted(known, key=str.lower):
            f.write('= %s\n' % distro)
            for (name, sha), signed in sorted(known[distro].items()):
                flag = FLAGS[signed]
                f.write('%s %s %s\n' % (sha, flag.lower() if signed == COPY or moving(name) or len(count[name.lower(), len(sha)]) > 1 else flag, name))
    os.replace(path + '.new', path)


def expand(address):
    """{4..6} in an address stands for 4, 5 and 6, for servers without a list of their files."""
    m = re.search(r'\{(\d+)\.\.(\d+)\}', address)
    if not m:
        return [address]
    return [a for i in range(int(m[1]), int(m[2]) + 1) for a in expand(address[:m.start()] + str(i) + address[m.end():])]


def report():
    """A line each minute with what is still running, so that a long run does not look like a stuck one."""
    start, before = time.time(), {}
    while True:
        time.sleep(60)
        with lock:
            now, names = dict(requests), sorted(running)
        busy = sorted(((n - before.get(s, 0), s, n) for s, n in now.items() if n > before.get(s, 0)), reverse=True)
        print('%3d min, still running: %s. %s' % ((time.time() - start) / 60, ', '.join(names),
              ', '.join('%s: %d requests' % (s, n) for _, s, n in busy[:3]) or 'No new requests'), file=sys.stderr, flush=True)
        before = now


def collect(line, known, all_done):
    name, key, depth, skip, tops, *other = line.rstrip('\n').split('\t')
    with lock:
        running.add(name)
    stem = os.path.join(HERE, 'iso-keys', key)
    key = stem + '.gpg'
    start, entries, files, seen, failed = time.time(), {}, {}, {}, []
    mark = hashlib.sha256(line.encode() + b''.join(open(stem + e, 'rb').read() for e in ('.gpg', '.pub', '.sigstore') if os.path.exists(stem + e))).hexdigest()[:16]
    done = all_done[name][1] if name in known and all_done.get(name, ('',))[0] == mark else set()
    with concurrent.futures.ThreadPoolExecutor(8) as walk, concurrent.futures.ThreadPoolExecutor(8) as read:
        tops = [t for top in tops.split() for t in expand(top)]
        for url, names in find(walk, [t for t in tops if t.endswith('/') and not t.startswith('page:')], '' if skip == '-' else skip, int(depth), done, seen, other):
            files[url] = read.submit(one, url, names, key, other)
        for url in tops:
            if '*' in url:          # stands for the name of each folder on that page
                folder, rest = url.split('*', 1)
                names = links(folder)
                if names is None:
                    failed.append(url)
                for n in names or ():
                    if n.endswith('/'):
                        u = folder + n[:-1] + rest.replace('*', n[:-1])
                        files[u] = read.submit(one, u, (), key)
                continue
            for u in page(url[5:]) if url.startswith('page:') else () if url.endswith('/') else (url,):
                files[u] = read.submit(one, u, {u.rsplit('/', 1)[1] + e for e in SIGNATURE}, key)
        for url, f in files.items():
            found, complete = f.result()
            if not complete:
                failed.append(url)
            for sha, iso, signed in found:
                entries[iso, sha] = max(entries.get((iso, sha), COPY), signed)
    try:
        confirmed = confirm(name)
    except Exception:       # what was read above still counts, and the list keeps the old marks
        traceback.print_exc()
        confirmed = set()
    with lock:
        running.discard(name)
        old = known.setdefault(name, {})
        new = len(set(entries) - set(old))
        for k, signed in entries.items():
            old[k] = max(old.get(k, COPY), signed)
        for k in list(old):
            if k[1] in not_sha256:      # from before 1.1.19-1.35
                del old[k]
            elif k[1] in confirmed:
                old[k] = max(old[k], DEVELOPER)
        if not old:
            del known[name]
        save(OUT, known)
        all_done[name] = (mark, finished(seen, failed, done))
        save_done(all_done)
    print('%-16s %5d ISO files, %5d new, %5d signed, %4d by a developer, %4d checksum files, %3d old folders skipped, %2d files failed, %3d s%s' %
          (name, len(old), new, list(old.values()).count(SIGNED), list(old.values()).count(DEVELOPER), len(files), len(done - set(seen)), len(failed), time.time() - start, '' if entries or done else '   NOTHING FOUND'), flush=True)
    return bool(entries or done)


def safe(line, known, done):
    """An error in one distribution shows at once and does not stop the others."""
    try:
        return collect(line, known, done)
    except Exception:
        name = line.split('\t')[0]
        with lock:
            running.discard(name)
        print('%-16s ERROR, see the log' % name, flush=True)
        traceback.print_exc()
        return False


def main():
    known, done = load(OUT), load_done()
    # Now and not after half an hour: can the files be written?
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    save(OUT, known)
    save_done(done)
    threading.Thread(target=report, daemon=True).start()
    lines = [x for x in open(os.path.join(HERE, 'iso-sources.tsv'), encoding='utf-8') if x.strip() and not x.startswith('#')]
    if len(sys.argv) > 1:
        lines = [x for x in lines if x.split('\t')[0] in sys.argv[1:]]
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        good = list(pool.map(lambda x: safe(x, known, done), lines))
    return 0 if good and all(good) else 1


if __name__ == '__main__':
    sys.exit(main())
