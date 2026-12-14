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
    for mode, title in (("PLAY", "The main page"), ("FX", "While FX is held"), ("FXKEY", "While an effect key is held"),
                        ("STYLE", "While ARP is held"), ("SEQ", "While SEQ is held"), ("BAND", "While PLAY is held"),
                        ("EDIT", "The note editor (KEEP held)"),
                        ("SETUP", "The setup page (GLO)"), ("DICE", "The DICE page (GLO again)"),
                        ("SPACE", "The SPACE page (GLO a third time)")):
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


def header(rows):
    """app/fl_ctl_gen.h: the names the screen prints above the knobs of FX held and of an effect key held, taken from
    the map (a sound's own four knobs are named by the engine, each sound its own)"""
    def lab(mode, ctl, part):
        got = [r for r in rows if r["mode"] == mode and r["ctl"] == ctl and r["part"] in (part, "ANY")]
        return got[0]["label"] if got else ""
    o = ["/* The knobs' names on the screen: made by tools/controls.py from fl_ctl.def. Do not edit. */", "#pragma once"]
    o.append("static const char *const FL_FXKNOB_LABEL[4] = {" + ", ".join('"%s"' % lab("FX", k, "ANY") for k in ("K1", "K2", "K3", "K4")) + "};")
    o.append("static const char *const FL_FXKEY_LABEL[4] = {" + ", ".join('"%s"' % lab("FXKEY", k, "ANY") for k in ("K1", "K2", "K3", "K4")) + "};")
    return "\n".join(o) + "\n"


def selftest(rows):
    """the check must catch each kind of fault: break the map four ways and see that it complains"""
    wrong = 0
    def must_fail(name, broken):
        nonlocal wrong
        if not check(broken):
            print(f"FAIL selftest: {name} went unnoticed")
            wrong += 1
    k1 = next(r for r in rows if r["mode"] == "PLAY" and r["ctl"] == "K1" and r["part"] in ("LEAD", "ANY"))
    k2 = next(r for r in rows if r["mode"] == "PLAY" and r["ctl"] == "K2" and r["part"] in ("LEAD", "ANY"))
    must_fail("two knobs with one job", [dict(r, job=k1["job"]) if r is k2 else r for r in rows])
    must_fail("two knobs with one name", [dict(r, label=k1["label"]) if r is k2 else r for r in rows])
    must_fail("one control with two jobs", rows + [dict(k1, job="EXTRA")])
    must_fail("a button with no job", [r for r in rows if r["ctl"] != "SEQ"])
    must_fail("a knob with no job on a part", [r for r in rows if r is not k2])
    return wrong


if __name__ == "__main__":
    rows = load()
    cmd = sys.argv[1] if len(sys.argv) > 1 else "check"
    if cmd == "table":
        print(table(rows))
        sys.exit(0)
    gen = HERE.parent / "app" / "fl_ctl_gen.h"
    if cmd == "header":
        gen.write_text(header(rows))
        print(f"{gen.name} written")
        sys.exit(0)
    bad = check(rows)
    if not gen.exists() or gen.read_text() != header(rows):
        bad.append("app/fl_ctl_gen.h is not what the map says: run tools/controls.py header")
    readme = HERE.parent / "README.md"
    if readme.exists() and table(rows).strip() not in readme.read_text():
        bad.append("README.md's control table is not what the map says: paste the output of tools/controls.py table")
    for b in bad:
        print("FAIL " + b)
    wrong = selftest(rows)
    print(f"controls: {len(rows)} jobs, {len(bad)} faults; the check itself caught {5 - wrong} of 5 planted faults")
    sys.exit(1 if bad or wrong else 0)
