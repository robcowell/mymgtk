# maxYMiser FM 1.67: the pattern editor's keys (behaviour spec)

Source: the editor's main loop and dispatcher `sub_2e96a` (`$2e96a`–`$33826`) in the UPX-unpacked MYM_2MB.PRG, plus
the routines it calls. Addresses are TEXT offsets. The original listing `mym2mb.asm` misses the IKBD interrupt
handler and its jump-table targets; re-run `tools/dis.py` with the extra entry points
`3383a 3382a 33a96 33aa0 33aae 33ab4 33ac2 33acc 33ad6 33ae0 33aea 33af4 33afe` to see them (I wrote
`notes/mym2mb_x.asm` that way; every address below exists in both listings, except the `$3383a`.. handler).

State offsets are relative to the tracker state at `$4f5d8` (formats.md 2.1): +0 songpos `$4f5d8`, +1 play row
`$4f5d9`, +2 cursor row `$4f5da`, +4..7 current patterns `$4f5dc`, +8 add `$4f5e0`, +9 paste mode `$4f5e1`,
+A column mask `$4f5e2`, +B scroll `$4f5e3`, +C octave `$4f5e4`, +F current instrument `$4f5e7`, +11 instrument
bank `$4f5e9`, +19 playing `$4f5f1`, +1A recording ("edit mode") `$4f5f2`, +1B pattern-play `$4f5f3`,
+25 mutes `$4f5fd`, +26 next songpos `$4f5fe`, +27 jam `$4f5ff`, +2C..2F track play rows `$4f604`, +31 DMA mode
`$4f609`, +34..37 next patterns `$4f60c`, +3A editor volume `$4f612`. Song length `$4fa18`, repeat `$4fa19`.

Editor-only variables used throughout:

| address | meaning |
|---|---|
| `d_1c104` | cursor column 0..29 inside the 3-track window (see 1.2) |
| `d_37f01` | window offset: 0 = window shows tracks A,B,C; 1 = window shows B, C, DMA |
| `d_37f00` | current DMA sample 0..7 (the DMA analogue of +F) |
| `d_1ae0c` | current lower panel (1 escape menu, 2 normal, 3 about, 4 help, 5 config, 6 adv. edit, 7 transpose, 8 zap, 9 disk, $A SE ext) |
| `d_20cba` | block: +0 track mask, +1 first row, +2 last row, +3 tracks in block buffer, +4 rows in block buffer |
| `d_2b906` / `d_2b908` | mouse x (0..$13F) / y (0..$C7) |

---------------------------------------------------------------------------------------------------

## 0. Keyboard input model

### 0.1 Where keys and modifiers live (IKBD handler `$3383a`)

The editor replaces the ACIA vector (`$10e`, `$2c03a`) and reads the IKBD itself. Every byte from the keyboard
goes through a 256-entry jump table at `$33896`:

- `d_33c52` (+0): the **last raw scancode, make or break**. Every make code is stored (`$33aae`); every break code
  (`$81..$F7`) is stored too (`$33ab4`) and also resets the key-repeat delay `d_33cde` to 9.
- `$33c53` (+1): **Control** held — set by `$1d` (`$33ac2`), cleared by `$9d` (`$33acc`).
- `$33c54` (+2): **Alternate** held — `$38` / `$b8` (`$33ad6` / `$33ae0`).
- `$33c55` (+3): **Shift** held — **left Shift only**, `$2a` / `$aa` (`$33aea` / `$33af4`).
- `$33c56` (+4): Caps Lock toggle — `$3a` flips it (`$33afe`). Only used for text entry (`sub_2c628`), not by the
  pattern editor.
- Right Shift (`$36`) is **not** a modifier: it is an ordinary key (record/play, 6.3).
- +5..+9: mouse packet state. The button header (`$f8..$fb`) is held in +5 and copied into +0 when the packet ends,
  but only if the packet had no movement in that axis (`$33b7a`, `$33bd8`, `$33c42`). So a click arrives in
  `d_33c52` as `$fa` (left), `$f9` (right) or `$fb` (both).

Modifiers are tested with `tst.b` on those bytes; the dispatcher never looks at more than one: each handler tests
them in a fixed order and takes the first one set (orders are given per key below). There is no handling of
combinations (Ctrl+Shift etc.) beyond "first one found wins".

### 0.2 The main loop and auto-repeat (`$2e96e`..`$2ebb4`)

```
loop:  if key in $f9..$fb: key = 0          ; a click is consumed once
       prev = key                            ; d_2ebb8
wait:  wait one VBL (sub_2836a)
       k = key
       Down/Up/Left/Right/Help/Undo          -> handled every frame (repeat)
       if recording && !Shift && !(scroll && playing):
           note-key ranges $02-$0D $10-$1B $1E-$28 $2C-$35 -> handled every frame (repeat)
       Delete, CapsLock, Backspace, Insert   -> handled every frame (repeat)
       if k == prev: goto wait               ; everything else fires once per press
       ...dispatch the rest...
       goto loop
```

Handlers that repeat end with `sub_33ca2`, which waits `(d_33cde+1) x 20 ms` (4 ticks of the 200 Hz counter
each) unless the key changes, then lowers `d_33cde` by 3 while it is above 0: delays 200, 140, 80, then 20 ms
per step (plus the loop's VBL), reset to the long delay by any key release. Keys that are not in the repeat
list (keypad, F-keys, Tab, Return...) fire once per press, even if their handler calls `sub_33ca2`.

Consequences: note keys repeat only in edit mode; Ctrl/Shift+Up/Down (instrument +-) repeat, the keypad +/-
don't; letters with Ctrl (panel keys) in edit mode go through the repeat path too (harmless: each panel routine
does nothing if its panel is already shown).

