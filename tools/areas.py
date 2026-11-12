"""Tag each routine of the listing by the hardware it touches and the strings it references; print
contiguous areas. python3 -I areas.py listing.asm strings.txt"""
import collections
import re
import sys

HW = [("YM", r"\$(ffff)?88[0-9a-f]{2}\b|\$8800|\$8802"), ("MFP", r"\$(ffff)?fa[0-9a-f]{2}\b"),
      ("DMA", r"\$(ffff)?89[0-9a-f]{2}\b"), ("ACIA/MIDI", r"\$(ffff)?fc0[0-6]\b"),
      ("VIDEO", r"\$(ffff)?82[0-9a-f]{2}\b|\$(ffff)?8[0-9a-f]{3}0a"), ("VEC", r"\$(70|68|134|120|110|114|118)\.w"),
      ("GEMDOS", r"GEMDOS"), ("XBIOS", r"XBIOS"), ("LINEA", r"dc\.w\s+\$a00")]
strings = {}
for ln in open(sys.argv[2]):
    a, _, s = ln.rstrip("\n").partition(" ")
    strings[int(a, 16)] = s
subs = collections.OrderedDict()
cur = None
for ln in open(sys.argv[1]):
    m = re.match(r"^(sub_[0-9a-f]+|start):$", ln.strip())
    if m:
        cur = m.group(1)
        subs[cur] = {"tags": collections.Counter(), "strs": [], "n": 0}
        continue
    if cur is None or not re.match(r"^[0-9a-f]{5}\s", ln):
        continue
    s = subs[cur]
    s["n"] += 1
    for name, rx in HW:
        if re.search(rx, ln, re.I):
            s["tags"][name] += 1
    for m in re.finditer(r"d_([0-9a-f]{5})", ln):
        a = int(m.group(1), 16)
        if a in strings and len(strings[a].strip()) > 3:
            s["strs"].append(strings[a].strip()[:28])
for name, s in subs.items():
    if s["tags"] or s["strs"]:
        t = " ".join(f"{k}{v}" for k, v in s["tags"].most_common())
        print(f"{name} n={s['n']:4} {t:40} {'; '.join(dict.fromkeys(s['strs']))[:90]}")
