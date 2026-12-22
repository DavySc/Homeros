# llvm-dwarfdump's resolved DW_AT_ranges per entry, in the same form: python3 rng.py EXE
import re, subprocess, sys
off = None; inr = False
for line in subprocess.Popen(['llvm-dwarfdump', '--debug-info', sys.argv[1]], stdout=subprocess.PIPE, text=True).stdout:
    m = re.match(r'0x([0-9a-f]+):\s+DW_TAG', line)
    if m: off = int(m.group(1), 16); inr = False
    if 'DW_AT_ranges' in line: inr = True
    elif re.search(r'DW_AT_', line): inr = False
    m = re.search(r'\[0x([0-9a-f]+), 0x([0-9a-f]+)\)', line)
    if inr and m and int(m.group(1), 16) < int(m.group(2), 16): print('%x %x %x' % (off, int(m.group(1), 16), int(m.group(2), 16)))
