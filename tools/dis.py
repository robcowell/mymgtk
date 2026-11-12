"""Recursive-descent disassembly of a TOS program (68000..040) with capstone.

python3 -I dis.py PROG.PRG out.asm [extra entry hex ...]

Follows control flow from the entry (TEXT+0) and from relocated pointers that land on instructions
reached by flow; marks GEMDOS/BIOS/XBIOS calls with their function numbers; prints strings in data.
"""
import re
import struct
import sys
from capstone import CS_ARCH_M68K, CS_MODE_M68K_040, Cs

GEMDOS = {0x3c: "Fcreate", 0x3d: "Fopen", 0x3e: "Fclose", 0x3f: "Fread", 0x40: "Fwrite", 0x41: "Fdelete",
          0x42: "Fseek", 0x4e: "Fsfirst", 0x4f: "Fsnext", 0x1a: "Fsetdta", 0x2f: "Fgetdta", 0x3b: "Dsetpath",
          0x47: "Dgetpath", 0x0e: "Dsetdrv", 0x19: "Dgetdrv", 0x48: "Malloc", 0x49: "Mfree", 0x4a: "Mshrink",
          0x09: "Cconws", 0x02: "Cconout", 0x07: "Crawcin", 0x0b: "Cconis", 0x20: "Super", 0x30: "Sversion",
          0x4c: "Pterm", 0x00: "Pterm0", 0x2a: "Tgetdate", 0x2c: "Tgettime", 0x36: "Dfree"}
XBIOS = {0x02: "Physbase", 0x03: "Logbase", 0x04: "Getrez", 0x05: "Setscreen", 0x06: "Setpalette",
         0x07: "Setcolor", 0x0c: "Midiws", 0x0e: "Iorec", 0x1a: "Jdisint", 0x1b: "Jenabint", 0x1f: "Xbtimer",
         0x20: "Dosound", 0x22: "Kbdvbase", 0x25: "Vsync", 0x26: "Supexec", 0x40: "Blitmode", 0x58: "VsetMode",
         0x80: "locksnd", 0x81: "unlocksnd", 0x86: "soundcmd", 0x8b: "devconnect"}

prog = open(sys.argv[1], "rb").read()
_m, tl, dl, bl, sl, _r, _f, _a = struct.unpack(">HIIIIIIH", prog[:28])
img = bytearray(prog[28:28 + tl + dl])
# relocation table
relocs = set()
p = 28 + tl + dl + sl
first = struct.unpack(">I", prog[p:p + 4])[0]
p += 4
if first:
    off = first
    relocs.add(off)
    while p < len(prog):
        b = prog[p]
        p += 1
        if b == 0:
            break
        if b == 1:
            off += 254
            continue
        off += b
        relocs.add(off)
size = tl + dl
md = Cs(CS_ARCH_M68K, CS_MODE_M68K_040)
md.detail = False

insns = {}
todo = [0] + [int(x, 16) for x in sys.argv[3:]]
labels = {0: "start"}
BRANCH = re.compile(r"^(b(ra|sr|hi|ls|cc|cs|ne|eq|vc|vs|pl|mi|ge|lt|gt|le)|db\w+)(\.[bwls])?$")
STOP = {"rts", "rte", "rtr", "jmp", "bra", "illegal"}
targets_from_reloc = []


def decode_one(a):
    for ins in md.disasm(bytes(img[a:a + 10]), a, 1):
        return ins
    return None


