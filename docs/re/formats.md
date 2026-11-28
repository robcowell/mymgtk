# maxYMiser file formats: .MYS, .MYV, .MYI and maxYMiser SNDH

Sources: replayer `replay.s/sndh.s` + `trakdata.s` (maxYMiser_replay tag 1.67), `SOURCE/MULTSNDH.S`, `PLAY_BIN.S`,
the manual (man_v167.txt), and the editor disassembly `notes/mym2mb.asm` (unpacked MYM_2MB.PRG v1.67, TEXT offsets).
All multi-byte values are **big-endian**. Offsets are hex unless written in decimal.

Provenance tags used below:

- **[R]** read from the replayer source.
- **[E]** read from the editor disassembly (save/load routines: `sub_342cc` SNDH save, `sub_34478` MYV save,
  `sub_34528` MYS save, `sub_34588` MYI save, `sub_35f5c` pattern packer, `sub_36012` unpacker,
  `sub_3776e/37726` used-pattern scan, `sub_37846/377fe` used-sequence scan, `sub_346fc` SNDH load,
  `sub_349a6` MYV load, `sub_34ae6` MYS load, `sub_34bcc` MYI load, `sub_2cc8c` TC tag).
- **[V]** verified against the example files with `notes/mymfmt.py` / `notes/myi_check.py` (results in section 9).

Editor memory map (useful because every file block is a straight dump of it) [E]:

| editor address | contents | file block |
|---|---|---|
| `$37fd8`–`$46d83` (`$edac` bytes) | live replayer = SNDH header + code + replayer vars, ending with `voicedatapoint` | SNDH code block |
| `$46d84` | `trakerdatapoint` (in memory; rewritten at save) | |
| `$46d88` | `digi0point`..`digi7point` (8 self-relative longs) | MYV +0 |
| `$46da8` | `"MYM1INST"` | MYV +20 |
| `$46db0` | 32 instruments × 64 bytes | MYV +28 |
| `$475b0` | digiparams, 8 × 4 bytes | MYV +828 |
| `$475d0` | 256 sequences × 128 bytes | MYV +848 |
| `$4f5d0` | `"MYM0TRAK"` | MYS +0 |
| `$4f5d8` | tracker state, 64 bytes | MYS +8 |
| `$4f618` | song list 256 × 4 | MYS +48 |
| `$4fa18` / `$4fa19` | song length / repeat | MYS +448 / +449 |
| `$4fa1a` | 256 patterns × 512 bytes, **unpacked** | (packed in file) |
| `$6fa1a` | `"MYM1DIGI"` | |
| (via digiNpoint) | 8 sample buffers | |

The tag constants are set at start-up (`$2bc4c`…): `MYM0TRAK`, `MYM1INST`, `MYM1DIGI` [E][V]. Note the
**TRAK tag says version 0, the INST/DIGI tags version 1**.

---------------------------------------------------------------------------------------------------

## 1. Pattern rows and the RLE packing

### 1.1 Row (8 bytes) — YM tracks 1-3 [R `parsetracker`, `trakdata.s`] [V]

| byte | field | values |
|---|---|---|
| 0 | note | `0` = empty (no change); `1` = note off; `2..127` = note. Note `n` indexes `squa_freq_tab` (128 entries): `n=12` is C-0 (period 7645), so octave = `n div 12 - 1`, semitone = `n mod 12` (e.g. `$45`=69=A-4, verified musical in EXAMPLE1) |
| 1 | instrument | `0` = none; `1..32` |
| 2 | volume (attenuation) | `0` = no change; `1..$F` = attenuation 1..15; `$10` = attenuation 0 (shown as "0"); replayer does `and #$F` |
| 3 | effect 1 type | ASCII `'0'..'9'`, `'A'..'Z'` (see §4), `0` = none |
| 4 | effect 1 value | `$00..$FF` |
| 5 | effect 2 type | as byte 3 |
| 6 | effect 2 value | as byte 4 |
| 7 | RLE byte | in files: number of empty rows that follow this row; in editor memory always 0 |

Note: `trakdata.s` comments list "3 effect 1 type, 4 effect 1 number" (correct); the comment in `parsetracker`
("+3 effect 1 type ;+4 effect 1 number" vs "+3 volume…") is partly garbled — the code uses 3/4 and 5/6.

### 1.2 Row — STe DMA track (track 4) [R `parsetrackste`]

| byte | field |
|---|---|
| 0 | note 1 (`0` none, `1` note off, else note; clipped `while n>=68: n-=12` unless DMA mode = MIDI) |
| 1 | sample 1 (`1..8`; >8 ignored) — setting a sample resets volume 1 to 0 |
| 2 | volume 1 (`0` none, else `&$F`) |
| 3 | note 2 |
| 4 | sample 2 |
| 5 | volume 2 |
| 6 | reserved (0) |
| 7 | RLE byte |

Channel 2 is only parsed when DMA mode (state +49) is 2 (two channels) or 4 (MIDI).

### 1.3 Packed pattern stream

A pattern is 64 rows. In a file, patterns `0..N` are stored back to back, each packed as:

```
for each kept row: 8 bytes, byte 7 = number of all-zero rows that follow it (within the pattern)
sum over kept rows of (1 + byte7) == 64 exactly
```

**Unpacker (replayer `gen_patterntab`) [R]** — builds a table of 256 pattern pointers:

```
p = pattern_data_start; i = 0
do {
    table[i++] = p
    n = 0
    do { n += 1 + p[7]; p += 8 } while (n < 64)
} while (p < pattern_data_end)
```

