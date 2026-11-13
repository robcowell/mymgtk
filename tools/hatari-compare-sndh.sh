#!/bin/sh
# tools/hatari-compare-sndh.sh TUNE.SND [WORKDIR]: an SNDH played by its own replayer in Hatari (an STe with TOS,
# at its TC rate: TC times a second from the 200 Hz system tick, as maxYMiser's PLAY_TC.S counts it) against
# mymgtk playing it as loaded (gwEm's 1.67 replayer on the emulated STe): the YM register writes call by call
# (tools/compare_ticks.py: periods, mixer, noise, buzzer), and the sound by spectrogram and level
# (tools/compare_audio.py). For checking imports of tunes saved by other maxYMiser versions, whose replayers
# differ from 1.67's.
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
# the rate: the file's TC tag, else the song's own setting
tag=$(head -c 1024 "$tune" | LC_ALL=C grep -ao 'TC[0-9]\{2,3\}' | head -1 | cut -c3-)
tc="${tag:-$tc}"
cat > "$W/play.s" <<EOF
		section	text
		clr.l	-(sp)
		move.w	#\$20,-(sp)
		trap	#1
		addq.l	#6,sp
		moveq	#1,d0
		jsr	tune
		moveq	#0,d1			; the counter: -TC each 5 ms tick, +200 and a call when it runs out
.wait:		move.l	\$4ba.w,d0		; _hz_200
.same:		cmp.l	\$4ba.w,d0
		beq.s	.same
		sub.w	#$tc,d1
		bgt.s	.wait
		add.w	#200,d1
		movem.l	d1,-(sp)
		jsr	tune+8
		movem.l	(sp)+,d1
		bra.s	.wait
		section	data
tune:		incbin	'$tune'
		even
EOF
(cd "$W" && "$vasm" -Ftos -no-opt -quiet -o PLAY.PRG play.s)
run_hatari() {
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 600 hatari --machine ste --tos "$tos" --fast-boot on \
        --confirm-quit off --sound 50066 --fast-forward on --run-vbls 1000 "$@" -d "$W" "$W/PLAY.PRG" \
        >/dev/null 2>&1 || true
}
run_hatari --trace psg_write --trace-file "$W/psg.txt"
run_hatari --avirecord --avi-vcodec bmp --avi-file "$W/h.avi"
ffmpeg -loglevel error -y -i "$W/h.avi" -vn -acodec pcm_s16le "$W/hatari.wav"
rm -f "$W/h.avi"
MYM_TRACE="$W/ours.txt" MYM_RATE=50066 "$here/tests/play_wav" "$here/data/replay/MYM_REPL-1.67.bin" "$W/song.myv" "$W/song.mys" 24 \
    "$W/mymgtk.wav" "$tc" >/dev/null
echo "== YM writes (TC $tc)"
"$py" -I "$here/tools/compare_ticks.py" "$W/psg.txt" "$W/ours.txt"
echo "== sound"
"$py" -I "$here/tools/compare_audio.py" "$W/hatari.wav" "$W/mymgtk.wav"
echo "(files in $W)"