Key releases also reach the dispatcher (as break codes). Only the note-key releases are used (2.6).

---------------------------------------------------------------------------------------------------

## 1. Cursor

### 1.1 Rows

| key | modifiers tested | action | address |
|---|---|---|---|
| Down `$50` | Alt -> block (5); Ctrl -> next instrument (7.2); Shift -> next instrument | row = (row+1) & 63 | `$2ebe4` |
| Up `$48` | Alt -> block; Ctrl -> prev instrument; Shift -> prev instrument | row = (row-1) & 63 | `$2ec66` |
| Undo `$61` | none | row = (row+16) & 63 | `$2f62a` |
| Help `$62` | none | row = (row-16) & 63 | `$2f65e` |
| ClrHome `$47` | none | row = 0 | `$2f1a4` |

- **All row moves wrap** modulo 64 (63+1 = 0, 0-16 = 48 etc.).
- All of them do nothing while **playing with scroll on** (+19 and +B both set).
- Up/Down only (not Help/Undo/ClrHome): when **scroll is on** (and not playing, by the rule above), the new row
  is also written to the play row +1 and the four track play rows +2C..+2F (`$2ec36`), so the next play starts
  there.

### 1.2 Columns

The window holds 30 columns, 10 per track (`d_1c104`), the track = column / 10. With DMA off (+31 = 0) the window
always shows tracks A, B, C (offset `d_37f01` = 0). With DMA on, offset 1 shows B, C and the DMA track, whose
columns are 20..25 (no 26..29).

YM track columns (c = column mod 10; confirmed by the mouse hit-test `$333ce` and the entry code `$2fdf6`):

| c | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 |
|---|---|---|---|---|---|---|---|---|---|---|
| field | note | inst hi | inst lo | volume | fx1 type | fx1 val hi | fx1 val lo | fx2 type | fx2 val hi | fx2 val lo |
| row byte | 0 | 1 | 1 | 2 | 3 | 4 | 4 | 5 | 6 | 6 |

DMA columns (offset 1): 20 note 1 (byte 0), 21 sample 1 (byte 1), 22 volume 1 (byte 2), 23 note 2 (byte 3),
24 sample 2 (byte 4), 25 volume 2 (byte 5). "DMA channel 1" below means columns 20..22, "channel 2" 23..25.

"Track under the cursor" (used everywhere): 0/1/2 by column band, plus the offset, so with offset 1 the bands are
B, C, DMA. Several routines also use a 5-way index (A, B, C, DMA ch1, DMA ch2) with ch2 = offset 1 and column >= 23.

| key | action | address |
|---|---|---|
| Left `$4b` (no modifier) | column-1. At 0: DMA off -> column 29 (C's last); DMA on, offset 0 -> column 25 with offset 1 (DMA ch2 volume); offset 1 -> column 9, offset 0 (A's last) | `$2ece8` |
| Right `$4d` (no modifier) | column+1. DMA off: from 29 -> 0. DMA on: offset 0 at 29 -> column 20 offset 1; offset 1 at 25 -> column 0 offset 0 | `$2ee9e` |
| Tab `$0f` | to the next note column: A -> B -> C -> (DMA on: DMA ch1 -> DMA ch2) -> A. From inside a track it goes to the next track's note column, never to the current one's | `$2f072` |
| Shift+Tab | to the current track's note column if the cursor isn't on it; if it is, to the previous track's note column: A -> C (DMA off) or A -> DMA ch2 (DMA on); DMA ch2 -> ch1 -> C | `$2f10a` |
| Alt+Q/W/E | cursor to the note column of A / B / C (offset 0) | `$2f78e`, `$2f7ac`, `$2f7cc` |
| Alt+R/T | DMA on: to DMA ch1 / ch2 note (offset 1); DMA off: nothing | `$2f7ec`, `$2f818` |

Left/Right modifier order: Shift (pattern -/+), Ctrl (song position -/+), Alt (block). Left/Right/Tab are not
blocked while playing with scroll. **The cursor wraps both ways, rows and columns.** The column is not changed by
any edit (see 2.4).

### 1.3 Mouse

A left click (`$fa`) in the pattern area (x `$10..$CB`, y `$67..$C0`) only sets the **column** (`$333ce`): the
three track bands start at x `$10`, `$50`, `$90`; inside a YM band the boundaries are at x offsets
`$0F $16 $1A $20 $26 $2A $2E $34 $38`; in the DMA band (offset 1, third band) at `$0F $16 $1C $2F $36`. The row
is not changed by a click. (mymgtk's click also sets the row: that is an addition, not a conflict.)

---------------------------------------------------------------------------------------------------

## 2. Entering data (no modifier) — `$2fd18`

Reached for the note-key scancodes (`$02-$0D`, `$10-$1B`, `$1E-$28`, `$2C-$35`) with no Ctrl/Alt/Shift.

### 2.1 Note column (columns 0, 10, 20 and, with offset 1, 23) — `$2ff48`

1. The scancode is packed to an index (`$02-$0D` -> 0..11, `$10-$1B` -> 13..24, `$1E-$28` -> 25..35,
   `$2C-$35` -> 37..46) and looked up in a 47-byte table at `$2bbfa`; `$FF` = not a note key -> ignored.
   The table gives semitone offsets in the usual tracker layout:
   Z=0 S=1 X=2 D=3 C=4 V=5 G=6 B=7 H=8 N=9 J=10 M=11 ,=12 L=13 .=14 ;=15 /=16 and
   Q=12 2=13 W=14 3=15 E=16 R=17 5=18 T=19 6=20 Y=21 7=22 U=23 I=24 9=25 O=26 0=27 P=28 [=29 ==30 ]=31.
   Keys 1, 4, 8, -, A, F, K, ' give nothing. (These are ST scancode positions, i.e. physical keys.)
2. **Normal octave** (+C = 0..7): note = offset + 12 + 12 x octave (Z at octave 0 is note 12 = C-0; the highest,
   ] at octave 7, is 127, so no clipping is needed or done). Instrument = current instrument +F for a YM track;
   for the DMA track it is the current DMA sample + 1 (`d_37f00`+1, 1..8).
