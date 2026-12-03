#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# LOOPTRON, FM-1 edition: our sources laid over Dinghy (github.com/zvenson/dinghy, GPL-3.0-only) at a pinned commit.
#   fm1/build.sh prepare     fetch Dinghy into fm1/work/dinghy (once) and lay our sources and tables over it
#   fm1/build.sh host        prepare, then run the edition on this computer (fm1/tests/run.sh): a C compiler, Python 3
#                            with numpy and Pillow; no FM-1, no toolchain
#   fm1/build.sh [package]   prepare, then Dinghy's own build: fm1/out/looptron-fm1-<version>.fwsc
#                            (needs JieLi's toolchain and three files of JieLi's AC79 SDK: Dinghy's README says how;
#                            .github/workflows/fm1-build.yml does all of it on GitHub)
# LOOPTRON_FM1_VERSION sets the version on the screen (X.Y, one digit each). The package identity is always FM-1_952.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
PIN=14cda7a85d867d9fce7fdc1359b811866cad360e
VERSION="${LOOPTRON_FM1_VERSION:-0.9}"
D="${DINGHY_DIR:-$HERE/work/dinghy}"
MODE="${1:-package}"

prepare() {
    if [ ! -d "$D/.git" ]; then
        mkdir -p "$D"
        git -C "$D" init -q
        git -C "$D" fetch -q --depth 1 https://github.com/zvenson/dinghy "$PIN"
        git -C "$D" checkout -q FETCH_HEAD
    fi
    [ "$(git -C "$D" rev-parse HEAD)" = "$PIN" ] || { echo "fm1/build.sh: $D is not Dinghy at $PIN" >&2; exit 1; }
    git -C "$D" checkout -q -- firmware tools tests     # (an earlier overlay goes)
    cp "$HERE/src/looptron_fm1.c" "$D/firmware/src/dinghy.c"
    cp "$HERE/src/lt_voice.h" "$HERE/src/lt_fx.h" "$HERE/src/lt_loop.h" "$D/firmware/src/"
    python3 "$HERE/tools/gen_data.py" "$D/firmware/gen/lt_data.h"
    python3 "$HERE/tools/patch_build.py" "$D/tools/build.py"
    echo "fm1/build.sh: LOOPTRON laid over Dinghy $PIN in $D"
}

case "$MODE" in
prepare)
    prepare ;;
host)
    prepare
    LOOPTRON_FM1_VERSION="$VERSION" sh "$HERE/tests/run.sh" "$D" ;;
package)
    prepare
    (cd "$D" && sh build.sh --release "$VERSION")
    mkdir -p "$HERE/out"
    cp "$D/build/dinghy-$VERSION.fwsc" "$HERE/out/looptron-fm1-$VERSION.fwsc"
    ls -l "$HERE/out/looptron-fm1-$VERSION.fwsc"
    sha256sum "$HERE/out/looptron-fm1-$VERSION.fwsc" 2>/dev/null || shasum -a 256 "$HERE/out/looptron-fm1-$VERSION.fwsc" ;;
*)
    echo "usage: fm1/build.sh [prepare|host|package]" >&2; exit 2 ;;
esac
