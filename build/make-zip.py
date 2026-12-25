#!/usr/bin/env python3
"""Make a zip file that depends only on the names and contents of the files.

Usage: make-zip.py FOLDER ZIP
All files get the date in SOURCE_DATE_EPOCH.
"""
import os
import sys
import time
import zipfile

folder, target = os.path.abspath(sys.argv[1]), sys.argv[2]
date = time.gmtime(int(os.environ['SOURCE_DATE_EPOCH']))[:6]
names = sorted(os.path.join(d, f) for d, _, files in os.walk(folder) for f in files)
with zipfile.ZipFile(target, 'w', zipfile.ZIP_DEFLATED) as z:
    for name in names:
        entry = zipfile.ZipInfo(os.path.relpath(name, os.path.dirname(folder)), date)
        entry.compress_type = zipfile.ZIP_DEFLATED
        entry.external_attr = 0o644 << 16
        with open(name, 'rb') as f:
            z.writestr(entry, f.read())