3. **Drum mode** (+C = 8, set by F9): note is always `$3C` (60, C-4, "middle C") and the instrument is
   `(table value & 31) + 1`, so each key selects its own instrument: Z -> 1, S -> 2, X -> 3 ... ] -> 32,
   and keys with the same table value give the same instrument (Q and , both give 13). On the DMA track this
   number is written as the sample.
4. The note is **always auditioned** (`sub_380f8`, track 0..2 / 3 = DMA ch1 / 4 = DMA ch2), whether or not edit
   mode is on, except while playing in edit mode with scroll off (the test at `$38110`). The audition uses the
   editor volume +3A.
5. If **edit mode is off** (+1A = 0): nothing else — no write, no cursor move.
6. Edit mode on: byte n = note, byte n+1 = instrument (**written even when it is 0**, i.e. no current instrument
   clears the row's instrument), and if the editor volume +3A is non-zero, byte n+2 = +3A (left alone when +3A is
   0). n = 0, or 3 for DMA ch2. Then the cursor moves down by **add** (`$2ff18`): row = (row + add) & 63, unless
   playing with scroll on. add = 0 means it stays put.

The pattern number is not checked: typing into a track that shows a preset pattern (`$F0..$FF`) writes into
that pattern's (hidden) memory.

A **note-key release** (break code, no modifiers, octave not 8, `$2f692`) calls `sub_2c7ae` for the track under
the cursor, which silences that track's audition if it is still playing the same note: notes sound while held.

### 2.2 Hex digits (instrument, volume, effect values) — `$2fd4e`

Edit mode required (else ignored). Effect-type columns are diverted first (2.3). The digit comes from
`sub_2c66a`: the top-row keys 1..9, 0, and the letter keys whose unshifted character is a..f (via the TOS key
table), giving 0..15; anything else is ignored.

| column | effect |
|---|---|
| inst hi (c=1) | inst = (digit << 4) \| (inst & $0F), then **clamped to $20** (e.g. 3 with low digit 5 gives $20) |
| inst lo (c=2) | inst = (inst & $F0) \| digit; if that is above $20 the key is **ignored** |
| volume (c=3) | digit 1..F stored as is; **0 is stored as $10** (attenuation 0) |
| fx1 val hi / lo (c=5/6) | high / low nibble of byte 4; allowed whatever the type byte is |
| fx2 val hi / lo (c=8/9) | high / low nibble of byte 6 |
| DMA sample 1 / 2 (cols 21 / 24) | digit 0..8 stored as is (0 = none); 9..F ignored |
| DMA volume 1 / 2 (cols 22 / 25) | digit 1..8 stored; 0 stored as $10; 9..F ignored |

After every accepted digit the cursor moves **down by add** (same rule as notes) and **stays in the same
column**: entering both digits of an instrument means typing the high digit, moving back up, moving right, and
typing the low digit (or setting add to 0).

### 2.3 Effect-type columns (c = 4 or 7) — `$3003e`

Edit mode required. Key `1`..`9` stores the ASCII digit `'1'..'9'`; key `0` **clears** the type byte (the value
byte is left alone); any other key is translated with the TOS Caps-Lock key table and stored if it gives `A..Z`
(so letters are always upper case; no check that the effect exists). Then cursor down by add, same column.

### 2.4 Summary of the cursor after an edit

Every editing key (note, digit, effect type, Del variants, CapsLock note-off) ends with "row += add, wrap", except
when playing with scroll on. Insert, Ctrl+Insert, block/track/pattern paste and transposes don't move the cursor;
Backspace moves it up one. **No key ever advances the column.**

### 2.5 Caps Lock: note off — `$3028c`

Edit mode required. On a note column (c = 0, or DMA ch2 note) byte 0 (resp. 3) = 1, nothing else changed (the
instrument stays), then down by add. On any other column: nothing, and the cursor does not move.

### 2.6 Shift + letters

Shift + a note key does **not** enter a note (and Shift stops note keys repeating). Only these Shift+letters do
anything (`$2fbc4`):

| key | action | address |
|---|---|---|
| Shift+Q/W/E/R/T | toggle mute bit 0/1/2/3/4 of +25 (A, B, C, DMA ch1, DMA ch2), silence that track's audition (`sub_2c7ae`), redraw | `$2fc0a`.. |
| Shift+N | "one empty pattern": the track under the cursor gets the lowest pattern number not used (7.4) as current and next pattern; if edit mode is on, the song entry at songpos is rewritten from the four current patterns | `$2fc8c` |
| Shift+S | toggle scroll +B (0 / $FF) | `$2fcfa` |

