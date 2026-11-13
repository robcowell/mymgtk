# Example songs

Open them from the **Examples** menu at the top right of the window, or with `./mymgtk examples/<file>`. They
are maxYMiser SNDH files, so the real maxYMiser opens them too, and they play in any SNDH player.

| File | Song | What it shows |
|---|---|---|
| `1FIRST.SND` | First Steps | The basics: square waves and noise. A lead with a delayed vibrato (a vibrato sequence) and a portamento (`P`), chords as 3-step arpeggios (`X37` minor, `X47` major), a square bass, and drums made from noise and a falling square (a fixed-frequency sequence). The song list starts with hats only, then the beat, then the tune. |
| `2TIMERFX.SND` | Timer Effects | What the MFP's timers add (mixer sequence, low nibble): a SID lead (`5`: the timer switches the volume at the note's pitch, slightly detuned by the fixed-detune flag on the timer), a sync-buzzer bass (`B`: the timer restarts the buzzer, which is detuned up a 12th), chords on a pulse-width-modulated square (`9` with a PWM sequence), and a plain buzzer (envelope) bass. |
| `3STEDRUM.SND` | STe Drums | An STe song: drum samples on the DMA track's two channels (kick and snare on one, hats on the other; Config: DMA mode 2, DMA volume levels 2), and the LMC1992 treble opening during the intro (`U12`…`U16`). The YM has the lead, the chords and a square-plus-buzzer bass. Needs an STe. |
| `GWEM_EX1.SND`… `GWEM_EX3.SND` | Example 1-3, by gwEm | gwEm's own examples from his replayer's repository (public domain): a square and buzzer with YM digidrums, a drum loop with a buzzer and lead, and a short song using the preset patterns. |

The first three were written for mymgtk; they're CC0 (no rights reserved): take them apart and use anything in
them. They're made by `tools/mkexamples.c` (`make examples`), where each instrument, sequence and pattern is
written out with its fields named. The drum samples are synthesised there too. `make test` checks that the files
here are what it makes, and that each loads and saves back byte-identical.
