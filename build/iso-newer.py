#!/usr/bin/env python3
"""For each known ISO file, find a newer one of the same kind, for "Check ISOs".

Usage: iso-newer.py OUTPUT      build/pack.sh uses it

It reads INSTALL/ventoy/iso_known.txt and build/iso-support.txt, and needs no
internet. Two files are of the same kind if their names have the same words,
such as "debian", "netinst" and "amd64", in any order. The numbers between them
are the version. Files whose names do not say the version are left out, and test
versions never count as newer.

The output has blocks: "> NEWER FILES" (up to two, or none), "! DATE" until
which the distribution has updates for this version (or none), and then the
names of the files for which this is true.

build/pack.sh runs it with Python 3.7 (Debian 10, see Dockerfile.pack).

Written by Claude. SPDX-License-Identifier: GPL-3.0-or-later
"""
import collections, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
KNOWN = os.path.join(HERE, '..', 'INSTALL', 'ventoy', 'iso_known.txt')
SUPPORT = os.path.join(HERE, 'iso-support.txt')

ARCH = [(r'x86[-_]64[-_]v\d|amd64v\d', 'x86_64_v'), (r'arm64[-_]aarch64|arm64|aarch64', 'arm64'), (r'x86[-_]64|amd64|x64|64[-_ ]?bits?', 'x86_64'),
        (r'i[3-6]86|x86|386|32[-_ ]?bits?', 'x86'), (r'loong(?:arch)?64', 'loong64')]
ARCH = [(re.compile(r'(?<![a-z0-9])(?:%s)(?![a-z0-9])' % p), name) for p, name in ARCH]
TEST = re.compile(r'(\d*)(alpha|beta|rc|cr|pre|preview|test|testing|dev|snapshot|daily|unstable|weekly|nightly|w\d+|rtm)\d*$')
NO_VERSION = {'latest', 'current'}
# Words that changed from one version to the next, although the kind stayed the same
SAME = {
    'Ubuntu': {'live'},                                             # the server since 20.04
    'Fedora': {'desktop'},                                          # KDE since 42
    'Solus': {'release'},
    'EndeavourOS': set('x86_64 apollo artemis atlantis cassini endeavour galileo ganymede gemini mercury titan triton neo nova'.split()),
}


def kind(distro, name):
    """(words, version, is it a test version), or None if the name has no version."""
    text = re.sub(r'\.iso$', '', name.lower())
    if distro == 'openSUSE':
        text = re.sub(r'^(agama-installer\.\w+)-\d+\.\d+\.\d+-', r'\1-', text)      # the version of the installer
        text = re.sub(r'tumbleweed(.*)snapshot(\d{8})', r'tumbleweed\1\2', text)
        text = re.sub(r'(build|snapshot)\d+(\.\d+)*', '', text)
    if distro == 'NixOS':
        text = re.sub(r'\.[0-9a-f]{10,12}(?=-)', '', text)                          # the commit
    if distro == 'Microsoft':
        text = re.sub(r'\b(\d\d)h(\d)\b', r'\1 \2', text)                          # 26H2
    words, version, test, respin = set(), [], False, None
    for pattern, arch in ARCH:
        text, n = pattern.subn('', text)
        if n:
            words.add(arch)
    for part in re.split(r'[-_.+ ~()]+', text):
        if not part or re.match(r'(linux|build)\d+$', part):                        # Manjaro: the kernel
            continue
        m = re.match(r'(v|r|u)?(\d+)$', part)
        letter = re.match(r'(\d+)([a-d])$', part)
        date = re.match(r'(\d{8})t(\d{4,6})z?$', part)
        if part in NO_VERSION:
            return None
        if m and m[1] == 'r' and version:
            respin = int(m[2])
        elif m:
            version.append(int(m[2]))
        elif letter:                                                                # Kali Linux 2019.1a
            version += [int(letter[1]), ord(letter[2]) - 96]
        elif date:                                                                  # Gentoo
            version += [int(date[1]), int(date[2])]
        elif TEST.match(part):
            test = True
            version += [int(part[:len(TEST.match(part)[1])])] if TEST.match(part)[1] else []
        else:
            words.add(part)
    words -= SAME.get(distro, set())
    if distro == 'EndeavourOS' and version:
        if version[0] <= 12 and len(version) > 1 and version[1] >= 2000:            # month and year
            version[:2] = version[1], version[0]
        version[0] += 2000 if version[0] < 100 else 0
    if distro == 'Alpine Linux' and version and version[0] > 1000:                  # edge
        test = True
    if distro == 'Debian' and version and version[0] >= 100:                        # Debian 5.0.10 is "5010"
        return None
    if respin is not None:                                                          # "18-r3" is newer than 18 and older than 18.1
        version = (version + [0, 0])[:max(2, len(version))] + [respin]
    while len(version) > 1 and version[-1] == 0:
        version.pop()
    return (frozenset(words), tuple(version), test) if version and words else None