---------------------------------------------------------------------------------------------------

## 3. Delete, Insert, Backspace

All of these need **edit mode** (else nothing) and act on the pattern of the track under the cursor (no check for
presets). "Row" = the cursor row in that pattern.

### 3.1 Delete `$53` — `$300e4` (modifier order: Shift, Ctrl, Alt)

| key | YM track | DMA ch1 (cols 20-22) | DMA ch2 (cols 23-25) |
|---|---|---|---|
| Del | on the volume column: byte 2. **Anywhere else** (note, instrument, either effect): bytes 0-1 (note + instrument) | volume column: byte 2; else bytes 0-1 | volume column: byte 5; else bytes 3-4 |
| Shift+Del | all 8 bytes | bytes 0-2 | bytes 3-5 |
| Ctrl+Del | bytes 2-7 (volume and both effects) | byte 2 | byte 5 |
| Alt+Del | c <= 6 (note..fx1 value): fx1 (bytes 3-4); c >= 7: fx2 (bytes 5-6) | nothing | nothing |

Then (all variants, including Alt+Del on DMA where nothing was cleared) cursor down by add. Repeats while held.

### 3.2 Insert `$52`, Shift+Insert, Shift+Return — `$3050c`

Insert a blank row **in the cursor's track only**, but the whole row of that track (all its columns): rows
row..62 move down one, row 63 is lost, the cursor row is cleared. On the DMA track only the cursor's channel moves
(bytes 0-2 for ch1; bytes 3-7 for ch2). The cursor doesn't move.

Edge case (do-while loop at `$3058a`): with the cursor on row 63, row 62 is copied to 63 and **row 62** is
cleared.

### 3.3 Ctrl+Insert — `$3062e`

Insert a blank line at the cursor row in **all four tracks** (A, B, C and the DMA track, whatever the DMA mode;
all 8 bytes), each pattern once: B is skipped if its pattern equals A's; C is processed only if it differs from
A's and B's; DMA only if it differs from A, B and C. Quirks: if C equals A or B the routine stops before the DMA
track; when B was skipped the "B pattern" register used for the later comparisons is stale. Same row-63 edge case.
No cursor move.

### 3.4 Backspace `$0e` — `$3075a`

Plain (and Shift/Alt, which are not tested): if row = 0, only the cursor moves (to 63, by the wrap). Otherwise rows
row..63 move up one over row-1 (row-1 is lost), row 63 is cleared, and the cursor moves up one. On the DMA track
only the cursor's channel moves, as for Insert.

Ctrl+Backspace (`$30888`): the same on all four tracks with the same de-duplication and quirks as Ctrl+Insert,
all 8 bytes; cursor up one.

---------------------------------------------------------------------------------------------------

## 4. Cut / copy / paste

### 4.1 The column mask (+A) and paste mode (+9)

The mask byte (`$4f5e2`, `$FF` at start-up `$2bd0e`) has one bit per row byte, **bit 7 = byte 0**:

| bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| byte | note | instrument | volume | fx1 type | fx1 value | fx2 type | fx2 value | RLE byte (always 0) |

The Adv. edit panel toggles bits 7..1 one each (`$31d82`..`$31da6`); its "all" button sets the mask to `$FF`, or
to `$01` if it already was `$FF` (`$31d70`). For the DMA track, bits 7/6/5 mean note/sample/volume of the channel.

Copy always takes **all** bytes; the mask applies to what **cut clears** and to what **paste writes**.

Per-row paste helpers (src = buffer row, dst = pattern row), YM version / DMA versions:

- **Overwrite** (+9 = 0, `sub_1ef8a`): every masked byte dst = src.
- **Overlay** (+9 = 1, `sub_1f01a`): if the mask includes the note and src has a note (byte 0 != 0), every masked
  byte is copied, zeros included; otherwise only the masked src bytes that are non-zero are copied.
- **Underlay** (+9 = 2, `sub_1f14c`): if the mask includes the note and dst has a note, nothing is copied to that
  row; otherwise each masked byte is copied only where dst's byte is zero.
- DMA channel versions (`sub_1efb0/1efe4`, `sub_1f062/1f0d6`, `sub_1f194/1f208`) do the same over 3 bytes (buffer
  bytes 0-2 into dst 0-2 for ch1, 3-5 for ch2), with bits 7/6/5, the "has a note" test on the channel's note.
- Cut clears: `sub_1f282` (masked bytes of 8), `sub_1f2a0` (DMA ch1: bytes 0-2 by bits 7-5), `sub_1f2d0` (ch2:
  bytes 3-5 by bits 7-5).

### 4.2 Track: Shift+F3 cut, Shift+F4 copy, Shift+F5 paste

Buffer: `$1f4f6`, 64 rows x 8 bytes.

- Copy `sub_1f300` / cut `sub_1f308` (`$2f3ba`, `$2f3ca`): the track under the cursor; **nothing happens if its
  pattern is a preset (>= $F0)**. All 64 rows into the buffer: YM rows whole; a DMA channel's 3 bytes go to buffer
  bytes 0-2 (rest zeroed), so a DMA channel is stored like a YM row with note/instrument/volume. Cut then clears
  the masked columns of each row.
- Paste `sub_1f3de`: all 64 buffer rows onto the track under the cursor from row 0 with the paste mode (DMA:
  the cursor's channel). No preset check. Cross-pasting works by position (YM note/inst/vol <-> DMA
  note/sample/volume).

