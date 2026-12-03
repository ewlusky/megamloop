#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# LOOPTRON FM-1 edition on this computer: Dinghy's host harness (tests/host.c) runs the firmware unchanged, a script
# presses the keys, and report.py says what was heard and seen. Called by fm1/build.sh host.
#   fm1/tests/run.sh DINGHY_DIR
# Twice: a plain build (sound, screens, expectations) and one with the address and undefined-behaviour sanitizers
# (the same scripts and four random ones: nothing may read or write out of bounds, overflow or divide by zero).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
D="$1"
[ -f "$D/firmware/src/dinghy.c" ] || { echo "usage: fm1/tests/run.sh DINGHY_DIR (after fm1/build.sh prepare)" >&2; exit 2; }
cd "$D"
OUT=build/host
mkdir -p "$OUT"
rm -f "$OUT"/*.ppm "$OUT"/*.wav "$OUT"/*.log
CF="-Wall -Wno-unused-function -DDINGHY_HOST -DAPP_VER=\"${LOOPTRON_FM1_VERSION:-0.9}\" -Ifirmware/hal -Ifirmware/src -Ifirmware/gen"
CC="${CC:-cc}"
echo "== compile: plain"
$CC -O2 $CF -o "$OUT/looptron" firmware/src/dinghy.c
echo "== compile: with sanitizers"
$CC -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined $CF -o "$OUT/looptron-san" firmware/src/dinghy.c
fail=0
for s in "$HERE"/scripts/*.txt; do
    n=$(basename "$s" .txt)
    echo "== $n"
    timeout 300 "$OUT/looptron" "$OUT/$n" "$s" > "$OUT/$n.log" 2>&1 || { echo "RUN FAILED: $n"; fail=1; }
    grep -v "screen ->" "$OUT/$n.log" || true
    python3 "$HERE/report.py" "$OUT/$n" "$s" || fail=1
done
echo "== instructions per sample (Linux perf counter, if this machine allows it)"
DINGHY_PERF=1 "$OUT/looptron" "$OUT/perf" "$HERE/scripts/08-full.txt" 2>&1 | grep "^perf" || echo "(no perf counter here)"
# The same question where there is no counter: valgrind counts every instruction of a build with the chip's own -Os.
# Dinghy's note for scale: the engines of sloopDX take about 1000 to 1500 a sample and run well on the FM-1.
if command -v valgrind >/dev/null 2>&1; then
    echo "== instructions per sample (valgrind)"
    $CC -Os -g -fno-inline-functions-called-once $CF -o "$OUT/looptron-os" firmware/src/dinghy.c 2>/dev/null
    for n in 03-fx 08-full; do
        timeout 900 valgrind --tool=callgrind --callgrind-out-file="$OUT/cg-$n.out" "$OUT/looptron-os" "$OUT/cg-$n" \
            "$HERE/scripts/$n.txt" > "$OUT/cg-$n.log" 2>&1 || true
        frames=$(sed -n 's/.*(\([0-9]*\) frames).*/\1/p' "$OUT/cg-$n.log" | head -n 1)
        callgrind_annotate --inclusive=yes "$OUT/cg-$n.out" 2>/dev/null | grep -E "app_audio|lt_block|lt_part_render|lt_tick_|lt_r_|fx_frame|fx_prepare|lt_advance|lt_commands" \
            | head -n 16 | python3 -c "
import sys
fr = int('${frames:-0}' or 0)
for l in sys.stdin:
    p = l.split()
    try: ir = int(p[0].replace(',', ''))
    except ValueError: continue
    name = [w for w in p if ':' in w][-1].split(':')[-1] if any(':' in w for w in p) else p[-1]
    print('  $n: %-16s %6.0f instructions a sample' % (name, ir / fr if fr else 0))
"
    done
fi
export ASAN_OPTIONS=detect_leaks=0
for s in "$HERE"/scripts/*.txt; do
    n=$(basename "$s" .txt)
    echo "== sanitizers: $n"
    timeout 600 "$OUT/looptron-san" "$OUT/san-$n" "$s" > "$OUT/san-$n.log" 2>&1 || { echo "SANITIZER RUN FAILED: $n"; tail -n 40 "$OUT/san-$n.log"; fail=1; }
done
for seed in 1 2 3 4; do
    echo "== sanitizers: random panel and MIDI, seed $seed"
    python3 "$HERE/gen_stress.py" "$seed" 45 > "$OUT/stress-$seed.txt"
    timeout 900 "$OUT/looptron-san" "$OUT/stress-$seed" "$OUT/stress-$seed.txt" > "$OUT/stress-$seed.log" 2>&1 \
        || { echo "SANITIZER RUN FAILED: seed $seed"; tail -n 40 "$OUT/stress-$seed.log"; fail=1; }
    python3 "$HERE/report.py" "$OUT/stress-$seed" "$OUT/stress-$seed.txt" --brief || fail=1
done
[ "$fail" = 0 ] && echo "LOOPTRON FM-1: ALL HOST TESTS PASSED" || echo "LOOPTRON FM-1: SOME HOST TESTS FAILED"
exit "$fail"
