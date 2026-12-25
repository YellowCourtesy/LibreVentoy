#!/usr/bin/env python3
"""Check that all languages have the same texts in the same order.

Usage: check-languages.py languages.json

The Windows installer finds a text by its place and not by its name. See
Ventoy2Disk/Ventoy2Disk/Language.h and StickCheck/stickcheck.h.
"""
import json
import os
import re
import sys

repo = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
with open(sys.argv[1], encoding="utf-8-sig") as f:
    languages = json.load(f)
with open(os.path.join(repo, "Ventoy2Disk", "Ventoy2Disk", "Language.h")) as f:
    order = re.findall(r"^\s*(STR_\w+)(?: = 0)?,", f.read(), re.M)
with open(os.path.join(repo, "StickCheck", "stickcheck.h")) as f:
    checks = {"STR_CHECK_" + name: text for name, text in re.findall(r'^    X\((\w+), +"(.*)"\)', f.read(), re.M)}

for language in languages:
    name = language["name"]
    if [key for key in language if key.startswith("STR_")] != order + list(checks):
        sys.exit(f"{name}: the texts are not the ones of Language.h and stickcheck.h in the same order")
    for key, english in checks.items():
        text = language[key]
        if text.count("%s") != english.count("%s") or text.count("%") != text.count("%s") or len(text) > 1000:
            sys.exit(f"{name}: {key} does not fit the English text")
        if name.startswith("English") and text != english:
            sys.exit(f"{name}: {key} is not the text in stickcheck.h")