def newer(own, others):
    """Up to two (version, name): the newest one of the same branch, such as 24.04.4 for 24.04.1, and the newest one of all."""
    found = [x for x in others if x[0] > own]
    if not found:
        return []
    newest = max(found)
    for n in (len(own), len(own) - 1):
        branch = [x for x in found if n and x[0][:n] == own[:n]]
        if branch and max(branch) != newest:
            return [max(branch), newest]
        if branch:
            break
    return [newest]


def load():
    known, current = {}, None
    for line in open(KNOWN, encoding='ascii'):
        line = line.rstrip('\n')
        if line.startswith('= '):
            current = known.setdefault(line[2:], [])
        elif not line.startswith('#') and ' t ' not in line[:67]:      # not the ones that a third party copied
            current.append(line.split(' ', 2))
    support, current = {}, None
    if os.path.exists(SUPPORT):
        for line in open(SUPPORT, encoding='utf-8'):
            line = line.rstrip('\n')
            if line.startswith('= '):
                name, pattern = line[2:].split('\t')
                current = support.setdefault(name, (re.compile(pattern), {}))[1]
            elif not line.startswith('#'):
                version, date = line.split(' ')
                version = [int(x) for x in version.split('.')]
                while len(version) > 1 and version[-1] == 0:
                    version.pop()
                current[tuple(version)] = date
    return known, support


def blocks(known, support):
    """(newer files, date) -> names"""
    out = collections.defaultdict(set)
    for distro, entries in known.items():
        kinds = {name: kind(distro, name) for _, _, name in entries}
        groups, same = collections.defaultdict(list), collections.defaultdict(list)
        for name, k in kinds.items():
            if k and not k[2]:
                groups[k[0]].append((k[1], name))
        for checksum, _, name in entries:
            if kinds[name]:
                same[checksum].append(name)
        pattern, dates = support.get(distro, (None, {}))
        for names in same.values():
            name = max(names, key=lambda n: (len(kinds[n][1]), n))     # the name that says most
            words, version, _ = kinds[name]
            found = [n for _, n in newer(version, groups[words])]
            date = ''
            if pattern and pattern.search(name):
                date = next((dates[version[:n]] for n in range(len(version), 0, -1) if version[:n] in dates), '')
            out[', '.join(found), date].add(name)
    return out


def main():
    out = blocks(*load())
    with open(sys.argv[1], 'w', encoding='ascii', newline='\n') as f:
        f.write('# Newer ISO files of the same kind, and until when a version has updates. Made by build/iso-newer.py.\n')
        for (files, date), names in sorted(out.items()):
            f.write('> %s\n! %s\n' % (files, date) + ''.join(n + '\n' for n in sorted(names)))
    print('%d ISO files, %d with a newer one, %d with a date' % (sum(map(len, out.values())), sum(len(v) for k, v in out.items() if k[0]), sum(len(v) for k, v in out.items() if k[1])))


if __name__ == '__main__':
    main()
