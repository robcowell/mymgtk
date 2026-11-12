#!/usr/bin/env python3
"""compare_audio.py HATARI.WAV MYMGTK.WAV: the two recordings aligned (Hatari's starts at boot) by their 10 ms
loudness envelopes, then compared by level per band and by 2048-point spectrogram frames (phase-blind: the
noise generator and the tone phases after boot differ between the two)."""
import sys
import wave

import numpy as np


def load(p):
    w = wave.open(p)
    a = np.frombuffer(w.readframes(w.getnframes()), dtype='<i2').reshape(-1, w.getnchannels()).astype(float)
    return a.mean(1) / 32768, w.getframerate()


h, r = load(sys.argv[1])
o, r2 = load(sys.argv[2])
assert r == r2, "the two must have the same rate"
hop = r // 100


def env(x):
    x = x - np.convolve(x, np.ones(hop) / hop, 'same')
    return np.sqrt(np.add.reduceat(x * x, np.arange(0, len(x) - hop, hop)) / hop)


eh, eo = env(h), env(o)
seg = eo[100:900]
cs = [np.corrcoef(eh[k:k + 800], seg)[0, 1] for k in range(0, len(eh) - 800)]
k = int(np.nanargmax(cs))
shift = k * hop - 100 * hop
L, o0 = int(r * 6), r * 2
b = o[o0:o0 + L] - o[o0:o0 + L].mean()


def at(s):
    x = h[o0 + s:o0 + s + L]
    return x - x.mean()


best = max(range(shift - hop * 2, shift + hop * 2), key=lambda s: np.dot(at(s), b))
a = at(best)
print(f"aligned (loudness correlation {cs[k]:.2f}); rms Hatari {a.std():.4f}, mymgtk {b.std():.4f}")
f = np.fft.rfftfreq(L, 1 / r)
Sa, Sb = np.abs(np.fft.rfft(a * np.hanning(L))), np.abs(np.fft.rfft(b * np.hanning(L)))
for lo, hi in [(0, 200), (200, 1000), (1000, 4000), (4000, 10000), (10000, 25000)]:
    m = (f >= lo) & (f < hi)
    print(f"  {lo:5d}-{hi:5d} Hz: mymgtk {20 * np.log10(Sb[m].sum() / Sa[m].sum()):+.1f} dB")
N, win = 2048, np.hanning(2048)


def sg(x):
    return np.array([20 * np.log10(np.abs(np.fft.rfft(x[i:i + N] * win)) + 1e-6) for i in range(0, len(x) - N, N)])


SA, SB = sg(a), sg(b)
band = slice(int(60 * N / r), int(12000 * N / r))
pc = [np.corrcoef(SA[i, band], SB[i, band])[0, 1] for i in range(len(SA))]
pk = np.mean([abs(np.argmax(SA[i, band]) - np.argmax(SB[i, band])) <= 1 for i in range(len(SA))])
print(f"spectrogram: median frame correlation {np.median(pc):.3f}; strongest partial in the same bin in {100 * pk:.0f}% "
      f"of frames; level {np.mean(SB[:, band] - SA[:, band]):+.2f} dB")
