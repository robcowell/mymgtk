#!/bin/sh
# Assemble gwEm's public-domain maxYMiser replayer (third_party/maxYMiser_replay-1.67) the two ways maxYMiser
# 1.67 has it, into data/replay/:
#   sndh-1.67.bin      the code block maxYMiser puts at the start of every SNDH it saves ($edac bytes):
#                      the SNDH build (BUILD_BIN=0), the track data in the same section, DIGI_LENGTH 32768, and
#                      the editor routines it calls (MIDI, Falcon crossbar, the EDIT tag) as labels before it,
#                      where the editor has them. Byte-identical to the block in MYM_2MB.PRG.
#   MYM_REPL-1.67.bin  the binary replayer (BUILD_BIN=1), identical to the release's SOURCE/MYM_REPL.BIN.
# Needs vasm (vasmm68k_mot): VASM=<path> or ~/vasm/vasmm68k_mot.
set -eu
here="$(cd "$(dirname "$0")/.." && pwd)"
src="$here/third_party/maxYMiser_replay-1.67"
out="$here/data/replay"
vasm="${VASM:-$HOME/vasm/vasmm68k_mot}"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
cp -r "$src/replay.s" "$work/"
cd "$work"
tr -d '\r' < replay.s/trakdata.s | sed 's/^\([[:space:]]*\)section[[:space:]]*bss/\1;section bss/I' > trakdata1.s
cat > sndh.s <<'ASM'
          comment   HEAD=%111
BUILD_BIN equ 0
HALF_MEG equ 0
SEQ_LENGTH equ 64
SEQ_LEN_LOG2 equ 6
DIGI_LENGTH equ 32768
          section text
sendmidistart:
          dcb.b   46,0
sendmidistop:
          dcb.b   210,0
midinoteout:
          dcb.b   330,0
midiallnoteoff:
          dcb.b   2400,0
crossbarfreq:
          dcb.b   1,0
crossbarset:
          dcb.b   753,0
editortag:
          dcb.b   4,0
          include   replay.s/sndh.s
          include   trakdata1.s
ASM
"$vasm" -no-opt -Fbin -quiet -nowarn=40 -o sndh.out sndh.s
mkdir -p "$out"
# (the prefix is 3744 bytes; the block ends with voicedatapoint, $edac bytes in)
dd if=sndh.out of="$out/sndh-1.67.bin" bs=1 skip=3744 count=60844 status=none
"$vasm" -no-opt -Fbin -quiet -o bin.out replay.s/stubrepl.s
# (its OUTPUT .PRG directive makes vasm write bin.PRG)
cp "$(ls bin.PRG bin.out 2>/dev/null | head -1)" "$out/MYM_REPL-1.67.bin"
ls -l "$out"
