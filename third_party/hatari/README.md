# From Hatari 2.4.1

[Hatari](https://www.hatari-emu.org/) (github.com/hatari/hatari, tag v2.4.1) is distributed under the GNU General
Public License, version 2 or (at your option) any later version (`gpl.txt` here). mymgtk uses it under
version 3 (mymgtk's `LICENSE`).

- `ym2149_fixed_vol.h`: the YM2149's output level for every combination of three fixed volumes, as measured on
  a real ST by Paulo Simoes (copyright 2012 Paulo Simoes), unchanged.
- `src/engine/ym2149.c` ports the YM2149 parts of Hatari's `src/sound.c` (the 250 kHz counters, the envelope
  blocks, the 32x32x32 table built from the measured one, the PWM alias filter, the weighted-average
  resampler, the DC filter), and `src/engine/dmasound.c` the STe parts of `src/dmaSnd.c` (the DMA FIFO and
  frames, the microwire, the LMC1992's volume and its bass/treble filter, the mixing with the YM), so that
  mymgtk sounds as Hatari does.
