#!/usr/bin/env python3
"""(SYNC test build) fm1.toml ir_pass: each unit's IR passed on unchanged (fm1-base tools/build.py: "without changes
the round trip makes the same code"), so the build writes each unit's optimised IR and stack_check can bound the
stacks (tools/stack_depth.py resolves the indirect calls on it). Usage: ir_copy.py IN.ll OUT.ll [UNIT]"""
import shutil
import sys

shutil.copyfile(sys.argv[1], sys.argv[2])
