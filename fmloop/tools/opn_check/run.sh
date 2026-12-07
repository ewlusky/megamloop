#!/bin/sh
# Measures FMLOOP's Mega Drive sounds (W_OPN) against the chip: each of the thirty, held a second and let go, through
# Nuked-OPN2 (as a YM3438, and as the Mega Drive 1's YM2612) and through our engine; then measure.py compares them.
#     sh tools/opn_check/run.sh [WORKDIR]          (from fmloop/; needs gcc, git, python3 with numpy and scipy)
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
W=${1:-${TMPDIR:-/tmp}/opn_check}
NUKED=335747d78cb0abbc3b55b004e62dad9763140115         # nukeykt/Nuked-OPN2, 1.0.9 (2023-08-11)
mkdir -p "$W/r"
if [ ! -f "$W/Nuked-OPN2/ym3438.c" ]; then
    git clone -q https://github.com/nukeykt/Nuked-OPN2.git "$W/Nuked-OPN2"
    git -C "$W/Nuked-OPN2" checkout -q $NUKED
fi
cc -O2 -I"$W/Nuked-OPN2" -o "$W/chip" "$HERE/chip.c" "$W/Nuked-OPN2/ym3438.c" -lm
cc -O2 -o "$W/ours" "$HERE/ours.c" -lm
: > "$W/r/names.txt"
for g in B:1:36 C:2:60 L:3:72; do                      # bass at C2, chords at C4, lead at C5
    L=${g%%:*}; rest=${g#*:}; part=${rest%%:*}; note=${rest#*:}
    for i in 0 1 2 3 4 5 6 7 8 9; do
        "$W/chip" OPN_$L$i $note 1.0 0.6 0 "$W/r/ref_$L$i.f32" 2>/dev/null
        "$W/chip" OPN_$L$i $note 1.0 0.6 1 "$W/r/md1_$L$i.f32" 2>/dev/null
        "$W/ours" $part $i $note 1.0 0.6 "$W/r/eng_$L$i.f32" 2>> "$W/r/names.txt"
    done
done
python3 "$HERE/measure.py" "$W/r"