while todo:
    a = todo.pop()
    while 0 <= a < tl and a not in insns:
        ins = decode_one(a)
        if ins is None:
            break
        insns[a] = ins
        mn = ins.mnemonic
        ops = ins.op_str
        base = mn.split(".")[0]
        t = None
        m = re.search(r"\$([0-9a-f]+)$", ops)
        if BRANCH.match(mn) and m:
            t = int(m.group(1), 16)
        elif base in ("jsr", "jmp") and "(pc)" in ops:
            m2 = re.match(r"\$([0-9a-f]+)\(pc\)", ops)
            if m2:
                t = int(m2.group(1), 16)
        elif base in ("jsr", "jmp", "lea", "pea", "move") and (a + 2) in relocs or (a + 4) in relocs:
            # absolute operand, relocated: a pointer into the program
            for r in (a + 2, a + 4, a + 6):
                if r in relocs and r < a + ins.size:
                    v = struct.unpack(">I", img[r:r + 4])[0]
                    if base in ("jsr", "jmp") and v < tl:
                        t = v
                    elif v < size:
                        labels.setdefault(v, f"d_{v:05x}")
        if t is not None and 0 <= t < tl:
            labels.setdefault(t, f"L_{t:05x}" if base not in ("bsr", "jsr") else f"sub_{t:05x}")
            if base in ("bsr", "jsr") or base == "jmp" and "(pc)" not in ops:
                labels[t] = f"sub_{t:05x}"
            todo.append(t)
        if base in STOP or (base in ("jmp",)):
            break
        a += ins.size
# relocated longs inside text that weren't instructions: pointer tables -> candidate code
covered = set()
for a, ins in insns.items():
    covered.update(range(a, a + ins.size))
for r in sorted(relocs):
    if r not in covered and r + 4 <= len(img):
        v = struct.unpack(">I", img[r:r + 4])[0]
        if v < size:
            labels.setdefault(v, f"p_{v:05x}")
            targets_from_reloc.append(v)


def trapname(a):
    """Function number pushed before a trap: the last move.w #$n,-(sp) within 6 instructions."""
    ins = insns[a]
    num = None
    prev = a
    for _ in range(6):
        cand = [x for x in insns if x < prev and x + insns[x].size == prev]
        if not cand:
            break
        prev = cand[0]
        m = re.match(r"#\$([0-9a-f]+), -\(a7\)", insns[prev].op_str)
        if insns[prev].mnemonic in ("move.w",) and m:
            num = int(m.group(1), 16)
            break
    tr = ins.op_str
    table = GEMDOS if tr == "#$1" else XBIOS if tr == "#$e" else {}
    if num is None:
        return ""
    return f"  ; {('GEMDOS' if tr == '#$1' else 'XBIOS' if tr == '#$e' else 'BIOS')} ${num:x} {table.get(num, '')}"


out = open(sys.argv[2], "w")
calls = []
a = 0
while a < size:
    if a in labels:
        out.write(f"\n{labels[a]}:\n")
    if a in insns:
        ins = insns[a]
        ops = ins.op_str
        for t, name in ((int(m.group(1), 16), None) for m in re.finditer(r"\$([0-9a-f]{3,})", ops)):
            if t in labels:
                ops = ops.replace(f"${t:x}", labels[t], 1)
        note = trapname(a) if ins.mnemonic == "trap" else ""
        if note:
            calls.append((a, note))
        out.write(f"{a:05x}  {img[a:a + ins.size].hex():<20} {ins.mnemonic:<8} {ops}{note}\n")
        a += ins.size
    else:
        # data: strings or bytes until the next instruction/label
        e = a + 1
        while e < size and e not in insns and e not in labels:
            e += 1
        chunk = bytes(img[a:e])
        pos = 0
        for m in re.finditer(rb"[ -~]{5,}\x00?", chunk):
            if m.start() > pos:
                out.write(f"{a + pos:05x}  db {chunk[pos:m.start()][:48].hex()}{'...' if m.start() - pos > 48 else ''}\n")
            out.write(f"{a + m.start():05x}  str {m.group().rstrip(bytes([0])).decode()!r}\n")
            pos = m.end()
        if pos < len(chunk):
            out.write(f"{a + pos:05x}  db {chunk[pos:][:48].hex()}{'...' if len(chunk) - pos > 48 else ''}\n")
        a = e
out.close()
print(f"text {tl}, {len(insns)} instructions, {len(labels)} labels, {len(relocs)} relocations, "
      f"{len(targets_from_reloc)} relocated longs not in code", file=sys.stderr)
from collections import Counter
print(Counter(n.split(' ', 3)[-1].strip() for _, n in calls).most_common(40), file=sys.stderr)
