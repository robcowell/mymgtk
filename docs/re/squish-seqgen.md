# maxYMiser 1.67: Zap/Pack, the sequence generator, Morph, sequence editor keys, 'N'

Source: the disassembly (TEXT offsets of the unpacked MYM_2MB.PRG). All behaviour below is described in my own
words from the disassembly; addresses back each claim. "State +x" = tracker state at `$4f5d8+x` (formats.md 2.1).
`seq n` = the 128-byte sequence at `$475d0 + n*128` (63 words, length byte +126, repeat byte +127).
`patt p` = the 512 unpacked bytes at `$4fa1a + p*512` (64 rows x 8). Every routine works on editor RAM in place.

Two "used" tables are shared by everything here:

- **pattern table** (`$37ab8`, 256 bytes) built by `sub_3776e` (formats.md 1.4): song entries 0..len-1 (len 0 => all
  256), tracks 1-3 plus track 4 only if DMA mode (state +$31) != 0, entries `< $F0`; plus the current-pattern bytes
  state +4..+6 (+7 if DMA mode != 0) **without** the `< $F0` test.
  - `sub_37726` = last used pattern: highest index `0..$EF` set, or -1.
  - `sub_37744` = first unused pattern: lowest index `0..$EF` not set, or -1 if all $F0 are set.
- **sequence table** (`$379b8`, 256 bytes) built by `sub_37846` (formats.md 3.4): entry 0 always set; song entries
  0..len-1 (len 0 => none), tracks 1-3 only, entries `< $F0`, every row's fx1/fx2 whose type byte is one of
  `L A V M N F I` marks its value byte; same for the patterns in state +4..+6 (no `< $F0` test); and all 8 sequence
  bytes (record +48..+55) of all 32 instruments. `8` (PWM sequence effect) is not in the list.
  - `sub_377fe` = last used sequence: highest index set (always >= 0).
  - `sub_3781c` = first unused sequence: lowest index not set (never 0), or -1 if all 256 are set.

"Used" never looks at contents: a sequence/pattern full of data but referenced nowhere counts as unused.

---------------------------------------------------------------------------------------------------

## 1. Zap/Pack panel (panel id 8; click handling in the main dispatcher at `$32172`..`$323c2`)

Three columns of buttons. The mouse x decides the column: x < $3e = left, $3e..$55 = middle, else right.
Devastate row (y $22..$2e, `$32172`), Squish row (y $2e..$3a, `$32282`), Update (x 6..$22, y $46..$52, `$32396`).
Columns: **left = both, middle = song / patterns, right = instruments / sequences** (matches mymgtk's All/Song/Instr
and All/Patts/Seqs headings). No confirmation is asked for any of them. Every action first stops playback
(`sub_37fdc` = replayer stop, `sub_395aa` = DMA stop) and ends with redraws and a replayer re-init
(`sub_3912c` with a0 = state).

### 1.1 Devastate

| button | routine | calls, in order |
|---|---|---|
| both (`$321a6`) | | clear-instr `sub_2bc66`, clear-song `sub_2bc36`, instr-defaults `sub_2bdf6`, song-defaults `sub_2bcbc`, CNF reload `sub_2cd3e` |
| song (`$32202`) | | clear-song, song-defaults, CNF reload |
| instruments (`$32244`) | | clear-instr, instr-defaults |

**clear-song `sub_2bc36`**: zero every byte from `$4f5d8` up to (not incl.) `$6fa1a`: the 64 state bytes, the song
list, length, repeat, and all 256 patterns. Re-writes the TRAK tag at `$4f5d0`.

**song-defaults `sub_2bcbc`** then sets (all other state bytes stay 0):

