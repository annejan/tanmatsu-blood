#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
"""Time for each function in a part of a badge profile (100 samples a second).

    tools/profile_functions.py blood-profile.bin application.elf [from to]

from, to: seconds after the first sample. Needs riscv32-esp-elf-nm on the PATH.
"""
import bisect
import collections
import struct
import subprocess
import sys

data = open(sys.argv[1], 'rb').read()
count = len(data) // 92
first, last = (int(float(x) * 100) for x in sys.argv[3:5]) if len(sys.argv) > 4 else (0, count)
names = []
for line in subprocess.run(['riscv32-esp-elf-nm', '-Cn', sys.argv[2]], capture_output=True, text=True, check=True).stdout.splitlines():
    part = line.split(None, 2)
    if len(part) == 3 and part[1] in 'tTwW':
        names.append((int(part[0], 16), part[2].split('(')[0]))
start = [n[0] for n in names]


def name(pc):
    return names[bisect.bisect(start, pc) - 1][1]


work, callers, waiting = collections.Counter(), collections.defaultdict(collections.Counter), 0
for i in range(first, min(last, count)):
    s = struct.unpack_from('<23I', data, i * 92)
    if s[2] & 255 == 2:
        waiting += 1
        continue
    work[name(s[0])] += 1
    callers[name(s[0])][name(s[1])] += 1
total = sum(work.values())
print(f'{total} samples at work, {waiting} waiting')
for f, n in work.most_common(30):
    print(f'{100 * n / total:5.1f}%  {f:28} from ' + ', '.join(f'{c} {k}' for c, k in callers[f].most_common(3)))
