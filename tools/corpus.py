"""Find maxYMiser-written SNDH files in a folder (ICE-depacked): print version info, copy them out.

python3 -I corpus.py <sndh folder> <out folder>
"""
import collections
import re
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent / "ext"))
from unice import unice  # noqa: E402

src, out = Path(sys.argv[1]), Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
found = []
fails = 0
for f in sorted(src.rglob("*.sndh")) + sorted(src.rglob("*.SND")):
    b = f.read_bytes()
    if b[:4] == b"ICE!":
        try:
            b = unice(b)
        except Exception:
            fails += 1
            continue
    if b"maxYMiser" not in b and b"maxymiser" not in b.lower():
        continue
    conv = re.search(rb"CONV([ -~]*)", b[:800])
    rep = re.search(rb"maxYMiser replay routine by gwEm[ -~]*?\(c\) (\d{4})", b)
    year = re.search(rb"YEAR([ -~]*)", b[:800])
    tail = b"Ey up Grazey" in b[-20:]
    rel = f.relative_to(src)
    name = "__".join(rel.parts)
    (out / name).write_bytes(b)
    found.append((str(rel), conv.group(1).decode(errors="replace") if conv else "", rep.group(1).decode() if rep else "?",
                  year.group(1).decode(errors="replace") if year else "", len(b), b[:4].hex(), tail))
by = collections.Counter(r[2] for r in found)
print(len(found), "maxYMiser files;", fails, "ICE failures; by replay (c) year:", sorted(by.items()))
hdr = collections.Counter(r[5] for r in found)
print("first bytes:", hdr.most_common(12))
convs = collections.Counter(re.sub(r"\d{4}", "YYYY", r[1]) for r in found)
print("CONV:", convs.most_common(8))
print("with 'Ey up Grazey' trailer:", sum(r[6] for r in found))
(out / "INDEX.tsv").write_text("\n".join("\t".join(map(str, r)) for r in found) + "\n")
