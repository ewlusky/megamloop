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
    # the TAPE against the bar lines, natively (the SDK's C as a host calls it)
    ${CC:-cc} -std=gnu99 -O1 -g -DFL_DEBUG -I"$SDK/sdk/include" -I"$SDK/sdk/src" -I"$S" -o "$HERE/out/vibe/tape_test" \
        "$HERE/test/vibe_tape_test.c" "$S/main.c" "$S/tape.c" "$S/fl_engine.c" "$S/fl_music.c" "$S/fl_seq.c" \
        "$S/fl_view.c" "$SDK/sdk/src/vibe_sdk.c" "$SDK/sdk/src/vibe_font.c" -lm
    "$HERE/out/vibe/tape_test"
    # a host that leads, and the host's rate and block size (test/vibe_host_test.c says what is asked)
    ${CC:-cc} -std=gnu99 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -DFL_DEBUG \
        -I"$SDK/sdk/include" -I"$SDK/sdk/src" -I"$S" -o "$HERE/out/vibe/host_test" \
        "$HERE/test/vibe_host_test.c" "$S/main.c" "$S/tape.c" "$S/fl_engine.c" "$S/fl_music.c" "$S/fl_seq.c" \
        "$S/fl_view.c" "$SDK/sdk/src/vibe_sdk.c" "$SDK/sdk/src/vibe_font.c" -lm
    for c in "rate 44100 128" "rate 48000 127" "rate 96000 1" "rate 192000 255" "rate 8000 256" "rate 5000 256" \
             "host 127.5 4 4" "host 87.3 3 4" "host 127.5 9 8" "host 127.5 7 8" "host 127.5 7 8 3" \
             "clk 120 4" "clk 127.5 4" "clk 120 1" "clk 96 1 15" "clk 140 4 1.5" "clkplay 120" "clkdaw 132" \
             "cv off" "cv bass" "cv lead" "cv kick"; do
        ASAN_OPTIONS=detect_leaks=0 "$HERE/out/vibe/host_test" $c
    done
    echo "host: all passed"
    # INTENSITY as a host plays it: the levels, the hands, the DAW, the pedal, the stage (test/vibe_inten_test.c)
    ${CC:-cc} -std=gnu99 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -DFL_DEBUG \
        -I"$SDK/sdk/include" -I"$SDK/sdk/src" -I"$S" -o "$HERE/out/vibe/inten_test" \
        "$HERE/test/vibe_inten_test.c" "$S/main.c" "$S/tape.c" "$S/fl_engine.c" "$S/fl_music.c" "$S/fl_seq.c" \
        "$S/fl_view.c" "$SDK/sdk/src/vibe_sdk.c" "$SDK/sdk/src/vibe_font.c" -lm
    ASAN_OPTIONS=detect_leaks=0 "$HERE/out/vibe/inten_test"
    # encoders 1-4 pushed: every knob as made and back again, and no pad played for it (test/vibe_push_test.c)
    ${CC:-cc} -std=gnu99 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -DFL_DEBUG \
        -I"$SDK/sdk/include" -I"$SDK/sdk/src" -I"$S" -o "$HERE/out/vibe/push_test" \
        "$HERE/test/vibe_push_test.c" "$S/main.c" "$S/tape.c" "$S/fl_engine.c" "$S/fl_music.c" "$S/fl_seq.c" \
        "$S/fl_view.c" "$SDK/sdk/src/vibe_sdk.c" "$SDK/sdk/src/vibe_font.c" -lm
    ASAN_OPTIONS=detect_leaks=0 "$HERE/out/vibe/push_test"
    # clicks on all the screen and the stage show, and the first PLAY of whoever comes back (test/vibe_click_test.c)
    ${CC:-cc} -std=gnu99 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -DFL_DEBUG \
        -I"$SDK/sdk/include" -I"$SDK/sdk/src" -I"$S" -o "$HERE/out/vibe/click_test" \
        "$HERE/test/vibe_click_test.c" "$S/main.c" "$S/tape.c" "$S/fl_engine.c" "$S/fl_music.c" "$S/fl_seq.c" \
        "$S/fl_view.c" "$SDK/sdk/src/vibe_sdk.c" "$SDK/sdk/src/vibe_font.c" -lm
    ASAN_OPTIONS=detect_leaks=0 "$HERE/out/vibe/click_test"
fi