| state | value | | state | value |
|---|---|---|---|---|
| +$08 add | 1 | | +$1C currentseqedit | 1 |
| +$0A lowlevelmask | $FF | | +$1D destseqedit | 1 |
| +$0B scrollpattern | $FF | | +$20..+$23 midiinst1..4 | 1,1,1,1 |
| +$0D songspeed | 6 | | +$24 timerenables | 7 |
| +$0E timercfreq | $32 (50 Hz) | | +$28..+$2B midichan1..4 | 0,1,2,3 |
| +$0F currentinstedit | 1 | | +$31 ste_dmasound | 2 |
| +$10 destinstedit | 1 | | +$32 midiinst5 | 1 |
| +$13 / +$14 | 7 / 6 | | +$33 midichan5 | 4 |
| +$17 | 7 | | +$38 stedmavolume | 7 |
| +$18 mouse pointer type | 0 (then reloads the UI palette for it) | | song length `$4fa18` | 1 |

So: song length 1, repeat 0, entry 0 = patterns 0,0,0,0, everything else 0. It also **clears the SNDH composer
(26 bytes at `$37fec`) and title (26 bytes at `$3800c`)** (`$2bd84`..`$2bd9e`), rebuilds the `TC` tag from 50 Hz
(`sub_2cc8c`), and resets two replayer longs (`$46d80` = 8, `$46d84` = `$884c`). The year (`$38074`) is not touched.
(mymgtk's `mym_zap` currently *keeps* title and artist: that differs.)

**CNF reload `sub_2cd3e`**: reads `MYM.CNF` into a buffer (`sub_35670`); if the read worked and the in-memory
"reload settings" flag (`$37efa`) is set, `sub_34d38` applies it over the defaults: state +$0B, +$12..+$18 (colours,
pointer), +$1F midienables, +$20..+$23, +$28..+$2B, +$32, +$33, +$39 midilatency, the 4-byte year, and some editor
globals. Without the file or the flag, the defaults above stand.

**clear-instr `sub_2bc66`**: zero `$46db0` up to `$4f5d0` (32 instruments, digiparams, all 256 sequences); re-write
the INST tag; zero the whole sample area `$6fa22`..`$afa21` (8 x 32 KB) and re-write the DIGI tag at `$6fa1a`.

**instr-defaults `sub_2bdf6`**: for every instrument record: +$20 (sequence speed) = 1, +$25 (digi rate) = $20; all
else 0 (names empty). For **every** sequence 0..255: length byte = 1, repeat 0, words 0. The 8 digi pointers are set
so sample i lives at `$6fa22 + i*$8000`. Digiparams stay 0 (all samples length 0). State +$0F/+$10/+$1C/+$1D are not
reset by the instruments-only button.

### 1.2 Squish

| button | does | afterwards |
|---|---|---|
| both (`$322b6`) | patterns `sub_375c4`, then sequences `sub_373d0` | state +4..+7 := the 4 bytes of song entry [state +0]; state +$1E := 0 |
| patterns (`$32314`) | `sub_375c4` | state +4..+7 := song entry [state +0] |
| sequences (`$32356`) | `sub_373d0` | state +$1E := 0 |

Order matters for "both": the sequence pass scans the already-renumbered patterns.

#### Patterns, `sub_375c4`

Helper **move-pattern `sub_376c4`(to, from)**: copy patt `from` (512 bytes) over patt `to`, zero patt `from`, then
rewrite every byte equal to `from` into `to` in (a) the song list, the first `len*4` bytes, **all four columns**
(DMA column included even when DMA is off; no `< $F0` test) and (b) state +4..+7.

```
N = last_used_pattern(); if N == -1: return                      # $375c8
# Phase A: presets ($375e2..$37632), table built once by the call above
for p in used patterns (ascending), while p <= N:
    first4 = bytes 0..3 of patt p (big-endian long)
    if   first4 == 0:            preset = $FF
    elif first4 == $01000000:    preset = $FE      # row 0: note 1 (note off), inst 0, vol 0, fx1 type 0
    else: continue
    if bytes 4..511 of patt p are all zero:        # 127 longs, so row 0 bytes 4..7 must be 0 too
        move_pattern(preset, p)                    # patt $FF / $FE memory receives the content
# Phase B: duplicates ($37634..$3769a), table rebuilt once
N = last_used_pattern(); if N == -1: return
hi = N
while hi != lowest_used:
    for lo in used patterns ascending, lo < hi:
        if patt lo == patt hi (all 512 bytes):
            move_pattern(lo, hi)                   # hi becomes all zero; refs hi -> lo
    hi = next used pattern below hi                # same table, not rebuilt
# Phase C: compaction ($3769c..$376bc), tables rebuilt every iteration
loop:
    last = last_used_pattern();  if last == -1: break
    hole = first_unused_pattern(); if hole == -1: break
    if last < hole: break
    move_pattern(hole, last)
```

Notes:
- **Presets:** only a pattern that is entirely zero becomes `$FF`, and only one whose whole content is a single
  `01 00 00 00 00 00 00 00` at row 0 becomes `$FE`. `$FD` is never produced. Phase A only checks patterns in the used
  table (unused ones are left as they are).
- **Duplicates:** compare all 512 bytes. Each group of identical patterns ends up as its **lowest-numbered member**;
  the others become zero and lose all references. (After a merge the zeroed `hi` is compared with the remaining `lo`s,
  but all-zero used patterns were already turned into `$FF` in phase A, so nothing else matches.)
- **Compaction is not order-preserving:** the highest used pattern moves into the lowest hole, repeatedly. Used
  {0,2,5,7} becomes 0, 1 (old 7), 2, 3 (old 5). Pattern 0 can be a hole, so the result is always 0..k-1.
- A moved/merged source pattern is left all zero (it is above the saved range afterwards).
- Quirks to reproduce or decide about:
  - With DMA mode 0, DMA-column patterns are not "used" (they can be overwritten as holes) but DMA-column bytes are
    still rewritten whenever a pattern with the same number is moved.
  - Song length 0: the rewrite count `len*4-1` becomes `$FFFF`, so `sub_376c4` rewrites matching bytes in **64 KB**
    from `$4f618` (song list, length, repeat and raw pattern bytes). A bug; probably guard it in mymgtk.
  - The current-pattern bytes count as used, so a pattern only "shown" is kept, then the UI resets state +4..+7 from
    the song entry anyway.

#### Sequences, `sub_373d0`

Helper **move-sequence `sub_3744c`(to, from)**: copy seq `from` (128 bytes incl. length/repeat) over seq `to`; set
seq `from` to 126 zero bytes + length 1 + repeat 0. Then rewrite references `from` -> `to` in:
- instrument records +48..**+54 only** (7 fields, `$37480`..`$374c2`): the **PWM sequence field (+55) is never
  rewritten** (bug);
- every row of the patterns in song entries 0..len-1, tracks 1-3 (no `< $F0` test; a pattern listed several times is
  rewritten several times, harmlessly), then the patterns in state +4..+6 (`sub_3754a`): fx1/fx2 with type in
  `L A V M N F I` and value == `from` get value `to`. Effect `8` is not rewritten.

```
hi = last_used_sequence()                            # $373d4 (table built once)
lo0 = 0                                              # lowest used index: always 0
while hi != 0:
    for lo in used sequences ascending from 0, lo < hi:
        if seq lo == seq hi (all 128 bytes, 32 longs, incl. stale words, length, repeat):
            move_sequence(lo, hi)
    hi = next used sequence below hi
# compaction ($3742e), tables rebuilt each iteration
loop:
    last = last_used_sequence(); hole = first_unused_sequence()
    if hole == -1 or last < hole: break
    move_sequence(hole, last)
```

Notes:
- **Sequence 0 takes part.** It is always "used" and is the first one compared, so any referenced sequence that is
  byte-identical to seq 0 (normally the default empty: 126 zeros, length 1, repeat 0) gets merged into 0, i.e. its
  references become 0 = "no sequence". (Audible for e.g. an all-zero volume sequence, but that is what it does.)
- Duplicates need all 128 bytes equal: two sequences with the same steps but different stale words beyond the length
  are kept apart.
- Survivor = lowest number; compaction = highest used into lowest hole (not order-preserving), result 0..k.
- After a merge the cleared `hi` (default empty) may "match" a later default-empty `lo`; the resulting copy changes
  nothing and finds no references to rewrite: no visible effect.
- Consequences of the PWM bugs: an instrument's +55 keeps its old number after a merge or move (now an empty or a
  different sequence); a sequence used only through `8xx` effects is not "used", so it can be overwritten as a hole
  or dropped from the saved range.

