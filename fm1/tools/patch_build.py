#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Makes Dinghy's tools/build.py build LOOPTRON: its own package identity (FM-1_952, whatever the version) and its
name and colour on the update loader's screen. Every line it changes must be there exactly once, or it stops.

  patch_build.py PATH/TO/dinghy/tools/build.py
"""
import sys
from pathlib import Path

EDITS = [
    ('BOARD_PREFIX = {"fm1": "FM-1_99",', 'BOARD_PREFIX = {"fm1": "FM-1_95",'),
    ('SCREEN_NAME = "DINGHY" ', 'SCREEN_NAME = "LOOPTRON" '),
    ('SCREEN_COLOUR = 0xB47F ', 'SCREEN_COLOUR = 0x2E36 '),          # the teal of LOOPTRON, #2EC4B6
    ('PRODUCT = "FM-1_990" ', 'PRODUCT = "FM-1_952" '),
    ('    PRODUCT = BOARD_PREFIX[BOARD] + "0"\n', '    PRODUCT = BOARD_PREFIX[BOARD] + "2"\n'),
    ('        PRODUCT = BOARD_PREFIX[BOARD] + m[2]\n', '        PRODUCT = BOARD_PREFIX[BOARD] + "2"\n'),
]


def main():
    path = Path(sys.argv[1])
    text = path.read_text()
    for old, new in EDITS:
        if text.count(old) != 1:
            raise SystemExit(f"patch_build.py: expected one line with {old!r}, found {text.count(old)}")
        text = text.replace(old, new)
    path.write_text(text)
    print("patch_build.py: identity FM-1_952, loader screen LOOPTRON")


if __name__ == "__main__":
    main()
