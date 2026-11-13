# maxYMiser FM 1.67: MIDI behaviour (spec)

Source: UPX-unpacked `MYM_2MB.PRG` (TEXT offsets), disassembled with `tools/dis.py` and the extra entry points
`371e0 37f12` (plus the IKBD ones from keys.md); the editor's copy of the replayer is `$37fd8..$46d83`
(`sndh.s` labels are given where the routine is from the public replayer source). State offsets are relative to
the tracker state at `$4f5d8` (formats.md 2.1). The replayer's channel buffers ("instrumentstart") are at
`$467e6`: YM A `$467e6`, B `$46866`, C `$468e6` (128 bytes each), DMA ("instrumentD") `$46966`.

Short names used below:

| name | state | meaning |
|---|---|---|
| `flags` | +1F | b0 external clock, b1 Sync24 (only meaningful with b0), b2 controllers on. b0=0 "internal", b0=1 b1=0 "MIDI", b0=1 b1=1 "SY24" (display `$232e0`) |
| `inst[t]` | +20,+21,+22,+23,+32 | per track t = 0 A, 1 B, 2 C, 3 DMA ch1, 4 DMA ch2 |
| `chan[t]` | +28,+29,+2A,+2B,+33 | MIDI channel 0..15 of track t |
| `latency` | +39 | 0..63 (config editor `$26e9e`: up/down, clamped 0..$3F) |

`inst` byte encoding (config editor `$1e6a6`, same code for all 5 tracks): **`$00` = `--`** (disabled),
**`$01..$20`** = instrument (for DMA tracks: sample) 1..32, **`$DD` = `DD`** (drum kit). Up cycles
`... $1F $20 $DD $00 $01 ...`, down the reverse; typing a high digit 2 gives `$20`. Defaults (`$2bdb4`, MYM.CNF):
inst 1 on all five tracks, channels A..ch2 = 0,1,2,3,4 (distinct), flags 0, latency 0.

---------------------------------------------------------------------------------------------------

## 0. Transport layer (input and output)

- **No buffers.** The editor's ACIA interrupt handler `$3383a` loops: if the keyboard ACIA has a byte
  (`$fc00` b0) it handles it; otherwise if the MIDI ACIA has one (`$fc04` b0) it jumps to the MIDI byte handler
  `$36040`, which processes that **one byte** completely (including playing notes, recording into the pattern,
  even running replay ticks for clocks) and returns to the loop (`$36f3e` -> `$33844`). The loop exits when
  neither ACIA has data. The MIDI ACIA is never programmed (TOS default 31250 8N1).
- **Output** is busy-wait on TDRE (`$fc04` b1) for every byte: `sub_37374` (any byte), `sub_37138` (FA),
  `sub_37166` (FC), `sub_37194` (FB), `sub_371c2` (F8). **No running status on output**: every message is sent
  with its status byte.
- Parser state at `$36f42`: +0 status high nibble, +1 low nibble (channel), +2 data1, +3 data2, +4 "waiting
  for data2", +5 "in SysEx", +6..+B SysEx buffer (6 bytes), word `$36f4e` SysEx byte count.

### 0.1 Byte classification (`$36040`)

```
b = byte
if b >= $80:
    if b == $FF:                        stopnow (MUSIC+4, $37fdc) ; record off (sub_1dac2)   -- always
    elif b == $F0:                      insysex = 1 ; count = 0
    elif b == $F7:                      insysex = 0 ; check MMC (section 6)
    elif b in ($F1,$F2,$F3) or b < $F0: status = b>>4 ; chan = b&15 ; waiting2 = 0   (running status)
    else (F4 F5 F6 F8..FE):
        if flags.b0 && !flags.b1:       F8 -> clock (4.2) ; FA -> start ; FC -> stop ; FB -> continue
        everything else ignored
else (data byte):
    if insysex: if count < 6: sysex[count] = b ; count++
    elif waiting2: data2 = b ; waiting2 = 0 ; dispatch
    else: data1 = b
          if status in (C, D) or (status == F and chan in (1,3)): dispatch     (one data byte)
          else: waiting2 = 1                                                  (two data bytes)
```

