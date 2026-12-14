#!/usr/bin/env python3
"""Panel/dead-control audit for QuadADSR (parses explicit widget lines). Exit 1 on any hit."""
import json, pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
cpp = (ROOT / "src" / "QuadADSR.cpp").read_text()
svg = (ROOT / "res" / "QuadADSR.svg").read_text()
fail = []

# Parse widget creation lines in file order.
pat = re.compile(r"add(Param|Input|Output)\(create(?:Param|Input|Output)Centered<([A-Za-z0-9]+)>\(Vec\(([\d.]+)f,\s*([\d.]+)f\), module, QuadADSR::([A-Z0-9_]+)\)\)")
creations = []
for m in pat.finditer(cpp):
    kind, widget, x, y, ident = m.group(1), m.group(2), float(m.group(3)), float(m.group(4)), m.group(5)
    r = 14 if widget == "RoundBlackKnob" else 11
    creations.append((ident, x, y, r, kind))

if len(creations) != 60:
    fail.append(f"widget count {len(creations)} != 60")
ids = [c[0] for c in creations]
if len(set(ids)) != len(ids):
    fail.append("duplicate widget IDs")

for ident, x, y, r, _k in creations:
    if x - r < 0 or x + r > 630 or y - r < 0 or y + r > 380:
        fail.append(f"out of bounds {ident} at ({x},{y}) r{r}")
for i in range(len(creations)):
    for j in range(i + 1, len(creations)):
        n1, x1, y1, r1, _ = creations[i]
        n2, x2, y2, r2, _ = creations[j]
        if abs(y1 - y2) < r1 + r2 and abs(x1 - x2) < r1 + r2:
            fail.append(f"overlap {n1} / {n2}")

keys = [(y, x) for _n, x, y, _r, _k in creations]
if keys != sorted(keys):
    fail.append("creation order is not monotonic by (y,x)")

for lab in ["Gate", "Loop", "Out", "A CV", "D CV", "S CV", "R CV", "A Amt", "D Amt", "S Amt", "R Amt", ">A<", ">D<", ">S<", ">R<"]:
    if lab not in svg:
        fail.append(f"SVG label missing: {lab}")

# Dead-control scan: every ID must appear at least 3 times in the source
# (enum + config + widget; process arrays add more for most).
all_ids = []
for e in range(1, 5):
    for suf in ["LOOP_PARAM", "A_PARAM", "A_ATTEN_PARAM", "D_PARAM", "D_ATTEN_PARAM", "S_PARAM", "S_ATTEN_PARAM", "R_PARAM", "R_ATTEN_PARAM"]:
        all_ids.append(f"ENV{e}_{suf}")
    for suf in ["GATE_INPUT", "A_CV_INPUT", "D_CV_INPUT", "S_CV_INPUT", "R_CV_INPUT"]:
        all_ids.append(f"ENV{e}_{suf}")
    all_ids.append(f"ENV{e}_OUTPUT")
for ident in all_ids:
    n = len(re.findall(rf"\b{ident}\b", cpp))
    if n < 3:
        fail.append(f"possibly dead control {ident}: only {n} references")

# Process must reference the explicit ID arrays.
for tok in ["knobIds[e][s]", "attenIds[e][s]", "cvIds[e][s]", "gateIds[e]", "loopIds[e]", "outIds[e]"]:
    if tok not in cpp:
        fail.append(f"process token missing: {tok}")

man = json.loads((ROOT / "plugin.json").read_text())
if man.get("version") != "2.0.0" or man.get("slug") != "QuadADSR" or man["modules"][0]["slug"] != "QuadADSR":
    fail.append(f"manifest wrong: {man.get('slug')} {man.get('version')}")

if fail:
    print("AUDIT FAIL:")
    for f in fail:
        print(" -", f)
    sys.exit(1)
print(f"AUDIT CLEAN: {len(creations)} widgets (36 params, 20 inputs, 4 outputs), bounds/overlaps/order/labels/dead-controls/manifest OK")
