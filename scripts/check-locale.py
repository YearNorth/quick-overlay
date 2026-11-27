#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 YearNorth
# Every text the code asks for, by a literal key, is in every locale, and the locales have the
# same keys: a key missing shows up in OBS as the key itself ("Rundown.Edit").
import pathlib
import re
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '.')
pattern = re.compile(r'(?:\btext|obs_module_text)\("([A-Za-z][A-Za-z0-9.]*)"\)')
used = set()
for path in (root / 'src').rglob('*.cpp'):
    used |= set(pattern.findall(path.read_text(encoding='utf-8')))

locales = {}
for path in sorted((root / 'data' / 'locale').glob('*.ini')):
    keys = set()
    for line in path.read_text(encoding='utf-8').splitlines():
        m = re.match(r'([A-Za-z][A-Za-z0-9.]*)=', line)
        if m:
            keys.add(m.group(1))
    locales[path.name] = keys

failed = False
for name, keys in locales.items():
    for key in sorted(used - keys):
        print(f'FAIL {name}: missing {key}')
        failed = True
names = list(locales)
for other in names[1:]:
    for key in sorted(locales[names[0]] ^ locales[other]):
        print(f'FAIL {names[0]} and {other} differ on {key}')
        failed = True
if not failed:
    print(f'PASS {len(used)} keys used, {len(names)} locales with the same keys')
sys.exit(1 if failed else 0)
