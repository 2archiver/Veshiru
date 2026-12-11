#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Count which functions a clang -fprofile-use build matched, from the build log.

Needs -mllvm -pgo-warn-missing-function so that functions with no profile record are reported.
A function is counted once however many translation units define it.
"""
import re
import sys

MISMATCH = re.compile(r'function control flow change detected \(hash mismatch\) (\S+)')
MISSING = re.compile(r'no profile data available for function (\S+)')

mismatch, missing = set(), set()
for line in open(sys.argv[1], encoding='utf-8', errors='replace'):
    m = MISMATCH.search(line)
    if m:
        mismatch.add(m.group(1))
        continue
    m = MISSING.search(line)
    if m:
        missing.add(m.group(1))
missing -= mismatch
print(f'{sys.argv[2]}: hash mismatch {len(mismatch)}, no profile record {len(missing)}')