Consequences / quirks (all faithful to the code):
- Running status works for all channel messages (status is never cleared).
- Real-time bytes (F8..FF) never disturb running status or a message in progress.
- F1/F2/F3 replace the running status, so data bytes after an SPP are taken as further SPPs.
- F0 does not clear the running status, and only F7 ends a SysEx: a channel status byte inside an unterminated
  SysEx does **not** end it (data keeps going into the SysEx buffer until F7).
- Before any status byte has been received, status 0 is used; such messages are ignored.
- Ax (poly pressure), Dx (channel pressure), Ex (pitch bend), F1, F3 are parsed and ignored. FE (active
  sensing), F9, FD, F4..F6 ignored. No MIDI thru (but see 4.3 / 5.1 / 7.3 for real-time and note echoes).

### 0.2 Dispatch (`$361c8`)

| status | handled at | condition |
|---|---|---|
| Cx program change | `$361c8` | always |
| 8x note off | `$36260` | always |
| 9x note on (vel 0 -> note off) | `$36320` | always |
| Bx controller | `$3646a` | only if flags.b2; otherwise ignored |
| F2 song position pointer | `$36e94` | only if flags.b0 && !flags.b1 |

Note and program-change input have **no enable switch** and work whatever the clock mode.

---------------------------------------------------------------------------------------------------

## 1. MIDI note input

### 1.1 The channel → track table (`sub_36f50`, table `$36ff2`)

16 entries of 8 bytes, one per MIDI channel: `+0 count`, `+1 rotation index`, `+2.. track list`.
`sub_36f50` clears it and appends, **in order A, B, C, DMA ch1, DMA ch2**, each track t to the list of
`chan[t]` — **all five tracks, whatever their `inst` (also `--`) and whatever the DMA mode**. Rotation indices
restart at 0. It is rebuilt whenever a channel is edited in the config panel (`$1e154`, `$1e252`, `$1e350`,
`$1e44e`, `$1e54c`), on init/defaults (`$2bd76`), on loading a CNF/song (`$34e28`, `$2fad2`, `$326b8`,
`$3273a`).

### 1.2 Note on (`$36320`)

```
if velocity == 0: -> note off (1.3)
if note < 12: ignore
e = table[channel]; if e.count == 0: ignore
t = e.list[e.index]; e.index = (e.index + 1) mod e.count          ; plain round robin
i = inst[t]                                                        ; NOT checked for 0 ('--')
if i == $DD: i = ((note - 60) & 31) + 1 ; note = 60               ; drum kit
manualplaynote(note, i, t)                                         ; sub_380f8 = replayer manualplaynote
if recording (+1A): record (1.5)
```

- **Note numbers are used unchanged**: MIDI note n = maxYMiser note n (note 12 = C-0, 60 = C-4 "middle C",
  the same numbering as the keyboard entry in keys.md 2.1). Notes 0..11 are ignored. No upper limit (the DMA
  tracks clip notes >= 68 down by octaves inside manualplaynote unless DMA mode = 4).
- **Velocity is ignored** (except 0 = note off). The auditioned note uses the editor volume +3A, as for the
  keyboard (manualplaynote reads it).
- **"Semi-intelligent multiplexing" is a pure round robin** over the tracks sharing the channel, in the fixed
  order A, B, C, ch1, ch2, starting at the first one. There is no free-voice search and no stealing rule: the
  next note simply goes to the next track in the list and replaces whatever that track was playing (held or
  not). The index is not touched by note-offs and persists until the table is rebuilt. A channel with one
  track sends every note to that track (mono, last note wins).
- **Drum kit `DD`**: each key plays note 60 (C-4) with instrument `((note-60) & 31) + 1`: 60 -> 1, 61 -> 2,
  ... 91 -> 32, 92 -> 1 again; below 60 wraps from the top (59 -> 32, 36 -> 9). Same formula as the keyboard's
  F9 octave, but keyed from MIDI note 60.
