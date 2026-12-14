#!/usr/bin/env python3
"""Rewrite QuadADSR.cpp: explicit per-control config/widget lines and
explicit ID arrays in process(), replacing loop-helper ID arithmetic.
Keeps every other section byte-identical. Run once; output is committed source."""
import math, pathlib, re

p = pathlib.Path(__file__).resolve().parent.parent / "src" / "QuadADSR.cpp"
src = p.read_text()

def frac(sec): return math.log(sec / 0.001) / math.log(10000.0)

STAGES = [("A", "Attack"), ("D", "Decay"), ("S", "Sustain"), ("R", "Release")]
DEF = {"A": frac(0.01), "D": frac(0.2), "S": 0.7, "R": frac(0.3)}

# --- explicit constructor config ---
cfg = ["\tQuadADSR() {", "\t\tconfig(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);", "\t\tresetEffDefaults();"]
for e in range(4):
    n = e + 1
    cfg.append(f'\t\tconfigParam(ENV{n}_LOOP_PARAM, 0.f, 1.f, 0.f, "Envelope {n} Loop");')
    cfg.append(f'\t\tconfigInput(ENV{n}_GATE_INPUT, "Envelope {n} Gate Input");')
    for sname, lname in STAGES:
        if sname == "S":
            cfg.append(f'\t\tconfigParam<SustainQuantity>(ENV{n}_S_PARAM, 0.f, 1.f, 0.7f, "Envelope {n} Sustain");')
            cfg.append(f'\t\tif (auto* q = dynamic_cast<SustainQuantity*>(getParamQuantity(ENV{n}_S_PARAM))) q->env = {e};')
        else:
            cfg.append(f'\t\tconfigParam<TimeQuantity>(ENV{n}_{sname}_PARAM, 0.f, 1.f, {DEF[sname]:.6f}f, "Envelope {n} {lname}");')
            cfg.append(f'\t\tif (auto* q = dynamic_cast<TimeQuantity*>(getParamQuantity(ENV{n}_{sname}_PARAM))) {{ q->env = {e}; q->stage = {STAGES.index((sname, lname))}; }}')
        cfg.append(f'\t\tconfigParam<AttenQuantity>(ENV{n}_{sname}_ATTEN_PARAM, -1.f, 1.f, 1.f, "Envelope {n} {lname} CV Amount");')
        cfg.append(f'\t\tconfigInput(ENV{n}_{sname}_CV_INPUT, "Envelope {n} {lname} CV Input");')
    cfg.append(f'\t\tconfigOutput(ENV{n}_OUTPUT, "Envelope {n} Output");')
cfg.append("\t}")
cfg_text = "\n".join(cfg)

src2 = re.sub(r"\tQuadADSR\(\) \{.*?\n\t\}\n", cfg_text + "\n", src, count=1, flags=re.S)
assert src2 != src, "constructor replace failed"
src = src2

# --- explicit widget creation ---
ROWS = [70, 152, 234, 316]
CLUSTERS = [140, 260, 380, 500]
wid = []
for e in range(4):
    n = e + 1
    y = ROWS[e]
    wid.append(f'\t\taddInput(createInputCentered<PJ301MPort>(Vec(30.f, {y}.f), module, ENV{n}_GATE_INPUT));')
    wid.append(f'\t\taddParam(createParamCentered<CKSS>(Vec(65.f, {y}.f), module, ENV{n}_LOOP_PARAM));')
    for (sname, _lname), cx in zip(STAGES, CLUSTERS):
        wid.append(f'\t\taddParam(createParamCentered<RoundBlackKnob>(Vec({cx - 30}.f, {y}.f), module, ENV{n}_{sname}_PARAM));')
        wid.append(f'\t\taddInput(createInputCentered<PJ301MPort>(Vec({cx}.f, {y}.f), module, ENV{n}_{sname}_CV_INPUT));')
        wid.append(f'\t\taddParam(createParamCentered<RoundBlackKnob>(Vec({cx + 30}.f, {y}.f), module, ENV{n}_{sname}_ATTEN_PARAM));')
    wid.append(f'\t\taddOutput(createOutputCentered<PJ301MPort>(Vec(600.f, {y}.f), module, ENV{n}_OUTPUT));')
wid_text = "\n".join(wid)

# Replace the widget for-loop (from "const float rowY" to the loop end before widget closing brace).
start = src.index("\t\tconst float rowY[4]")
end_marker = "\t}\n};\n\nModel* modelQuadADSR"
end = src.index(end_marker)
src = src[:start] + wid_text + "\n" + src[end:]

# --- process(): explicit ID arrays + substitutions ---
def id_row(kind, e):
    n = e + 1
    if kind == "knob": return ", ".join(f"ENV{n}_{s}_PARAM" for s, _ in STAGES)
    if kind == "atten": return ", ".join(f"ENV{n}_{s}_ATTEN_PARAM" for s, _ in STAGES)
    if kind == "cv": return ", ".join(f"ENV{n}_{s}_CV_INPUT" for s, _ in STAGES)

arrays = []
arrays.append("\t\tstatic const int loopIds[4] = {" + ", ".join(f"ENV{e+1}_LOOP_PARAM" for e in range(4)) + "};")
arrays.append("\t\tstatic const int gateIds[4] = {" + ", ".join(f"ENV{e+1}_GATE_INPUT" for e in range(4)) + "};")
arrays.append("\t\tstatic const int outIds[4] = {" + ", ".join(f"ENV{e+1}_OUTPUT" for e in range(4)) + "};")
for kind, nm in [("knob", "knobIds"), ("atten", "attenIds"), ("cv", "cvIds")]:
    rows_txt = ", ".join("{" + id_row(kind, e) + "}" for e in range(4))
    arrays.append(f"\t\tstatic const int {nm}[4][4] = {{{rows_txt}}};")
arr_text = "\n".join(arrays) + "\n"

anchor = "\t\tfloat sr = args.sampleRate > 0.f ? args.sampleRate : 44100.f;\n"
assert anchor in src
src = src.replace(anchor, anchor + arr_text, 1)

proc_start = src.index("void process(const ProcessArgs& args) override {")
proc_end = src.index("\n\t}\n};", proc_start)
proc = src[proc_start:proc_end]
proc = proc.replace("inputs[e * 5 + 0]", "inputs[gateIds[e]]")
proc = proc.replace("params[e * 9 + 0]", "params[loopIds[e]]")
proc = proc.replace("params[knobParam(e, s)]", "params[knobIds[e][s]]")
proc = proc.replace("params[attenParam(e, s)]", "params[attenIds[e][s]]")
proc = proc.replace("inputs[cvInput(e, s)]", "inputs[cvIds[e][s]]")
proc = proc.replace("outputs[e]", "outputs[outIds[e]]")
src = src[:proc_start] + proc + src[proc_end:]

# Remove now-unused helper statics.
src = re.sub(r"\tstatic int knobParam\(int e, int stage\)[^\n]*\n", "", src)
src = re.sub(r"\tstatic int attenParam\(int e, int stage\)[^\n]*\n", "", src)
src = re.sub(r"\tstatic int cvInput\(int e, int stage\)[^\n]*\n", "", src)

assert "knobParam" not in src and "attenParam" not in src and "cvInput" not in src
p.write_text(src)
print("rewrote", p, len(src.splitlines()), "lines")
