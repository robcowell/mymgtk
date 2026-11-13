# maxYMiser FM 1.67: sample storage and the sample editor (behaviour spec)

Source: the disassembly of (UPX-unpacked MYM_2MB.PRG, TEXT offsets = addresses below). Cross-checked against the
manual (7.4, 8.15), the change log (v1.07-v1.12c) and the replayer source. Arithmetic was checked by emulating the
loops in Python (scripts not kept). "L" = a sample's length word, "S" = its Start offset, "buf" = its 32 KiB buffer.

Confidence: everything is read straight from the code unless marked **(unsure)**.

---------------------------------------------------------------------------------------------------

## 1. Where samples live, and the model mymgtk needs

- **Eight fixed 32 KiB buffers**, back to back, in the 2 MB build: buffer *i* starts at `$6fa22 + i*$8000`
  (`$6fa22`, `$77a22`, ... `$a7a22`), i.e. immediately after the `MYM1DIGI` tag at `$6fa1a`. There is no
  allocation or resizing: a sample changing size just uses more or less of its buffer. Base addresses are
  hard-coded in three places (`sub_274f6` $27506.., `sub_275a8` $275be.., `sub_34106` $34130..).
- **`digiNpoint`** at `$46d88 + 4i` (self-relative long): points at `buf_i + S`. At start-up it is set to the
  buffer base (`$2be30`..`$2be76`), so S = 0.
- **`digiparams`** at `$475b0 + 4i`: word L, then two zero bytes.
- The current sample number (0..7) is the byte `d_37f00`. Every edit works on that sample only. The helper
  `sub_33ce0` returns a0 = `digiNpoint` target (= buf + S) and a1 = &L; **every editing function works on the L
  bytes starting at buf + S**, not at the buffer base.
