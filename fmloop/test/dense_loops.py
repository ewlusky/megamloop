# dense_loops.py OUT IMP [LEADPASSES]: IMPROVISE's cost measured the way a player would meet it.
# Four loops of one bar at 120 BPM are played in through the panel (drums, three hits a sixteenth and two layers;
# bass, two notes a sixteenth and two layers; chords, sixteen; lead, three notes a sixteenth and LEADPASSES layers),
# then every part's IMPROVISE is turned to IMP on the DICE page, and the readout is asked every three seconds.
# LEADPASSES 1: 135, 90, 12 and 90 notes (as dense as hands could make a bar); 9 (as it comes): 450 in the lead,
# near the 512 a loop holds. "Changes in 2.6.1" in ../README.md has the figures.
#
# LEADPASSES 9 with IMP 10 makes blocks run late, and that is what it is for. Run it in the emulator only. On an FM-1's
# built-in speaker a late block is heard before MASTER is applied to it, at full level, so MASTER 0 does not make this
# scenario silent (it was heard on 29 December 2026). LEADPASSES 1 ran on an FM-1 with no block late.
#
# It writes two scripts of the same gestures:
#   OUT.emu.txt   "MS btn MASK", "MS keys MASK", "MS turn ROLE 1", "MS read", "MS say", "MS mark NAME": the lines the
#                 remote panel of every fm1-base firmware takes over USB MIDI, for an emulator or a real FM-1
#                 (buttons FX 1 SEL 2 ENV 4 LFO 8 EDIT 16 GLO 32 HOME 64 SAVE 128 ARP 256 SEQ 512 PLAY 1024
#                 REC 2048; keys: bit k is key k; roles 3..6 are KNOB 1..4). Start it on a fresh FMLOOP: stopped,
#                 no loops, LEAD chosen.
#   OUT.host.txt  the same for fm1-base's host simulator (app/build/host/fmloop_host OUT.host.txt DIR); its expects
#                 are meant to fail: they print how many notes each loop got.
import sys
out, imp = sys.argv[1], int(sys.argv[2])
lead_passes = int(sys.argv[3]) if len(sys.argv) > 3 else 9
B = dict(FX=1, SEL=2, ENV=4, LFO=8, EDIT=16, GLO=32, HOME=64, SAVE=128, ARP=256, SEQ=512, PLAY=1024, REC=2048)
W = [0, 2, 4, 5, 7, 9, 11, 12, 14, 16, 17, 19, 21, 23, 24, 26]      # sixteen keys (on the FM-1 5 and 17 are black:
                                        # a held drum rolls, a chord takes a change; the others are white keys)
ev = []                                 # (ms, kind, a, b)
def tap(t, name): ev.append((t, "tap", name, 0))
def keys(t, ks): ev.append((t, "keys", tuple(sorted(set(ks))), 0))
def turn(t, role, n): ev.append((t, "turn", role, n))
def say(t): ev.append((t, "say", 0, 0))
def read(t): ev.append((t, "read", 0, 0))
def mark(t, name): ev.append((t, "mark", name, 0))
def note(t, what): ev.append((t, "note", what, 0))

BAR, S16 = 2000, 125
def bar(t0, pick, every=1):             # sixteen steps from t0: pick(i) gives the keys of step i
    for i in range(0, 16, every):
        keys(t0 + i * S16 + 8, pick(i))

t = 3000
say(t)
# DRUMS: REC from a stop counts a bar in; a bar of three drums a sixteenth; two layers on top
tap(3500, "SEL")
tap(4000, "REC")
t0 = 6000
bar(t0, lambda i: [W[(0 if i % 4 == 0 else 5 + i % 3)], W[(2 if i % 8 == 4 else 8 + i % 5)], W[(i * 7 + 1) % 16]])
tap(t0 + 1880, "REC")
t0 += BAR
tap(t0 + 20, "REC")
for p in range(2):
    bar(t0 + 150 * 0 + p * BAR, lambda i, p=p: [W[(i * 3 + p) % 16], W[(i * 5 + 2 + p) % 16], W[(i + 9 + 4 * p) % 16]])
