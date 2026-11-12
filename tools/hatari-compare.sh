#!/bin/sh
# tools/hatari-compare.sh SONG [WORKDIR]: play a maxYMiser song in Hatari (an STe with TOS, gwEm's PLAY_BIN.S
# example player at the song's TC rate) and in mymgtk's engine, and compare:
#   - every YM register write (Hatari's psg_write trace against the engine's), in order and per register,
#     and the periods between writes from the same code (the timer effects);
#   - the sound (Hatari's AVI recording against tests/play_wav), aligned, by spectrogram and level.
# Needs: make tests/play_wav tests/tomys; vasm (VASM, or ~/vasm/vasmm68k_mot); hatari; a TOS 1.62 image (TOS, or
# ~/tos162uk.rom); ffmpeg; Python with numpy (PYTHON). Writes into WORKDIR (default: a new temp folder).
set -eu
here="$(cd "$(dirname "$0")/.." && pwd)"
song="$1"
W="${2:-$(mktemp -d)}"
vasm="${VASM:-$HOME/vasm/vasmm68k_mot}"
tos="${TOS:-$HOME/tos162uk.rom}"
py="${PYTHON:-python3}"
mkdir -p "$W"
tc=$("$here/tests/tomys" "$song" "$W/song.mys" "$W/song.myv")
cp "$here/data/replay/MYM_REPL-1.67.bin" "$W/MYM_REPL.BIN"
tr -d '\r' < "$here/third_party/maxYMiser_replay-1.67/SOURCE/PLAY_BIN.S" |
    sed -e "s/sub.w   #50,tccount/sub.w   #$tc,tccount/" -e 's/example3.myv/song.myv/' -e 's/example3.mys/song.mys/' > "$W/play.s"
(cd "$W" && "$vasm" -Ftos -no-opt -quiet -o PLAY.PRG play.s)
run_hatari() {
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 600 hatari --machine ste --tos "$tos" --fast-boot on \
        --confirm-quit off --sound 50066 --fast-forward on --run-vbls 1000 "$@" -d "$W" "$W/PLAY.PRG" >/dev/null 2>&1 || true
}
run_hatari --trace psg_write --trace-file "$W/psg.txt"
run_hatari --avirecord --avi-vcodec bmp --avi-file "$W/h.avi"
ffmpeg -loglevel error -y -i "$W/h.avi" -vn -acodec pcm_s16le "$W/hatari.wav"
rm -f "$W/h.avi"
MYM_TRACE="$W/ours.txt" MYM_RATE=50066 "$here/tests/play_wav" "$here/data/replay/MYM_REPL-1.67.bin" \
    "$W/song.myv" "$W/song.mys" 24 "$W/mymgtk.wav" "$tc" >/dev/null
echo "== YM writes"
"$py" -I "$here/tools/compare_ym.py" "$W/psg.txt" "$W/ours.txt"
echo "== sound"
"$py" -I "$here/tools/compare_audio.py" "$W/hatari.wav" "$W/mymgtk.wav"
echo "(files in $W)"