- **`--` tracks are not excluded from note-on** (only from note-off, program change and instrument
  controllers). If a `--` track shares a channel it still takes its turn in the rotation: manualplaynote with
  instrument 0 on a YM track only sets the channel's current note (`127(a1)`, "if inst zero, just modify playing
  note"), so the note is effectively swallowed (or re-pitches what that track is playing); on a DMA track
  sample 0 plays nothing. In record mode it is written with instrument 0. With the default distinct channels this
  never matters. (Certain from the code; surprising enough to flag. mymgtk may choose to skip `--` tracks in the
  rotation, but that is a deliberate deviation.)
- **DMA tracks** get `inst[t]` as the **sample number**; manualplaynote turns anything above 8 into 0 (silent),
  so instruments 9..32, and DD results above 8, play nothing on a DMA track (but are recorded as is).
- **Audition suppression**: manualplaynote does nothing while playing **and** recording **and** scroll is off
  (`$38110`), exactly as for the keyboard; the recording below still happens.
- DMA tracks are in the rotation even when DMA is off (+31 = 0): such notes play nothing and are not recorded.

### 1.3 Note off (`$36260`; also note-on with velocity 0)

```
if note < 12: ignore
for t in A, B, C, ch1, ch2:
    if chan[t] == channel and inst[t] != 0 and inst[t] != $DD:
        kill(t, note)                                              ; sub_2c7ae
```

`sub_2c7ae(note, t)` (the same routine as the keyboard key release, keys.md 2.1):
- YM track: only if the channel's current note (buffer +127) equals `note`: if not playing, restore that
  channel's MFP timer (stop its timer effect); set YM volume register 8+t to 0, clear the current instrument
  (+122) and zero the channel buffer bytes 0..91. **A hard cut, no release**, and it cuts a song note too if
  the number matches.
- DMA ch1/ch2: compare with the stored note (`$46966` / `$46969`; first clipped below 68 by octaves unless DMA
  mode 4); if equal clear note, sample and the "sent" flag (+8 / +9). In DMA mode 4 that makes the note output
  send a note-off on the next tick (7.2).
- Velocity of note-off is ignored. Because every track on the channel is tried and only the one(s) currently on
  that note stop, note-off "finds" the right voice in the round robin.
- **Drum (`DD`) tracks ignore note-off** (one-shot drums), as do `--` tracks.
- Note-off is never recorded.

### 1.4 Track pattern used