t0 += 2 * BAR
tap(t0 - 120, "REC")
note(t0 + 300, "notes0")
# BASS: a bar of two notes a sixteenth, two layers
tap(t0 + 400, "ENV")
t0 += BAR
tap(t0 + 20, "REC")
bar(t0, lambda i: [W[(i * 2) % 8], W[(i * 3 + 1) % 8]])
tap(t0 + 1880, "REC")
t0 += BAR
tap(t0 + 20, "REC")
for p in range(2):
    bar(t0 + p * BAR, lambda i, p=p: [W[(i + 2 * p) % 8], W[(i * 5 + 3 + p) % 8]])
t0 += 2 * BAR
tap(t0 - 120, "REC")
note(t0 + 300, "notes1")
# CHORDS: a chord an eighth, then the eighths between
tap(t0 + 400, "LFO")
t0 += BAR
tap(t0 + 20, "REC")
bar(t0, lambda i: [W[(i // 2 * 3) % 7]], every=2)
tap(t0 + 1880, "REC")
t0 += BAR
tap(t0 + 20, "REC")
bar(t0 + S16, lambda i: [W[(i // 2 * 2 + 1) % 7]], every=2)
t0 += BAR
tap(t0 - 120, "REC")
note(t0 + 300, "notes2")
# LEAD: a bar of three notes a sixteenth, then layers until the loop is nearly full
tap(t0 + 400, "EDIT")
t0 += BAR
tap(t0 + 20, "REC")
bar(t0, lambda i: [W[(i * 2) % 16], W[(i * 2 + 2) % 16], W[(i * 2 + 4) % 16]])
tap(t0 + 1880, "REC")
t0 += BAR
tap(t0 + 20, "REC")
for p in range(lead_passes):
    bar(t0 + p * BAR, lambda i, p=p: [W[(i * 3 + p) % 16], W[(i * 5 + 2 * p + 1) % 16], W[(i * 7 + 3 * p + 2) % 16]])
t0 += lead_passes * BAR
tap(t0 - 120, "REC")
note(t0 + 300, "notes3")
# the DICE page: GLO, GLO; the four knobs
t = t0 + 500
tap(t, "GLO"); t += 500
tap(t, "GLO"); t += 500
say(t); t += 300
for role in (3, 4, 5, 6):
    if imp:
        turn(t, role, imp); t += 160 * imp + 100
    else:
        t += 160 * 10 + 100
say(t); t += 300
tap(t, "HOME"); t += 600
note(t, "imp")
mark(t, "dense"); t += 100
read(t)
for k in range(8):
    t += 3000
    read(t)
say(t + 100)
mark(t + 150, "stop")
tap(t + 300, "PLAY")
read(t + 2500)
END = t + 3000

ev.sort(key=lambda e: e[0])
# the emulator's script
L = []
for (ms, kind, a, b) in ev:
    if kind == "tap":
        L += [(ms, f"btn {B[a]}"), (ms + 100, "btn 0")]
    elif kind == "keys":
        L += [(ms, f"keys {sum(1 << k for k in a)}"), (ms + 60, "keys 0")]
    elif kind == "turn":
        L += [(ms + 160 * i, f"turn {a} 1") for i in range(b)]
    elif kind in ("say", "read"):
        L.append((ms, kind))
    elif kind == "mark":
        L.append((ms, f"mark {a}"))
L.sort(key=lambda x: x[0])
open(out + ".emu.txt", "w").write("".join(f"{ms} {s}\n" for ms, s in L))
# the host simulator's
H, now = ["master 0"], 0
ROLE = {3: "K1", 4: "K2", 5: "K3", 6: "K4"}
for (ms, kind, a, b) in ev:
    if kind in ("say", "read", "mark"):
        continue
    if ms > now:
        H.append(f"wait {ms - now}"); now = ms
    if kind == "tap":
        H.append(f"tap {a}"); now += 80
    elif kind == "keys":
        for k in a:
            H.append(f"key {k} down"); now += 2
        H.append("wait 50"); now += 50
        for k in a:
            H.append(f"key {k} up"); now += 2
    elif kind == "turn":
        H.append(f"turn {ROLE[a]} {b} 160"); now += 160 * b
    elif kind == "note":
        if a == "imp":
            H += [f"expect imp{p} -1" for p in range(4)] + ["expect part -1", "expect run -1"]
        else:
            H += [f"expect {a} -1", f"expect bars{a[-1]} -1", "expect rec -1"]
H.append(f"wait {END - now}")
for p in range(4):
    H.append(f"expect notes{p} -1")
open(out + ".host.txt", "w").write("\n".join(H) + "\n")
print(out, "emulated seconds:", END // 1000 + 1, "events:", len(ev))