### 4.3 Pattern: Ctrl+F3 cut, Ctrl+F4 copy, Ctrl+F5 paste

Buffer: `$1f8b0`, 4 tracks x 64 rows x 8.

- Copy `sub_1f6f6` / cut `sub_1f6fe` (`$2f304`, `$2f2f4`): tracks A, B, C, and the DMA track if DMA is on, whole
  rows. Cut clears masked columns (DMA track: both channels, bits 7-5). It also stores the four current pattern
  numbers at `$200b0` — the same 4 bytes the song editor uses as its entry clipboard (4.5).
- Paste `sub_1f772`: buffer tracks into the current patterns of A, B, C (and the DMA track, both channels, if DMA
  is on), from row 0, paste mode applies. No preset checks.

### 4.4 Block: Alt+F3 cut, Alt+F4 copy, Alt+F5 paste; marking with Alt+cursor

**Marking** (`sub_227d8`; refused while playing with scroll): any Alt+arrow starts a **new** block: mask = the
track under the cursor (5-way: bits 0-4 = A, B, C, DMA ch1, DMA ch2), first = last = cursor row. Then the routine
loops on its own until Alt is released, handling (with repeat):

- Alt+Down (`$22a14`): at row 63 nothing; else if last < first then first -= 1; row += 1; last = row.
- Alt+Up (`$22a46`): at row 0, last = $FF (-1) and nothing else; else if last < first then first -= 1;
  last -= 1; row -= 1.
- Alt+Right (`$22950`): moves to the next track and adds it to the mask: A -> B's note column (sets the A and B
  bits); B -> C, same sub-column (column + 10); C -> DMA ch1 note (DMA on), or C's note column with only C's bit
  set again (DMA off); DMA ch1 -> ch2 note; ch2 stays.
- Alt+Left (`$228b0`): **removes the current track's bit** and moves to the previous track: A -> A column 0
  (leaving the mask without A); B -> A column 0; C -> B, same sub-column (column - 10); DMA ch1 -> C (column - 10,
  i.e. C's note/inst columns); ch2 -> ch1 (column - 3).
- Alt+F3/F4/F5 (`$22a7c`..) inside the loop: block cut/copy/paste.

A row is highlighted (and taken) when first <= row <= last (signed, `$1af6e`). So the block only grows
**downwards** from the anchor. Alt+Up from the anchor gives last = first-1: an empty block. Further Alt+Ups keep
it empty, with first trailing one row below the cursor (first = row+1, last = row); an Alt+Down from there gives
a 2-row block (first = old row, last = row+1). Example: anchor 10, Up, Up -> first 9, last 8 (empty), Down ->
first 8, last 9. In practice: mark by going down; Alt+Up shrinks a block marked downwards.

Block buffer `$202ba` (5 tracks x 64 rows x 8).

- Copy `sub_200b4` / cut `sub_200bc` (`$2f1fe`, `$2f1ee`): first clears +3/+4 (so a copy of an empty block also
  empties the buffer). If last < first: nothing more. For each marked track 0..4: its rows first..last into the
  buffer (DMA channels normalised to bytes 0-2 as for tracks); +3 = number of tracks, +4 = rows per track. Cut
  clears masked columns.
- Paste `sub_2018e`: needs +3 and +4 non-zero. Destination: the cursor's 5-way track and the following ones
  (one per buffered track, up to DMA ch2), from the cursor row; rows past 63 are dropped. Track indices 3 and 4
  both mean the DMA track's pattern, used **even when DMA is off**. Paste mode applies. No cursor move.

The block (`d_20cba`) survives until the next Alt+arrow; Alt+F1/F2/F7/F8 transpose it (4.6).

### 4.5 "F3-5 edits in song mode"

In the song editor (its own key loop `sub_21b2c`, opened with Ctrl+O), F3 cuts the song entry at songpos (4
bytes to `$200b0`, entry set to 0), F4 copies it, F5 pastes it (and makes it the current patterns); with Alt,
they act on the song editor's own marked range (`sub_22728` cut: entries set to $FF; `sub_22764` copy;
`sub_2279a` paste at songpos). Because `$200b0` is shared, Ctrl+F3/F4 in the pattern editor also fills the song
entry clipboard with the four current pattern numbers.

### 4.6 Transpose (`sub_22d6a`)

| keys | instruments | tracks | rows | address |
|---|---|---|---|---|
| Shift+F7 / F8 | current | track under cursor | 0-63 | `$2f4bc`, `$2f528` |
| Ctrl+F7 / F8 | current | all (mask $1F) | 0-63 | `$2f35e`, `$2f37e` |
| Alt+F7 / F8 | current | block mask | block rows | `$2f278`, `$2f2a8` |
| Shift+F1 / F2 | all | track under cursor | 0-63 | `$2f3e4`, `$2f450` |
| Ctrl+F1 / F2 | all | all | 0-63 | `$2f31e`, `$2f33e` |
| Alt+F1 / F2 | all | block mask | block rows | `$2f218`, `$2f248` |

F1/F7 = **down one semitone**, F2/F8 = **up one semitone**. Tracks: 0-2 only when DMA is off, 0-4 when on.

