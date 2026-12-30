#!/bin/sh
# SPDX-License-Identifier: MIT
# FMLOOP for the FM-1: fmloop/app built with fm1-base (github.com/charlesvestal/fm1-base, MPL-2.0) at a pinned commit,
# with the felucca-bsp commit that fm1-base itself pins.
#   fmloop/build.sh check       no FM-1 and no fm1-base: a C compiler and Python 3. The control map's one-job check, the
#                               generated files are current, and the four host tests of the code that does not know
#                               the FM-1 (sound, player, the app against a stand-in platform, the simulator scripts)
#   fmloop/build.sh prepare     fetch fm1-base and felucca-bsp into fmloop/work/fm1-base (once)
#   fmloop/build.sh host        prepare, then the app in fm1-base's host simulator: it runs the scripts in app/tests;
#                               the log and the screenshots are in fmloop/out/host
#   fmloop/build.sh [package]   prepare, then the FM-1 package: fmloop/out/fmloop-fm1-<version>.fwsc. It needs
#                               JieLi's toolchain (Linux x86-64): fm1-base's tools/setup_toolchain.sh fetches it, pinned
#                               by hash; .github/workflows/fmloop-build.yml does all of it on GitHub
# FMLOOP_FM1_VERSION sets the release's version (X.Y or X.Y.Z). A release needs fmloop/docs/screen.png (the hubs' card);
# without it the build is a development build (identity FM-1_95200).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
PIN=a62027dd80f663e1bec8e22662c8343872d76cb8
BSP_PIN=135fe4ba3ae1c7988a0c95e41eda4cf22d556844
VERSION="${FMLOOP_FM1_VERSION:-2.6.93}"
B="${FM1_BASE_DIR:-$HERE/work/fm1-base}"
MODE="${1:-package}"

fetch_pin() {    # DIR URL COMMIT: that commit alone, checked
    if [ ! -e "$1/.git" ]; then
        mkdir -p "$1"
        git -C "$1" init -q
        git -C "$1" fetch -q --depth 1 "$2" "$3"
        git -C "$1" checkout -q FETCH_HEAD
    fi
    [ "$(git -C "$1" rev-parse HEAD)" = "$3" ] || { echo "fmloop/build.sh: $1 is not at $3" >&2; exit 1; }
}

prepare() {
    fetch_pin "$B" https://github.com/charlesvestal/fm1-base "$PIN"
    fetch_pin "$B/bsp" https://github.com/hugelton/felucca-bsp "$BSP_PIN"
    for p in "$HERE"/patches/fm1-base-*.patch; do    # ours over the pin, once (each one's reason is at its top)
        [ -f "$p" ] || continue
        git -C "$B" apply --reverse --check "$p" 2>/dev/null || git -C "$B" apply "$p" ||
            { echo "fmloop/build.sh: $p does not apply to fm1-base $PIN" >&2; exit 1; }
    done
    echo "fmloop/build.sh: fm1-base $PIN with felucca-bsp $BSP_PIN in $B"
}

py() {           # fm1-base's own Python (its .venv, from tools/setup_toolchain.sh) when it is there
    if [ -x "$B/.venv/bin/python" ]; then echo "$B/.venv/bin/python"; else echo "${PYTHON:-python3}"; fi
}