`pattern_data_end` is (BIN replayer) `song_start + songdatalength`; (SNDH) `digi0 - 8`, i.e. the stream must be
followed **immediately** by the 8-byte `MYM1DIGI` tag. No pattern count is stored anywhere.
At play time each channel keeps a row index (state +44..+47) into the packed rows and an RLE counter (instrument
buffer +61, DMA +7): when the counter is 0 the next packed row is parsed and the counter is loaded from its byte 7,
otherwise it is decremented. Counters are cleared at each song step.

**Editor unpacker `sub_36012` [E]**: for each 8-byte row in the stream: copy it, clear its byte 7, then append
`byte7` rows of 8 zero bytes. (It is a flat stream → flat memory; pattern boundaries are implicit.)

**Editor packer `sub_35f5c` [E] [V: re-packing reproduced every example MYS and SNDH stream byte-for-byte]**:

```
N = last_used_pattern()            # see 1.4; if none, 0
out = []
for p in 0..N:
    rows = pattern p (64 x 8 bytes, from memory)
    out += rows[0]                 # row 0 is ALWAYS emitted, even if empty
    run = 0
    for r in 1..63:
        if rows[r] has any nonzero byte (all 8 bytes tested, incl. byte 7):
            out[-1] = run          # byte 7 of the last emitted row
            out += rows[r]; run = 0
        else:
            run += 1
    out[-1] = run
```

Consequences: an entirely empty pattern is one row `00 00 00 00 00 00 00 3F`; a non-first row is never emitted if
all-zero; rows are emitted verbatim apart from byte 7. The buffer is `Malloc((N+1)*512)`.

### 1.4 Which patterns are saved: `last_used_pattern()` (`sub_3776e` + `sub_37726`) [E] [V on 9 files]

```
used = 256-entry table, cleared
L = song_length (byte); iterations = (L-1) & $FF + 1   # L=0 => 256 entries scanned
for e in 0..iterations-1:
    for t in 0..2 (and t=3 only if state[+49] (DMA mode) != 0):
        p = song[e*4+t]; if p < $F0: used[p] = 1
for t in 0..2 (and 3 if DMA mode != 0):
    used[state[+4+t]] = 1           # the "current pattern" bytes, no < $F0 test
N = highest i in 0..$EF with used[i], or 0 if none
```

So the stored count is `N+1`; unused lower-numbered patterns are still stored (as whatever is in memory, usually
one `..3F` row).

---------------------------------------------------------------------------------------------------

## 2. .MYS (song) — `sub_34528` [E], layout [R `trakdata.s`] [V]

```
+000  8      "MYM0TRAK"
+008  64     tracker/editor state (2.1)
+048  1024   song list: 256 entries x 4 bytes (pattern for track 1, 2, 3, STe DMA track)
+448  1      song length (number of entries used)
+449  1      song repeat position
+44A  ...    packed patterns 0..N (1.3), to end of file
```

`$44a` = 1098 bytes are written verbatim from `$4f5d0`, then the packed stream. No trailer, no padding.
File size = `$44a + 8 * kept_rows`.

Before writing, the editor clears in memory (so they are 0 in the file) [E, `sub_34528` + `sub_1da9a`]:
state +26 (recording), +27 (pattern play), +30 (sequence edit position), +37 (channel mutes)
(and some editor internals). All 9 examples have these 0 [V].

Loading (`sub_34ae6`) [E]: requires the first 8 bytes `MYM0TRAK`, copies 1090 bytes to `$4f5d8`, clears state +2,
unpacks the rest of the file, then sets current patterns from the song entry at the current song position.

### 2.1 Tracker state (64 bytes at +008) [R `trakdata.s`; uses in sndh.s]

