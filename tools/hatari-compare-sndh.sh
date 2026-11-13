#!/bin/sh
# tools/hatari-compare-sndh.sh TUNE.SND [WORKDIR]: an SNDH played by its own replayer in Hatari (from the VBL, so
# 50 Hz tunes: an STe with TOS) against mymgtk playing it as loaded (gwEm's 1.67 replayer on the emulated STe):
# the sound compared by spectrogram and level (tools/compare_audio.py). For checking imports of tunes saved by
# other maxYMiser versions, whose replayers differ from 1.67's.
# Needs: make tests/play_wav tests/tomys; vasm (VASM, or ~/vasm/vasmm68k_mot); hatari; a TOS image (TOS, or
# ~/tos162uk.rom); ffmpeg; Python with numpy (PYTHON).
set -eu
here="$(cd "$(dirname "$0")/.." && pwd)"
tune="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
W="${2:-$(mktemp -d)}"
vasm="${VASM:-$HOME/vasm/vasmm68k_mot}"
tos="${TOS:-$HOME/tos162uk.rom}"
py="${PYTHON:-python3}"
mkdir -p "$W"
tc=$("$here/tests/tomys" "$tune" "$W/song.mys" "$W/song.myv")
cat > "$W/play.s" <<EOF
		section	text
		clr.l	-(sp)
		move.w	#\$20,-(sp)
		trap	#1
		addq.l	#6,sp
		moveq	#1,d0
		jsr	tune
.wait:		move.l	\$466.w,d0
.same:		cmp.l	\$466.w,d0
		beq.s	.same
		jsr	tune+8
		bra.s	.wait
		section	data
tune:		incbin	'$tune'
		even
EOF
(cd "$W" && "$vasm" -Ftos -no-opt -quiet -o PLAY.PRG play.s)
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 600 hatari --machine ste --tos "$tos" --fast-boot on \
    --confirm-quit off --sound 50066 --fast-forward on --run-vbls 1000 --avirecord --avi-vcodec bmp \
    --avi-file "$W/h.avi" -d "$W" "$W/PLAY.PRG" >/dev/null 2>&1 || true
ffmpeg -loglevel error -y -i "$W/h.avi" -vn -acodec pcm_s16le "$W/hatari.wav"
rm -f "$W/h.avi"
MYM_RATE=50066 "$here/tests/play_wav" "$here/data/replay/MYM_REPL-1.67.bin" "$W/song.myv" "$W/song.mys" 24 \
    "$W/mymgtk.wav" "$tc" >/dev/null
echo "== sound (TC $tc; the original plays from the VBL)"
"$py" -I "$here/tools/compare_audio.py" "$W/hatari.wav" "$W/mymgtk.wav"
echo "(files in $W)"