- "Current instrument" mode: the mask is first reduced to the YM tracks (`& 7`) if the cursor is in YM columns,
  or to the DMA channels (`& $18`) if it is in the DMA area. The instrument compared is +F for YM, DMA sample+1
  for DMA. A row matches when the **last instrument number seen** equals it: a row with an instrument number
  updates "last seen", a row without one keeps it; "last seen" starts at 0 once per call (not per track, so it
  carries from one track into the next) and rows before the range are not looked at.
- Only real notes are changed (byte >= 12: empty, note-off and 2..11 are skipped). note += d; if the result is
  above 127 it has 108 subtracted (127+1 -> 20), if below 12 it has 108 added (12-1 -> 119): a wrap by 9 octaves,
  never a clip.
- Volume and effects are untouched. The DMA channels use their note/sample bytes (0/1, 3/4).
- Bug: the row count is `last - first` as a byte; an empty block with last < first (e.g. after Alt+Up) makes it
  run **256 rows** from `first`, running on into the following patterns in memory.

---------------------------------------------------------------------------------------------------

## 5. Function keys without block marking

`$2f1d0`: n = scancode - $3A (F1 = 1 .. F10 = 10). Modifier order: Alt, Ctrl, Shift, none.

| key | none | Shift | Ctrl | Alt |
|---|---|---|---|---|
| F1 | octave 0 | transp. all, track, -1 | all, pattern, -1 | all, block, -1 |
| F2 | octave 1 | all, track, +1 | all, pattern, +1 | all, block, +1 |
| F3 | octave 2 | cut track | cut pattern | cut block |
| F4 | octave 3 | copy track | copy pattern | copy block |
| F5 | octave 4 | paste track | paste pattern | paste block |
| F6 | octave 5 | – | – | – |
| F7 | octave 6 | current inst, track, -1 | current, pattern, -1 | current, block, -1 |
| F8 | octave 7 | current, track, +1 | current, pattern, +1 | current, block, +1 |
| F9 | octave 8 = **drum mode** (2.1) | – | – | – |
| F10 | jam on (+27 = $FF) | jam off | – | – |

Octave is +C = n-1 (`$2f5b4`). F10 / Shift+F10 call `sub_26f3a` (redraws the jam indicator on the normal panel).
"Drum entry mode" is nothing more than octave 8; F1..F8 leave it.

---------------------------------------------------------------------------------------------------

## 6. Other keys

### 6.1 Add: the ` key (`$29`) — `$2f5d0`

No Shift: add = add+1, 16 -> 0. Shift: add-1, 0 -> 16. Range 0..16. (`$29` is the key next to Backspace on the ST,
the one that types a backquote.) It is **not** a playback key.

### 6.2 Song position and pattern

- Ctrl+Left (`$2ed82`): at songpos 0 nothing; else p = songpos-1. Ctrl+Right (`$2ef46`): p = songpos+1, and if p
  >= song length, p = repeat position. Then, if not (playing and jam): songpos = p, next songpos +26 = p+1, current
  and next patterns = song entry p. If playing in jam mode: songpos = p, +26 = p, and if pattern-play is on also
  +26 = p+1 and next patterns = entry p (current patterns not touched).
- Shift+Left / Shift+Right (`$2edf6`, `$2efc6`): the track under the cursor's pattern -1 / +1, in both the current
  and next pattern bytes. Left does nothing at 0; Right does nothing at >= $EF. There is no wrap and no preset
  skipping: from a preset ($FF) Left goes $FE, $FD... down into real patterns; Right from a preset does nothing.
  If edit mode is on, the song entry at songpos is rewritten from the four current patterns and the song display
  redrawn (`sub_21aaa`). In jam mode: with pattern-play on, only the **next** pattern changes; with it off, nothing
  while playing (as normal when stopped).

### 6.3 Playback and edit mode

`sub_1da70` = edit mode on (+1A = $FF, colour change), `sub_1da9a` = off. `sub_37fdc` stops, `sub_37fd8` plays.

