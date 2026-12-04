#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""FMLOOP's control map checked, and written out as the manual's table.

  tools/controls.py check          fails (exit 1) when the map breaks a rule
  tools/controls.py table          the Markdown table for the README

The rules (Evan's: "stop having multiple knobs do the same thing"):
  1. one control, one gesture, one part, one mode: one job
  2. inside a mode no job belongs to two controls (the same job on the same control in another mode is fine:
     PLAY and VOLUME work everywhere)
  3. every knob has a job for every part on the main page, and no knob's job repeats on another knob
  4. every button, encoder and key group of the FM-1 has a job on the main page
"""
import re, sys, pathlib

HERE = pathlib.Path(__file__).resolve().parent
DEF = HERE.parent / "app" / "fl_ctl.def"
BUTTONS = ["FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC", "OCTDN", "OCTUP"]
ENCODERS = ["SELECT", "ALGO", "PRESET", "K1", "K2", "K3", "K4"]
OTHER = ["MASTER", "WHITE", "BLACK"]
PARTS = ["DRUMS", "BASS", "CHORDS", "LEAD"]
PRINTED = {"OCTDN": "OCT-", "OCTUP": "OCT+", "ALGO": "ALGORITHM", "PRESET": "PRESETS", "K1": "KNOB 1", "K2": "KNOB 2",
           "K3": "KNOB 3", "K4": "KNOB 4", "WHITE": "white keys", "BLACK": "black keys"}
GEST = {"TAP": "", "HOLD": " held", "TURN": "", "PRESS": "", "DTAP": " tapped twice"}


def load():
    rows = []
    for m in re.finditer(r'^CTL\(\s*(\w+),\s*(\w+),\s*(\w+),\s*(\w+),\s*(\w+),\s*"([^"]*)",\s*"([^"]*)"\)', DEF.read_text(), re.M):
        rows.append(dict(zip(("mode", "ctl", "gest", "part", "job", "label", "what"), m.groups())))
    return rows


def check(rows):
    bad = []
    seen = {}
    for r in rows:
        if r["ctl"] not in BUTTONS + ENCODERS + OTHER:
            bad.append(f"unknown control {r['ctl']}")
        for p in (PARTS if r["part"] == "ANY" else [r["part"]]):
            k = (r["mode"], r["ctl"], r["gest"], p)
            if k in seen:
                bad.append(f"two jobs for {k}: {seen[k]} and {r['job']}")
            seen[k] = r["job"]
    for mode in sorted({r["mode"] for r in rows}):
        owner = {}
        for r in rows:
            if r["mode"] != mode:
                continue
            o = owner.setdefault(r["job"], r["ctl"])
            if o != r["ctl"]:
                bad.append(f"{mode}: the job {r['job']} is on {o} and on {r['ctl']}")
    for p in PARTS:
        labels = {}
        for k in ("K1", "K2", "K3", "K4"):
            got = [r for r in rows if r["mode"] == "PLAY" and r["ctl"] == k and r["part"] in (p, "ANY")]
            if len(got) != 1:
                bad.append(f"PLAY: {k} has {len(got)} jobs for {p}")
                continue
            if got[0]["label"] in labels:
                bad.append(f"PLAY, {p}: {k} and {labels[got[0]['label']]} are both {got[0]['label']}")
            labels[got[0]["label"]] = k
    for c in BUTTONS + ENCODERS + OTHER:
        if not any(r["mode"] == "PLAY" and r["ctl"] == c for r in rows):
            bad.append(f"PLAY: {c} has no job")
    return bad


def table(rows):
    out = []
    for mode, title in (("PLAY", "The main page"), ("FX", "While FX is held"), ("SETUP", "The setup page (GLO)")):
        out.append(f"### {title}\n")
        out.append("| Control | Part | Name | What it does |")
        out.append("| --- | --- | --- | --- |")
        for r in rows:
            if r["mode"] != mode:
                continue
            ctl = PRINTED.get(r["ctl"], r["ctl"]) + GEST[r["gest"]]
            part = "" if r["part"] == "ANY" else r["part"].lower()
            out.append(f"| {ctl} | {part} | {r['label']} | {r['what']} |")
        out.append("")
    return "\n".join(out)


if __name__ == "__main__":
    rows = load()
    if len(sys.argv) > 1 and sys.argv[1] == "table":
        print(table(rows))
        sys.exit(0)
    bad = check(rows)
    for b in bad:
        print("FAIL " + b)
    print(f"controls: {len(rows)} jobs, {len(bad)} faults")
    sys.exit(1 if bad else 0)