case "$MODE" in
check)
    cd "$HERE"
    T="$HERE/out/check"
    rm -rf "$T"
    mkdir -p "$T/wav" "$T/shots"
    CC="${CC:-cc}"
    SRC="app/fl_seq.c app/fl_music.c app/fl_engine.c"
    W="-std=c99 -Wall -Wextra"
    echo "== the control map"
    "${PYTHON:-python3}" tools/controls.py check
    echo "== the package's description fits (fm1-base takes 600 characters at most)"
    "${PYTHON:-python3}" -c 'import re,sys; d=re.search(r"^description\s*=\s*\"(.*)\"\s*$", open("app/fm1.toml").read(), re.M).group(1); sys.exit(0 if len(d) <= 600 and "\"description\": \"" + d + "\"" in open("firmware.json").read() else 1)' ||
        { echo "fmloop/build.sh: the description in app/fm1.toml is over 600 characters, or firmware.json's differs" >&2; exit 1; }
    echo "== every hint on the screen fits it (letters 6 px apart, 240 px across), in both editions"
    "${PYTHON:-python3}" -c 'import re,sys; b=[n for n, t in re.findall(r"#define (HINT_\w+) \"([^\"]*)\"", open("app/fl_view.c").read()) if len(t) * 6 - 1 > 240]; sys.exit(", ".join(b) or 0)' ||
        { echo "fmloop/build.sh: a hint in app/fl_view.c is wider than the screen" >&2; exit 1; }
    echo "== dicebox (app/db_*.h) is the library as it is: copies from ewlusky/fingerpaint dicebox/, never edited here"
    sh app/dicebox-check.sh
    echo "== the generated files are current"
    cp app/fl_art.h "$T/fl_art.h.was"
    "${PYTHON:-python3}" tools/gen_art.py > /dev/null
    cmp app/fl_art.h "$T/fl_art.h.was" || { echo "fmloop/build.sh: app/fl_art.h is not what tools/gen_art.py makes" >&2; exit 1; }
    echo "== nothing of the C library but memset and memcpy (the FM-1's firmware has no more)"
    "${PYTHON:-python3}" tools/device_calls.py app/app.c app/fl_seq.c app/fl_engine.c app/fl_music.c app/fl_view.c app/fl_spk.c
    echo "== nothing but single-precision floats, and nothing unused"
    for f in fl_engine fl_seq fl_music fl_view fl_spk; do
        $CC $W -O2 -Wdouble-promotion -Wfloat-conversion -Werror -c app/$f.c -o "$T/$f.o"
    done
    echo "== the sound"
    $CC $W -O2 -o "$T/eng_test" test/eng_test.c app/fl_engine.c -lm
    "$T/eng_test" "$T/wav"
    "$T/eng_test" table > "$T/effects.md"
    "${PYTHON:-python3}" -c 'import sys; sys.exit(0 if open(sys.argv[1]).read().strip() in open("README.md").read() else 1)' "$T/effects.md" ||
        { echo "fmloop/build.sh: README.md's table of the effects is not what the engine says: paste the output of eng_test table" >&2; exit 1; }
    "$T/eng_test" sounds > "$T/sounds.md"
    "${PYTHON:-python3}" -c 'import sys; sys.exit(0 if open(sys.argv[1]).read().strip() in open("README.md").read() else 1)' "$T/sounds.md" ||
        { echo "fmloop/build.sh: README.md's table of the sounds' knobs is not what the engine says: paste the output of eng_test sounds" >&2; exit 1; }
    echo "== every sound ends cleanly, every knob anywhere; a voice taken while it sounds does not click"
    $CC $W -DFL_DEBUG -O2 -o "$T/tail_check" test/tail_check.c app/fl_engine.c -lm
    "$T/tail_check"
    echo "== every knob is heard: none under its floor, none with a half that does nothing (test/knob_check.c, a minute)"
    $CC -std=gnu99 -Wall -Wextra -O2 -o "$T/knob_check" test/knob_check.c app/fl_engine.c -lm
    "$T/knob_check" > "$T/knobs.txt" ||
        { grep -E '!|H \(' "$T/knobs.txt" >&2; echo "fmloop/build.sh: a knob changes its sound too little (the lines above, of out/check/knobs.txt)" >&2; exit 1; }
    tail -n 2 "$T/knobs.txt"
    echo "== the player"
    $CC $W -Wno-format -DFL_DEBUG -O1 -g -fsanitize=address,undefined -o "$T/seq_test" test/seq_test.c $SRC -lm
    "$T/seq_test"
    echo "== the player, played adversarially (test/qa_test.c)"
    $CC $W -Wno-format -DFL_DEBUG -O1 -g -fsanitize=address,undefined -o "$T/qa_test" test/qa_test.c $SRC -lm
    "$T/qa_test"
    echo "== the app against a stand-in FM-1"
    $CC $W -O1 -g -fsanitize=address,undefined -Itest/stub -Iapp -o "$T/app_test" test/app_test.c app/fl_view.c app/fl_spk.c $SRC -lm
    "$T/app_test"
    echo "== the same as a measuring build (FA_SY_MEASURE 1: what a two-unit run asks of the radio)"
    $CC $W -DFA_SY_MEASURE=1 -O1 -g -fsanitize=address,undefined -Itest/stub -Iapp -o "$T/app_test_measure" test/app_test.c app/fl_view.c app/fl_spk.c $SRC -lm
    "$T/app_test_measure" > "$T/app_test_measure.log" || { grep -B 3 FAIL "$T/app_test_measure.log" >&2; exit 1; }
    tail -n 1 "$T/app_test_measure.log"
    echo "== the app, played adversarially (test/qa_app_test.c)"
    $CC $W -O1 -g -fsanitize=address,undefined -Itest/stub -Iapp -o "$T/qa_app_test" test/qa_app_test.c app/fl_view.c app/fl_spk.c $SRC -lm
    "$T/qa_app_test"
    echo "== random hands on the app (test/app_random_test.c): forty players, four at a time"
    $CC $W -O1 -g -fsanitize=address,undefined,float-cast-overflow -Itest/stub -Iapp -o "$T/app_random_test" \
        test/app_random_test.c app/fl_view.c app/fl_spk.c $SRC -lm
    printf '%s\n' 0 10 20 30 | xargs -P 4 -I@ "$T/app_random_test" @ 10 20
    echo "== the picture, through a played session"
    $CC $W -O1 -g -fsanitize=address,undefined -o "$T/view_shot" test/view_shot.c app/fl_view.c $SRC -lm
    "$T/view_shot" "$T/shots" | tail -1
    echo "== the simulator's scripts against the stand-in FM-1"
    $CC $W -O1 -g -fsanitize=address,undefined -Itest/stub -Iapp -o "$T/script_run" test/script_run.c app/fl_view.c app/fl_spk.c $SRC -lm
    for t in app/tests/*.txt; do
        n=$(basename "$t" .txt)
        mkdir -p "$T/$n"
        echo "-- $n"
        if "$T/script_run" "$t" "$T/$n" > "$T/$n.log"; then
            grep -v '^  ok' "$T/$n.log" || true
        else
            cat "$T/$n.log"
            echo "fmloop/build.sh: $n failed" >&2
            exit 1
        fi
    done
    echo "fmloop/build.sh: every check passed" ;;
prepare)
    prepare ;;
host)
    prepare
    echo "== fm1-base's Bluetooth clock test, with our patch (fmloop/patches)"
    mkdir -p "$HERE/out"
    ${CC:-cc} -Wextra -o "$HERE/out/ble_time_test" "$B/tests/bt/ble_time_test.c" && "$HERE/out/ble_time_test" ||
        { echo "fmloop/build.sh: fm1-base's Bluetooth clock test failed with fmloop/patches" >&2; exit 1; }
    (cd "$HERE" && "$(py)" "$B/tools/build.py" app --host)
    OUT="$HERE/out/host"
    rm -rf "$OUT"
    mkdir -p "$OUT"
    for t in "$HERE"/app/tests/*.txt; do
        n=$(basename "$t" .txt)
        mkdir -p "$OUT/$n"
        echo "== $n" | tee -a "$OUT/host.log"
        "$HERE/app/build/host/fmloop_host" "$t" "$OUT/$n" 2>&1 | tee -a "$OUT/host.log" || true
    done
    n=$(grep -c '^host: ' "$OUT/host.log" || true)
    want=$(ls "$HERE"/app/tests/*.txt | wc -l)
    if grep -q '^FAIL' "$OUT/host.log" || [ "$n" != "$want" ]; then
        echo "fmloop/build.sh: the host simulator's checks failed ($n of $want scripts ran to their end):" >&2
        grep '^FAIL' "$OUT/host.log" >&2 || true
        exit 1
    fi
    echo "fmloop/build.sh: $want scripts, every check passed" ;;
package)
    prepare
    rm -f "$HERE"/app/build/*.fwsc
    mkdir -p "$HERE/out"
    if [ -f "$HERE/docs/screen.png" ]; then
        (cd "$HERE" && "$(py)" "$B/tools/build.py" app --release "$VERSION")
        cp "$HERE/app/build/fmloop-$VERSION.fwsc" "$HERE/out/fmloop-fm1-$VERSION.fwsc"
    else
        (cd "$HERE" && "$(py)" "$B/tools/build.py" app)
        cp "$HERE/app/build/fmloop.fwsc" "$HERE/out/fmloop-fm1-dev.fwsc"
    fi
    ls -l "$HERE"/out/*.fwsc
    sha256sum "$HERE"/out/*.fwsc 2>/dev/null || shasum -a 256 "$HERE"/out/*.fwsc ;;
*)
    echo "usage: fmloop/build.sh [check|prepare|host|package]" >&2; exit 2 ;;
esac