| key | action | address |
|---|---|---|
| Space | playing: stop and **edit off**. Stopped: toggle edit mode | `$30352` |
| Return | edit off, song mode (+1B = 0); if stopped, play the song from songpos | `$303e0` |
| Ctrl+Return | stop, songpos 0, +26 = 1, edit off, song mode, play | `$30398` |
| Shift+Return | = Insert (3.2) | `$303d4` |
| `$2b` (the key right of the Return area, # and ~ on a UK ST) | pattern-play on and play (from the pattern's top) | `$30486` |
| Shift+`$2b` | pattern-play on; if stopped, start playing at the **cursor row** (the play rows are set from it) | `$3040a` |
| Right Shift `$36` | stopped: edit on, pattern-play, play. Playing: toggle edit mode | `$304c8` |
| Ctrl+Right Shift | pattern-play and play, without touching edit mode (also a YM port-B write, `sub_37174`) | `$304a0` |
| Esc `$01` | escape menu (panel 1), or back to the normal panel if it is shown | `$2ebba` |

So the help's "Tilde play pattern / +Shift from pos" is scancode `$2b`, and "`" (increase add) is `$29`.
Neither Return variant turns edit mode on.

### 6.4 Shift+N, Ctrl+N: empty patterns (7.4)

- Shift+N: 2.6.
- Ctrl+N (`$2fb50`): tracks A, B, C (and the DMA track if DMA is on), in that order, each get the lowest unused
  pattern number, re-scanned after each assignment, so A gets the lowest, B the next and so on. Current and next
  patterns are set; if none is free the routine stops there (earlier tracks already changed). If edit mode is
  on, the song entry at songpos is rewritten.

### 6.5 Panel keys: Control + letter — `$2f844`

The panel letters need **Control** (letters alone are notes, Shift+letters are 2.6, Alt+letters are 1.2). The
scancode is translated with the TOS Caps-Lock table, so it follows the machine's keyboard layout.

| Ctrl+ | action |
|---|---|
| A | Adv. edit panel (`sub_19bd8`) |
| B | About (`sub_18b4c`) |
| C | Config (`sub_19358`) |
| D | Disk op. (`sub_1a66e`) |
| E | SE Ext. (`sub_1aa68`) |
| F | fast load: the editor's own file selector with an SND wildcard (`sub_34ed4`); if a file was chosen, load it as SNDH (`sub_346fc`), then re-init the replayer (`sub_3912c`, `sub_36f50`) |
| H | Help (`sub_18f4a`) |
| L | edit the current sequence's length (modal field, `sub_259e8`) |
| N | four empty patterns (6.4) |
| O | song editor: normal panel first if needed, then the song editor loop (`sub_21b2a`) |
| P | edit the current sequence's repeat point (`sub_25b5a`) |
| Q | sequence editor (modal, `sub_261e8`) |
| R | redraw the screen (`sub_169a4` and friends) |
| S | fast save: file selector with the SND wildcard (`sub_34e44`); if confirmed, save SNDH (`sub_342cc`) |
| T | Transpose panel (`sub_19f8a`) |
| U | edit the current sequence number (`sub_257c6`) |
| V | edit the current instrument's volume sequence field (`sub_23bea`; nothing if instrument 0) |
| X | normal panel (`sub_186e8`) |
| Z | Zap/pack panel (`sub_1a32a`) |

Panel keys do nothing when that panel is already up (except F, L, N, O, P, Q, R, S, U, V, which always act). Other
Ctrl+letters (G, I, J, K, M, W, Y) and Ctrl+digits: nothing.

---------------------------------------------------------------------------------------------------

## 7. Instruments (keypad and Ctrl/Shift+Up/Down)

"DMA area" below = offset 1 and cursor column >= 20.

### 7.1 Keypad

| key | action | address |
|---|---|---|
| `(` `$63` / `)` `$64` / `/` `$65` / `*` `$66` | instrument bank +11 = 0 / 1 / 2 / 3 (the current instrument is not changed) | `$309c2`.. |
| Enter `$72` | bank + 1, 4 -> 0 | `$30a30` |
| 0 `$70` | current instrument = 0 ("no instrument"); ignored in the DMA area | `$30a5c` |
| 1..8 | YM: current instrument = bank x 8 + n (1..32). DMA area: DMA sample = n-1 | `$30a98` |
| 9 | nothing | `$30aa2` |
| . `$71` | YM: **resets the current instrument's record** (all 64 bytes 0, then sequence speed (rec 32) = 1 and digi rate (rec 37) = $20); nothing if instrument 0. DMA area: clears the current DMA sample (`sub_395aa`, `sub_34106`) | `$30afe` |
| - `$4a` | previous instrument (7.2) | `$30b78` |
| + `$4e` | next instrument | `$30be6` |

### 7.2 Previous / next (keypad -/+, Ctrl or Shift + Up/Down)

YM: next = +1 with 33 -> 1; previous = -1 with results <= 0 -> 32 (so 1 -> 32 and 0 -> 32): a wrap over 1..32 that
never lands on 0. The bank +11 is set to (instrument-1)/8 so the bank follows. DMA area: DMA sample +-1 & 7 (wrap).
Ctrl/Shift+Up/Down repeat while held (they are cursor keys); the keypad keys don't.

### 7.3 Right click

A right click on the instrument list (x `$DC..$11B`, y 1..$30) selects instrument bank x 8 + (y-1)/6 + 1
(`$3349e`). (Other right-click areas are play/mute buttons, not the pattern.)

### 7.4 "Unused pattern" (`sub_37744`)

The lowest number in 0..$EF that appears neither in song entries 0..length-1 (tracks A, B, C, and the DMA column
only if DMA is on; presets ignored) nor in the current patterns. **Its contents are not checked or cleared**: an
unused pattern holding data is handed out as it is.

---------------------------------------------------------------------------------------------------

## 8. Differences from mymgtk (src/patternview.c, main.c, songview.c, edit.c, panels.c)

Cursor and keys
1. Help/Undo -> PageUp/PageDown: maxYMiser **wraps** (row +-16 & 63); mymgtk clamps. End has no ST equivalent.
2. Row moves are refused while playing with scroll; with scroll on and stopped, Up/Down move the play position too.
3. Tab: maxYMiser has a stop on **each DMA channel** (ch1 and ch2 note columns). Shift+Tab goes to the start of
   the current track first, then the previous one; mymgtk always goes to the previous track.
4. Alt+Q/W/E/R/T (jump to track) is missing in mymgtk.
5. Ctrl/Shift+Up/Down (previous/next instrument) are missing (mymgtk moves the cursor).
6. Hex entry: maxYMiser keeps the column and moves down by add after **every** digit (and after an effect type);
   mymgtk steps to the second digit / to the effect value. Instrument high digit: maxYMiser accepts any digit and
   clamps to $20, low digit rejects > $20; mymgtk rejects a high digit > 2 and clamps the low one. maxYMiser lets
   effect values be typed with no effect type; mymgtk refuses. Effect type: maxYMiser takes any A-Z or 1-9 and `0`
   clears it; mymgtk only accepts valid effects. DMA: samples 0..8 (0 allowed), volumes 1..8 (0 -> $10, 9..F
   refused); mymgtk allows samples 1..8 and any volume digit.
7. Notes: maxYMiser writes the instrument byte **always** (0 when no instrument is selected) and, on the DMA
   track, writes the DMA sample+1 and the editor volume too; mymgtk writes the instrument only if non-zero and
   only the note on DMA. Drum mode (F9 = octave 8) is missing. Note release (stopping the audition) is
   probably missing. Typing into preset patterns is allowed by maxYMiser (hidden memory), refused by mymgtk (fine
   to keep).
8. Shift+letters: mymgtk treats Shift+note keys as notes (lower-cased); maxYMiser ignores them except
   Shift+Q..T (mutes), Shift+N, Shift+S — none of which mymgtk has.
9. Delete: maxYMiser's plain Del clears note+instrument everywhere except on the volume column; mymgtk clears the
   field under the cursor (instrument only, effect only...). Shift+Del on DMA clears only the cursor's channel;
   mymgtk clears all 8 bytes. **Ctrl+Del and Alt+Del are missing** (mymgtk treats them as Del).
10. Insert/Backspace: same for YM; on DMA maxYMiser shifts only the cursor's channel. Backspace at row 0 moves the
   cursor to 63 in maxYMiser (mymgtk: nothing). **Ctrl+Insert / Ctrl+Backspace (all tracks) and
   Shift+Return / Shift+Insert = insert** are missing. The row-63 quirk (3.2) is probably not worth copying.
11. CapsLock note-off: same, except mymgtk also takes `#` as note-off, and maxYMiser does nothing (not even a move)
   on non-note columns.
12. ` and #: mymgtk plays the pattern on ` (grave/asciitilde/notsign). In maxYMiser ` (`$29`) is **add +1, Shift: add -1**,
   and the play-pattern key is `$2b` (UK # ~, US \ |), with Shift = from the cursor row. mymgtk's `#` note-off
   should become play-pattern.
13. Space: maxYMiser also turns edit mode **off** when it stops playback. Return turns edit off. Right Shift while
   playing toggles edit (mymgtk always sets edit on and restarts); Ctrl+Right Shift doesn't touch edit mode.
14. Shift+Left/Right: maxYMiser clamps (0 / $EF), walks down through presets from $FF, and **writes the song entry
   in edit mode**; mymgtk wraps, jumps presets, and never writes the song.
15. Ctrl+Left/Right at the end goes to the repeat position (check `ed_set_songpos`).
16. Keypad: only +/- exist in mymgtk and they clamp 0..32; maxYMiser wraps 1..32 and keeps the bank in step.
   Banks ( ) / * Enter, 0, 1-8, and . (reset instrument) are missing.
17. Ctrl+letter panel keys are not in mymgtk (it uses Ctrl+O/S for Disk op., which in maxYMiser are the song
   editor and fast SNDH save). F/S fast load/save, L/P/U/V/Q field shortcuts.

Blocks, clipboard, transpose
18. mymgtk's block is one track, marked with Alt+Up/Down in both directions (min..max). maxYMiser's block covers
   **several tracks** (Alt+Left/Right add/remove tracks) and only works downwards from the anchor (4.4).
19. Cut/copy/paste of track, pattern and block (Shift/Ctrl/Alt + F3/F4/F5) are not in mymgtk's pattern view
   (F-keys with modifiers are passed on). The column mask and paste modes exist in panels.c but:
20. **The mask bit order differs**: maxYMiser bit 7 = note ... bit 1 = fx2 value, bit 0 = the RLE byte (all = $FF,
   none = $01); mymgtk's `mask_toggled` uses bit 0 = note ... bit 6 = fx2 value. Since +A is saved in .MYS files,
   mymgtk reads and writes other masks than maxYMiser. Fix: bit = 7 - i, and "all/none" = $FF / $01.
21. Transpose: maxYMiser's current-instrument test uses the last instrument seen (rows without a number inherit),
   mymgtk's `matches()` only the row's own number (its comment says otherwise). Out-of-range notes wrap by 108 in
   maxYMiser; mymgtk leaves them. maxYMiser also transposes the DMA channels (by sample number), mymgtk skips DMA
   rows. maxYMiser's "pattern" scope is all tracks' current patterns (mask $1F), not one pattern.
22. Shift+N / Ctrl+N: maxYMiser's "empty" is "unused" (contents not checked, lowest number from 0); mymgtk's
   `mym_first_free_pattern` (song view N key) also requires empty content and searches upward from the cell.

---------------------------------------------------------------------------------------------------

## 9. Uncertain or not worked out

- What `sub_37fd8` does with `d_37fd0` = 0 (assumed: play from row 0 of the current entry); whether Return
  while already playing restarts anything (the code only clears pattern-play and edit mode).
- During playback with scroll on, which routine keeps the cursor row on the play row (not in this dispatcher);
  so where a note typed then lands is not established here.
- The exact semantics intended for Alt+Up block marking: the code (and the highlight test) give the behaviour in
  4.4, which looks like a bug rather than a design.
- `sub_37174` (Ctrl+Right Shift) writes YM register 15 (port B); its purpose is unknown (printer port strobe?).
- The modal routines behind Ctrl+L/P/U/V/Q and the song editor loop were only skimmed.
- The F-key routines don't check the panel, so they act in any panel the main loop is running under; panels with
  their own key loops (song editor, sequence editor) handle keys themselves.
