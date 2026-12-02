#!/usr/bin/env python3
"""Turn '[PV] pad <frame> <mask>' lines from a spoke log into a pvprobe .input script.

usage: pads2input.py <instance.log> <out.input> [--min-start F]
Each pressed state becomes 'F:BUTTONS:N' (N = frames until the next change).
"""
import re
import sys

BITS = [(0, 'A'), (1, 'B'), (2, 'T'), (3, 'S'), (4, 'R'), (5, 'L'), (6, 'U'), (7, 'D')]

log, out = sys.argv[1], sys.argv[2]
changes = []
for line in open(log, encoding='utf-8', errors='replace'):
    m = re.match(r'\[PV\] pad (\d+) ([0-9A-Fa-f]{2})\s*$', line.strip())
    if m:
        changes.append((int(m.group(1)), int(m.group(2), 16)))

entries = []
for i, (frame, mask) in enumerate(changes):
    if not mask:
        continue
    end = changes[i + 1][0] if i + 1 < len(changes) else frame + 3
    dur = max(end - frame, 1)
    btns = ''.join(c for b, c in BITS if mask & (1 << b))
    entries.append(f'{frame}:{btns}:{dur}')

open(out, 'w').write(','.join(entries))
print(f'{log}: {len(changes)} changes -> {len(entries)} entries, last frame {changes[-1][0] if changes else 0}')
