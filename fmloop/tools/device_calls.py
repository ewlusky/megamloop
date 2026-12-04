#!/usr/bin/env python3
"""The FM-1's firmware has memset and memcpy of the C library and nothing else: no strcmp, no strlen, no memmove,
no printf, no libm. The host tests would not notice (they link the whole library), so this reads the app's sources
as the device compiles them (without the PLAT_HOST and FL_DEBUG parts) and fails on a call to anything else.
usage: tools/device_calls.py FILE.c ..."""
import re
import sys

LIBC = (r"str[a-z]+|mem(?!set\b|cpy\b)[a-z]+|v?s?n?f?printf|puts|putchar|malloc|calloc|realloc|free|abs|labs|atoi|atof|"
        r"strto[a-z]+|qsort|rand|srand|exit|abort|assert|"
        r"(?:sin|cos|tan|asin|acos|atan|atan2|sinh|cosh|tanh|exp|exp2|log|log2|log10|pow|sqrt|cbrt|floor|ceil|round|"
        r"trunc|fabs|fmod|fmin|fmax|ldexp|frexp|hypot|lrint|lround)[fl]?")
CALL = re.compile(r"(?<![A-Za-z0-9_.>])(" + LIBC + r")\s*\(")


def device_text(src):
    out, skip = [], 0                    # skip: depth inside a host-only #ifdef (0: not inside)
    for line in src.split("\n"):
        s = line.strip()
        if skip:
            if re.match(r"#\s*if", s):
                skip += 1
            elif re.match(r"#\s*endif", s):
                skip -= 1
            elif skip == 1 and re.match(r"#\s*else", s):
                skip = 0                 # (the #else of a host-only block is the device's)
            out.append("")
            continue
        if re.match(r"#\s*ifdef\s+(?:PLAT_HOST|FL_DEBUG)\b", s):
            skip = 1
            out.append("")
            continue
        out.append(line)
    text = "\n".join(out)
    text = re.sub(r"/\*.*?\*/", lambda m: re.sub(r"[^\n]", " ", m.group(0)), text, flags=re.S)   # comments
    text = re.sub(r"//[^\n]*", "", text)
    text = re.sub(r'"(?:\\.|[^"\\\n])*"', '""', text)                                             # strings
    return text


bad = 0
for path in sys.argv[1:]:
    for n, line in enumerate(device_text(open(path).read()).split("\n"), 1):
        if re.match(r"\s*(?:void|int|char|size_t|float|double)\b.*\b(?:" + LIBC + r")\s*\(.*\)\s*;", line):
            continue                     # (a declaration, not a call)
        for m in CALL.finditer(line):
            print("%s:%d: %s() is not in the FM-1's firmware (memset and memcpy are all it has)" % (path, n, m.group(1)))
            bad += 1
sys.exit(1 if bad else 0)
