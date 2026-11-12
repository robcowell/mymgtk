#!/usr/bin/env python3
"""compare_ym.py HATARI_PSG_TRACE ENGINE_TRACE: YM register writes from Hatari (--trace psg_write) against
mymgtk's engine (MYM_TRACE lines "cycle reg value pc"): the sequence in order, each register's values, and the
periods between writes from one piece of code (the timer effects)."""
import collections
import sys

FRAME = 160256          # STe PAL: CPU cycles per VBL (Hatari's video_cyc restarts each frame)

hatari, times_h = [], collections.Counter()
sel, frame, last, prev = 0, 0, -1, {}
for line in open(sys.argv[1]):
    p = line.split()
    if len(p) < 4 or p[1] != 'write' or not p[2].startswith('ff88'):
        continue
    vc = int(p[3].split('=')[1])
    if vc < last:
        frame += 1
    last = vc
    pc = int(line.split('pc=')[1].split()[0], 16)
    a, v = p[2].split('=')
    v = int(v, 16)
    if a == 'ff8800':
        sel = v
        continue
    if pc >= 0xe00000:                  # (TOS's own writes)
        continue
    hatari.append((sel, v))
    t, k = frame * FRAME + vc, (sel, pc)
    if k in prev and t - prev[k] < 20000:
        times_h[t - prev[k]] += 1
    prev[k] = t

ours, times_o, prev = [], collections.Counter(), {}
for line in open(sys.argv[2]):
    t, r, v, pc = map(int, line.split())
    ours.append((r, v))
    k = (r, pc)
    if k in prev and t - prev[k] < 20000:
        times_o[t - prev[k]] += 1
    prev[k] = t

n = min(len(hatari), len(ours))
first = next((i for i in range(n) if hatari[i] != ours[i]), n)
regs_h, regs_o = collections.defaultdict(list), collections.defaultdict(list)
for r, v in hatari[:n]:
    regs_h[r].append(v)
for r, v in ours[:n]:
    regs_o[r].append(v)
same = sum(1 for r in regs_h if regs_h[r][:len(regs_o[r])] == regs_o[r][:len(regs_h[r])])
print(f"{len(hatari)} writes in Hatari, {len(ours)} in mymgtk; identical in order for {first}; "
      f"registers with identical value streams {same}/{len(regs_h)}")
print("  periods between writes, Hatari:", times_h.most_common(5))
print("  periods between writes, mymgtk:", times_o.most_common(5))