### 1.3 Statistics ("update", and on panel open at `$1a366`)

Only two numbers are shown, nothing in bytes: `sub_27c56` shows `last_used_sequence()` (`sub_377fe`) and
`sub_27c8a` shows `last_used_pattern()` (`sub_37726`), or a "--" text when it is -1. Both are drawn as a 2-digit
byte (`sub_27fa4`) and only when the Zap panel (id 8) is open. The saved sizes follow from them (formats.md: `S*128`
sequence bytes, patterns 0..N). mymgtk's `zap_update` matches this.

---------------------------------------------------------------------------------------------------

## 2. S.E.Ext sequence generator (panel id 10, drawn by `sub_1aa68`, clicks at `$327f4`..`$32944`)

Fields (program globals: initially 0, not in MYM.CNF, not in any file):

| field | storage | editing |
|---|---|---|
| Minimum | word `$272c8` | `sub_271ba`: 4 hex digits typed from the top nibble down (cycles), Up/Right +1, Down/Left -1 (16-bit wrap) |
| Maximum | word `$27402` | `sub_272f4`: same |
| Oscillations | byte `$274f5` | `sub_27442`: one hex digit 0..F, arrows +-1 mod 16; 0 is shown as a two-letter "ramp" label (`$2743c`) |

The byte before Oscillations (`$274f4`) is never written, so the oscillation count read as a word (`$2777e`) is 0..15.

