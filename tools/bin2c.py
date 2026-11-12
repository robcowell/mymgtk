#!/usr/bin/env python3
"""bin2c.py <file> <symbol> > out.c: a binary file as a C array (and its length)."""
import sys

data = open(sys.argv[1], "rb").read()
name = sys.argv[2]
print(f"/* generated from {sys.argv[1]} by tools/bin2c.py */")
print(f"const unsigned int {name}_len = {len(data)};")
print(f"const unsigned char {name}[] = {{")
for i in range(0, len(data), 16):
    print("    " + ", ".join(f"0x{b:02x}" for b in data[i:i + 16]) + ",")
print("};")
