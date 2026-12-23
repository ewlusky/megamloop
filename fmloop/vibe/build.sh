#!/bin/sh
# FMLOOP for the VIBE FM: builds the .wasm and the .zip with the VIBE FM SDK, from vibe/main.c and the FM-1 edition's
# own player, sound and picture (app/fl_*.c, unchanged). SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
#
#   sh fmloop/vibe/build.sh <vibe-fm-sdk>          ->  fmloop/out/vibe/fmloop.wasm, fmloop.zip
#   sh fmloop/vibe/build.sh <vibe-fm-sdk> check    ->  the same, then the SDK's vibe-check
#
# Needs Zig 0.13.0 (`zig` on the PATH, or ZIG=/path/to/zig) and, for check, Node and a C compiler (the TAPE test).
# The SDK builds a folder whose name is the firmware's id, so the files are put together in <sdk>/fmloop first.
set -e
HERE="$(cd "$(dirname "$0")/.." && pwd)"
SDK="$(cd "${1:?usage: sh fmloop/vibe/build.sh <vibe-fm-sdk> [check]}" && pwd)"
S="$SDK/fmloop"
rm -rf "$S"
mkdir -p "$S" "$HERE/out/vibe"
cp "$HERE"/vibe/*.c "$HERE"/vibe/*.h "$HERE/vibe/firmware.json" "$S/"
[ -f "$HERE/vibe/icon.png" ] && cp "$HERE/vibe/icon.png" "$S/"
# (FL_VIBE heads the headers too: since FM-1 2.3 some of FL's fields and rows are the FM-1's alone, and a file of
# this folder that includes fl_seq.h, as main.c does, must see FL as the player it is built with has it)
for f in fl_engine.c fl_music.c fl_seq.c fl_view.c fl_engine.h fl_music.h fl_seq.h fl_view.h fl_art.h fl_ctl_gen.h fl_megasyn.h fl_dacs.h; do
    { echo "#define FL_VIBE 1      /* (vibe/build.sh: the VIBE FM edition) */"; cat "$HERE/app/$f"; } > "$S/$f"
done
cp "$HERE"/app/db_*.h "$S/"              # dicebox: the dice, the ear, harmony and form the player improvises with
(cd "$SDK" && sh tools/build.sh fmloop)
cp "$SDK/build/fmloop.wasm" "$SDK/build/fmloop.zip" "$HERE/out/vibe/"
if [ "$2" = check ]; then
    (cd "$SDK" && node tools/vibe-check.mjs build/fmloop.wasm)
    # our own tests: the Vibe for this machine, on the SDK's C as a host calls it, with the address and undefined-behaviour
    # sanitizers. Built side by side, then run side by side, four at a time
    T="$HERE/out/vibe"
    test_build() {
        ${CC:-cc} -std=gnu99 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -DFL_DEBUG \
            -I"$SDK/sdk/include" -I"$SDK/sdk/src" -I"$S" -o "$T/${1}_test" \
            "$HERE/test/vibe_$1_test.c" "$S/main.c" "$S/tape.c" "$S/fl_engine.c" "$S/fl_music.c" "$S/fl_seq.c" \
            "$S/fl_view.c" "$SDK/sdk/src/vibe_sdk.c" "$SDK/sdk/src/vibe_font.c" -lm
    }
    pids=
    for t in tape host inten push click random; do
        test_build $t & pids="$pids $!"
    done
    for p in $pids; do wait "$p"; done
    #   click: clicks on all the screen and the stage show, and the first PLAY of whoever comes back
    #   inten: INTENSITY as a host plays it: the levels, the hands, the DAW, the pedal, the stage
    #   push: encoders 1 to 4 pushed: every knob as made and back again, and no pad played for it
    #   tape: the TAPE: its bar lines, its place at any tempo, its layers, its edges; what a DAW's project keeps; and every
    #         effect locked over a STOP
    #   host: a host that leads, and the host's rate and block size
    #   random: visitors who press, turn and drag anything at random, then let go and press STOP twice: silence
    # (each file in test/ says what is asked; the long ones first; what one says is kept together; one that fails fails all)
    ASAN_OPTIONS=detect_leaks=0 xargs -P 4 -I@ sh -c '
        if o=$("$0"/@ 2>&1); then r=0; else r=1; fi
        printf "%s\n%s\n" "== @" "$o"
        exit $r' "$T" <<TESTS
click_test 3
click_test 4
click_test 1
click_test 2
click_test 5
click_test 6
click_test 7
click_test 8
click_test 9
random_test 100 6 20
random_test 106 6 20
random_test 112 6 20
random_test 118 6 20
inten_test
push_test
tape_test locks 0 6
tape_test locks 6 12
tape_test locks 12 18
tape_test locks 18
tape_test keep
tape_test time 97.5
tape_test time 122.4
tape_test clk 127.3
tape_test lines
tape_test mid
tape_test layer 8
tape_test layer -8
tape_test layer 0
tape_test edges
tape_test undo
host_test rate 44100 128
host_test rate 48000 127
host_test rate 96000 1
host_test rate 192000 255
host_test rate 8000 256
host_test rate 5000 256
host_test host 127.5 4 4
host_test host 87.3 3 4
host_test host 127.5 9 8
host_test host 127.5 7 8
host_test host 127.5 7 8 3
host_test clk 120 4
host_test clk 127.5 4
host_test clk 120 1
host_test clk 96 1 15
host_test clk 140 4 1.5
host_test clkplay 120
host_test clkdaw 132
host_test cv off
host_test cv bass
host_test cv lead
host_test cv kick
TESTS
    echo "FMLOOP VIBE: all passed"
fi