Four buttons in a 2x2 grid (x $16..$36, y $31..$3c, `$32866`): column x < $26 = **Gen** (mode 0), else **Mod**
(mode 1); row y < $36 = **Up** (dir 0), else **Down** (dir 1). They call `sub_27766(mode, dir)` then redraw the
sequence editor (`sub_2619a`). There is no length or waveform field: the shape is ramp (osc 0) or triangle (osc > 0).

`sub_27766` works on **the current sequence** (state +$1C), uses its length `L` (byte +126) and **never changes the
length, the repeat or words at index >= L**. All arithmetic is 16-bit: `diff` = (b - a) as a 16-bit wrap-around
subtraction read as signed, `muls.w` gives a 32-bit product, `divs.w` truncates toward zero, then the low word of
`start + quotient` is used.

```
lerp(a, b, i, n) = (a + trunc((int16)(b - a) * i / n)) & $FFFF
out(v) : word = (v + mode * old_word) & $FFFF     # Gen writes v, Mod adds v to what was there
Up: (A, B) = (Min, Max)    Down: (A, B) = (Max, Min)

osc == 0 (ramp, $27788):
    n = L - 1
    for i in 0..n:  out(lerp(A, B, i, n))          # word 0 = A, word L-1 = B exactly
    # L == 1 => n == 0 => divide by zero (68000 exception: the editor would crash)

osc >= 1 (triangles, $277d8):
    rem = L; k = osc
    loop:
        seg = rem / k (unsigned, integer)
        if seg < 2: stop
        triangle(seg)                              # sub_27812, writes seg words, continues where the last ended
        k -= 1; if k == 0: stop
        rem -= seg

triangle(seg):
    h1 = (seg + 1) >> 1;  h2 = seg - h1
    for i in 0..h1-1: out(lerp(A, B, i, h1))       # rises from A, never quite reaches B
    for i in 0..h2-1: out(lerp(B, A, i, h2))       # starts at B exactly, falls toward A
```

