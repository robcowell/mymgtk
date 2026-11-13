#!/usr/bin/env python3
"""compare_ticks.py HATARI_PSG_TRACE ENGINE_TRACE: two replayers' YM register writes compared call by call (each
call starts with its write of register 0): the tone periods of the channels with tone on, the mixer, the noise
period (when a channel has noise on) and the buzzer (period and shape, when a channel uses it). Volumes are left
out: timer effects (SID) write them between calls, at moments that differ between two emulators. Aligned at the
first call with a volume set (give or take three); the first calls that differ are listed.

Hatari's trace: --trace psg_write (TOS's own writes left out); the engine's: MYM_TRACE ("cycle reg value pc")."""
import sys


def hatari(path):
    out, sel = [], 0
    for line in open(path):
        p = line.split()
        if len(p) < 4 or p[1] != 'write' or not p[2].startswith('ff88'):
            continue
        a, v = p[2].split('=')
        v = int(v, 16)
        if a == 'ff8800':
            sel = v
        elif int(line.split('pc=')[1].split()[0], 16) < 0xe00000:
            out.append((sel & 15, v))
    return out


def engine(path):
    return [(int(p[1]) & 15, int(p[2])) for p in (line.split() for line in open(path)) if len(p) >= 3]


def calls(writes):
    res, reg = [], [0] * 16
    for r, v in writes:
        if r == 0:
            res.append(tuple(reg))
        reg[r] = v
    first = next((i for i, t in enumerate(res) if any(t[8:11])), len(res))
    return res[first:]


def heard(t, buzz):
    """what can be heard of a call's registers: a period only where it sounds (buzz: the buzzer is in use)"""
    tones = tuple(t[2 * c] | (t[2 * c + 1] & 15) << 8 if not t[7] >> c & 1 else None for c in range(3))
    noise = t[6] & 31 if (t[7] & 0x38) != 0x38 else None
    return tones + (t[7] & 63, noise) + ((t[11] | t[12] << 8, t[13] & 15) if buzz else ())


def differ(a, b):
    buzz = any(r & 16 for r in a[8:11] + b[8:11])        # (volume bit 4: a channel on the buzzer)
    return heard(a, buzz) != heard(b, buzz)


h, o = calls(hatari(sys.argv[1])), calls(engine(sys.argv[2]))
best = None
for shift in range(-3, 4):                              # (the first calls can be a call apart)
    hh, oo = h[max(0, shift):], o[max(0, -shift):]
    n = min(len(hh), len(oo))
    bad = [i for i in range(n) if differ(hh[i], oo[i])]
    if best is None or len(bad) < len(best[0]):
        best = (bad, hh, oo, n)
bad, h, o, n = best
print(f"{n} calls compared: {n - len(bad)} the same (periods, mixer, noise, buzzer), {len(bad)} differ")
for i in bad[:5]:
    print(f"  call {i}: original {heard(h[i], True)} vol {h[i][8:11]}\n           mymgtk   {heard(o[i], True)} vol {o[i][8:11]}")