Pattern = current pattern of the track: +4/+5/+6 for A/B/C, **+7 for both DMA channels**. Row address
`$4fa1a + pattern*$200 + row*8` (the editor's unpacked 64-row patterns).

### 1.5 Recording (`$363f6`..`$36466`)

Only if recording (+1A) is on (play state irrelevant otherwise):

- Row = the **cursor row** +2. While playing with scroll on, the replayer copies the play row into +2 at every
  new row (`sndh.s` `.testscroll`), so notes land on the row currently playing: **no quantisation**, always the
  current row (rounded down in time).
- YM track (t < 3): byte 0 = note, byte 1 = instrument (`i`, written even if 0), byte 2 = editor volume +3A if
  +3A != 0 (else left alone).
- DMA tracks: skipped entirely (no write, no cursor move) if DMA mode +31 = 0. Ch1 writes bytes 0/1/2, ch2
  bytes 3/4/5, same rules (byte 1/4 = the sample number `i`, unclamped).
- For `DD` the recorded note is 60 and the instrument the computed one.
- Then, unless playing with scroll on, **cursor row = (row + add) & 63** (+8 add). This happens **per note-on**,
  so a 3-note chord moves the cursor 3 x add rows (and writes each note on a different row, in different
  tracks according to the rotation). Then the pattern is redrawn (`sub_1beaa`).
- The cursor column/window is not involved: the track comes only from the rotation.

---------------------------------------------------------------------------------------------------

## 2. Program change (`$361c8`)

```
v = program (0..127)
x = v + 1  if v < 32  else $DD                ; PC 0..31 -> instrument 1..32, PC >= 32 -> drum kit
for t in A, B, C, ch1, ch2:
    if chan[t] == channel and inst[t] != 0: inst[t] = x
redraw the config panel (sub_1e56a)
```

- Responds only on the matching channel; changes **every** track on that channel (including DMA tracks, where
  it is the sample number, and DD tracks), except `--` tracks.
- It changes only the MIDI instrument setting, not the editor's current instrument +F nor anything playing.
- Always active (no "controllers" requirement).

---------------------------------------------------------------------------------------------------

## 3. Controllers (`$3646a`, only if flags.b2)

`v` = controller value (data2, 0..127). 14-bit LSB controllers are not supported. CC < 60 = **tracker
controllers, on any channel**; 60..119 = **instrument controllers, channel-specific**; CC >= 120 (incl. 120,
121, 123 all-notes-off) ignored. Numbers not listed are ignored.

### 3.1 Tracker controllers (any channel)

| CC | effect | address |
|---|---|---|
| 16..20 | mute track A, B, C, ch1, ch2 (bit 0..4 of +25): **v < 32 = mute, v >= 32 = unmute**. Only on a change of state; then the track's sound is cut (`sub_2c7ae` with note $FF = unconditional) — on unmute too — and the panel redrawn | `$36496`..`$36616` |
| 21 | song speed +D = `(v >> 3) + 2` (2..17); not blocked in external-clock mode | `$36644` |
| 22 | song position: `p = min(v, length-1)`. If not playing, or not in jam mode (+27 = 0): +0 = p, +26 = p+1, current patterns +4..+7 and next patterns +34..+37 = song entry p (takes effect immediately). If playing in jam mode: +0 = p, +26 = p; and only in pattern-play mode (+1B) also +26 = p+1 and next patterns = entry p | `$36682` |
| 23, 24 | nothing (manual's jam/pattern-play controllers are disabled; help text says so) | `$36700`, `$3670a` |
| 25 | pattern position: ignored if scroll && playing; cursor row +2 = `v >> 1` (0..63); if scroll on, also play row +1 and track rows +2C..+2F | `$36714` |
| 26 | nothing (instrument select, disabled) | `$36764` |
| 27 | mouse pointer: ignored in mono; copies pointer shape `v >> 4` (0..7) from `d_2baa2` into the sprite `d_2b676` (does **not** update +18) | `$3676e` |
| 28 | global noise transpose: YM A,B,C buffer +92 = `-((v - 64) asr 1)` (+32..-31) | `$367b4` |
| 29, 30, 31 | same for A / B / C only | `$367dc`..`$36814` |
| 32 | global transpose: YM A,B,C buffer +93 = `(v - 64) asr 1` (-32..+31 semitones) | `$36830` |
| 33, 34, 35 | same for A / B / C | `$36856`..`$3688a` |
| 36, 37 | DMA ch1 / ch2 transpose (`$4697c` / `$4697d` = instrumentD +22/+23), same formula | `$368a4`, `$368be` |
| 38 | global volume: YM A,B,C buffer +94 (track volume, attenuation) = `15 - (v >> 3)`; DMA ch1/ch2 track volume (instrumentD +24/+25) = `8 - v/15` (8..0) — identical to the replayer's `globalvolume` (MUSIC+$C) | `$368d8` |
| 39, 40, 41 | YM A / B / C track volume = `15 - (v >> 3)` | `$36918`..`$36950` |
| 42, 43 | DMA ch1 / ch2 track volume = `8 - v/15` | `$3696c`, `$36988` |
| 44..47 | next pattern of track A/B/C/DMA (+34..+37) = v, except v = 126/127 -> $FE/$FF (note-off / empty presets) | `$369a4`..`$369fe` |
| 48 | microwire master volume: STe (`dmasound_setup` `d_396e2` = 2): LMC1992 `$4C0 \| (v*41/128)` (0..40); Falcon (= 3): attenuation `15 - (v >> 3)`; else ignored | `$36a1c` |
| 49 | microwire pan: STe: v < 64: right = `v*21/64`, left = 20; v >= 64: left = `(127-v)*21/64`, right = 20 (LMC `$500`/`$540` + `$554`/`$514`). Falcon: v < 64: right att 0, left att `15 - (v>>2)`; else left 0, right `(v-64) >> 2` (`d_39de3/4`) | `$36a6e` |
| 50 | bass, STe only: LMC `$440 \| v/10` (0..12) | `$36b18` |
| 51 | treble, STe only: LMC `$480 \| v/10` | `$36b44` |

Notes:
- The YM transposes/volumes and DMA transposes/volumes live in the replayer's channel buffers, which `stopnow`
  clears completely (`$3836c`: `$467e6..$46d80`), so **every controller transpose/volume resets to 0 on stop**.
- The per-track volumes are attenuations added on top of the instrument and volume column (formats.md 3.x).

### 3.2 Instrument controllers (channel-specific, `$36b74`)

```
e = table[channel]; if e.count == 0: ignore
t = e.list[0]                         ; the FIRST track on the channel (A,B,C,ch1,ch2 order), not the rotation
if t >= 3: ignore                     ; DMA tracks have no instrument
k = inst[t]; if k == $DD: ignore
rec = instrument k record ($46db0 + (k-1)*64)        ; k == 0 ('--') is NOT checked: writes 64 bytes before
                                                     ; instrument 1 -> treat as "ignore" in mymgtk
write the field below; redraw the instrument editor;
clear "current instrument" (+122) of YM A, B and C   ; so their next note row reloads the instrument
```

| CC | record offset (formats.md 3.1) | value |
|---|---|---|
| 60..67 | 48..55: volume, arpeggio, vibrato, mixer, noise, fixed-freq, timer, PWM sequence | `v >> 1` (0..63) |
| 109 | 38 instrument volume (attenuation) | `15 - (v >> 3)` |
| 110 | 32 sequence speed | `(v >> 2) + 1` (1..32) |
| 111 | 36 digi sample | `v / 15` (0..8) |
| 112 | 37 digi rate | `$97 - v` (151..24) |
| 113 | 34 buzzer waveform | `v >> 3` (0..15) |
| 114 | 35 start sync | `v >> 6` (0/1) |
| 115 | 39 coarse tune (fixed detune coarse) | `v - 64` (signed) |
| 116 | 40 fine tune | `v - 64` (signed) |
| 117 | 33 pulse width | `v * 2` (0..254, byte) |

These change the instrument in the song data (persistent), not a copy. A note already sounding keeps its copy
until the next note with an instrument number reloads it (the +122 clear only forces that reload).

---------------------------------------------------------------------------------------------------

## 4. Clock input

### 4.1 Modes

- **Internal** (flags.b0 = 0): the replay runs from Timer C (4.4); received F8/FA/FB/FC/SPP ignored.
- **MIDI** (b0 = 1, b1 = 0): F8/FA/FB/FC and F2 SPP from MIDI.
- **SY24** (b0 = 1, b1 = 1): Sync24 from the joystick port (4.5); MIDI real-time and SPP ignored.

With b0 set the speed field can't be edited (`sub_1d81e`, `sub_1d86e` etc. skip) and the `S` effect is ignored
(`sndh.s` `.songSpeed`). **Speed is not forced to 6**: the current speed +D stays (CC21 can still change it).

### 4.2 F8 clock (`sub_37110`)

```
if playing (+19):
    send F8 out (sub_371c2)            ; echo, also counts a Sync24 output pulse (5.3)
    run ONE replay tick (MUSIC+8, $37fe0)  with IPL lowered to 5
```

So **one MIDI clock = one replay tick**, and a row lasts `speed` clocks: speed 6 = 6 clocks per row = 16th
notes at 24 ppqn (the intended setting; other speeds run faster/slower than the master). While stopped, clocks
are ignored (not echoed). The tick runs inside the ACIA interrupt, immediately.

While playing in external mode Timer C does not call the replayer (4.4); while stopped it does (at the TC rate),
so auditioning still works.

### 4.3 Start / stop / continue

| byte | routine | behaviour |
|---|---|---|
| FA start | `sub_37072` | ignored if already playing. Else: recording off (`sub_1dac2`), pattern-play +1B = 0 (song mode), time counter cleared, `playnow` (MUSIC+0): starts **song play at row 0 of the current song position +0** (the editor build doesn't reset +0; skips a `$FD` loop entry as usual; with scroll on the cursor row goes to 0); playnow sends FA out (5.2). Then **latency**: `latency` times `sub_37110`, i.e. that many replay ticks run immediately, each also sending an F8 out |
| FC stop | `sub_370b0` | if playing: `stopnow` (MUSIC+4; sends FC out, silences, all-notes-off for DMA MIDI, clears the channel buffers) and recording off |
| FB continue | `sub_370ca` | (no "already playing" check) re-runs the replayer's set-up parts (pattern table, timers, DMA: `sub_3c900 sub_3a30e sub_3a3c0 sub_3a472 sub_3a296 sub_3912c`), playing = $FF **without touching song position, rows or record/pattern mode**, sends FB out (`sub_37194`), then the latency ticks as for FA |
| FF reset | `$3605c` | always (any mode): `stopnow` + recording off |

### 4.4 Song position pointer (F2, `$36e94`)

```
spp = (msb << 7) | lsb                      ; MIDI beats = 16th notes = rows
pos = spp >> 6 ; row = spp & 63             ; 64 rows per pattern, 1 row per MIDI beat
if pos >= length: pos = length-1 ; row = 63
+0 = pos ; +26 = pos+1 ; patterns +4..+7 and next patterns +34..+37 = song entry pos
play row +1 = cursor row +2 = track rows +2C..+2F = row ; speed counter +30 = 0
```

Applied immediately, playing or not (it also moves the editor cursor). Assumes 1 row = 6 clocks and 64-row
patterns; `$FD` loop entries are not skipped. Because `playnow` zeroes the rows, **SPP followed by FA keeps the
song position but restarts at row 0**; SPP followed by FB (the standard sequence) resumes at the exact row.

### 4.5 Sync24 input (joystick port, `$33b0c`)

Only with b0 and b1 set. Each IKBD joystick-1 packet: `j = byte & 7`, compared with the previous value:
if bit 0 (up) changed: rising -> start (`sub_37072`) if bit 2 (left) is 0, continue (`sub_370ca`) if bit 2 is
1; falling -> stop (`sub_370b0`). Otherwise if bit 1 (down) changed and is now 1 -> clock (`sub_37110`).
(Irrelevant to an ALSA build; listed for completeness.)

### 4.6 Timer C / internal clock (`$37f12`, the 200 Hz Timer C vector `$114`)

```
if !(playing && flags.b0):              ; internal clock, or stopped
    acc -= TC (+E, 50..200) ; if acc > 0: goto rest      ; acc word at $37fcc
    acc += 200                           ; => the replayer runs TC times per second
    clocks: send (6 div speed) F8s ; frac += (6 mod speed) * 65536 / speed (word $37fce, never reset);
            on carry send one more F8    ; (F8s are only sent while playing, sub_371c2)
    replay tick (MUSIC+8)
rest: Sync24 output step (5.3) ; play-time counter ; chain to the old Timer C handler
```

---------------------------------------------------------------------------------------------------

## 5. Clock output

### 5.1 MIDI clock

- Internal clock: **6 F8 per row on average**, spread over the row's ticks: each replay tick sends
  `6/speed` clocks (integer part each tick, remainder through a 16-bit fractional accumulator), **sent before
  the tick** is run. At speed 6: one F8 per tick; speed 3: two per tick; speed 12: one every other tick; speed
  4: 1, 2, 1, 2 ... The speed used is the current +D, so `S` effects keep 6 clocks per row. Tempo =
  `TC * 60 / (speed * 4)` bpm (24 ppqn, 4 rows per beat). Only while playing ("constantly ... during playback").
- External MIDI clock: every received F8 is re-sent (4.2) before its tick, plus one F8 per latency tick at
  start/continue (so a downstream slave receives `latency` extra clocks — quirk).
- No SPP and no active sensing are ever sent.

### 5.2 Start / stop / continue out

- **FA** (`sendmidistart` = `sub_37138`) from `playnow` (`$382e8`), i.e. on every play start: song play,
  pattern play, record start, and FA/MMC/Sync24-triggered starts. Not conditional on any MIDI setting.
- **FC** (`sendmidistop` = `sub_37166`) from `stopnow` (`$383c8`), i.e. on every stop, including FF reset and
  FC/MMC-triggered stops.
- **FB** (`sub_37194`) on a received/Sync24 continue (`$370f4`) and from one editor start path that resumes at
  the cursor row (mouse button at x `$a2..$cd`, y `$10..$1b`, `$33502`..`$33588`: sets pattern-play and plays
  from the cursor row without `playnow`).
- Some keyboard start paths (`$304b4`, `$30f4a`, `$30f70`, `$30fa4`, `$30fca`) first drop the Sync24 run line
  (`sub_37174`) without sending a MIDI byte.

### 5.3 Sync24 output (printer port, YM register 15) — the "~250 bpm" limit

Every F8 sent adds 2 to a pulse counter (`$37236`). On every 200 Hz Timer C interrupt (`sub_371e0`): if the
counter is non-zero, decrement it; when it was even set data bit D1 (clock high), when odd clear D1..D7 (clock
low, D0 kept). So each Sync24 pulse takes two 5 ms ticks: at most 100 pulses/s = 250 bpm at 24 ppqn; faster
tempos accumulate a backlog that is paid off ("catch-up") when the tempo drops. Run line D0: set by FA out, set
together with D2 by FB out, cleared by FC out. (An ALSA build has no equivalent; the MIDI F8 stream itself is
not rate-limited — F8s go out immediately.)

---------------------------------------------------------------------------------------------------

## 6. MMC (`$36080`)

On F7, if exactly 4 bytes were received after F0 and they are `7F 7F 06 cmd` (universal real-time, **device
ID 7F only**, MMC command):

- `cmd 01` **Stop**: as FC (`sub_370b0`: stop if playing, recording off).
- `cmd 02` **Play**: ignored if playing; else song position +0 = 0, +26 = 1, then exactly as FA (`sub_37072`):
  record off, song mode, `playnow` from the **start of the song**, FA out, latency ticks.
- Anything else (deferred play 03, other device IDs, longer messages) ignored.

MMC works **in every clock mode** (it is checked before the real-time mode test), and needs no enable.

---------------------------------------------------------------------------------------------------

## 7. Note output (DMA mode +31 = 4, "mid")

### 7.1 Where it runs

The replayer calls `midinoteout` (`sub_37238`) at the end of **every replay tick** (`sndh.s` ~5035, `$3c80e`)
when +31 = 4, playing or not (the editor's replayer still ticks when stopped). The two DMA channels are parsed
as usual (`parsetrackste`), with these MIDI-mode differences: channel 2 is parsed (as in 2-channel mode) and
notes are **not clipped** to < 68. Each channel's buffer (`instrumentD`): note, sample, volume, and a flag
(+8 / +9) that the parser clears on every row with a note (or note-off), and manualplaynote clears when a note
is auditioned (keyboard or MIDI input routed to a DMA track). Mutes (+25 b3/b4) stop the parsing.

### 7.2 Per tick, per channel (ch1: channel `chan[3]` (+2B), ch2: `chan[4]` (+33))

```
if flag != 0: nothing                       ; nothing new since last time
flag = $FF
n = note ; s = sample (sticky: set by any row with a sample 1..8, cleared by note-off) ; last = last note sent
if s != 0: send 9c last 00                   ; retrigger: old note off first
if n >= 12:
    m = (n + dma_transpose) & $7F            ; CC36/37 transpose
    send 9c m vel  with vel = T[volume + dma_track_volume]
                   T = 127 111 95 79 63 47 31 15, then 0 for index >= 8
if s == 0: send 9c last 00                   ; legato: new note on first, then old note off
last = (n >= 12) ? m : n                     ; untransposed when n < 12 (0 or 1)
```

- **Note-off messages are always note-on with velocity 0** (`9c nn 00`). Status byte repeated every message.
- **Legato rule**: rows **without** a sample (instrument) number (and no sample still set from an earlier row)
  overlap: new note-on, then the old note's off. Rows with a sample, or any row while a sample is still set,
  send the old note-off first. A note-off row (`1` / CapsLock note, or the `$FE` preset pattern) clears the
  sample and sends only the off; from then on notes without a sample are legato again. This is the manual's
  "note off commands ... legato mode".
- **Velocity from the volume column**: the channel's volume is the row's volume column (0..15 after `& $F`,
  the displayed `0` = $10 -> 0 = loudest; reset to 0 by a row with a sample and no volume) plus the DMA track
  volume (CC38/42/43, 0..8). Volume (sum) 8 or more gives **velocity 0**, i.e. effectively a note-off. A
  volume-only row sends nothing (flag not cleared).
- **The sample number is not sent** (no program change); it only selects the legato rule.
- A note re-sent at the same pitch is sent again (no de-duplication).
- Timing: notes go out on the replay tick after the row is parsed (same tick in practice), so at most 1/TC late.
- **Auditioned DMA notes go out too**: a keyboard note on a DMA track, or MIDI input routed by the rotation to a
  DMA track, sets note/sample (`inst[t]`, > 8 -> 0)/volume (+3A & $F) and clears the flag, so it is sent on the
  next tick on that DMA track's channel — for MIDI input that is the **same channel it arrived on** (an echo).
  The matching MIDI note-off (1.3) clears note/sample/flag, so the next tick sends `9c last 00`.

### 7.3 All notes off (`midiallnoteoff` = `sub_37382`)

Called from `stopnow` (`$383fc`, only if +31 = 4) and from a song-reset routine (`$31b90`, which also zeroes TC
and mutes — Zap/new song). It sends `9c last1 00` on `chan[3]` and `9c' last2 00` on `chan[4]` (only the last
note of each channel; **no CC 123/120**) and clears both flags. Side effects of the code (quirks, not intent):
stopnow has already cleared the DMA buffers, so the next stopped tick finds flag 0, sample 0, note 0 and sends
the same two note-offs once more, then sets `last = 0`; the first note after that (if it has a sample) is
preceded by a `9c 00 00`. At power-up (flags 0) the first tick also sends `9c 00 00` on both channels.

---------------------------------------------------------------------------------------------------

## 8. Other

- No MIDI thru of channel messages; real-time echo only as described (F8 while playing in MIDI-clock mode;
  FA/FB/FC are regenerated by the start/stop they trigger).
- Active sensing neither sent nor checked.
- No MIDI output of YM tracks (only the two DMA channels in mode 4).
- Keyboard/MIDI interplay: everything MIDI does goes through the same routines as the keyboard
  (manualplaynote, `sub_2c7ae`, the row write), so mutes don't stop MIDI-played notes ("jam" use, manual 11).

---------------------------------------------------------------------------------------------------

## 9. Uncertainties

- `--` tracks in the note-on rotation (1.2): the code clearly doesn't skip them; I haven't run it to see the
  audible effect of manualplaynote with instrument 0 (it sets only the current-note byte; whether the replayer
  re-pitches a sounding note from it wasn't traced).
- Instrument controllers with the first track's `inst` = 0 write out of bounds (3.2); real effect untested.
- The F8-fraction rounding (6*65536/speed truncated) can drop one clock in ~65536/rem ticks for speeds that
  don't divide 6; negligible.
- The mouse "play from cursor" button at `$33502` (sends FB) was identified only by its hit box; which on-screen
  button it is wasn't checked.
- The song-reset caller of `midiallnoteoff` (`$31b4c..$31b9a`) is probably a Zap/new-song button (it clears
  TC, mutes, cursor and block), not confirmed.
- Sync24 pin meanings (D0 run, D1 clock, D2 continue; joystick up/down/left in) come from the bit usage only.
- Not verified in an emulator: everything here is from static reading of the code paths above.