So the `osc` triangles cover exactly `L` words (the last one takes the remainder), e.g. L=63, osc=4 gives
15+16+16+16. If `L < 2*osc` the first segment is < 2 and **nothing is written** (Gen and Mod do nothing).
seg = 2 gives `[A, B]`, seg = 3 gives `[A, A+diff/2, B]`.

---------------------------------------------------------------------------------------------------

## 3. Morph (button x $0a..$32, y $46..$52, inline at `$328cc`..`$32944`)

```
c = state +$1C (current), d = state +$1D (dest)
if c == d: nothing
lo, hi = (c, d) if d > c else (d, c)            # SIGNED byte compare (bgt): see quirk below
if seq lo length byte != seq hi length byte: nothing at all
n = hi - lo
cur = lo
loop:                                           # writes lo+1, lo+2, ... hi-1
    for w in 0..62:                             # all 63 words, regardless of the length
        next[w] = (cur[w] + trunc((int16)(hi[w] - cur[w]) / n)) & $FFFF
    next.length = the common length             # repeat byte (+127) is NOT written: keeps its old value
    n -= 1
    if (n & $FF) == 1: stop
    cur = next
```

- Results are written to the sequences **strictly between** the two numbers (n-1 of them); the two end sequences are
  unchanged. Each step is computed from the previous result (iteratively: remaining distance / remaining steps,
  truncated toward zero), not as `lo + (hi-lo)*k/n`. The 16-bit differences wrap, so e.g. 0 -> $FFFF counts as a step of -1.
- Lengths must be equal or Morph does nothing (no partial morph). Stale words beyond the length are morphed too.
- **Adjacent sequences** (hi = lo+1): the first pass rewrites seq hi with its own value, then `n` becomes 0, the stop
  test fails and the next pass divides by zero: crash. mymgtk should treat this as "nothing to do".
- **Signed compare:** if one number is < $80 and the other >= $80, the >= $80 one is taken as the lower, `n` is
  negative and the loop runs until `n`'s low byte is 1, writing far past seq 255 (into the TRAK tag, state, song).
  When both are on the same side of $80 it works. mymgtk should use an unsigned order (or refuse).
- No undo snapshot is taken here (none of these panel actions has one in the original).

---------------------------------------------------------------------------------------------------

## 4. Sequence editor (7.3)

### 4.1 Keys inside the word editor, `sub_261e8` (entered by click at `$32f2c` or key at `$2fa18`)

a1 = step cursor (state +$1E), a2 = seq [state +$1C]. On entry the nibble cursor (byte `$266a4`) is set to 0
(rightmost digit; 3 = leftmost). After every key: redraw (`sub_2619a`) and the three channels' instrument caches are
cleared (`$46860`, `$468e0`, `$46960`).

| key (scancode) | effect |
|---|---|
| F3 `$3d` cut | buffer := word[cursor]; word[cursor] := 0 |
| F4 `$3e` copy | buffer := word[cursor] |
| F5 `$3f` paste | word[cursor] := buffer |
| Help `$62`, ClrHome `$47` | cursor := 0 |
| Undo `$61` | cursor := length - 1 |
| Enter `$72`, Return `$1c`, Esc `$01`, codes `$f9`/`$fa` (probably mouse buttons) | leave the editor |
| Up `$48` | cursor -= 1, from 0 wraps to length-1 |
| Down `$50` | cursor += 1, on reaching length goes to **repeat** (not 0) |
| Left/Right `$4b`/`$4d` | nibble cursor +1 / -1 mod 4 |
| with modifier `$33c55` set: Up / Down / Left / Right | the nibble under the nibble cursor +1 (Up) or -1 (others), wrapping inside the nibble, no carry |
| hex digit | replaces the nibble under the nibble cursor (cursor does not move) |
| Insert `$52` | if length < 63: length += 1, words cursor..len-2 shift up one (word[cursor] stays, so it is duplicated; the old word at index old-length is overwritten); if cursor < repeat: repeat += 1 |
| Delete `$53` | if length > 1: words cursor+1..**length** shift down one, so index length-1 (just past the new end) receives the old word at index length (stale data, or the length/repeat bytes read as a word when length was 63); length -= 1; if cursor >= new length: cursor -= 1; if the old cursor < repeat: repeat -= 1; then if length <= repeat: repeat -= 1 |

