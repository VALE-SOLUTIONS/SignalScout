#!/usr/bin/env python3
"""Print the static-memory end markers and the largest BSS/data contributors from a linker map.

Used by CI when a firmware link fails with "C5 RF dump overlaps BSS" so the overage is visible.
"""
import re
import sys

LIMIT = 0x40820000
path = sys.argv[1] if len(sys.argv) > 1 else ""
try:
    lines = open(path, errors="replace").read().splitlines()
except OSError:
    print(f"no map file ({path or 'no path given'}): the link did not run, nothing to report")
    sys.exit(0)

for marker in ("_iram_end", "_data_end", "_bss_end"):
    for line in lines:
        m = re.match(r"\s+(0x[0-9a-f]+)\s+(?:PROVIDE\s*\(\s*)?(?:\w+\s*=\s*)?" + marker + r"\b", line) or \
            re.match(r"\s+(0x[0-9a-f]+)\s+" + marker + r"\s*=", line)
        if m:
            end = int(m.group(1), 16)
            print(f"{marker} = {m.group(1)}  (RF dump bank starts 0x40820000; margin {LIMIT - end:+d} bytes)")
            break

entries = []
i = 0
while i < len(lines):
    line = lines[i]
    m = re.match(r"^ (\.(?:bss|dram0\.bss|data|noinit)\S*)\s*$", line)
    if m and i + 1 < len(lines):
        line = " " + m.group(1) + " " + lines[i + 1].strip()
        i += 1
    m = re.match(r"^ (\.(?:bss|dram0\.bss|data|noinit)\S*)\s+(0x[0-9a-f]+)\s+(0x[0-9a-f]+)\s+(\S+)", line)
    if m and int(m.group(3), 16) >= 0x100:
        entries.append((int(m.group(3), 16), m.group(1), m.group(4)))
    i += 1

print("Largest static contributors (bytes, section, object):")
for size, sec, obj in sorted(entries, reverse=True)[:30]:
    print(f"{size:8d}  {sec}  {obj.split('/')[-1]}")

print("Raw marker lines:")
for line in lines:
    if re.search(r"\b_(?:iram|data|bss)_end\b", line):
        print(line.strip())