- Nothing in the editor ever clears the bytes after the end of a sample except Clr/Lod (section 9). So the bytes
  past L are *stale data* from earlier lengths, and several functions read or expose them (the trailing byte, the
  Len field, octave down's last interpolation, the tuning drift). **To be byte-exact mymgtk must model each
  sample as a 32 KiB buffer + S + L**, not as an exactly-sized array (`instpanel.c` currently reallocs and
  zero-fills; see 12).
- Nothing bounds-checks S + L against the 32 KiB buffer. With S > 0 a function that grows the sample (octave
  down, tuning down, Len) can write into the next sample's buffer, and the replayer/saver read across it.
  (For sample 7 the bytes after `$afa22` are whatever follows in RAM.)

The trailing byte saved in MYV/SNDH files (formats.md 3) is simply `buf[S + L]`. After Lod or Clr it is 0; after
any edit it is whatever the function left there (given per function below).

## 2. Common dispatch (S.E.Ext panel) and "changed" state

The panel's buttons are hit-tested in the main dispatcher (`$32946`..`$32c84`). Each one does the same wrapper:

```
save play-state byte $4f5e6; clear it
sub_395aa      ; shut down the DMA/digidrum sound system (frees the converted 4-bit copies etc.)
<edit routine>
sub_3912c      ; rebuild it (setup_dma: re-converts the 8-bit samples into 4-bit YM copies, out of place)
restore $4f5e6
(tuning buttons also call sub_266a6: redraw the Len field)
```

| hit box (x, y) | routine | function |
|---|---|---|
| $52-$62, $0a-$16 | `sub_33e2a` | attenuate one step |
| $62-$72, $0a-$16 | `sub_33d06` | amplify one step |
| $46-$56, $16-$22 | `sub_34296` | fine tune up (pitch up 1/8 semitone) |
| $56-$66, $16-$22 | `sub_34212` | semitone up |
| $66-$76, $16-$22 | `sub_340e4` | octave up |
| $46-$56, $22-$2e | `sub_34248` | fine tune down |
| $56-$66, $22-$2e | `sub_341c4` | semitone down |
| $66-$76, $22-$2e | `sub_34098` | octave down |
| $42-$72, $34-$40 | `sub_33f4e` | YMise |
| $42-$72, $40-$4c | `sub_3407c` | Sign/Unsign |
| $45-$6e, $4f-$55 | `sub_275a8` | Start field (keyboard editor) |

(Which label sits on which box is inferred from what each routine does; the x ranges overlap at $62 and the
first test wins.)

DigiDrums panel (`$330a6`..`$33276`): sample number field `sub_266f4`, Len `sub_267b2`, Lod, Clr, Sav; there is
also a keyboard path to Clr (`$30afe`, `sub_34106`; **(unsure)** which key/context: it is gated on the digi-edit mode byte `d_37f01` and a cursor column >= $14).

**No "song changed" flag exists in 1.67.** None of these routines or their dispatch writes anything except the
sample, its length/pointer, the display and the sound system; the program has no unsaved-changes prompt (no such
string, quit doesn't ask). mymgtk's `ed_changed` is its own addition, which is fine.

## 3. Amplify / attenuate (`sub_33d06`, `sub_33e2a`)

```
if L == 0: return
for k in 0..L-1:  p[k] = TABLE[p[k] as unsigned byte]      (p = buf + S)
```

Two 256-entry tables indexed by the unsigned byte (`$33d2a` amplify, `$33e4e` attenuate). Both are exactly, for
every one of the 256 entries (checked by `fit.py`):

- amplify: `out = clamp(floor(v * sqrt(2) + 0.5), -128, 127)`
- attenuate: `out = floor(v / sqrt(2) + 0.5)` (never clips)

with v the signed value. (No exact .5 ties occur, so "round half up" and "round half away from zero" agree.)

**So one click is x sqrt(2) = +/-3.01 dB, not the 1.5 dB the manual says.** Each click is one table pass, so N
clicks = N successive roundings (not one gain of N steps). L, S and the trailing byte are unchanged.

## 4. Sign / Unsign (`sub_3407c`)

`if L == 0 return; for k < L: p[k] += $80` (byte add, i.e. XOR $80). Only the L bytes from buf+S. mymgtk's XOR is
the same operation.

## 5. YMise (`sub_33f4e`)

```
if L == 0: return
for k < L: p[k] = LEVEL[ LUT[p[k] as unsigned byte] ]
```

- `LUT` (`$33f7c`, 256 bytes, 8-bit -> YM volume 0..15) is **byte-identical to the replayer's `digi_vol.s`**
  (checked by `ymcmp.py`), the table the replayer uses to make YM digidrums. mymgtk can use its copy of
  `digi_vol.s`.
- `LEVEL` (`d_37e82`, 16 signed bytes; also used by the M0 4-bit sample loaders `$348e6`, `$34a9a`, `$34d02`) is,
  for every level l, **the largest signed value v with LUT(v) = l** (checked for all 16). So LEVEL can be derived
  from `digi_vol.s` and YMise snaps every value to the top of its 4-bit bin; it is idempotent.

L, S, trailing byte unchanged.

## 6. Octave up: pitch x2, half length (`sub_340e4`)

```
L2 = L >> 1
if L2 == 0: return            ; L = 0 or 1: nothing happens at all (L = 1 stays 1)
L = L2
for k < L2: p[k] = p[2k]      ; plain decimation, no filtering; with L odd the last sample is dropped
```

Bytes p[L2..] are untouched, so the new trailing byte p[L2] is the old p[L2], and p[L2..L-1] keep the old data
(visible again if Len is raised).

## 7. Octave down: pitch /2, double length, with interpolation (`sub_34098`)

```
if L > $3fff: return          ; silently does nothing
L = 2L; if L == 0: return
; expand from the end: p[2k] = p[2k+1] = s[k]  for k = L_old-1 down to 0
; then for every odd i = 1, 3, ..., 2*L_old-1:
p[i] = p[i-1] + asr(p[i+1] - p[i-1], 1)        ; signed, arithmetic shift = floor of the half difference
```

So output = `s0, s0+floor((s1-s0)/2), s1, ..., s[n-1], s[n-1]+floor((X-s[n-1])/2)` where **X = p[2*L_old], the
byte after the new end** (stale buffer data, 0 after Lod/Clr). That byte is not written, so it is also the new
trailing byte. The result can't overflow (it is a midpoint). Example, s = 0, 10, -10, 127 and X = 0 ->
0, 5, 10, 0, -10, 58, 127, 63.

## 8. Semitone and 1/8-semitone tuning

All four are nearest-neighbour (drop/duplicate) resamplers driven by a 16-bit phase accumulator; **each routine
keeps its own accumulator in a static word that persists between calls** (`d_34246` semitone up, `d_342ca` fine
up, `d_34210` semitone down, `d_34294` fine down; all 0 when the program starts; nothing else reads or resets
them, not even loading a song or changing sample). So the exact bytes depend on how many times each button was
pressed before in the session. mymgtk needs four session-global phase words to reproduce it.

Constants (16-bit): semitone up step `$f1a2` (= 2^(-1/12) * 65536), fine up `$fe29` (2^(-1/96)); semitone down
length factor `$879d`/2^15 (2^(1/12)) with step `$0f39` (= factor-1), fine down `$80ee`/2^15 (2^(1/96)) with step
`$01db`.

### Tune up (shorten): `sub_34212` (semitone), `sub_34296` (fine)

```
if L == 0: return
src = dst = p; ph = PHASE; n = L
loop:
    b = *src++; n -= 1
    if n == 0: break              ; the last source byte is never kept
    ph += STEP (16-bit); if carry: *dst++ = b      ; keep on carry, else drop
L = dst - p; PHASE = ph
```

New L is not computed by formula but counted. Consequences: L = 1 or 2 becomes 0 (sample emptied); with phase 0
the first byte is dropped (no carry on the first add). E.g. from phase 0: semitone up 10 -> 8, 100 -> 93,
32767 -> 30927; fine up 10 -> 8, 100 -> 98. Bytes after the new end are not cleared: the new trailing byte is the
old p[newL].

### Tune down (lengthen): `sub_341c4` (semitone), `sub_34248` (fine)

```
if L == 0: return
L2 = (L * MUL) >> 15              ; mulu.w, 32-bit, floor
if L2 >= $8000: return            ; nothing happens: max L is 30928 (semitone), 32531 (fine)
L = L2
src = p + L_old; dst = p + L2; ph = PHASE
while dst != p:
    b = *--src; *--dst = b
    ph += STEP; if carry and dst != p: *--dst = b  ; duplicate
PHASE = ph
```

Notes:

- Length rounds down, so small samples don't grow: semitone down leaves L unchanged up to L = 16, fine down up to
  L = 137 (bytes are still reshuffled).
- The loop stops when the destination is full, not when the source is used up, so source and length can
  disagree by one byte. Emulated over all L from phase 0: 76% exact; 24% read **one byte before the sample**
  (p[-1]: the last byte of the previous sample's buffer, or for sample 0 the last tag byte at `$6fa21`, or
  buf[S-1] when S > 0) which becomes output byte 0; with other phases it can instead drop the first source byte.
  (`tune.py` reproduces this; feed it the real preceding byte.)
- Writes up to p + L2; with S > 0 this can run into the next buffer (no check).
- Trailing byte p[L2] is not written: it is old stale data (0 if the sample came from Lod/Clr and was never
  longer).

## 9. DigiDrums: Clr, Lod, Sav, Len

### Clr (`sub_34106`, called from the Clr box $33140.. and the keyboard path $30b26)

Clears the whole digiparam long (L = 0 and the two pad bytes), resets `digiNpoint` to the buffer base (S = 0), and
zeroes **all 32 KiB** of the buffer (from the base, whatever S was). Redraws Len and Start.

### Lod (`$3311e`..`$3319e`, file I/O `sub_34ed4`)

1. File selector (all-files mask). `sub_34ed4`: Fsfirst for the size (DTA length), Malloc(size), Fopen, Fread the
   whole file, Fclose. If the data starts with the Ice packer's `ICE!` magic it is depacked (`sub_359f6`) into a
   second Malloc of the unpacked size (header +8) and that becomes the data.
2. Only on success (flag `d_35316` > 0): Clr (`sub_34106`, so S = 0 and the buffer is zero), then
   `n = size < $8000 ? size : $7fff` (a file of exactly 32768 bytes gives 32767), L = n, copy n bytes to the
   buffer base, Mfree.
3. The trailing byte is therefore always 0. On any failure (no file, read error, no memory) the old sample is left
   untouched.
4. **(unsure)** An empty file: if GEMDOS Malloc(0) fails the load is just abandoned; if it returns a block, the copy
   loop is entered with n = 0 (it tests after decrementing) and runs away. Either way not a valid case to copy.
5. No header handling or sign conversion: the manual's .WAV recipe is Sign/Unsign + Start = 44 by hand.

### Sav (`$331e2`..`$33276`, file I/O `sub_34e44` + `sub_351ee` + `sub_350de`)

- Ignored entirely when L = 0 (no selector).
- Fcreate, then Fwrite **exactly L bytes from buf + S** (no trailing byte, no header), Fclose.
- If the disk menu's one-shot pack toggle (`$37eca`) is on, `sub_350de` clears the toggle, reads the file back and
  rewrites it Ice-packed (`sub_35b5c`). (Packer output not analysed here.)

### Len (`sub_267b2`)

Edits **only the length word**. Up/right: +1 unless already >= $7fff; down/left: -1 unless 0; hex digits: four
nibbles, most significant first, the first must be < 8 (else ignored); Esc/Return/keypad Enter/mouse leave. No data
is moved, cleared or filled: **extending exposes the stale buffer bytes past the old end** (0 only if the buffer
has been clean since Lod/Clr; the old data after octave up or a tune-up; the old tail after a shorten) and
shortening leaves them for later. The trailing byte becomes buf[S + newL].

## 10. Start trim (`sub_275a8`; display `sub_274f6`)

- S = `digiNpoint` target - buffer base. Not editable when L = 0.
- Up/right: S += 1 with **no upper limit**; down/left: S -= 1, not below 0; hex: four nibbles, most significant
  first, any value (so 0..$ffff); the display shows the low 16 bits.
- **Moves no data and doesn't change L.** The sample (for playback, editing, Sav and MYV/SNDH saves) becomes the L
  bytes from buf + S, so raising S by 44 drops 44 bytes from the front and pulls 44 bytes of whatever lies past the
  old end (zeros after a fresh Lod) onto the back. Lowering S again restores the original view (nothing is lost).
- Lod and Clr reset S to 0. **(observation)** The MYV loader (`$348a6`) copies each sample's L+1 bytes to the
  *current* `digiNpoint` target and doesn't reset S or clear the buffer.

## 11. Edge cases summary

| function | L = 0 | L = 1 | upper limit |
|---|---|---|---|
| amp/att/YMise/sign | no-op | that byte | none (L <= $7fff) |
| octave up | no-op | no-op | - |
| octave down | no-op | L = 2 | L > $3fff: no-op |
| semitone/fine up | no-op | L becomes 0 | - |
| semitone/fine down | no-op | unchanged (L stays 1; p[-1] is only ever read when L grows) | L' >= $8000: no-op |
| Sav | ignored | 1 byte | - |
| Start | not editable | | none |
| Len | | | $7fff |

## 12. Checks against mymgtk (`src/edit.c`, `src/instpanel.c`)

- `mym_sample_gain`: uses 10^(1.5 dB/20) per step with `lround`. The editor is x sqrt(2) or / sqrt(2) **per click**
  with round-half-up and clamp (3); iterate per click, don't combine steps.
- `mym_sample_sign`: XOR $80 is the same as the editor's add, but it should cover the L bytes from S (mymgtk has no
  S yet).
- `drumlen_changed`: zero-fills an extension; the editor exposes the buffer's stale bytes. Needs the 32 KiB buffer
  model (1).
- `drum_loaded`: caps at `MYM_SAMPLE_MAX`; the editor gives min(size, $7fff) only when size >= $8000 (a 32768-byte
  file -> 32767), depacks Ice files, and clears the whole buffer (trailing byte 0, which mymgtk's `sampletail = 0`
  matches).
- `drum_saved`: writes min(L, stored length) bytes from 0; the editor writes L bytes from S, refuses L = 0.
- `drum_clear`: fine, but the buffer should be all-zero afterwards (so a later Len extension gives zeros) and S = 0.
- Missing: Start, the four persistent phase accumulators, the octave and tune functions, YMise.