**The copy buffer is one word and it shares its storage with the nibble cursor** (`$266a4` is both: F3/F4 do a word
store there, `$2659a`/`$265ae`; F5 reads the word, `$265be`). Consequences: after F3/F4 the nibble cursor is the
copied word's high byte (anything > 2 behaves and draws like nibble 3); Left/Right change the buffer's high byte to
`(hi +- 1) & 3`; re-entering the editor zeroes it. So F4 then F5 (moving only with Up/Down) pastes the exact word,
but moving the nibble cursor in between changes the pasted high byte. Not a whole-sequence buffer: length and repeat
are never involved.

### 4.2 Buttons and the sequence number fields

- **Cpy** (`$32f82`): copy all 128 bytes (words, length, repeat) of seq [+$1C] to seq [+$1D].
- **Clr** (`$32f36`): seq [+$1C] := 126 zero bytes, length 1, repeat 0; step cursor := 0.
- Current-sequence field `sub_257c6` (dest field `sub_258c0` is the same on +$1D): Up/Right +1, Down/Left -1, typed hex
  digits; the value wraps 1..255 and is never 0; **'N' (`$31`) := first unused sequence** (`sub_3781c`; unchanged if -1).
  Any change sets step cursor := 0.

### 4.3 'N' in the instrument's sequence fields (`$23caa` and the 7 siblings `$23e4c`..`$2486e`)

field := `first_unused_sequence()` (unchanged if -1); then, if the field is not 0, current sequence (state +$1C) :=
field and step cursor := 0. "Unused" = not in the sequence table above (seq 0, song tracks 1-3 + current patterns
1-3 with `LAVMNFI` effects, all 8 fields of all 32 instruments); contents are ignored.

---------------------------------------------------------------------------------------------------

## 5. 'N' for patterns

All use `sub_37744` = lowest pattern `0..$EF` not in the pattern table (song entries `< $F0` on tracks 1-3, track 4
when DMA mode != 0, plus current patterns state +4..+7); -1 = all used, then nothing changes. Contents are ignored.

- Song-list cells (`$1d14a`, also `$1d328`, `$1d4bc`, `$2202a`): the cell := first unused pattern.
- Pattern editor, letter 'N' with modifier `$33c53` (`$2f844` -> `$2fb50`): for each track t = 0..2 (0..3 if DMA mode
  != 0): state +4+t and state +$34+t (next pattern, jam) := first unused pattern. The table is rebuilt each time and
  includes state +4..+7, so the tracks get **successive** unused numbers. Then, if state +$1A (recording) is set, the 4
  current bytes are written into the song entry at state +0.
- Pattern editor, scancode `$31` with modifier `$33c55` (`$2fbc4` -> `$2fc8c`): the same for **one** track only, the
  one under the cursor (from the cursor column `$1c104`: < $0a track 1, < $14 track 2, else 3; plus `$37f01`).
- Which physical modifiers `$33c53` and `$33c55` are (Shift / Control / Alternate) I did not pin down; the key-map
  work should settle it.

---------------------------------------------------------------------------------------------------

## Uncertain / not verified

- Not run in Hatari: everything is from reading code. The crash claims (ramp with length 1, Morph on adjacent
  sequences) assume TOS's default divide-by-zero handler; I didn't find the editor installing its own.
- `sub_3912c` (replayer re-init, run after every Zap/Pack action) wasn't traced; I assume it doesn't change song or
  voice data.
- The CNF field list in 1.1 is read from `sub_34d38` and is only relevant if mymgtk emulates "reload settings".
- The roles of the modifier flags `$33c53`/`$33c55` (section 5 and the sequence-editor nibble keys).