Offsets relative to +008 (the replayer's `a0`). Most are editor UI state that is just saved and restored.

| off | name | meaning / replayer use |
|---|---|---|
| 0 | currentsongpos | song position (play starts here in editor; 0 outside editor) |
| 1 | currentpattpos | row in pattern (runtime) |
| 2 | currpattposedit | editor cursor row (cleared on load) |
| 3 | oldpattposedit | editor |
| 4-7 | currentpattern1..4 | patterns currently shown/playing per track |
| 8 | add | editor "Add" step |
| 9 | pastemode | 0 overwrite, 1 overlay, 2 underlay |
| A | lowlevelmask | editor column mask |
| B | scrollpattern | editor scroll flag |
| C | octave | editor keyboard octave |
| D | **songspeed** | ticks per row; row advances when tick counter (+48) reaches it. `S` effect sets it (only if ≥ 2) |
| E | **timercfreq** | replay rate in Hz (50..200); used for the SNDH `TCnnn` tag; the replayer itself does not read it |
| F | currentinstedit | editor (also: instrument saved by "save MYI") |
| 10 | destinstedit | editor |
| 11 | instrumentbank | editor |
| 12-17 | editor colours (r,g,b highlight; r,g,b mouse) | editor |
| 18 | mauspointertype | editor |
| 19 | playing | runtime |
| 1A | recording | cleared before save |
| 1B | patternplay | cleared before save |
| 1C | currentseqedit | editor |
| 1D | destseqedit | editor |
| 1E | seqeditpositon | cleared before save |
| 1F | midienables | b0 internal(0)/external(1) clock, b1 MIDI(0)/Sync24(1), b2 MIDI controllers; `S` ignored if b0 set |
| 20-23 | midiinst1..4 | editor MIDI |
| 24 | **timerenables** | b2 = timer A (YM ch A), b1 = timer B (ch B), b0 = timer D (ch C); set at init and by `Y` |
| 25 | channelmutes | b0..b4 = tracks 1..5 (cleared before save) |
| 26 | nextsongpos | runtime |
| 27 | livemode | jam mode (affects `$FD` loop patterns) |
| 28-2B | midichan1..4 | editor MIDI |
| 2C-2F | trackpattpos1..4 | runtime packed-row index per track |
| 30 | songspeedcount | runtime |
| 31 | **ste_dmasound** | 0 off, 1 one resampled DMA channel, 2 two channels, 3 one STe-native-rate channel, 4 MIDI out |
| 32 | midiinst5 | |
| 33 | midichan5 | |
| 34-37 | nextpattern1..4 | jam mode |
| 38 | **stedmavolume** | 0..3: number of extra pre-shifted DMA volume levels; a DMA note whose volume (+ track volume) is above it doesn't play [R `.dmadoresample`] |
| 39 | midilatency | |
| 3A | editorvolume | editor "Vol" (used by manual note play) |
| 3B-3F | reserved (5) | 0 in all examples |

### 2.2 Song list entries [R `playnow`, `replayrout`]

Each 4-byte entry = pattern numbers for track 1, 2, 3, DMA. Pattern numbers `$00..$EF` are real patterns.
Presets: `$FF` empty pattern, `$FE` note-off pattern (note off at row 0 only), `$FD` looping pattern
(jam mode), other `$F0..$FC` = treated as empty. An entry containing `$FD` in **any** of its 4 bytes is skipped in
normal play, except at song position 0 and at the last position (length-1). Song end: when the next position
≥ length, continue at the repeat position. Bytes beyond `length*4` are 0 in all examples [V].

---------------------------------------------------------------------------------------------------

## 3. .MYV (voice set) — `sub_34478` [E], layout [R `trakdata.s`, `setup_dma`, BIN constants] [V]

```
+000  32        digi0point..digi7point: 8 longs, each an offset from ITS OWN address to sample i
+020  8         "MYM1INST"
+028  2048      32 instruments x 64 bytes (3.1)
+828  32        digiparams: 8 x { word length; byte 0; byte 0 } (3.3)
+848  S*128     sequences 0..S-1 (3.2)
+848+S*128  8   "MYM1DIGI"
...             samples 0..7, each (length+1) bytes, back to back
```

The editor writes [E]:

- `digi0point = $28 + $828 + S*128` (= distance from +0 to sample 0, i.e. just after the DIGI tag);
- `digi(i+1)point = digi(i)point + len_i + 1 - 4` for i = 0..6;
- `$828` bytes from `$46da8` (INST tag + instruments + digiparams);
- `S*128` bytes of sequences;
- the DIGI tag;
- for each sample: `len_i + 1` bytes starting at the sample. The extra byte is whatever follows the sample in
  the editor's buffer; it was `$00` in every example (16 MYV samples, 8 per SNDH) [V], but it is **not** written
  as a constant (could be stale data if a sample was shortened with "Len" — unverified).

The replayer only needs: the 8 pointers (it adds each to its own address), digiparams at `digi0point+$828`
(`10*4 + 64*$20` in the BIN build), instruments at `+$28`, sequences at `+$848` (`2120` in the BIN build).

`S` (sequence count) = `last_used_sequence() + 1` (3.4). **It depends on the song currently in memory**, not only
on the instruments.

Loading (`sub_349a6`) [E]: requires `"MY"` at +20 and `"INST"` at +24; `"M0"` (old) or `"M1"` at +22. Then it
searches word-aligned from the start for `"MY" "M0"|"M1" "DIGI"`. The bytes from +28 to that tag go to `$46db0`
(M1: verbatim; M0: 2080 bytes verbatim then each old 64-byte sequence (31 words + len/rep word) is expanded to
128 bytes). Samples (M1) are read **sequentially** from after the tag, using the length words: for each i with
`len != 0` it copies `min(len,$7FFF)+1` bytes and skips the rest; **a sample with `len == 0` consumes no bytes**,
although the saver wrote 1 byte for it. So when an empty sample precedes a non-empty one, the editor reads the
later samples one byte early (editor bug; the replayer, which uses the pointers, is unaffected). M0 samples are
4-bit, converted through a table until a negative byte. A loader that must match the replayer should use the
pointers.

### 3.1 Instrument record (64 bytes) [R `trakdata.s`, instrument buffer comments, `parsetracker`] [V]

The replayer copies record bytes 16..63 into the channel buffer at 0..47 (buffer offset = record offset - 16).
The record offset of instrument `k` (1..32) is `+28 + (k-1)*64` in the MYV.

| rec | buf | field | notes |
|---|---|---|---|
| 0-15 | – | name | up to 15 chars + NUL, NUL padded |
| 16 | 0 | portamento flags | "de-tune matrix" bit mask: **b2 = square, b1 = buzzer, b0 = timer effect** (`getsqufreq` tests b2, `getbuzzfreq` b1, `gettimfreq` b0) |
| 17 | 1 | arpeggio flags | same bits; any nonzero enables the arp sequence |
| 18 | 2 | vibrato flags | same bits |
| 19 | 3 | transpose flags | same bits (`T` effect) |
| 20 | 4 | fixed-frequency flags | same bits |
| 21 | 5 | fixed-detune flags | same bits |
| 22-31 | 6-15 | reserved | 0 |
| 32 | 16 | sequence speed | ticks per sequence step (1 = every call); default 1 |
| 33 | 17 | pulse width | PWM timer effect; $00 = 50%, $FF = thinnest |
| 34 | 18 | buzzer wave | $0..$F (YM reg 13), used when the mixer buzzer nibble is 1 |
| 35 | 19 | start sync | 0 off / nonzero on |
| 36 | 20 | digi sample | 0 none, 1..8 |
| 37 | 21 | digi rate | MFP timer data, prescaler /4: rate = 614400/value Hz. Default $20 (19.2 kHz); `R` accepts $18..$CD |
| 38 | 22 | instrument volume | attenuation $0..$F |
| 39 | 23 | fixed detune coarse | signed semitones (or high byte of the fixed period when fixed freq + fixed detune) |
| 40 | 24 | fixed detune fine | signed period units (or low byte of the fixed period) |
| 41 | 25 | frequency resolution | 0 full, nonzero = buzzer resolution (quantise square/timer to buzzer table) |
| 42-47 | 26-31 | reserved | 0 |
| 48 | 32 | volume sequence | 0 = none, 1..255 |
| 49 | 33 | arpeggio sequence | |
| 50 | 34 | vibrato sequence | |
| 51 | 35 | mixer sequence | |
| 52 | 36 | noise sequence | |
| 53 | 37 | fixed frequency sequence | |
| 54 | 38 | timer (waveform) sequence | |
| 55 | 39 | PWM sequence | |
| 56-63 | 40-47 | reserved | 0 (copied into the buffer, unused) |

Defaults seen in empty slots: params `01 00 00 00 00 20 00 00 00 00` (speed 1, digi rate $20) in EXAMPLE1/3;
EXAMPLE2 (older) has rate 0 [V].

#### 3.1.1 The reserved bytes, and ymonkey's recipe in them

The replayer never reads buffer offsets 6-15, 25-31 or 40-47 [R: every access at those offsets in `sndh.s` is to
another structure: the YM shadow, the self-modified timer code, the DMA channel buffer]. `tests/test_reserved`
plays songs with record bytes 22-31, 42-47 and 56-63 scrambled and gets the same YM writes, cycle for cycle, and
the same sound [V]. The editor keeps them through load and save (verbatim blocks) and clears all 64 bytes when it
resets an instrument [E]. A .MYI keeps bytes 0-47 only (5.1), so 56-63 are lost there.

ymonkey keeps an instrument's recipe in **22-31 and 42-47** (16 bytes; 56-63 are left alone):

| rec | content |
|---|---|
| 22 | `'Y'` |
| 23 | version (1) |
| 24 | preset number (0 = made in the designer) |
| 25-31, 42-43 | 9 designer parameter bytes (`src/recipe.h`) |
| 44-47 | FNV-1a (32-bit, big-endian) of record bytes 16-21 and 32-41, then for each of the 8 sequence fields in order: `00` if 0, else `01`, the sequence's length and repeat bytes and its first *length* words |

The checksum covers what the instrument plays, and sequence contents rather than numbers, so a .MYI save and load
keeps the recipe. An instrument changed in mymgtk or maxYMiser no longer matches, and ymonkey treats it as a
custom instrument.

### 3.2 Sequence (128 bytes) [R `dosequences`, `SEQ_LENGTH`] [V]

```
+00  63 words   step values
+7E  1 byte     length (number of steps, 1..63)
+7F  1 byte     repeat (step index to loop to, < length)
```

Sequence `n` is at `sequences + n*128`. Sequence number 0 means "none" (the field value 0 skips the sequence);
the stored sequence 0 is conventionally empty with length 1, repeat 0. An unused sequence is 126 zero bytes +
`01 00` [V]. Words beyond `length` are kept as they are (EXAMPLE3 seq 3 and 3 library MYIs have stale words) [V].

Stepping (every `speed` ticks): output `word[counter]`, `counter += 1`; when `counter >= length`,
`counter = repeat`; if `repeat == length-1` the sequence is marked finished (value held). Meaning of the words:

| sequence | value |
|---|---|
| volume | word: volume $0..$F (0 = silent); final attenuation = volume - volume column - instrument volume - track volume |
| arpeggio | signed semitones (only if arp flags ≠ 0) |
| vibrato | signed period offset subtracted from the period (buzzer: `(v>>3 +1)>>1`) |
| mixer | `$NSBT` nibbles: N bit0 = noise on, S bit0 = square on, B = buzzer (0 off, 1 = instrument buzz wave, else this waveform), T = timer effect type (table below) |
| noise | noise period $00..$1F (+ `O` noise transpose, clamped) |
| fixed freq | absolute period; `$FFFF` = ignore for this step |
| timer | per effect: SID: list of attenuation steps (step vol = channel vol − value, max 16 steps used); sync-buzzer: buzzer waveform per step (max 8); square/buzzer FM: semitones per step; sync-buzzer FM: high byte semitones, low byte waveform |
| PWM | only the low byte is used, added to pulse width |

Timer effect type (mixer low nibble) [R `setupYMchan_MAC .timerjumptab`]:

| T | effect | | T | effect |
|---|---|---|---|---|
| 0 | none | | 9 | pulse width (PWM) |
| 1 | sync square | | B | sync buzzer |
| 2,3,4,6,7,8,A | nothing | | C | sync-buzzer FM |
| 5 | SID | | D | digidrum |
| | | | E | buzzer FM |
| | | | F | square FM |

Timer used per YM channel: A → MFP timer A, B → timer B, C → timer D (state +24 bits 2/1/0).

### 3.3 Digiparams and samples [R `setup_dma`] [V]

In the editor each sample lives in its own 32 KiB buffer, from a Start offset; the byte saved after a sample is
the next byte of its buffer (docs/re/samples.md, which also has the sample editor's functions).

`digiparams[i] = { uint16 length; uint8 0; uint8 0 }`. Samples are **signed 8-bit**, headerless (manual 7.4; the
STe path copies them raw and pre-shifts with `asr`); YM digidrums are made at init by an 8→4-bit LUT
(`digi_vol.s`). The editor caps lengths at `$7FFF` on load (manual: "up to 32kb").

### 3.4 Which sequences are saved: `last_used_sequence()` (`sub_37846` + `sub_377fe`) [E] [V on 7 of 9 files]

```
used = 256-entry table, cleared; used[0] = 1
for e in 0..song_length-1:                     # length 0 => nothing
    for t in 0..2:                             # DMA track is never scanned
        p = song[e*4+t]; if p < $F0: scan(p)
for t in 0..2: scan(state[+4+t])               # current patterns, no < $F0 test
for each of the 32 instruments: used[rec[48..55]] = 1      # all 8 sequence fields
S-1 = highest i with used[i]

scan(p): for all 64 rows of pattern p in memory:
    if fx1 type in "LAVMNFI": used[fx1 value] = 1
    if fx2 type in "LAVMNFI": used[fx2 value] = 1
```

Note that `8` (PWM sequence effect) is **not** in the list, so a sequence referenced only by `8xx` is not counted.
EXAMPLE1.MYV and EXAMPLE2.MYV store 136 sequences although their own songs and instruments use only up to 4 and 10;
all sequences above that are empty. The likely reason is that they were saved while another song was loaded (the
rule uses the song in memory); FMERGENC.SND, which really uses sequence 135, stores 136 too. Unproven.

---------------------------------------------------------------------------------------------------

## 4. Effects as the replayer implements them [R `parsefxcolumn`]

The type byte is ASCII. Types above `'Z'` and types not in the table do nothing. On a **muted** channel only
`B S U Y Z 7` run. Many effects write the channel's copy of the instrument and clear "current instrument" (buffer
+122), so the next row with the same instrument number reloads the instrument from the voice data.
`v` = effect value byte. Record field = instrument record offset (3.1).

| type | label | action |
|---|---|---|
| `1` | `.portaflags` | portamento flags (rec 16) = v |
| `2` | `.arpeggioflags` | arpeggio flags (rec 17) = v; arp sequence restarts its "finished" state |
| `3` | `.vibratoflags` | vibrato flags (rec 18) = v; unfinish vibrato seq |
| `4` | `.transposeflags` | transpose flags (rec 19) = v |
| `5` | `.fixfreqflags` | fixed-freq flags (rec 20) = v; unfinish fix seq |
| `6` | `.fixdetuneflags` | fixed-detune flags (rec 21) = v |
| `7` | `.pwms7ide` | PWM slide: signed rate v added each tick to an accumulator clamped to ±$FF; `v=$80` resets rate and accumulator; also re-enables slides after `9` |
| `8` | `.8wmseq` | PWM sequence (rec 55) = v, restart |
| `9` | `.9ulsewidth` | pulse width (rec 33) = v; PWM slides are ignored from now on |
| `A` | `.Arpeggioseq` | arp sequence (rec 49) = v, restart |
| `B` | `.patternBreak` | row := $3F, so the pattern ends after this row |
| `C` | `.startsynC` | start sync (rec 35) = v; re-sync |
| `D` | `.Detunecoarse` | rec 39 = v |
| `E` | `.dEtunefine` | rec 40 = v |
| `F` | `.Fixfreqseq` | fixed-freq sequence (rec 53) = v, restart |
| `G` | `.diGisample` | digi sample (rec 36) = v if v ≤ 8 |
| `H` | `.pitcHslide` | slide rate = −(signed v) per tick (slide accumulator); stops portamento |
| `I` | `.tImerseq` | timer sequence (rec 54) = v (no restart) |
| `J`,`K` | – | none |
| `L` | `.voLumeseq` | volume sequence (rec 48) = v, restart |
| `M` | `.Mixerseq` | mixer sequence (rec 51) = v, restart |
| `N` | `.Noiseseq` | noise sequence (rec 52) = v, restart |
| `O` | `.nOisetransp` | noise transpose (signed, runtime) = v |
| `P` | `.Portamento` | portamento rate = v, sign follows the pending glide; stops slide. A note with `P` in either column glides from the previous note (accumulator += period(old) − period(new)); with `P` on an instrument row the glide state is kept |
| `Q` | `.seQuencespeed` | sequence speed (rec 32) = v |
| `R` | `.digiRate` | digi rate (rec 37) = v if $18 ≤ v ≤ $CD |
| `S` | `.songSpeed` | song speed (state +D) = v if v ≥ 2 and internal clock |
| `T` | `.Transpose` | transpose (signed semitones, runtime) = v; applied where the transpose flags allow |
| `U` | `.Uwire` | LMC1992 (STe/TT; Falcon emulated): `00-0C` bass, `10-1C` treble, `80-A0` master volume, `C0-D0-E0` pan |
| `V` | `.Vibratoseq` | vibrato sequence (rec 50) = v, restart |
| `W` | `.buzzWave` | buzzer wave (rec 34) = v & $F; re-sync |
| `X` | `.eXtraarpeggio` | extra 3-step arp: high nibble, low nibble semitones; high nibble `$F` = 2-step |
| `Y` | `.dYnamictimer` | timer enable mask (state +24) = v & 7; timers are installed/released at once |
| `Z` | `.demoZync` | demo sync byte = v (BIN: `MUSIC+$18`; SNDH: the byte after `HDNS`) |

Note-column side effects: note `1` (and preset `$FE` at row 0) clears the whole channel buffer (instrument
unset); an instrument number different from the current one copies the 48 record bytes 16..63 and clears
runtime bytes 48..91.

---------------------------------------------------------------------------------------------------

## 5. .MYI (instrument)

### 5.1 Current format (v1.67 saver, `sub_34588`) [E only; no MYM3 file available to check]

```
+000  8      "MYM3.MYI"
+008  48     instrument record bytes 0..47 (name, flags, params) of the current instrument (state +F)
+038  8*128  the 8 sequences named by record bytes 48..55, in that order (vol, arp, vib, mix, noise, fix, timer, PWM),
             each the full 128-byte sequence (sequence 0 is written too if a field is 0)
+438  len+1  only if record byte 36 (digi sample) != 0: that sample's len+1 bytes
```

The sequence **numbers** are not saved.

### 5.2 Versions understood by the loader (`sub_34bcc`) [E]; the library's 504-byte files [V]

The first long is the version, then `".MYI"`. `v = 0..3` for `MYM0..MYM3`.

| version | sequences | sequence size in file | samples |
|---|---|---|---|
| MYM0 | 7 (no PWM) | 64 bytes = 31 words + len + repeat | 4-bit, converted until a negative byte |
| MYM1 | 7 | 64 | 8-bit |
| MYM2 | 7 | 128 (63 words + len + repeat) | 8-bit |
| MYM3 | 8 | 128 | 8-bit |

The 36 library files (`instr/*.MYI`, 504 bytes) are all `MYM0.MYI`: `8 + 48 + 7*64 = 504`, digi sample 0, every
len/rep plausible (1..31, rep < len) [V]. So the 504-byte format is known from the loader, not inferred.

Loader behaviour: copies the 48 bytes into the current instrument slot, clears its PWM sequence field, and for
each file sequence allocates the **first free sequence slot** (`sub_3781c`, using the 3.4 usage table) and writes
its number into the instrument. If a loaded sequence's data words are all 0 and its len/rep word is `$0100`, the
instrument field is set back to 0. A sample is put in the first empty sample slot (or the instrument's digi field
is cleared if none is free). **Its length is taken as `filesize - $1F8` (504) for every version**, which is right
only for 504-byte headers: for a MYM3 file it would be 576 bytes too long (editor bug; capped at `$7FFF`).

---------------------------------------------------------------------------------------------------

## 6. maxYMiser SNDH files

### 6.1 Layout written by `sub_342cc` (v1.67) [E] [V on the older-version SNDHs, see 6.4]

```
+0000   $edac     code block: copy of the editor's live replayer ($37fd8..$46d83), header tags patched
                  (its last long is voicedatapoint = 8)
+edac   4         trakerdatapoint = S*128 + $84c      (self-relative offset to the MYM0TRAK tag)
+edb0   32        digi0point = trakerdatapoint + packedlen + $44e ; digi(i+1) = digi(i) + len_i + 1 - 4
+edd0   $828      "MYM1INST" + instruments + digiparams        (identical to MYV +20)
        S*128     sequences                                     (identical to MYV +848)
        $44a      "MYM0TRAK" + state + song + len + repeat      (identical to MYS +0)
        packed    packed patterns 0..N                          (identical to MYS +44A)
        8         "MYM1DIGI"
        ...       8 samples, len_i + 1 bytes each
        14        "Ey up Grazey!!"   (v1.67 only; none of the example SNDHs, all older, has it)
```

So the SNDH holds **the same bytes as a .MYV (minus its 8 pointers) and a .MYS**, in the order
INST block, sequences, song, patterns, DIGI tag, samples — the song sits between the voice data and the
samples. The 8 digi pointers differ from the MYV's because the song is in between; the other 7 are relative and
identical. `S` and `N` follow the same rules (1.4, 3.4) [V].

Before saving: the editor restores the self-modified interrupt code from `interruptbackup` (`sub_3844e`), clears
state +26/+27/+30/+37, and sets the TIME word.

How the replayer finds its data [R]: `voicedatapoint` (a label just after the code) holds the offset to
`digi0point` (always 8: it is followed by `trakerdatapoint` and then the pointers);
`a0 = trakerdatapoint + (trakerdatapoint) + 8` is the tracker state; voice data = `voicedatapoint +
(voicedatapoint)`; pattern end = `digi0 - 8`. In the editor the label `editortag` lies just **before** the blob
(address −4, set to `"EDIT"`); in a standalone SNDH those 4 bytes are whatever precedes the file in memory.

### 6.2 Header tags inside the code block [R `sndh.s` +0..+$BA; E; V]

| off | bytes | content |
|---|---|---|
| 00 | 12 | `bra.w init`, `bra.w exit`, `bra.w play` (1.67: `60 00 02 A8 60 00 03 8E 60 00 25 56`) |
| 0C | 4 | `SNDH` |
| 10 | 4+27+1 | `COMM` + artist (≤ 26 chars, NUL padded to 27) + even pad 0 |
| 30 | 4+27+1 | `TITL` + title, same |
| 50 | 32 | `RIPP` `Not ripped (original track)` NUL |
| 70 | 4+36 | `CONV` `maxYMiser by Gareth Morris (c) 2025` NUL (older: `…2021`) — the loader checks this text, minus the year, to recognise a maxYMiser SNDH |
| 98 | 4+5+1 | `YEAR` + 4 digits (editor config "Year") NUL + pad |
| A2 | 5 | `##01` NUL |
| A7 | 6 | `TC` + 3 ASCII digits of state +E if ≥ 100, else 2 digits + NUL; then NUL (`sub_2cc8c`) |
| AE | 4+2 | `TIME` + word seconds; 0 = loops forever. Set only if the "time" checkbox is on: `units + 10*tens + 60*minutes` from the play timer digits |
| B4 | 4 | `HDNS` |
| B8 | 1+1 | demo sync byte (0) + pad |
| BA | | 1.67: banner text ` -*- maxYMiser replay routine … -*- `, `aboutv.txt`, then code. Older replayers: code starts here |

### 6.3 Is the code block reproducible?

Not exactly. It is a dump of the **live** replayer, so its variable areas hold the editor's run-time state
(malloc'd digi/DMA buffer pointers, saved MFP/YM state, etc.). Three SNDHs written by the same editor version
(FMERGENC, SEQUENCE, TRANS_Y, code `$eaf4` bytes) differ in `+1510..+1699` (DMA/digi buffer pointer area);
CHP4CASH vs PWMWVJAM (code `$6594`) differ in 3 bytes 128 apart (`+6028`, `+60a8`, `+6128`: the same byte of the
three channel buffers) [V]. A byte-identical SNDH save therefore needs the 1.67 code blob
(`notes/editor_sndh_blob.bin`, from the PRG image, where these areas are 0) **and** cannot match a real editor
save in those areas; everything after the code block is deterministic.

### 6.4 Loading an SNDH (`sub_346fc`) [E] (a first reading; the coordinator is analysing the loader in detail)

Checks `CONV` + `maxYMiser by Gareth Morris (c) 20` within the first 200 bytes; copies `COMM` and `TITL`
(≤ 26 chars to NUL); then searches word-aligned for `MY??INST` (version M0/M1 from those 2 bytes), then for
`MYM0TRAK`, copies instruments+digiparams+sequences (between the two tags), searches `MY M0|M1 DIGI`, copies
`$44a` bytes from the TRAK tag, unpacks the patterns up to the DIGI tag, reads the samples sequentially (same
zero-length quirk as the MYV loader). It ignores the pointers, `YEAR`, `TC` and `TIME`.

### 6.4.1 SNDHs from maxYMiser's first versions (no tags) [V on the archive's 121]

maxYMiser 2004-2006 (and a few later saves) wrote SNDHs without the `MYM?INST`/`MYM0TRAK` tags, and the
`MYM?DIGI` tag is often blank or junk, so 1.67's loader rejects them. The layout is otherwise 6.1's. The file's own
replayer finds its data from its init (the first `bra` target): `lea p(pc),a0` [`adda.l #n,a0`] `adda.l (a0),a0`
[`addq.l #8,a0`]: p is `trakerdatapoint`, a self-relative pointer to the track data; the `addq #8` skips the
8-byte tag space, which the oldest (2004, some 2005) don't have, so their state starts at the target. The voice
data starts right after the pointer (the 8 sample pointers, the tag space, 32 x 64-byte instruments, digiparams,
sequences up to the track data); samples start at the first sample pointer. What changed between versions is read
off the data:

- sequences: 64 bytes (31 words, length, repeat; 7 per instrument, so the PWM field is cleared) in the first
  versions, 128 later: the size at which every sequence has a plausible length and repeat and the instruments'
  sequence numbers all exist (one size fits in every file of the archive);
- samples: 8-bit with lengths when each pointer is the previous plus its length and 1; otherwise 4-bit, each ended
  by a negative byte (the `MYM0DIGI` coding).

Checked: all 121 load (`format.c` `load_untagged`); played against the originals' own replayers in Hatari
(`tools/hatari-compare-sndh.sh`: the YM writes call by call, `tools/compare_ticks.py`), 7 of 8 write the same
periods, mixer, noise and buzzer values on every call (volumes differ only where timer effects write them between
calls). The eighth, Crikey wot a tune (TC 54), has a buzzer-only instrument with no volume sequence: its own
replayer keeps the channel on the buzzer, 1.67's leaves it silent (a difference between the replayers, not the
import). Two 2014/2019 tunes don't start in the tool's player (their init doesn't return), so weren't compared.

### 6.5 Binary replayer (MYM_REPL.BIN) [R `PLAY_BIN.S`, `MULTSNDH.S`]

`MYM_REPL.BIN` (`BUILD_BIN=1`) ends at `voicedatapoint`; the program appends three longs: `voice − &long0`,
`song − &long1`, `songlength` (bytes of the .MYS), then the raw `.MYV` and `.MYS`. Entry points: `+0` init, `+4`
exit, `+8` play, `+$C` global volume (d0 0..127), `+$10` play note (d0 note, d1 instrument, d2 channel 0..4),
`+$14` set next song position, `+$18` demo sync byte. MULTSNDH reads the replay rate from MYS +22 (= state +E).

### 6.6 Export SNDH for Demos: the FLAG tag (mymgtk's own; maxYMiser writes none)

Demo tools (STudio's Demo Construction Kit) read an SNDH `FLAG` tag to learn what a tune drives. maxYMiser 1.67
writes none, so such a tool has to assume a maxYMiser tune uses MFP Timers A, B and D. **Export SNDH for Demos**
(the Export WAV button's menu; `tests/resave --demo`) writes the SNDH that saving writes (6.1, 6.2) and then
`FLAG~<letters>` NUL into the zero padding after the `TITL` text (+34; if that has no room, after the `COMM` text,
+14). No byte of code or data moves, the file is the same length, and every other tag stays at its offset.
Normal saving never writes the tag, and loading ignores it, so saving an exported file gives the plain SNDH back.
`src/sndhflag.c`, tested by `tests/test_sndhflag`.

The letters, in alphabetical order (as the SNDH archive writes them for maxYMiser tunes, e.g. `FLAG~abdy`):

| letter | when | source |
|---|---|---|
| `a` `b` `d` | MFP Timer A / B / D: state +24 bit 2 / 1 / 0 (YM channel A / B / C, 3.2), ORed with `v & 7` of every `Y` effect (4) in either effect column of the YM tracks of the patterns at song positions `0..length-1` | [R]; in Hatari (STudio `music/sndh_probe.py`) a song with +24 = 0 and no `Y` leaves A, B and D alone, and `3STEDRUM.SND` (+24 = 7) starts all three [V] |
| `e` | STe DMA sound: state +31 = 1, 2 or 3 (4 is MIDI out) | 2.1 |
| `l` | the LMC1992: a `U` effect in those patterns | 4 |
| `y` | the YM: always | |

Timer C is the replay's own (the `TC` tag), so `c` is never written. The letters' meanings (`a`-`d` Timers A-D,
`e` STe, `l` "lmc", `y` YM2149) are from the SNDH format page, sndh.atari.org/fileformat.php (read 2026-11-28;
it is now v2.2 and marks `FLAG` as a v2.2 tag, though the archive's files and STudio call it 2.1; no copy is in
this repository). That page lists each letter as `,"x",0`; the archive's own files concatenate them
(`FLAG~abdy` NUL), and so does mymgtk. Its DMA-rate digits (`0`-`3` for STe) aren't written.

The title's padding holds 27 − (title length) bytes, the artist's likewise; the longest tag, `FLAG~abdely` NUL, is
12 bytes, so it fits when the title or the artist has at most 15 characters. Otherwise the export refuses and
says so (a shorter tag fits a longer title).

---------------------------------------------------------------------------------------------------

## 7. Checklist for byte-identical saves

1. MYS: `$44a` verbatim block (with state +26/+27/+30/+37 zeroed) + packer of 1.3 with N from 1.4.
2. MYV: pointers (§3 formula), INST block, `S*128` sequences with S from 3.4 (needs the song!), DIGI tag,
   samples with one extra byte each (0 in practice).
3. SNDH: 1.67 code blob with the header fields of 6.2 patched, then §6.1. The variable areas of 6.3 can't be
   reproduced.
4. MYI: §5.1.
5. Keep reserved bytes, stale sequence words beyond `length` and the editor-only state bytes verbatim on load→save.

## 8. Uncertain or still needs the editor's disassembly

- The extra byte after each sample: always 0 in the examples, but it comes from editor memory (shortened or
  edited samples might leave other data). Needs the editor's sample buffer handling (Len, Clr, load).
- Why EXAMPLE1/2.MYV hold 136 sequences (3.4): the theory is "saved with another song in memory".
- Which parts of the 1.67 code blob change at run time (6.3), and whether the editor zeroes any of them before
  saving. Only `sub_3844e` (interrupt code restore) was seen.
- The TIME digits (units/tens/minutes of `d_37fd1..3`) are read from the code, not from a file: no example has a
  nonzero TIME.
- The `"Ey up Grazey!!"` trailer and the `MYM3.MYI` layout come only from the disassembly (no 1.67-saved files).
- Editor-only state bytes (colours, MIDI, paste mode…) are documented from `trakdata.s` comments only.
- What `sub_2bc66`/`sub_2bdf6`/`sub_2bc36`/`sub_2bcbc` (called before loads) clear, e.g. whether sequences
  above `S` are zeroed when a MYV is loaded.

## 9. Verification (python3 -I notes/mymfmt.py …; notes/myi_check.py)

| file | checks |
|---|---|
| EXAMPLE1/2/3.MYS | tag; pattern stream splits into whole 64-line patterns ending exactly at EOF; unpack→repack (editor algorithm) identical; rebuild identical; stored count = 1.4 rule (3, 3, 5 patterns); notes/instruments decode sensibly (A-4 lead, kick/hihat at C-2/F-2; EXAMPLE2 uses `S08/S03` swing and `P`) |
| EXAMPLE1/2/3.MYV | pointer chain (len+1 spacing, self-relative), tags, rebuild identical; S matches 3.4 for EXAMPLE3 (13); EXAMPLE1/2 do not (136 vs 5/11), see 3.4 |
| 6 SNDHs (CHP4CASH, FMERGENC, PWMWVJAM, SEQUENCE, TRANS_Y, TEST_STE; all saved by older editors) | voicedatapoint = 8; trakerdatapoint = S*128+$84c; digi0point = trak + packed + $44e; pointer chain; repack identical; N and S rules hold on all 6 (S = 25, 136, 29, 33, 29, 12); tail ends exactly after the samples (no trailer); header tag offsets as in 6.2; code blocks of one version differ only in run-time areas |
| 36 library .MYI | `MYM0.MYI`, 504 = 8+48+7*64, plausible len/rep |

Not verifiable with the material here: anything specific to files saved by 1.67 (trailer, MYM3.MYI, the
1.67 code blob in a real save).

## 10. Checked against a real 1.67 save (2026-11-12)

maxYMiser 1.67, run in Hatari, saved TUNES/CHP4CASH.SND as an ICE-packed SNDH (Disk Op., ICE ticked). [V]

- **ICE**: the editor writes the plain file, reads it back and packs it (`sub_350de` -> `sub_35b5c`). mymgtk's
  port of the packer (`src/ice.c`) repacks the depacked file into exactly the editor's packed file
  (76792 -> 20611 bytes). Header: `ICE!`, packed length (header included), unpacked length.
- **The 1.67 SNDH** is 76792 bytes, ends with `Ey up Grazey!!`, and matches mymgtk's save of the same tune
  everywhere after the code block except the tracker state's run-time bytes (song and pattern position,
  current/next patterns, track positions, speed counter, scroll), which hold whatever the editor was doing.
  The code block differs from the static image in its variables (a live dump), as 6.3 says.
- **YEAR** is the editor's Config year (its default is the release year, 2025), not the loaded file's:
  `sub_346fc` doesn't read YEAR. mymgtk keeps a Config year (default: this year) and writes it likewise.

## 11. MYM.CNF (`sub_34612` writes, `sub_34d38` reads) [E] [V: a file maxYMiser 1.67 saved]

29 bytes: 0 scroll (state +0B); 1-7 the editor's colours and mouse pointer (state +12..+18); 8-9 Show CPU
(word: 0 or $0777, the CPU bar's colour); 10 Reload (apply the configuration again after loading a song);
11 Speaker (TT/Falcon, YM port A bit 6); 12 VB Freq; 13-16 Year (ASCII, written into SNDHs); 17-20 MIDI
channels 1-4 (state +28..+2B); 21 channel 5 (+33); 22-25 MIDI instruments 1-4 (+20..+23); 26 instrument 5
(+32); 27 MIDI flags (+1F); 28 latency (+39). Unticked flags are 0, ticked $FF. maxYMiser's defaults:
`ff 00 07 06 00 00 07 00 00 00 ff ff 00 "2025" 00 01 02 03 04 01 01 01 01 01 00 00`.
mymgtk keeps the same file in ~/.config/mymgtk/MYM.CNF.
