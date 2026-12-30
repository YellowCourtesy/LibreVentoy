#!/usr/bin/env python3
"""Get from endoflife.date until when each version of a distribution has updates.

Usage: iso-support.py           writes build/iso-support.txt, from build/iso-support.tsv

Only the workflow on GitHub runs it, together with iso-hashes.py, and proves that
it made the file, see iso-proof.sh. If the website does not answer, the old
entries stay.

Written by Claude. SPDX-License-Identifier: GPL-3.0-or-later
"""
import json, os, re, sys, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'iso-support.txt')


def get(product):
    # https://endoflife.date/docs/api/v1/
    url = 'https://endoflife.date/api/v1/products/' + product
    with urllib.request.urlopen(urllib.request.Request(url, headers={'User-Agent': 'iso-hashes/1.0'}), timeout=40) as r:
        releases = json.load(r)['result']['releases']
    return ['%s %s' % (x['name'], x['eolFrom']) for x in releases
            if re.fullmatch(r'\d+(\.\d+)*', x['name']) and re.fullmatch(r'\d{4}-\d\d-\d\d', x.get('eolFrom') or '')]


def main():
    old, current, failed = {}, None, 0
    if os.path.exists(OUT):
        for line in open(OUT, encoding='utf-8'):
            line = line.rstrip('\n')
            if line.startswith('= '):
                current = old.setdefault(line[2:].split('\t')[0], [])
            elif not line.startswith('#'):
                current.append(line)
    text = '# Until when versions have updates, according to https://endoflife.date (MIT license). Made by build/iso-support.py.\n'
    for line in open(os.path.join(HERE, 'iso-support.tsv'), encoding='utf-8'):
        if line.startswith('#') or not line.strip():
            continue
        name, product, pattern = line.rstrip('\n').split('\t')
        try:
            entries = get(product)
        except Exception as e:
            print('  failed:', product, e, file=sys.stderr)
            entries, failed = old.get(name, []), 1
        print('%-16s %3d versions with an end of support' % (name, len(entries)))
        if entries:
            text += '= %s\t%s\n' % (name, pattern) + ''.join(x + '\n' for x in entries)
    with open(OUT, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)
    return failed


if __name__ == '__main__':
    sys.exit(main())
