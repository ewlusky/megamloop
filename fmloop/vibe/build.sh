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
for f in fl_engine.c fl_music.c fl_seq.c fl_view.c fl_engine.h fl_music.h fl_seq.h fl_view.h fl_art.h fl_ctl_gen.h fl_megasyn.h fl_dacs.h; do
    { case $f in *.c) echo "#define FL_VIBE 1      /* (vibe/build.sh: the VIBE FM edition) */";; esac; cat "$HERE/app/$f"; } > "$S/$f"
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
fi
